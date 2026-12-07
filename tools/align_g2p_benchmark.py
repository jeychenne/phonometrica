#!/usr/bin/env python3
# -*- coding: utf-8 -*-
#
# Copyright (C) 2026 Julien Eychenne
#
# This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
# License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any
# later version.
#
"""End-to-end benchmark of the ways to turn orthographic text into phones for forced alignment (development tool).

Each annotator's utterance layer of the ALEC recordings (12 recordings of spontaneous Quebec French, phones aligned
by hand by two annotators) is aligned by Phonometrica's C++ aligner (tools/align_file.cpp) in three modes:

  dict          french_mfa.dict only: utterances with a word missing from it are not aligned;
  dict+espeak   the dictionary, and espeak-ng for the words missing from it;
  espeak        espeak-ng only, no dictionary.

The phone layers produced are scored against the same annotator's phones, as in tools/align_benchmark.py: hypothesis
phones are matched to reference phones by edit distance, and only boundaries between identical phones are scored
(boundaries at the edges of the utterance are not). MFA's alignment (the MFA folder) is scored on the same
utterances. The phone error rate (edit distance between the phone sequences, divided by the number of reference
phones) measures how close each mode's pronunciations are to what the annotators heard.

    python tools/align_g2p_benchmark.py --data ~/Data/ALEC-Methods/Hugo/Données --align-file build/align_file \\
        --model wav2vec2-xlsr-53-espeak-f16.gguf --dict french_mfa.dict --espeak-data build/espeak \\
        --language fr-fr --work /tmp/g2p-bench --out report.json

Needs numpy (and align_benchmark.py next to this script). Outputs are cached in --work: delete them to re-run.
"""

import argparse
import json
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from align_benchmark import (PhoneMapper, Scorer, load_alec, mfa_phones, read_textgrid, ref_chunks,  # noqa: E402
                             same_phones)

MODES = ('dict', 'dict+espeak', 'espeak')


def levenshtein(a, b):
    prev = list(range(len(b) + 1))
    for i in range(1, len(a) + 1):
        cur = [i] + [0] * len(b)
        for j in range(1, len(b) + 1):
            cur[j] = min(prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + (a[i - 1] != b[j - 1]))
        prev = cur
    return prev[-1]


def run_aligner(args, wav, annot, out, mode):
    if os.path.exists(out):
        return True
    cmd = [args.align_file, args.model, wav, annot, '1', out]
    if mode == 'dict':
        cmd += [args.dict]
    elif mode == 'dict+espeak':
        cmd += [args.dict, '--language=' + args.language]
    else:
        cmd += ['--espeak', '--language=' + args.language]
    env = dict(os.environ, PHON_ESPEAK_DATA=args.espeak_data)
    print(' '.join(os.path.basename(c) for c in cmd), file=sys.stderr, flush=True)
    r = subprocess.run(cmd, env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    log = out + '.log'
    with open(log, 'w', encoding='utf-8') as f:
        f.write(r.stdout)
        f.write(r.stderr)
    if r.returncode != 0:
        print('  failed (see %s)' % log, file=sys.stderr)
        if os.path.exists(out):
            os.remove(out)
        return False
    return True


def hyp_phones(tiers, s, e):
    phones = [t for t in tiers if t.name == 'phones'][-1].items
    return [(a, b, x.strip()) for (a, b, x) in phones if x.strip() and s - 1e-6 <= (a + b) / 2 <= e + 1e-6]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--data', required=True)
    ap.add_argument('--align-file', required=True)
    ap.add_argument('--model', required=True, help='GGUF acoustic model')
    ap.add_argument('--vocab', default=None, help='vocab.json of the model (default: from the Hugging Face cache)')
    ap.add_argument('--dict', required=True)
    ap.add_argument('--espeak-data', required=True, help='directory that contains espeak-ng-data')
    ap.add_argument('--language', default='fr-fr')
    ap.add_argument('--work', required=True)
    ap.add_argument('--limit', type=int, default=0)
    ap.add_argument('--strip-suffix', default='x')
    ap.add_argument('--out', default=None)
    args = ap.parse_args()

    if args.vocab:
        vocab = json.load(open(args.vocab, encoding='utf-8'))
    else:
        from huggingface_hub import hf_hub_download
        vocab = json.load(open(hf_hub_download('facebook/wav2vec2-xlsr-53-espeak-cv-ft', 'vocab.json'),
                               encoding='utf-8'))
    mapper = PhoneMapper(vocab, strip_suffix=args.strip_suffix)

    def labels(ph):
        return [tuple(mapper.map(x) or [x]) for (_, _, x) in ph]

    os.makedirs(args.work, exist_ok=True)
    files = load_alec(args.data)
    if args.limit:
        files = files[:args.limit]

    # (reference, system, subset) -> Scorer; subset 'common' = utterances aligned by every mode and MFA.
    scores, per = {}, {}
    counts = {}

    def scorer(key):
        return scores.setdefault(key, Scorer())

    for f in files:
        mfa = read_textgrid(f['mfa']) if f['mfa'] else None
        for annot, path in sorted(f['refs'].items()):
            ref_tiers = read_textgrid(path)
            outs = {}
            for mode in MODES:
                out = os.path.join(args.work, '%s_%s_%s.TextGrid' % (f['stem'], annot, mode))
                if run_aligner(args, f['wav'], path, out, mode):
                    outs[mode] = read_textgrid(out)
            for (s, e, ph) in ref_chunks(ref_tiers):
                ref_lab = labels(ph)
                hyps = {}
                for mode, tiers in outs.items():
                    hp = hyp_phones(tiers, s, e)
                    if hp:
                        hyps[mode] = hp
                if mfa:
                    mp, _ = mfa_phones(mfa, s, e)
                    if mp:
                        hyps['MFA'] = mp
                c = counts.setdefault(annot, {'utterances': 0, 'ref_phones': 0})
                c['utterances'] += 1
                c['ref_phones'] += len(ph)
                common = all(m in hyps for m in MODES + ('MFA',))
                for system, hp in hyps.items():
                    c['aligned ' + system] = c.get('aligned ' + system, 0) + 1
                    hyp_lab = labels(hp)
                    pairs = same_phones(ref_lab, hyp_lab)
                    subsets = ['all'] + (['common'] if common else [])
                    for subset in subsets:
                        scorer((annot, system, subset)).add(ph, hp, s, e, pairs)
                        p = per.setdefault((annot, system, subset), [0, 0])
                        p[0] += levenshtein(ref_lab, hyp_lab)
                        p[1] += len(ref_lab)

    rows = []
    for (ref, system, subset), sc in sorted(scores.items()):
        d = sc.summary()
        errs, n = per[(ref, system, subset)]
        d.update({'reference': ref, 'system': system, 'subset': subset, 'per': round(100.0 * errs / max(n, 1), 1)})
        rows.append(d)
    print('%-9s %-12s %-7s %6s %6s %6s %6s %6s %7s %7s %6s' % (
        'reference', 'system', 'subset', 'n', '10ms', '20ms', '25ms', '50ms', 'mean', 'median', 'PER'))
    for d in rows:
        if d.get('n', 0) == 0:
            continue
        print('%-9s %-12s %-7s %6d %6.1f %6.1f %6.1f %6.1f %7.1f %7.1f %6.1f' % (
            d['reference'], d['system'], d['subset'], d['n'], d['<=10ms'], d['<=20ms'], d['<=25ms'], d['<=50ms'],
            d['mean_abs_ms'], d['median_abs_ms'], d['per']))
    print('counts:', json.dumps(counts, ensure_ascii=False))
    if args.out:
        json.dump({'counts': counts, 'results': rows}, open(args.out, 'w', encoding='utf-8'), ensure_ascii=False,
                  indent=1)


if __name__ == '__main__':
    main()
