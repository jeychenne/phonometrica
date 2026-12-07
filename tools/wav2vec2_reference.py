#!/usr/bin/env python3
# -*- coding: utf-8 -*-
#
# Copyright (C) 2026 Julien Eychenne
#
# This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
# License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any
# later version.
#
"""Reference log posteriors from PyTorch, to check the ggml port of wav2vec2 (development tool).

    python tools/wav2vec2_reference.py facebook/wav2vec2-xlsr-53-espeak-cv-ft OUTDIR sound1.wav[:start:end] ...

For each sound (optionally a stretch of it, in seconds), writes OUTDIR/NAME.pcm (16 kHz mono float32 samples, as
given to the model before normalisation) and OUTDIR/NAME.logp (float32 log posteriors, frames x vocabulary), and
OUTDIR/index.txt with one line per sound: NAME frames vocabulary. tools/test_wav2vec2.cpp reads these files.
"""

import math
import os
import sys

import numpy as np


def main():
    if len(sys.argv) < 4:
        sys.exit(__doc__)
    import soundfile as sf
    import torch
    from scipy.signal import resample_poly
    from transformers import Wav2Vec2ForCTC

    model = Wav2Vec2ForCTC.from_pretrained(sys.argv[1]).eval()
    out = sys.argv[2]
    os.makedirs(out, exist_ok=True)
    lines = []
    for spec in sys.argv[3:]:
        parts = spec.rsplit(':', 2)
        path, start, end = (parts[0], float(parts[1]), float(parts[2])) if len(parts) == 3 else (spec, None, None)
        x, sr = sf.read(path, dtype='float64', always_2d=True)
        x = x.mean(axis=1)
        if start is not None:
            x = x[int(start * sr):int(end * sr)]
        if sr != 16000:
            g = math.gcd(int(sr), 16000)
            x = resample_poly(x, 16000 // g, int(sr) // g)
        x = x.astype(np.float32)
        name = os.path.splitext(os.path.basename(path))[0] + ('' if start is None else '_%g_%g' % (start, end))
        xn = (x - x.mean()) / math.sqrt(x.var() + 1e-7)
        with torch.inference_mode():
            logits = model(torch.from_numpy(xn.astype(np.float32))[None]).logits[0]
            lp = torch.log_softmax(logits.double(), dim=-1).float().numpy()
        x.tofile(os.path.join(out, name + '.pcm'))
        lp.astype(np.float32).tofile(os.path.join(out, name + '.logp'))
        lines.append('%s %d %d' % (name, lp.shape[0], lp.shape[1]))
        print(lines[-1])
    with open(os.path.join(out, 'index.txt'), 'w') as f:
        f.write('\n'.join(lines) + '\n')


if __name__ == '__main__':
    main()
