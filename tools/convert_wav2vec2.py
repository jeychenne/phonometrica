#!/usr/bin/env python3
# -*- coding: utf-8 -*-
#
# Copyright (C) 2026 Julien Eychenne
#
# This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
# License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any
# later version.
#
"""Convert a Hugging Face wav2vec2 CTC checkpoint into a GGUF file for Phonometrica's forced aligner (development
tool; Python is not needed at run time).

    python tools/convert_wav2vec2.py facebook/wav2vec2-xlsr-53-espeak-cv-ft wav2vec2-xlsr-53-espeak-q8_0.gguf \
        --type q8_0

--type sets the storage type of the large matrices (transformer and output layers): f32, f16, q8_0, q5_0 or q4_0.
Convolutions, biases and normalisation weights are always stored in f32. The weight normalisation of the positional
convolution is folded into a plain weight.

tools/wav2vec2_reference.py writes PyTorch log posteriors for test sounds, which tools/test_wav2vec2.cpp compares
with the ggml port.

Tensor names and metadata keys are read by phon/application/wav2vec2.cpp; keep the two in step.
"""

import argparse
import json
import sys

import numpy as np


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('model', help='Hugging Face model id or local folder')
    ap.add_argument('output', help='GGUF file to write')
    ap.add_argument('--type', default='q8_0', choices=['f32', 'f16', 'q8_0', 'q5_0', 'q4_0'])
    ap.add_argument('--license', default='', help='licence of the model, stored in the file (e.g. apache-2.0)')
    args = ap.parse_args()

    import torch
    import gguf
    from transformers import Wav2Vec2ForCTC
    from huggingface_hub import hf_hub_download
    import os

    model = Wav2Vec2ForCTC.from_pretrained(args.model).eval()
    cfg = model.config

    def cfg_file(name):
        if os.path.isdir(args.model):
            return os.path.join(args.model, name)
        return hf_hub_download(args.model, name)

    vocab = json.load(open(cfg_file('vocab.json'), encoding='utf-8'))
    tokens = [None] * len(vocab)
    for t, i in vocab.items():
        tokens[i] = t
    if any(t is None for t in tokens) or len(tokens) != cfg.vocab_size:
        sys.exit('vocab.json does not match the model (%d tokens, vocab_size %d)' % (len(tokens), cfg.vocab_size))
    try:
        prep = json.load(open(cfg_file('preprocessor_config.json'), encoding='utf-8'))
    except Exception:
        prep = {}

    if cfg.feat_extract_norm not in ('layer', 'group'):
        sys.exit('unsupported feat_extract_norm: %s' % cfg.feat_extract_norm)
    if getattr(cfg, 'feat_extract_activation', 'gelu') != 'gelu' or cfg.hidden_act != 'gelu':
        sys.exit('only GELU activations are supported')
    if getattr(cfg, 'num_adapter_layers', 0) and getattr(cfg, 'add_adapter', False):
        sys.exit('models with an adapter are not supported')

    qtype = {'f32': gguf.GGMLQuantizationType.F32, 'f16': gguf.GGMLQuantizationType.F16,
             'q8_0': gguf.GGMLQuantizationType.Q8_0, 'q5_0': gguf.GGMLQuantizationType.Q5_0,
             'q4_0': gguf.GGMLQuantizationType.Q4_0}[args.type]

    w = gguf.GGUFWriter(args.output, 'wav2vec2')
    w.add_name(args.model)
    if args.license:
        w.add_string('general.license', args.license)
    w.add_string('general.source.url', 'https://huggingface.co/' + args.model)
    w.add_uint32('wav2vec2.hidden_size', cfg.hidden_size)
    w.add_uint32('wav2vec2.num_layers', cfg.num_hidden_layers)
    w.add_uint32('wav2vec2.num_heads', cfg.num_attention_heads)
    w.add_uint32('wav2vec2.intermediate_size', cfg.intermediate_size)
    w.add_array('wav2vec2.conv_dim', [int(x) for x in cfg.conv_dim])
    w.add_array('wav2vec2.conv_kernel', [int(x) for x in cfg.conv_kernel])
    w.add_array('wav2vec2.conv_stride', [int(x) for x in cfg.conv_stride])
    w.add_bool('wav2vec2.conv_bias', bool(cfg.conv_bias))
    w.add_string('wav2vec2.feat_extract_norm', cfg.feat_extract_norm)
    w.add_bool('wav2vec2.stable_layer_norm', bool(cfg.do_stable_layer_norm))
    w.add_uint32('wav2vec2.pos_conv_kernel', cfg.num_conv_pos_embeddings)
    w.add_uint32('wav2vec2.pos_conv_groups', cfg.num_conv_pos_embedding_groups)
    w.add_float32('wav2vec2.layer_norm_eps', float(cfg.layer_norm_eps))
    w.add_uint32('wav2vec2.sample_rate', int(prep.get('sampling_rate', 16000)))
    w.add_bool('wav2vec2.do_normalize', bool(prep.get('do_normalize', True)))
    w.add_uint32('wav2vec2.blank_id', int(cfg.pad_token_id))
    w.add_array('wav2vec2.vocab', tokens)

    n_params = 0

    def add(name, t, big=False):
        nonlocal n_params
        a = t.detach().float().cpu().numpy().astype(np.float32)
        n_params += a.size
        if big and qtype != gguf.GGMLQuantizationType.F32 and a.ndim == 2:
            if qtype == gguf.GGMLQuantizationType.F16:
                w.add_tensor(name, a.astype(np.float16))
            else:
                q = gguf.quants.quantize(a, qtype)
                w.add_tensor(name, q, raw_shape=q.shape, raw_dtype=qtype)
        else:
            w.add_tensor(name, a)

    w2v = model.wav2vec2
    fe = w2v.feature_extractor
    for i, layer in enumerate(fe.conv_layers):
        add('fe.conv.%d.weight' % i, layer.conv.weight)
        if layer.conv.bias is not None:
            add('fe.conv.%d.bias' % i, layer.conv.bias)
        norm = getattr(layer, 'layer_norm', None)
        if norm is not None:
            add('fe.norm.%d.weight' % i, norm.weight)
            add('fe.norm.%d.bias' % i, norm.bias)

    fp = w2v.feature_projection
    add('fp.norm.weight', fp.layer_norm.weight)
    add('fp.norm.bias', fp.layer_norm.bias)
    add('fp.proj.weight', fp.projection.weight, big=True)
    add('fp.proj.bias', fp.projection.bias)

    enc = w2v.encoder
    pc = enc.pos_conv_embed.conv
    with torch.no_grad():
        weight = pc.weight  # weight normalisation is applied by the parametrisation (or hook) on access
    add('enc.pos_conv.weight', weight)
    add('enc.pos_conv.bias', pc.bias)
    add('enc.norm.weight', enc.layer_norm.weight)
    add('enc.norm.bias', enc.layer_norm.bias)

    for i, L in enumerate(enc.layers):
        p = 'enc.layers.%d.' % i
        a = L.attention
        for nm, lin in (('q', a.q_proj), ('k', a.k_proj), ('v', a.v_proj), ('o', a.out_proj)):
            add(p + 'attn.%s.weight' % nm, lin.weight, big=True)
            add(p + 'attn.%s.bias' % nm, lin.bias)
        add(p + 'norm1.weight', L.layer_norm.weight)
        add(p + 'norm1.bias', L.layer_norm.bias)
        add(p + 'norm2.weight', L.final_layer_norm.weight)
        add(p + 'norm2.bias', L.final_layer_norm.bias)
        ff = L.feed_forward
        add(p + 'ff.in.weight', ff.intermediate_dense.weight, big=True)
        add(p + 'ff.in.bias', ff.intermediate_dense.bias)
        add(p + 'ff.out.weight', ff.output_dense.weight, big=True)
        add(p + 'ff.out.bias', ff.output_dense.bias)

    add('lm_head.weight', model.lm_head.weight, big=True)
    add('lm_head.bias', model.lm_head.bias)

    w.write_header_to_file()
    w.write_kv_data_to_file()
    w.write_tensors_to_file()
    w.close()
    print('wrote %s (%.1fM parameters, large matrices in %s)' % (args.output, n_params / 1e6, args.type))


if __name__ == '__main__':
    main()
