#!/usr/bin/env python3
# -*- coding: utf-8 -*-
#
# Copyright (C) 2026 Julien Eychenne
#
# This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
# License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any
# later version.
#
"""Reference features and speaker embeddings from the original toolkit (torchaudio and onnxruntime), to check the C++
filterbank and the ggml port of the speaker model (development tool).

    python tools/speaker_reference.py OUTDIR sound1.wav[:start:end] ... [--onnx MODEL.onnx] [--gguf MODEL.gguf]

For each sound (optionally a stretch of it, in seconds), resampled to 16 kHz mono as in the spike, writes:

    OUTDIR/NAME.pcm    float32 samples in [-1, 1], as given to the filterbank before scaling to the 16-bit range
    OUTDIR/NAME.fbank  float32 log mel filterbank of the whole sound, frames x 80, without mean subtraction
    OUTDIR/NAME.win    int64 pairs (start, end) of the windows in samples, end excluded: 1.5 s every 0.75 s, the
                       last one ending at the end of the sound; a sound shorter than 1.5 s is one window
    OUTDIR/NAME.emb    float32 L2-normalised embeddings, windows x 256

and OUTDIR/index.txt with one line per sound: NAME samples frames windows dimension. tools/test_fbank.cpp and
tools/test_speaker_embedder.cpp read these files.

The embeddings are computed as in the spike (tools/diarize_spike.py): the filterbank of each window on its own, minus
its mean over the window, through the ONNX model. Kaldi frames are processed independently, so the filterbank of a
window starting at a multiple of the 10 ms frame shift is a slice of the filterbank of the whole sound; the script
checks this. With --gguf it also checks the converted weights (forward pass of tools/convert_speaker_model.py).
"""

import argparse
import math
import os
import sys

import numpy as np

SR = 16000
WINDOW = 24000  # 1.5 s
STEP = 12000    # 0.75 s
SHIFT = 160     # 10 ms


def load(path, start, end):
    import soundfile as sf
    from scipy.signal import resample_poly

    with sf.SoundFile(path) as f:
        sr = f.samplerate
        if start is None:
            x = f.read(dtype='float32', always_2d=True)
        else:
            f.seek(int(start * sr))
            x = f.read(int((end - start) * sr), dtype='float32', always_2d=True)
    x = x.mean(axis=1)
    if sr != SR:
        g = math.gcd(sr, SR)
        x = resample_poly(x, SR // g, sr // g).astype(np.float32)
    return np.clip(x, -1, 1).astype(np.float32)


def fbank(x):
    import torch
    import torchaudio.compliance.kaldi as kaldi

    return kaldi.fbank(torch.from_numpy(x).unsqueeze(0) * (1 << 15), num_mel_bins=80, frame_length=25,
                       frame_shift=10, dither=0.0, sample_frequency=SR, window_type='hamming',
                       use_energy=False).numpy()


def windows(n):
    if n <= WINDOW:
        return [(0, n)]
    starts = list(range(0, n - WINDOW + 1, STEP))
    if starts[-1] + WINDOW < n:
        starts.append(n - WINDOW)
    return [(s, s + WINDOW) for s in starts]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('outdir')
    ap.add_argument('sounds', nargs='+', help='sound file, optionally followed by :start:end in seconds')
    ap.add_argument('--onnx', help='ONNX model (default: download it as tools/convert_speaker_model.py does)')
    ap.add_argument('--gguf', help='converted model, to check its weights against the ONNX model')
    args = ap.parse_args()

    import onnxruntime as ort

    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import convert_speaker_model as conv

    path = args.onnx
    if not path:
        from huggingface_hub import hf_hub_download
        path = hf_hub_download(conv.REPO, conv.ONNX_FILE)
    sess = ort.InferenceSession(path)
    weights = None
    if args.gguf:
        import gguf
        r = gguf.GGUFReader(args.gguf)
        # GGUF stores the dimensions in reverse order; tensor.data has the numpy shape.
        weights = {t.name: np.array(t.data, dtype=np.float32).reshape([int(d) for d in reversed(t.shape)])
                   for t in r.tensors}

    os.makedirs(args.outdir, exist_ok=True)
    lines = []
    for spec in args.sounds:
        parts = spec.rsplit(':', 2)
        if len(parts) == 3:
            p, start, end = parts[0], float(parts[1]), float(parts[2])
        else:
            p, start, end = spec, None, None
        x = load(p, start, end)
        name = os.path.splitext(os.path.basename(p))[0] + ('' if start is None else '_%g_%g' % (start, end))
        whole = fbank(x)
        wins = windows(len(x))
        feats = []
        for s, e in wins:
            f = fbank(x[s:e])
            if s % SHIFT == 0:
                k = s // SHIFT
                d = np.max(np.abs(f - whole[k:k + len(f)]))
                if len(f) > len(whole) - k or d > 1e-4:
                    sys.exit('%s: the filterbank of window %d-%d is not a slice of the whole (%.2e)' % (name, s, e, d))
            feats.append(f - f.mean(axis=0))
        emb = np.zeros((len(wins), conv.EMBEDDING), dtype=np.float32)
        worst = 1.0
        for i, f in enumerate(feats):
            v = sess.run(None, {'feats': f[None].astype(np.float32)})[0][0]
            emb[i] = v / np.linalg.norm(v)
            if weights is not None:
                u = conv.forward(weights, f[None].astype(np.float32))[0]
                worst = min(worst, float(np.dot(u, v) / (np.linalg.norm(u) * np.linalg.norm(v))))
        x.tofile(os.path.join(args.outdir, name + '.pcm'))
        whole.astype(np.float32).tofile(os.path.join(args.outdir, name + '.fbank'))
        np.array(wins, dtype=np.int64).tofile(os.path.join(args.outdir, name + '.win'))
        emb.tofile(os.path.join(args.outdir, name + '.emb'))
        lines.append('%s %d %d %d %d' % (name, len(x), len(whole), len(wins), conv.EMBEDDING))
        print(lines[-1] + ('' if weights is None else '  (GGUF weights: min cosine %.8f)' % worst))
        if weights is not None and worst < 0.99999:
            sys.exit('the GGUF weights do not reproduce the ONNX model')
    with open(os.path.join(args.outdir, 'index.txt'), 'w') as f:
        f.write('\n'.join(lines) + '\n')


if __name__ == '__main__':
    main()
