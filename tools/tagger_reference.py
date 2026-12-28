#!/usr/bin/env python3
# -*- coding: utf-8 -*-
#
# Copyright (C) 2026 Julien Eychenne
#
# This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
# License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any
# later version.
#
"""Reference labels and scores from PyTorch, to check the C++ part-of-speech tagger (development tool).

    python -I tools/tagger_reference.py runs/validation/model.pt ~/Data/tagger-spike/ud OUTDIR rhap:test [ps:test]
        [--lexicon rhap:train ps:train | --no-lexicon] [--fallback gsd:train gsd:dev gsd:test | --no-fallback]

For each treebank split, runs the checkpoint of tools/train_tagger.py on the tokens of each recording (the treebank's
tokens, punctuation removed, in windows as the C++ tagger cuts them) and writes OUTDIR/NAME.tsv (a line "D<TAB>doc"
per recording, then "T<TAB>form<TAB>upos<TAB>feats<TAB>lemma" per token), OUTDIR/NAME.logits (float32 scores, per
token: UPOS, features, lemma rules, in the order of the model file's labels), OUTDIR/index.txt (one NAME per line)
and OUTDIR/scores.json (accuracy per split, for tools/convert_tagger.py --results). tools/test_tagger_parity.cpp reads
these files. Lemmas come from the checkpoint's lexicon (see Lexicon in tools/train_tagger.py); for a checkpoint
written before the lexicon existed, --lexicon builds it from the splits it was trained on, and --fallback builds the
fallback lexicon.

For English, the tokens are those of the transcriptions (see tools/train_tagger.py), and the test files that
tools/train_tagger.py --write-tests makes for French are written to OUTDIR/tests.
"""

import argparse
import importlib.util
import json
import os
import sys

import numpy as np


def load_trainer():
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'train_tagger.py')
    spec = importlib.util.spec_from_file_location('train_tagger', path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('checkpoint')
    ap.add_argument('data')
    ap.add_argument('out')
    ap.add_argument('splits', nargs='+', help='e.g. rhap:test')
    ap.add_argument('--threads', type=int, default=8)
    ap.add_argument('--batch', type=int, default=8)
    ap.add_argument('--lexicon', nargs='+', help='build the lexicon from these splits (the training splits)')
    ap.add_argument('--no-lexicon', action='store_true', help='lemmas from the lemma head only')
    ap.add_argument('--fallback', nargs='+', help='build the fallback lexicon from these splits (gsd:train...)')
    ap.add_argument('--no-fallback', action='store_true', help='no fallback lexicon')
    args = ap.parse_args()

    import torch
    from transformers import AutoConfig, AutoModel, AutoTokenizer
    tt = load_trainer()

    torch.set_num_threads(args.threads)
    ck = torch.load(args.checkpoint, map_location='cpu', weights_only=False)
    meta = ck['meta']
    tokenizer = AutoTokenizer.from_pretrained(meta['encoder'])
    encoder = AutoModel.from_config(AutoConfig.from_pretrained(meta['encoder']), add_pooling_layer=False)
    model = tt.make_model(encoder, len(meta['upos']), len(meta['feats']), len(meta['lemma_rules']))
    model.load_state_dict(ck['state_dict'])
    model.eval()
    labels = tt.Labels(meta['upos'], meta['feats'], meta['lemma_rules'])
    lexicon = tt.checkpoint_lexicon(meta, args.data, args.lexicon, args.no_lexicon)
    fallback, source = tt.checkpoint_fallback(meta, args.data, args.fallback, none=args.no_fallback)
    print('lexicon: %s; fallback: %s' % ('none' if lexicon is None else '%d (form, UPOS) pairs' % len(lexicon),
                                         'none' if fallback is None else '%d pairs, %s' % (len(fallback), source)))
    subwords = tt.SubwordCache(tokenizer, meta['max_subwords'])
    ids = (tokenizer.cls_token_id, tokenizer.sep_token_id, tokenizer.pad_token_id)

    class Settings:
        eval_length = meta['window_length']
        eval_stride = meta['window_stride']
        max_subwords = meta['max_subwords']
        batch = args.batch

    os.makedirs(args.out, exist_ok=True)
    names, scores, tests = [], {}, {}
    for split in args.splits:
        name = split.replace(':', '_')
        if meta['language'] == 'en':
            sentences = tt.load_english(args.data, split)
            tt.set_english_tokens(sentences, tt.Rules.from_json(meta['tokenizer_rules']))
            tests[name] = sentences
        else:
            sentences = tt.load_split(os.path.expanduser(args.data), split)
        docs = tt.streams(sentences)
        logits = {}
        pred = tt.predict(model, subwords, labels, docs, Settings, ids, logits, lexicon, fallback)
        r = tt.score(docs, pred)
        scores[name] = {m: r[m] for m in ('upos', 'feats', 'lemma')}
        print('%s: %d tokens, UPOS %.3f, features %.3f, lemma %.3f' % (name, r['tokens'], r['upos'], r['feats'],
                                                                         r['lemma']))
        with open(os.path.join(args.out, name + '.tsv'), 'w', encoding='utf-8') as f, \
                open(os.path.join(args.out, name + '.logits'), 'wb') as b:
            for doc, toks in docs.items():
                f.write('D\t%s\n' % doc)
                for t, (u, fe, le), (lu, lf, ll) in zip(toks, pred[doc], logits[doc]):
                    f.write('T\t%s\t%s\t%s\t%s\n' % (t['form'], u, fe, le))
                    np.asarray(lu + lf + ll, dtype=np.float32).tofile(b)
        names.append(name)
    with open(os.path.join(args.out, 'index.txt'), 'w') as f:
        f.write('\n'.join(names) + '\n')
    with open(os.path.join(args.out, 'scores.json'), 'w') as f:
        json.dump(scores, f, indent=1)
    if tests:
        tt.write_tests(os.path.join(args.out, 'tests'), tokenizer, [s for v in tests.values() for s in v], tests)


if __name__ == '__main__':
    main()
