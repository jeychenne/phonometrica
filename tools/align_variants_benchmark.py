#!/usr/bin/env python3
# -*- coding: utf-8 -*-
#
# Copyright (C) 2026 Julien Eychenne
#
# This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
# License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any
# later version.
#
"""Can the aligner tell whether a French schwa, liaison consonant or final liquid was pronounced? (development tool)

Each utterance of the ALEC recordings (Florence's utterance layer and orthographic text) is turned into phones with
espeak-ng, word by word, and some phones are made optional:

  schwa (clitic)      a schwa in a one-vowel word (le, de, que, je...)
  schwa (other)       any other schwa espeak-ng writes (petit, semaine, fenêtre...)
  final liquid        a word-final l or ʁ after an obstruent (table, quatre: cluster simplification)
  epenthetic schwa    a schwa after a word ending in two consonants, before a consonant (ours blanc, quatre jours)
  liaison             the consonant espeak-ng inserts between two words in context (les amis -> z)

The acoustic model then chooses, in the Viterbi pass of the reference aligner (align_benchmark.py), whether each
optional phone is there; a penalty added to the log score of every optional phone moves its choices towards
deletion (> 0) or realisation (< 0). Its choices are compared with those of the two annotators (Florence, Kahina),
and the annotators with each other. A human choice is read from an edit-distance alignment of the annotator's phones
with the utterance's phones: the candidate counts as realised if it is matched by an equivalent phone (ə, œ and ø
are all schwa; r and ʁ are equivalent; for liaison, voicing is ignored), as absent if it is deleted, and it is left
out if it is substituted or if the phones on either side of it are not matched (the transcriptions differ there for
other reasons).

Boundary accuracy is also reported with the optional phones chosen by the model, all realised, and all absent.

    python tools/align_variants_benchmark.py --data ~/Data/ALEC-Methods/Hugo/Données \\
        --espeak build/espeak/espeak-ng-compiler --espeak-data build/espeak --cache /tmp/ctc-cache --out report.json

Needs numpy, torch and transformers (as align_benchmark.py), and an espeak-ng program with its data (the
espeak-ng-compiler built by Phonometrica's CMake with WITH_ESPEAK works).
"""

import argparse
import json
import os
import re
import subprocess
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from align_benchmark import (FRAME, SR, Arc, CtcModel, Params, PhoneMapper, Scorer, align_chunk,  # noqa: E402
                             interval_tier, load_alec, load_audio, mfcc, read_textgrid, recording_levels, same_phones)

CATEGORIES = ('schwa (clitic)', 'schwa (other)', 'final liquid', 'epenthetic schwa', 'liaison')
VOWELS = set('aeiouyɑɛɔøœəɪʊɒʌæɐɜɞɤɯɨʉɘɵ')
OBSTRUENTS = set('pbtdkɡgfvszʃʒ')
SCHWA = {'ə', 'œ', 'ø'}
RHOTIC = {'ʁ', 'r'}
VOICING = [{'z', 's'}, {'t', 'd'}]


# ---------------------------------------------------------------------------------------------------------------------
# espeak-ng
# ---------------------------------------------------------------------------------------------------------------------

class Espeak:
    def __init__(self, program, data, language):
        self.program, self.language = program, language
        self.env = dict(os.environ, ESPEAK_DATA_PATH=data)
        self.cache = {}

    def words(self, text):
        """Phones of each word espeak-ng outputs for `text` (stress, liaison hyphens and language switches removed)."""
        if text in self.cache:
            return self.cache[text]
        out = subprocess.run([self.program, '-q', '--ipa', '--sep=_', '-v', self.language, text], env=self.env,
                             stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True).stdout
        out = re.sub(r'\([a-z-]{1,10}\)', '', out).replace('ˈ', '').replace('ˌ', '').replace('-', '')
        words = []
        for w in out.split():
            ph = [p for p in w.split('_') if p]
            if ph:
                words.append(ph)
        self.cache[text] = words
        return words

    def word(self, token):
        return [p for w in self.words(token) for p in w]


# ---------------------------------------------------------------------------------------------------------------------
# Text
# ---------------------------------------------------------------------------------------------------------------------

SEPARATORS = re.compile(r'[,;:!?"()\[\]{}<>«»“”„…—–*\\\s]+')


def tokens(text):
    """Words of an orthographic text, as PronunciationDictionary::words() splits them."""
    text = text.replace('’', "'")
    out = []
    for item in SEPARATORS.split(text):
        item = re.sub(r'(?<!\d)\.|\.(?!\d)', ' ', item)
        for w in item.split():
            w = w.strip("./-")
            w = w.lstrip("'")
            if w:
                out.append(w)
    return out


def is_marker(token):
    return re.fullmatch(r'x+\d*', token.lower()) is not None


def is_vowel(phone):
    return phone[0] in VOWELS


def is_consonant(phone):
    return not is_vowel(phone)


# ---------------------------------------------------------------------------------------------------------------------
# Candidates
# ---------------------------------------------------------------------------------------------------------------------

def utterance_phones(toks, espeak):
    """[(label, word index, category or None)] for the utterance, with optional phones marked by their category."""
    iso = [espeak.word(t) for t in toks]
    items = []
    for wi, ph in enumerate(iso):
        nv = sum(1 for p in ph if is_vowel(p))
        word = []
        for k, p in enumerate(ph):
            cat = None
            if p == 'ə':
                cat = 'schwa (clitic)' if nv == 1 else 'schwa (other)'
            elif k == len(ph) - 1 and k > 0 and p in ('l', 'ʁ') and ph[k - 1] in OBSTRUENTS:
                cat = 'final liquid'
            word.append((p, wi, cat))
        nxt = iso[wi + 1] if wi + 1 < len(iso) else None
        # Liaison: the consonant espeak-ng inserts between the two words in context.
        if nxt and ph:
            pair = [p for w in espeak.words(toks[wi] + ' ' + toks[wi + 1]) for p in w]
            if (len(pair) == len(ph) + len(nxt) + 1 and pair[:len(ph)] == ph and pair[len(ph) + 1:] == nxt
                    and is_consonant(pair[len(ph)])):
                word.append((pair[len(ph)], wi, 'liaison'))
        # Epenthetic schwa: word ending in two consonants, before a consonant (not after a liaison consonant).
        if (nxt and len(ph) >= 2 and is_consonant(ph[-1]) and is_consonant(ph[-2]) and is_consonant(nxt[0])
                and not (word and word[-1][2] == 'liaison')):
            word.append(('ə', wi, 'epenthetic schwa'))
        items.extend(word)
    return items


def build_lattice(items, mapper, penalty, mode, pauses=True):
    """Lattice of the utterance. mode: 'variants' (optional phones are optional), 'all' (they are all there),
    'none' (they are all absent). Returns ((arcs, nodes), {arc index: item index}) or None if a phone is unknown."""
    arcs, node = [], 0
    arc_item = {}

    def pause():
        nonlocal node
        arcs.append(Arc(node, node + 1, 'pause'))
        arcs.append(Arc(node, node + 1, 'eps'))
        node += 1

    if pauses:
        pause()
    prev_word = None
    for i, (lab, wi, cat) in enumerate(items):
        toks = mapper.map(lab)
        if toks is None:
            return None
        if prev_word is not None and wi != prev_word and pauses:
            pause()
        prev_word = wi
        if cat is not None and mode == 'none':
            continue
        arc = Arc(node, node + 1, 'phone', toks, lab, wi, penalty if (cat is not None and mode == 'variants') else 0.0)
        arc_item[len(arcs)] = i
        arcs.append(arc)
        if cat is not None and mode == 'variants':
            arcs.append(Arc(node, node + 1, 'eps'))
        node += 1
    if pauses:
        pause()
    return (arcs, node + 1), arc_item


# ---------------------------------------------------------------------------------------------------------------------
# Human decisions
# ---------------------------------------------------------------------------------------------------------------------

def symbol(mapper, label):
    t = mapper.map(label)
    if t is None:
        return label
    return ' '.join(mapper_vocab_inv[x] for x in t)


mapper_vocab_inv = {}


def equivalent(canon_label, cat, ref):
    if canon_label == ref:
        return True
    if canon_label == 'ə' and ref in SCHWA:
        return True
    if canon_label in RHOTIC and ref in RHOTIC:
        return True
    if cat == 'liaison' and any(canon_label in v and ref in v for v in VOICING):
        return True
    return False


def human_decisions(items, canon_symbols, ref_symbols):
    """For each candidate item index: True (realised), False (absent) or None (unclear). Symbols are those of the
    model's vocabulary (see symbol())."""
    n, m = len(items), len(ref_symbols)
    D = np.zeros((n + 1, m + 1), dtype=np.int32)
    D[:, 0] = np.arange(n + 1)
    D[0, :] = np.arange(m + 1)
    cost = [[0 if equivalent(canon_symbols[i], items[i][2], ref_symbols[j]) else 1 for j in range(m)]
            for i in range(n)]
    for i in range(1, n + 1):
        for j in range(1, m + 1):
            D[i, j] = min(D[i - 1, j] + 1, D[i, j - 1] + 1, D[i - 1, j - 1] + cost[i - 1][j - 1])
    op = [None] * n         # 'match', 'sub' or 'del' for each canonical item
    i, j = n, m
    while i > 0 and j > 0:
        if D[i, j] == D[i - 1, j - 1] + cost[i - 1][j - 1]:
            op[i - 1] = 'match' if cost[i - 1][j - 1] == 0 else 'sub'
            i -= 1; j -= 1
        elif D[i, j] == D[i - 1, j] + 1:
            op[i - 1] = 'del'; i -= 1
        else:
            j -= 1
    while i > 0:
        op[i - 1] = 'del'; i -= 1
    out = {}
    for k, (lab, wi, cat) in enumerate(items):
        if cat is None:
            continue
        # Anchors: the nearest non-optional phones on either side must be matched.
        left = next((x for x in range(k - 1, -1, -1) if items[x][2] is None), None)
        right = next((x for x in range(k + 1, n) if items[x][2] is None), None)
        anchored = all(a is None or op[a] == 'match' for a in (left, right)) and not (left is None and right is None)
        if not anchored or op[k] == 'sub':
            out[k] = None
        else:
            out[k] = op[k] == 'match'
    return out


# ---------------------------------------------------------------------------------------------------------------------
# Statistics
# ---------------------------------------------------------------------------------------------------------------------

def agreement(pairs):
    """pairs: [(a, b)] booleans (a = reference). Returns n, rate of a, rate of b, accuracy, kappa, precision and
    recall of b for 'realised'."""
    n = len(pairs)
    if n == 0:
        return {'n': 0}
    a = np.array([p[0] for p in pairs], dtype=bool)
    b = np.array([p[1] for p in pairs], dtype=bool)
    acc = float((a == b).mean())
    pa, pb = a.mean(), b.mean()
    pe = pa * pb + (1 - pa) * (1 - pb)
    kappa = float((acc - pe) / (1 - pe)) if pe < 1 else float('nan')
    tp = float((a & b).sum())
    prec = tp / b.sum() if b.sum() else float('nan')
    rec = tp / a.sum() if a.sum() else float('nan')
    return {'n': n, 'ref_realised': round(100 * float(pa), 1), 'sys_realised': round(100 * float(pb), 1),
            'accuracy': round(100 * acc, 1), 'majority': round(100 * float(max(pa, 1 - pa)), 1),
            'kappa': round(kappa, 3), 'precision': round(100 * prec, 1), 'recall': round(100 * rec, 1)}


# ---------------------------------------------------------------------------------------------------------------------

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--data', required=True)
    ap.add_argument('--espeak', required=True, help='espeak-ng program')
    ap.add_argument('--espeak-data', required=True, help='directory that contains espeak-ng-data')
    ap.add_argument('--language', default='fr-fr')
    ap.add_argument('--model', default='facebook/wav2vec2-xlsr-53-espeak-cv-ft')
    ap.add_argument('--cache', default=None, help='folder where posteriors are cached between runs')
    ap.add_argument('--threads', type=int, default=8)
    ap.add_argument('--penalties', default='-4,-2,-1,0,1,2,4')
    ap.add_argument('--limit', type=int, default=0)
    ap.add_argument('--out', default=None)
    args = ap.parse_args()

    espeak = Espeak(args.espeak, args.espeak_data, args.language)
    model = CtcModel(args.model, args.threads)
    mapper = PhoneMapper(model.vocab, strip_suffix='x')
    mapper_vocab_inv.update({v: k for k, v in model.vocab.items()})
    blank = mapper.blank
    penalties = [float(x) for x in args.penalties.split(',')]
    sweep_prm = Params(refine=False)
    prm = Params()

    files = load_alec(args.data)
    if args.limit:
        files = files[:args.limit]

    rows = []           # one per candidate: category, word, human decisions, model decision per penalty
    scores = {}         # (reference, condition) -> Scorer
    stats = {'utterances': 0, 'skipped_markers': 0, 'skipped_unknown': 0, 'failed': 0, 'candidates': 0}

    for f in files:
        print('==', f['stem'], file=sys.stderr, flush=True)
        if 'Florence' not in f['refs']:
            continue
        wave = load_audio(f['wav'])
        levels = recording_levels(wave)
        flo = read_textgrid(f['refs']['Florence'])
        kah = read_textgrid(f['refs']['Kahina']) if 'Kahina' in f['refs'] else None
        flo_ph = [(a, b, x.strip()) for (a, b, x) in interval_tier(flo, 2) if x.strip()]
        kah_ph = [(a, b, x.strip()) for (a, b, x) in interval_tier(kah, 2) if x.strip()] if kah else []
        for (s, e, text) in interval_tier(flo, 0):
            if not text.strip():
                continue
            toks = tokens(text)
            if not toks:
                continue
            if any(is_marker(t) for t in toks):
                stats['skipped_markers'] += 1
                continue
            items = utterance_phones(toks, espeak)
            if build_lattice(items, mapper, 0.0, 'all') is None:
                stats['skipped_unknown'] += 1
                continue
            refs = {'Florence': [p for p in flo_ph if s - 1e-6 <= (p[0] + p[1]) / 2 <= e + 1e-6],
                    'Kahina': [p for p in kah_ph if s - 1e-6 <= (p[0] + p[1]) / 2 <= e + 1e-6]}
            canon = [symbol(mapper, lab) for (lab, _, _) in items]
            human = {k: human_decisions(items, canon, [symbol(mapper, x) for (_, _, x) in v])
                     for k, v in refs.items() if v}

            i0, i1 = int(round(s * SR)), int(round(e * SR))
            chunk = wave[i0:i1]
            ck = os.path.join(args.cache, '%s_%d_%d.npy' % (f['stem'], i0, i1)) if args.cache else None
            if ck and os.path.exists(ck):
                logp = np.load(ck)
            else:
                logp = model.log_posteriors(chunk)
                if ck:
                    os.makedirs(args.cache, exist_ok=True)
                    np.save(ck, logp)
            stats['utterances'] += 1
            cep = mfcc(chunk)

            # Model decisions for each penalty (no boundary refinement: it does not change the choice of phones).
            decisions = {}
            for pen in penalties:
                lat, arc_item = build_lattice(items, mapper, pen, 'variants')
                used = []
                res = align_chunk(logp, chunk, None, None, blank, sweep_prm, cep=cep, levels=levels, lattice=lat,
                                  used_arcs=used)
                if res is None:
                    decisions = None
                    break
                realised = {arc_item[a] for a in used if a in arc_item}
                decisions[pen] = {k: (k in realised) for k, it in enumerate(items) if it[2] is not None}
            if decisions is None:
                stats['failed'] += 1
                continue

            # Boundaries with the phones chosen at penalty 0, all realised, all absent.
            for mode in ('variants', 'all', 'none'):
                lat, _ = build_lattice(items, mapper, 0.0, mode)
                res = align_chunk(logp, chunk, None, None, blank, prm, cep=cep, levels=levels, lattice=lat)
                if res is None:
                    continue
                hyp = [(s + a, s + b, lab) for (a, b, lab, w, c) in res if lab]
                hyp_lab = [tuple(mapper.map(x) or [x]) for (_, _, x) in hyp]
                for ref_name, ref in refs.items():
                    if not ref:
                        continue
                    ref_lab = [tuple(mapper.map(x) or [x]) for (_, _, x) in ref]
                    scores.setdefault((ref_name, mode), Scorer()).add(ref, hyp, s, e, same_phones(ref_lab, hyp_lab))

            for k, (lab, wi, cat) in enumerate(items):
                if cat is None:
                    continue
                stats['candidates'] += 1
                rows.append({'file': f['stem'], 'start': round(s, 3), 'word': toks[wi], 'phone': lab, 'category': cat,
                             'Florence': human.get('Florence', {}).get(k), 'Kahina': human.get('Kahina', {}).get(k),
                             'model': {str(p): decisions[p][k] for p in penalties}})

    # --- report ---
    def table(title, select):
        print('\n' + title)
        print('%-18s %-22s %5s %7s %7s %6s %6s %7s %6s %6s' % ('category', 'comparison', 'n', 'ref%', 'sys%', 'acc',
                                                              'major', 'kappa', 'prec', 'rec'))
        for cat in CATEGORIES + ('all',):
            for name, a_key, b_key in select:
                pairs = []
                for r in rows:
                    if cat != 'all' and r['category'] != cat:
                        continue
                    a = r[a_key]
                    b = r['model'][b_key[1]] if isinstance(b_key, tuple) else r[b_key]
                    if a is None or b is None:
                        continue
                    pairs.append((a, b))
                d = agreement(pairs)
                if d['n'] == 0:
                    continue
                print('%-18s %-22s %5d %7.1f %7.1f %6.1f %6.1f %7.3f %6.1f %6.1f' % (
                    cat, name, d['n'], d['ref_realised'], d['sys_realised'], d['accuracy'], d['majority'], d['kappa'],
                    d['precision'], d['recall']))
                summary.append(dict(d, category=cat, comparison=name))

    summary = []
    table('Annotators (Kahina judged against Florence) and the model at penalty 0',
          [('Kahina vs Florence', 'Florence', 'Kahina'),
           ('model vs Florence', 'Florence', ('model', '0.0')),
           ('model vs Kahina', 'Kahina', ('model', '0.0'))])
    for pen in penalties:
        if pen == 0:
            continue
        table('Model at penalty %+g' % pen, [('model vs Florence', 'Florence', ('model', str(pen))),
                                              ('model vs Kahina', 'Kahina', ('model', str(pen)))])

    print('\nBoundaries (% within 20 ms; same scoring as align_benchmark.py)')
    bounds = []
    for (ref, mode), sc in sorted(scores.items()):
        d = sc.summary()
        print('%-9s %-9s n=%5d  10ms %5.1f  20ms %5.1f  25ms %5.1f  50ms %5.1f  mean %5.1f' % (
            ref, mode, d['n'], d['<=10ms'], d['<=20ms'], d['<=25ms'], d['<=50ms'], d['mean_abs_ms']))
        bounds.append(dict(d, reference=ref, mode=mode))
    print('\nstats:', stats)
    if args.out:
        json.dump({'stats': stats, 'agreement': summary, 'boundaries': bounds, 'candidates': rows},
                  open(args.out, 'w', encoding='utf-8'), ensure_ascii=False, indent=1)


if __name__ == '__main__':
    main()
