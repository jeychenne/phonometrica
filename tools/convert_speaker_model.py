#!/usr/bin/env python3
# -*- coding: utf-8 -*-
#
# Copyright (C) 2026 Julien Eychenne
#
# This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
# License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any
# later version.
#
"""Convert the WeSpeaker ResNet34 speaker embedding model (VoxCeleb, ONNX export) into a GGUF file for Phonometrica's
speaker separation (development tool; Python is not needed at run time).

    python tools/convert_speaker_model.py speaker-resnet34-f32.gguf --check
    python tools/convert_speaker_model.py speaker-resnet34-f32.gguf --onnx path/to/voxceleb_resnet34.onnx

Without --onnx the model is downloaded from Hugging Face (Wespeaker/wespeaker-voxceleb-resnet34, Apache 2.0). Needs
numpy, onnx and gguf; --check also needs torch and onnxruntime.

The export already folds batch normalisation into the convolutions, so every convolution has a bias and the network
is made of 2D convolutions, ReLU, residual additions, statistics pooling and one linear layer:

    input       features (frames x 80), seen as an image with 1 channel, 80 rows (mel bins), frames columns
    conv1       3x3, 1 -> 32, stride 1, padding 1, ReLU
    layer1..4   [3, 4, 6, 3] basic blocks with [32, 64, 128, 256] channels; the first block of layers 2-4 has stride 2
                and a 1x1 shortcut convolution with stride 2. Block: relu(conv2(relu(conv1(x))) + shortcut(x)), where
                conv1 carries the block's stride, both are 3x3 with padding 1, and shortcut(x) is x when absent.
    pooling     over time (the columns) for each channel and row (256 x 10 = 2560 values): mean, and standard
                deviation with the unbiased variance plus 1e-7 under the square root; flattened channel-major
                (index = channel * 10 + row) and concatenated as [means, deviations] (5120 values)
    seg1        linear 5120 -> 256 (weight 256 x 5120, applied as W x + b)

The export subtracts a constant vector from the output of seg1; it is folded into seg1.bias here. Embeddings are
L2-normalised by the caller.

Front end (not part of the network; see the metadata): Kaldi log mel filterbank of the samples scaled to the 16-bit
range, as torchaudio.compliance.kaldi.fbank with num_mel_bins=80, frame_length=25, frame_shift=10, dither=0,
window_type='hamming', use_energy=False and the other defaults (pre-emphasis 0.97, DC removal, 512-point FFT, power
spectrum, mel filters from 20 Hz to the Nyquist frequency, snip_edges), then the mean of each mel bin over the window
is subtracted.

Tensor names and metadata keys are read by phon/application/speaker_embedder.cpp; keep the two in step.
tools/speaker_reference.py writes features and embeddings for test sounds, which the C++ parity tests compare with.
"""

import argparse
import os
import sys

import numpy as np

REPO = 'Wespeaker/wespeaker-voxceleb-resnet34'
ONNX_FILE = 'voxceleb_resnet34.onnx'
BLOCKS = [3, 4, 6, 3]
CHANNELS = [32, 64, 128, 256]
STRIDES = [1, 2, 2, 2]
MEL_BINS = 80
EMBEDDING = 256
STD_EPS = 1e-7

# Settings of the speaker separation, chosen in the spike (PLAN-diarization.md, section 4.1).
WINDOW = 1.5
STEP = 0.75


def read_onnx(path):
    """Return the named weights of the network, in the layout described in the module docstring."""
    import onnx
    from onnx import numpy_helper

    model = onnx.load(path)
    g = model.graph
    inits = {t.name: numpy_helper.to_array(t).astype(np.float32) for t in g.initializer}
    if [i.name for i in g.input] != ['feats'] or [o.name for o in g.output] != ['embs']:
        sys.exit('unexpected inputs or outputs: is this the WeSpeaker ResNet34 export?')
    ops = {n.op_type for n in g.node}
    if 'BatchNormalization' in ops:
        sys.exit('batch normalisation is not folded in this export')

    def attrs(n):
        return {a.name: onnx.helper.get_attribute_value(a) for a in n.attribute}

    convs = [n for n in g.node if n.op_type == 'Conv']
    out = {}
    k = 0

    def take(name, kernel, stride, cin, cout, src=None):
        nonlocal k
        if k >= len(convs):
            sys.exit('fewer convolutions than expected')
        n = convs[k]
        k += 1
        a = attrs(n)
        w = inits[n.input[1]]
        b = inits[n.input[2]]
        pad = kernel // 2
        if (w.shape != (cout, cin, kernel, kernel) or list(a['strides']) != [stride, stride]
                or list(a['pads']) != [pad] * 4 or a.get('group', 1) != 1 or list(a.get('dilations', [1, 1])) != [1, 1]):
            sys.exit('convolution %d (%s) does not match the expected network: %s, %s'
                     % (k, name, w.shape, a))
        if src is not None and n.input[0] != src:
            sys.exit('convolution %d (%s) does not take the expected input' % (k, name))
        out[name + '.weight'] = w
        out[name + '.bias'] = b
        return n

    take('conv1', 3, 1, 1, CHANNELS[0])
    cin = CHANNELS[0]
    for L, (nb, c, s) in enumerate(zip(BLOCKS, CHANNELS, STRIDES), start=1):
        for b in range(nb):
            p = 'layer%d.%d.' % (L, b)
            stride = s if b == 0 else 1
            c1 = take(p + 'conv1', 3, stride, cin, c)
            take(p + 'conv2', 3, 1, c, c)
            if stride != 1 or cin != c:
                take(p + 'shortcut', 1, stride, cin, c, src=c1.input[0])
            cin = c
    if k != len(convs):
        sys.exit('%d convolutions left over' % (len(convs) - k))

    gemm = [n for n in g.node if n.op_type == 'Gemm']
    if len(gemm) != 1 or attrs(gemm[0]).get('transB', 0) != 1:
        sys.exit('expected one Gemm node with transB = 1')
    w = inits[gemm[0].input[1]]
    b = inits[gemm[0].input[2]]
    rows = CHANNELS[-1] * (MEL_BINS // 8)
    if w.shape != (EMBEDDING, 2 * rows) or b.shape != (EMBEDDING,):
        sys.exit('unexpected shape of the linear layer: %s' % (w.shape,))
    # The export ends with "Sub(seg_1 output, mean_vec)".
    subs = [n for n in g.node if n.op_type == 'Sub' and n.output[0] == 'embs']
    if subs:
        mv = inits.get(subs[0].input[1])
        if mv is None or mv.shape != (EMBEDDING,):
            sys.exit('unexpected final subtraction')
        b = b - mv
    out['seg1.weight'] = w
    out['seg1.bias'] = b
    return out


def forward(weights, feats):
    """Reference forward pass from the converted weights (torch, float64). feats: batch x frames x 80, mean
    subtracted. Returns batch x 256, not normalised."""
    import torch
    import torch.nn.functional as F

    W = {k: torch.from_numpy(v).double() for k, v in weights.items()}

    def conv(x, name, stride):
        w = W[name + '.weight']
        return F.conv2d(x, w, W[name + '.bias'], stride=stride, padding=w.shape[-1] // 2)

    x = torch.from_numpy(feats).double().transpose(1, 2).unsqueeze(1)  # batch x 1 x 80 x frames
    x = F.relu(conv(x, 'conv1', 1))
    for L, (nb, s) in enumerate(zip(BLOCKS, STRIDES), start=1):
        for b in range(nb):
            p = 'layer%d.%d.' % (L, b)
            stride = s if b == 0 else 1
            y = conv(F.relu(conv(x, p + 'conv1', stride)), p + 'conv2', 1)
            sc = conv(x, p + 'shortcut', stride) if (p + 'shortcut.weight') in W else x
            x = F.relu(y + sc)
    mean = x.mean(dim=-1)
    std = torch.sqrt(x.var(dim=-1, unbiased=True) + STD_EPS)
    stats = torch.cat([mean.flatten(1), std.flatten(1)], dim=1)
    return (stats @ W['seg1.weight'].T + W['seg1.bias']).numpy()


def check(path, weights):
    """Compare the reference forward pass with onnxruntime on random features of a few lengths."""
    import onnxruntime as ort

    sess = ort.InferenceSession(path)
    rng = np.random.default_rng(1)
    worst_abs, worst_cos = 0.0, 1.0
    for frames in (148, 149, 37, 300):
        f = rng.normal(0, 3, size=(3, frames, MEL_BINS)).astype(np.float32)
        f -= f.mean(axis=1, keepdims=True)
        a = sess.run(None, {'feats': f})[0].astype(np.float64)
        b = forward(weights, f)
        cos = np.sum(a * b, axis=1) / (np.linalg.norm(a, axis=1) * np.linalg.norm(b, axis=1))
        worst_abs = max(worst_abs, float(np.max(np.abs(a - b))))
        worst_cos = min(worst_cos, float(cos.min()))
        print('  %3d frames: max |diff| %.2e, min cosine %.8f' % (frames, np.max(np.abs(a - b)), cos.min()))
    if worst_cos < 0.99999:
        sys.exit('the converted weights do not reproduce the ONNX model (cosine %.6f)' % worst_cos)
    print('check passed (max |diff| %.2e, min cosine %.8f)' % (worst_abs, worst_cos))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('output', help='GGUF file to write')
    ap.add_argument('--onnx', help='local ONNX file (default: download %s from %s)' % (ONNX_FILE, REPO))
    ap.add_argument('--check', action='store_true',
                    help='compare a forward pass of the converted weights with onnxruntime before writing')
    args = ap.parse_args()

    import gguf

    path = args.onnx
    if not path:
        from huggingface_hub import hf_hub_download
        path = hf_hub_download(REPO, ONNX_FILE)
    weights = read_onnx(path)
    if args.check:
        check(path, weights)

    w = gguf.GGUFWriter(args.output, 'speaker')
    w.add_name('WeSpeaker ResNet34 (VoxCeleb)')
    w.add_string('general.license', 'apache-2.0')
    w.add_string('general.source.url', 'https://huggingface.co/' + REPO)
    w.add_string('general.description', 'Converted from %s by tools/convert_speaker_model.py; batch normalisation '
                 'folded into the convolutions and the output mean folded into seg1.bias.' % ONNX_FILE)
    w.add_string('speaker.network', 'resnet34')
    w.add_array('speaker.blocks', BLOCKS)
    w.add_array('speaker.channels', CHANNELS)
    w.add_array('speaker.strides', STRIDES)
    w.add_uint32('speaker.embedding_length', EMBEDDING)
    w.add_string('speaker.pooling', 'mean_std')
    w.add_float32('speaker.pooling_eps', STD_EPS)
    # Front end.
    w.add_uint32('speaker.sample_rate', 16000)
    w.add_float32('speaker.sample_scale', 32768.0)
    w.add_uint32('speaker.num_mel_bins', MEL_BINS)
    w.add_float32('speaker.frame_length', 0.025)
    w.add_float32('speaker.frame_shift', 0.010)
    w.add_string('speaker.window_type', 'hamming')
    w.add_float32('speaker.preemphasis', 0.97)
    w.add_bool('speaker.remove_dc', True)
    w.add_float32('speaker.low_freq', 20.0)
    w.add_float32('speaker.high_freq', 8000.0)
    w.add_bool('speaker.snip_edges', True)
    w.add_string('speaker.feature_norm', 'mean')
    # Speaker separation.
    w.add_float32('speaker.window', WINDOW)
    w.add_float32('speaker.step', STEP)

    n_params = 0
    for name, a in weights.items():
        n_params += a.size
        w.add_tensor(name, np.ascontiguousarray(a, dtype=np.float32))

    w.write_header_to_file()
    w.write_kv_data_to_file()
    w.write_tensors_to_file()
    w.close()
    print('wrote %s (%d tensors, %.2fM parameters, f32)' % (args.output, len(weights), n_params / 1e6))


if __name__ == '__main__':
    main()
