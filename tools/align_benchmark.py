#!/usr/bin/env python3
# -*- coding: utf-8 -*-
#
# Copyright (C) 2026 Julien Eychenne
#
# This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
# License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any
# later version.
#
"""Benchmark of CTC forced alignment against hand-aligned phone layers (development tool).

This is the reference implementation of the algorithm in phon/application/forced_aligner.cpp: posteriors from a
wav2vec2 CTC phone recogniser, Viterbi over a lattice of phones with optional pauses, blank stretches between two
phones split at a fixed fraction, and an optional second pass that moves each boundary to the point of maximum
spectral change nearby. It reports boundary errors at the usual tolerances, for several settings, against one or
more hand-aligned references, and scores the output of other aligners (such as MFA) on the same phones.

Two conditions are measured:

  ref   the reference's own phone sequence is aligned (what "align an existing phone layer" does);
  mfa   the phone sequence chosen by MFA (dictionary pronunciations) is aligned, so that the comparison with MFA
        uses the same phones. Hypothesis phones are matched to reference phones by edit distance.

Boundaries that coincide with the edges of the utterance interval are not scored: they are given, not estimated.

With --corpus seoul, the data is a subset of the Seoul Corpus (Korean, aligned automatically, not checked by hand),
used to measure pause detection: stretches of speech are joined across <SIL> intervals, aligned with the reference
phones and words, and pauses found are compared with the <SIL> intervals. --snr adds pink noise to check that
pauses are still found in noisy recordings.

Usage (see --help):

    python tools/align_benchmark.py --corpus alec --data ~/Data/ALEC-Methods/Hugo/Données \
        --cache /tmp/ctc-cache --out report.json
    python tools/align_benchmark.py --corpus seoul --data "$HOME/Data/Seoul Mini 2026" --snr 20

Needs numpy, scipy, soundfile, torch and transformers. Nothing here is needed at run time by Phonometrica.
"""

import argparse
import glob
import json
import math
import os
import re
import sys
import time
import unicodedata
from dataclasses import dataclass, field

import numpy as np

FRAME = 0.02          # wav2vec2 frame shift (320 samples at 16 kHz)
SR = 16000


# ---------------------------------------------------------------------------------------------------------------------
# TextGrid reader (long and short text formats, UTF-8 or UTF-16)
# ---------------------------------------------------------------------------------------------------------------------

@dataclass
class Tier:
    name: str
    kind: str                 # "interval" or "point"
    items: list               # (xmin, xmax, text) or (time, text)


_TOKEN = re.compile(r'"((?:[^"]|"")*)"|(?<![\[\w.])(-?\d+(?:\.\d+)?(?:[eE][-+]?\d+)?)(?![\]\w])|<exists>')


def read_textgrid(path):
    raw = open(path, 'rb').read()
    if raw[:2] in (b'\xfe\xff', b'\xff\xfe'):
        text = raw.decode('utf-16')
    else:
        try:
            text = raw.decode('utf-8-sig')
        except UnicodeDecodeError:
            text = raw.decode('latin-1')
    toks = []
    for m in _TOKEN.finditer(text):
        if m.group(1) is not None:
            toks.append(m.group(1).replace('""', '"'))
        elif m.group(2) is not None:
            toks.append(float(m.group(2)))
        else:
            toks.append('<exists>')
    pos = 2  # "ooTextFile", "TextGrid"
    pos += 2  # xmin, xmax
    if toks[pos] == '<exists>':
        pos += 1
    ntiers = int(toks[pos]); pos += 1
    tiers = []
    for _ in range(ntiers):
        cls, name = toks[pos], toks[pos + 1]; pos += 2
        pos += 2  # xmin xmax
        n = int(toks[pos]); pos += 1
        items = []
        if cls == 'IntervalTier':
            for _ in range(n):
                items.append((toks[pos], toks[pos + 1], str(toks[pos + 2]))); pos += 3
            tiers.append(Tier(name, 'interval', items))
        else:
            for _ in range(n):
                items.append((toks[pos], str(toks[pos + 1]))); pos += 2
            tiers.append(Tier(name, 'point', items))
    return tiers


# ---------------------------------------------------------------------------------------------------------------------
# Phone symbols -> model tokens
# ---------------------------------------------------------------------------------------------------------------------

# Symbols missing from the espeak inventory of the model, mapped to the nearest one it has. The same table is built
# into the C++ aligner (PhoneMapper::default_substitutions()).
SUBSTITUTIONS = {
    'g': 'ɡ', 'ʀ': 'ʁ', 'ɥ': 'y', 'ʏ': 'y', 'ɐ̃': 'ɑ̃', 'ɑ̃': 'ɑ̃', 'œ̃': 'œ̃', 'ɛ̃': 'ɛ̃', 'ɔ̃': 'ɔ̃',
    'ã': 'ɑ̃', 'õ': 'ɔ̃', 'ẽ': 'ɛ̃', ':': 'ː', 'ɜ̃': 'œ̃', 'ʎ': 'ʎ', 'ʤ': 'dʒ', 'ʧ': 'tʃ', 'ʦ': 'ts', 'ʣ': 'dz',
    'ɚ': 'ɚ', 'ɝ': 'ɜː', 'ɫ': 'ɫ', 'ɹ': 'ɹ', 'ɻ': 'ɻ', 'ʍ': 'w', 'ɒ': 'ɒ', 'ɘ': 'ə', 'ɵ': 'ɵ', 'ɞ': 'œ',
}


class PhoneMapper:
    def __init__(self, vocab, blank='<pad>', strip_suffix=''):
        self.vocab = vocab
        self.blank = vocab[blank]
        self.specials = {i for t, i in vocab.items() if t.startswith('<') and t.endswith('>')}
        self.tokens = sorted((t for t in vocab if vocab[t] not in self.specials), key=len, reverse=True)
        self.strip_suffix = strip_suffix
        self.cache = {}

    def _greedy(self, s):
        out = []
        i = 0
        while i < len(s):
            for t in self.tokens:
                if s.startswith(t, i):
                    out.append(self.vocab[t]); i += len(t); break
            else:
                return None
        return out

    def map(self, label):
        """Token ids for one phone label, or None if it cannot be mapped."""
        if label in self.cache:
            return self.cache[label]
        s = unicodedata.normalize('NFC', label.strip())
        if self.strip_suffix and len(s) > len(self.strip_suffix) and s.endswith(self.strip_suffix):
            s = s[:-len(self.strip_suffix)]
        s = SUBSTITUTIONS.get(s, s)
        res = [self.vocab[s]] if s in self.vocab and self.vocab[s] not in self.specials else None
        if res is None and s:
            t = ''.join(SUBSTITUTIONS.get(c, c) for c in s)
            res = self._greedy(t)
            if res is None:
                # Drop diacritics and length marks, then try again.
                d = ''.join(c for c in unicodedata.normalize('NFD', t)
                            if not unicodedata.combining(c) and c not in 'ːˑ̃ʰʲʷ')
                d = unicodedata.normalize('NFC', d)
                res = self._greedy(d) if d else None
        self.cache[label] = res
        return res


# ---------------------------------------------------------------------------------------------------------------------
# Acoustic model
# ---------------------------------------------------------------------------------------------------------------------

class CtcModel:
    def __init__(self, name, threads):
        import torch
        from transformers import Wav2Vec2ForCTC
        torch.set_num_threads(threads)
        self.torch = torch
        self.model = Wav2Vec2ForCTC.from_pretrained(name).eval()
        from huggingface_hub import hf_hub_download
        self.vocab = json.load(open(hf_hub_download(name, 'vocab.json'), encoding='utf-8'))
        self.seconds = 0.0
        self.audio = 0.0

    def log_posteriors(self, wave):
        torch = self.torch
        x = wave.astype(np.float32)
        x = (x - x.mean()) / math.sqrt(x.var() + 1e-7)
        t0 = time.time()
        with torch.inference_mode():
            logits = self.model(torch.from_numpy(x)[None]).logits[0]
            lp = torch.log_softmax(logits.double(), dim=-1).float().numpy()
        self.seconds += time.time() - t0
        self.audio += len(wave) / SR
        return lp


def load_audio(path):
    import soundfile as sf
    from scipy.signal import resample_poly
    x, sr = sf.read(path, dtype='float64', always_2d=True)
    x = x.mean(axis=1)
    if sr != SR:
        g = math.gcd(int(sr), SR)
        x = resample_poly(x, SR // g, int(sr) // g)
    return x


# ---------------------------------------------------------------------------------------------------------------------
# Lattice Viterbi (mirrors phon/application/alignment_lattice.cpp)
# ---------------------------------------------------------------------------------------------------------------------

@dataclass
class Arc:
    src: int
    dst: int
    kind: str                 # 'phone', 'pause' or 'eps'
    tokens: list = field(default_factory=list)
    label: str = ''
    word: int = -1            # index of the word occurrence this phone belongs to
    penalty: float = 0.0      # log penalty for taking a phone arc (optional phones; see align_variants_benchmark.py)


def linear_lattice(phones, words, pause_between_words, pause_edges):
    """phones: list of (label, tokens); words: word index of each phone. Optional pauses between words (and at the
    edges) are pause arcs in parallel with epsilon arcs."""
    arcs = []
    node = 0

    def optional_pause():
        nonlocal node
        arcs.append(Arc(node, node + 1, 'pause'))
        arcs.append(Arc(node, node + 1, 'eps'))
        node += 1

    if pause_edges:
        optional_pause()
    for i, (lab, toks) in enumerate(phones):
        if i > 0 and pause_between_words and words[i] != words[i - 1]:
            optional_pause()
        arcs.append(Arc(node, node + 1, 'phone', toks, lab, words[i]))
        node += 1
    if pause_edges:
        optional_pause()
    return arcs, node + 1


@dataclass
class Params:
    split: float = 0.7            # share of a blank stretch between two units given to the first one
    offset: float = 0.0           # constant added to every boundary (s)
    pause_min_frames: int = 5     # minimum pause duration in the Viterbi pass, in frames
    pause_weight: float = 0.5     # weight of the silence evidence in the pause emission
    pause_alpha: float = 0.2      # silence threshold: noise floor + pause_alpha * (speech level - noise floor)
    pause_penalty: float = 0.0    # log penalty for entering a pause
    min_pause: float = 0.12       # pauses between words shorter than this (s) are given back to their neighbours
    pause_edges: str = 'energy'   # 'energy': pause edges where the intensity crosses the threshold; 'spectral'
    refine: bool = True
    refine_window: float = 0.05   # search window around each boundary (s)
    refine_sigma: float = 0.03    # width of the Gaussian prior around the initial boundary (s)
    refine_context: float = 0.02  # half-width of the windows whose MFCC means are compared (s)
    min_phone: float = 0.01
    pauses: bool = True           # optional pauses between words and at the edges


TOK, BLK, PAU, INIT = 0, 1, 2, 3


def frame_db(wave, nframes, hop=320, win=400, center=False):
    """Intensity (dB) of frames of `win` samples every `hop` samples; frame i starts at i * hop (or is centred on it)."""
    db = np.empty(nframes)
    for i in range(nframes):
        a = max(0, i * hop - (win // 2 if center else 0))
        seg = wave[a: a + win]
        db[i] = 10 * math.log10(float(np.mean(seg * seg)) + 1e-10) if len(seg) else -100.0
    return db


def percentile(v, q):
    """Percentile with linear interpolation (numpy's default), written out so that the C++ code can match it."""
    s = np.sort(np.asarray(v, dtype=float))
    pos = q / 100.0 * (len(s) - 1)
    lo = int(math.floor(pos)); hi = min(lo + 1, len(s) - 1)
    return float(s[lo] + (pos - lo) * (s[hi] - s[lo]))


def recording_levels(wave):
    """Noise floor and speech level (dB) of a whole recording: 10th and 95th percentiles of the 20 ms intensities.
    Pauses are found relative to these, so that they are found in noisy recordings too."""
    db = frame_db(wave, len(wave) // 320)
    return percentile(db, 10), percentile(db, 95)


def silence_threshold(levels, prm):
    floor, speech = levels
    return floor + prm.pause_alpha * (speech - floor)


def silence_evidence(wave, nframes, threshold):
    """Per-frame silence evidence in [-1, 1] (1: clearly below the threshold)."""
    db = frame_db(wave, nframes)
    return np.tanh(0.5 * np.clip((threshold - db) / 3.0, -10, 10))


def viterbi(logp, sil, arcs, nnodes, blank, prm):
    """Returns the list of units on the best path: dict(kind, arc, frames=[(t, statekind)...])."""
    T = logp.shape[0]
    # --- expand arcs into states ---
    st_kind, st_arc, st_tok, st_emit = [], [], [], []
    entries, exits = {}, {}

    def add_state(kind, arc, tok):
        st_kind.append(kind); st_arc.append(arc); st_tok.append(tok)
        return len(st_kind) - 1

    preds = []      # list of (pred, weight) per state

    def link(a, b, w=0.0):
        preds[b].append((a, w))

    init = add_state(INIT, -1, blank); preds.append([(init, 0.0)])
    for ai, a in enumerate(arcs):
        if a.kind == 'phone':
            ids = []
            for j, t in enumerate(a.tokens):
                s_t = add_state(TOK, ai, t); preds.append([(s_t, 0.0)])
                s_b = add_state(BLK, ai, blank); preds.append([(s_b, 0.0)])
                link(s_t, s_b)
                if j > 0:
                    pt, pb = ids[-1]
                    link(pb, s_t)
                    if a.tokens[j - 1] != t:
                        link(pt, s_t)
                ids.append((s_t, s_b))
            entries[ai] = [(ids[0][0], a.tokens[0])]
            exits[ai] = [(ids[-1][0], a.tokens[-1]), (ids[-1][1], None)]
        elif a.kind == 'pause':
            prev = None
            first = None
            for j in range(min(max(1, prm.pause_min_frames), 100)):
                s = add_state(PAU, ai, blank); preds.append([])
                if prev is not None:
                    link(prev, s)
                else:
                    first = s
                prev = s
            link(prev, prev)
            entries[ai] = [(first, None)]
            exits[ai] = [(prev, None)]
    S = len(st_kind)
    # --- connect arcs through the nodes (epsilon arcs carry the predecessor sets forward) ---
    node_in = [[] for _ in range(nnodes)]   # (state, last token or None); -1 = start of utterance
    node_in[0] = [(init, None), (-1, None)]
    out_arcs = [[] for _ in range(nnodes)]
    for ai, a in enumerate(arcs):
        out_arcs[a.src].append(ai)
    for n in range(nnodes):
        for ai in out_arcs[n]:
            a = arcs[ai]
            if a.kind == 'eps':
                node_in[a.dst].extend(node_in[n])
                continue
            node_in[a.dst].extend(exits[ai])
            for (es, etok) in entries[ai]:
                w = -prm.pause_penalty if a.kind == 'pause' else -a.penalty
                for (ps, ptok) in node_in[n]:
                    if ps == -1:
                        continue
                    if etok is not None and ptok is not None and etok == ptok and st_kind[ps] == TOK:
                        continue
                    link(ps, es, w)
    starts = set([init])
    # start states: entries of arcs whose source node has -1 in node_in
    for ai, a in enumerate(arcs):
        if a.kind != 'eps' and any(ps == -1 for ps, _ in node_in[a.src]):
            starts.update(es for es, _ in entries[ai])
    finals = set(ps for ps, _ in node_in[nnodes - 1] if ps >= 0)
    if not finals:
        finals = {init}

    # --- emissions ---
    st_tok = np.array(st_tok)
    em = logp[:, st_tok].copy()                      # (T, S)
    pau = np.array([k == PAU for k in st_kind])
    if pau.any():
        em[:, pau] += prm.pause_weight * sil[:, None]
    # --- Viterbi ---
    K = max(len(p) for p in preds)
    P = np.full((S, K), 0, dtype=np.int64)
    W = np.full((S, K), -np.inf)
    for s, pl in enumerate(preds):
        for k, (a, w) in enumerate(pl):
            P[s, k] = a; W[s, k] = w
    NEG = -1e30
    delta = np.full(S, NEG)
    start_list = np.array(sorted(starts))
    delta[start_list] = em[0, start_list]
    back = np.zeros((T, S), dtype=np.int32)
    for t in range(1, T):
        cand = delta[P] + W
        k = np.argmax(cand, axis=1)
        best = cand[np.arange(S), k]
        back[t] = P[np.arange(S), k]
        delta = best + em[t]
        delta[best < NEG / 2] = NEG
    fl = np.array(sorted(finals))
    s = int(fl[np.argmax(delta[fl])])
    score = float(delta[s])
    if score < NEG / 2:
        return None
    path = np.empty(T, dtype=np.int64)
    for t in range(T - 1, -1, -1):
        path[t] = s
        s = back[t, s]
    # --- group frames into units ---
    units = []
    for t in range(T):
        s = int(path[t]); a = st_arc[s]; k = st_kind[s]
        if not units or units[-1]['arc'] != a:
            units.append({'arc': a, 'kind': 'init' if k == INIT else arcs[a].kind, 'frames': []})
        units[-1]['frames'].append((t, k, s))
    return units, path, st_tok


def segments_from_units(units, T, prm):
    """Turn the best path into [start_frame, end_frame, unit] with fractional frame bounds. The blank stretch
    after a phone's last token frame is split at prm.split: the phone keeps that share and the next unit gets the
    rest. Leading blanks (before the first unit) are split the same way."""
    for u in units:
        f = u['frames']
        if u['kind'] == 'phone':
            tokf = [t for (t, k, s) in f if k == TOK]
            u['first'], u['last'] = tokf[0], tokf[-1]
        else:
            u['first'], u['last'] = f[0][0], f[-1][0]
    bounds = []
    for i, u in enumerate(units):
        if i == 0:
            b = 0.0
        else:
            p = units[i - 1]
            if p['kind'] == 'phone':
                gap_start, gap_end = p['last'] + 1, u['first']
                b = gap_start + prm.split * (gap_end - gap_start)
            elif p['kind'] == 'init':
                b = prm.split * u['first']
            else:
                b = float(u['first'])
        bounds.append(b)
    out = []
    for i, u in enumerate(units):
        if u['kind'] == 'init':
            continue
        if i + 1 < len(units):
            end = bounds[i + 1]
        elif u['kind'] == 'phone':
            end = u['last'] + 1 + prm.split * (T - u['last'] - 1)
        else:
            end = float(T)
        out.append([bounds[i], end, u])
    return out


# ---------------------------------------------------------------------------------------------------------------------
# Boundary refinement: maximum spectral change near each boundary
# ---------------------------------------------------------------------------------------------------------------------

def mfcc(wave, hop=0.005, win=0.025, nfilt=26, ncep=12):
    """MFCC c1..c12 every 5 ms (frame i is centred on i*hop). Same recipe as Aligner::spectral_change() in C++."""
    n_hop = int(round(hop * SR)); n_win = int(round(win * SR)); nfft = 512
    x = np.append(wave[0], wave[1:] - 0.97 * wave[:-1])
    nfr = int(len(x) // n_hop) + 1
    pad = np.concatenate([np.zeros(n_win // 2), x, np.zeros(n_win)])
    idx = np.arange(n_win)[None, :] + n_hop * np.arange(nfr)[:, None]
    frames = pad[idx] * np.hamming(n_win)[None, :]
    spec = np.abs(np.fft.rfft(frames, nfft)) ** 2
    # mel filterbank
    def hz2mel(f): return 2595 * np.log10(1 + f / 700.0)
    def mel2hz(m): return 700 * (10 ** (m / 2595.0) - 1)
    mels = np.linspace(hz2mel(0), hz2mel(SR / 2), nfilt + 2)
    bins = mel2hz(mels) / (SR / 2) * (nfft // 2)
    fb = np.zeros((nfilt, nfft // 2 + 1))
    k = np.arange(nfft // 2 + 1)
    for m in range(1, nfilt + 1):
        l, c, r = bins[m - 1], bins[m], bins[m + 1]
        up = (k - l) / (c - l); down = (r - k) / (r - c)
        fb[m - 1] = np.maximum(0, np.minimum(up, down))
    e = np.log(spec @ fb.T + 1e-10)
    n = np.arange(nfilt)
    dct = np.cos(np.pi / nfilt * (n[None, :] + 0.5) * np.arange(1, ncep + 1)[:, None])
    return e @ dct.T


def spectral_change(cep, context_frames):
    """D[i] = distance between the mean MFCC of the frames just before frame i and just after it."""
    n = cep.shape[0]
    cs = np.vstack([np.zeros((1, cep.shape[1])), np.cumsum(cep, axis=0)])
    D = np.zeros(n)
    c = context_frames
    for i in range(n):
        a0, a1 = max(0, i - c), i
        b0, b1 = i, min(n, i + c)
        if a1 - a0 < 1 or b1 - b0 < 1:
            continue
        ma = (cs[a1] - cs[a0]) / (a1 - a0)
        mb = (cs[b1] - cs[b0]) / (b1 - b0)
        D[i] = np.linalg.norm(ma - mb)
    return D


def refine_boundaries(times, D, hop, prm, lo, hi):
    """Move each boundary in `times` (seconds from chunk start) to the maximum of D x Gaussian prior within the
    search window, keeping boundaries ordered and at least prm.min_phone apart."""
    out = list(times)
    for i, b in enumerate(times):
        left = out[i - 1] + prm.min_phone if i > 0 else lo
        right = times[i + 1] - prm.min_phone if i + 1 < len(times) else hi
        a = max(left, b - prm.refine_window); z = min(right, b + prm.refine_window)
        if z <= a:
            continue
        i0 = int(math.ceil(a / hop + 0.5 - 1e-9)); i1 = int(math.floor(z / hop + 0.5 + 1e-9))
        best, bt = -1.0, b
        for j in range(i0, i1 + 1):
            if j < 0 or j >= len(D):
                continue
            t = (j - 0.5) * hop    # D[j] compares the frames before frame j with j and after
            w = D[j] * math.exp(-0.5 * ((t - b) / prm.refine_sigma) ** 2)
            if w > best:
                best, bt = w, t
        out[i] = bt
    return out


# ---------------------------------------------------------------------------------------------------------------------
# Aligning one chunk
# ---------------------------------------------------------------------------------------------------------------------

def align_chunk(logp, wave, phones, words, blank, prm, pause_between_words=True, pause_edges=True, cep=None,
                levels=None, lattice=None, used_arcs=None):
    """Returns [(start_s, end_s, label or '' for pause, word, conf)] relative to the chunk start. `levels` are the
    noise floor and speech level of the whole recording (see recording_levels()); by default, those of the chunk.
    `lattice` (arcs, number of nodes) replaces the linear lattice built from `phones`; the indices of the phone arcs
    on the best path are then appended to `used_arcs` if it is a list."""
    T = logp.shape[0]
    if lattice is not None:
        arcs, nn = lattice
    else:
        arcs, nn = linear_lattice(phones, words, pause_between_words and prm.pauses, pause_edges and prm.pauses)
    if levels is None:
        levels = recording_levels(wave)
    thr = silence_threshold(levels, prm)
    sil = silence_evidence(wave, T, thr)
    # frames needed: at least one per token
    if lattice is None and sum(len(t) for _, t in phones) > T:
        return None
    r = viterbi(logp, sil, arcs, nn, blank, prm)
    if r is None:
        return None
    units, path, st_tok = r
    if used_arcs is not None:
        used_arcs.extend(u['arc'] for u in units if u['kind'] == 'phone')
    segs = segments_from_units(units, T, prm)
    res = []
    for (s, e, u) in segs:
        if u['kind'] == 'phone':
            a = arcs[u['arc']]
            lp = [logp[t, st_tok[st]] for (t, k, st) in u['frames'] if k == TOK]
            conf = float(np.exp(np.mean(lp))) if lp else 0.0
            res.append([s * FRAME + prm.offset, e * FRAME + prm.offset, a.label, a.word, conf])
        else:
            res.append([s * FRAME + prm.offset, e * FRAME + prm.offset, '', -1, 1.0])
    dur = len(wave) / SR
    # Tile the chunk: leading and trailing stretches outside any unit become pauses, unless they are shorter than a
    # frame (then the neighbouring unit absorbs them). Adjacent pauses are merged. Same as alignment::align().
    for r in res:
        r[0] = min(max(r[0], 0.0), dur); r[1] = min(max(r[1], 0.0), dur)
    if res[0][0] > 0.0:
        if res[0][0] < FRAME:
            res[0][0] = 0.0
        else:
            res.insert(0, [0.0, res[0][0], '', -1, 1.0])
    if res[-1][1] < dur:
        if dur - res[-1][1] < FRAME:
            res[-1][1] = dur
        else:
            res.append([res[-1][1], dur, '', -1, 1.0])
    for i in range(len(res) - 1):
        b = max(res[i][0], res[i][1])
        res[i][1] = b; res[i + 1][0] = b
    res[-1][1] = dur
    merged = []
    for r in res:
        if merged and not r[2] and not merged[-1][2]:
            merged[-1][1] = r[1]
        else:
            merged.append(r)
    res = merged
    # Pauses between words shorter than min_pause go back to their neighbours (split in the middle).
    if prm.min_pause > 0:
        out = []
        i = 0
        while i < len(res):
            x = res[i]
            if not x[2] and 0 < i < len(res) - 1 and x[1] - x[0] < prm.min_pause and out:
                mid = (x[0] + x[1]) / 2
                out[-1][1] = mid; res[i + 1][0] = mid
                i += 1
                continue
            out.append(x)
            i += 1
        res = out
    inner = [res[i][1] for i in range(len(res) - 1)]
    new = list(inner)
    if prm.refine:
        if cep is None:
            cep = mfcc(wave)
        D = spectral_change(cep, max(1, int(round(prm.refine_context / 0.005))))
        new = refine_boundaries(inner, D, 0.005, prm, 0.0, dur)
    if prm.pause_edges == 'energy' and any(not x[2] for x in res):
        # The edges of a pause are where the intensity (5 ms steps, 15 ms window) crosses the silence threshold,
        # nearest to the boundary found by the Viterbi pass, within refine_window; else that boundary is kept.
        hop = 0.005
        n5 = int(len(wave) / 80) + 1
        db5 = frame_db(wave, n5, hop=80, win=240, center=True)
        for i, b in enumerate(inner):
            left_pause, right_pause = not res[i][2], not res[i + 1][2]
            if not (left_pause or right_pause):
                continue
            lo = max(0.0, b - prm.refine_window); hi = min(dur, b + prm.refine_window)
            j0 = max(1, int(math.ceil(lo / hop - 1e-9))); j1 = min(n5 - 1, int(math.floor(hi / hop + 1e-9)))
            best = None
            for j in range(j0, j1 + 1):
                if right_pause and db5[j - 1] >= thr > db5[j]:
                    c = j * hop
                elif left_pause and db5[j - 1] < thr <= db5[j]:
                    c = j * hop
                else:
                    continue
                if best is None or abs(c - b) < abs(best - b):
                    best = c
            new[i] = best if best is not None else b
        for i in range(len(new)):
            lo = new[i - 1] + prm.min_phone if i > 0 else 0.0
            hi = (inner[i + 1] if i + 1 < len(inner) else dur) - prm.min_phone
            new[i] = min(max(new[i], lo), max(lo, hi))
    for i, b in enumerate(new):
        res[i][1] = b; res[i + 1][0] = b
    return res


# ---------------------------------------------------------------------------------------------------------------------
# Evaluation
# ---------------------------------------------------------------------------------------------------------------------

def same_phones(a, b):
    """Index pairs of identical phones in two label sequences, after a Levenshtein alignment."""
    return [(i, j) for (i, j) in edit_align(a, b) if a[i] == b[j]]


def edit_align(a, b):
    """Levenshtein alignment of two label sequences; returns matched index pairs (identities and substitutions)."""
    n, m = len(a), len(b)
    D = np.zeros((n + 1, m + 1), dtype=np.int32)
    D[:, 0] = np.arange(n + 1); D[0, :] = np.arange(m + 1)
    for i in range(1, n + 1):
        for j in range(1, m + 1):
            D[i, j] = min(D[i - 1, j] + 1, D[i, j - 1] + 1, D[i - 1, j - 1] + (0 if a[i - 1] == b[j - 1] else 1))
    pairs = []
    i, j = n, m
    while i > 0 and j > 0:
        if D[i, j] == D[i - 1, j - 1] + (0 if a[i - 1] == b[j - 1] else 1):
            pairs.append((i - 1, j - 1)); i -= 1; j -= 1
        elif D[i, j] == D[i - 1, j] + 1:
            i -= 1
        else:
            j -= 1
    return pairs[::-1]


class Scorer:
    TOLS = (0.010, 0.020, 0.025, 0.050)

    def __init__(self):
        self.err = []

    def add(self, ref, hyp, lo, hi, pairs=None):
        """ref, hyp: lists of (start, end, label) in absolute time. Edges within 1 ms of [lo, hi] are skipped."""
        if pairs is None:
            pairs = list(zip(range(len(ref)), range(len(hyp))))
        for i, j in pairs:
            for k in (0, 1):
                r = ref[i][k]
                if abs(r - lo) < 0.001 or abs(r - hi) < 0.001:
                    continue
                self.err.append(hyp[j][k] - r)

    def summary(self):
        e = np.array(self.err)
        if len(e) == 0:
            return {'n': 0}
        a = np.abs(e)
        d = {'n': int(len(e)), 'mean_abs_ms': round(1000 * float(a.mean()), 1),
             'median_abs_ms': round(1000 * float(np.median(a)), 1), 'mean_signed_ms': round(1000 * float(e.mean()), 1)}
        for t in self.TOLS:
            d['<=%dms' % round(t * 1000)] = round(100 * float((a <= t + 1e-9).mean()), 1)
        return d


# ---------------------------------------------------------------------------------------------------------------------
# ALEC corpus (12 recordings with two hand-aligned references and MFA output)
# ---------------------------------------------------------------------------------------------------------------------

def find(dirname, stem):
    pats = [os.path.join(dirname, stem + '*'), os.path.join(dirname, stem[:-2] + '*')]
    for p in pats:
        g = sorted(glob.glob(p))
        if g:
            return g[0]
    return None


def interval_tier(tiers, index):
    t = tiers[index]
    assert t.kind == 'interval'
    return t.items


def load_alec(root):
    files = []
    for wav in sorted(glob.glob(os.path.join(root, 'audio', '*.wav'))):
        stem = os.path.basename(wav)[:-4]
        key = stem[:6]   # e.g. "020gb1"; some files end in gg, others in gw
        entry = {'stem': stem, 'wav': wav, 'refs': {}, 'mfa': None}
        for annot in ('Florence', 'Kahina'):
            g = sorted(glob.glob(os.path.join(root, annot, key + '*')))
            if g:
                entry['refs'][annot] = g[0]
        g = sorted(glob.glob(os.path.join(root, 'MFA', key + '*')))
        if g:
            entry['mfa'] = g[0]
        files.append(entry)
    return files


def ref_chunks(tiers):
    """Utterance intervals (first tier, non-empty text) with the reference phones (third tier) inside them."""
    utt = interval_tier(tiers, 0)
    phones = [(a, b, x.strip()) for (a, b, x) in interval_tier(tiers, 2)]
    out = []
    for (s, e, txt) in utt:
        if not txt.strip():
            continue
        ph = [(a, b, x) for (a, b, x) in phones if x and s - 1e-6 <= (a + b) / 2 <= e + 1e-6]
        if ph:
            out.append((s, e, ph))
    return out


def mfa_phones(tiers, s, e):
    words = [t for t in tiers if t.name == 'words'][0].items
    phones = [t for t in tiers if t.name == 'phones'][0].items
    ph = [(a, b, x.strip()) for (a, b, x) in phones if x.strip() and x.strip() != 'spn' and s <= (a + b) / 2 <= e]
    wid = []
    for (a, b, x) in ph:
        m = (a + b) / 2
        k = next((i for i, (wa, wb, wx) in enumerate(words) if wa <= m <= wb), -1)
        wid.append(k)
    return ph, wid


# ---------------------------------------------------------------------------------------------------------------------

# ---------------------------------------------------------------------------------------------------------------------
# Seoul Corpus subset (Korean, automatically aligned): pause detection
# ---------------------------------------------------------------------------------------------------------------------

# Seoul Corpus phone labels -> model tokens, chosen from the tokens the model favours over each label's frames
# (several Korean vowels are heard as neighbouring espeak vowels; tense and aspirated stops as plain ones).
SEOUL_TOKENS = {
    'aa': 'a', 'ee': 'e', 'nn': 'n', 'xx': 'ə', 'vv': 'o', 'ii': 'i', 'k0': 'k', 'oo': 'u', 'c0': 'tʃ', 'll': 'l',
    'mm': 'm', 's0': 's', 'ng': 'ŋ', 'yv': 'j o', 'uu': 'u', 't0': 't', 'p0': 'p', 'kk': 'k', 'tt': 't', 'ss': 's',
    'th': 't', 'ch': 'tʃ', 'hh': 'h', 'kh': 'k', 'cc': 'tʃ', 'yo': 'j o', 'ye': 'j e', 'ph': 'p', 'ya': 'j a',
    'we': 'w e', 'yu': 'j u', 'wa': 'w a', 'wv': 'w o', 'wi': 'w i', 'pp': 'p', 'xi': 'ə i'}


def seoul_chunks(tiers, max_len=15.0):
    """Stretches of speech joined across <SIL> intervals (other <...> labels end a stretch), at most max_len long.
    Returns dicts with start, end, phones [(a, b, label)], words (index of each phone's word) and sils [(a, b)]."""
    phones, words = tiers[0].items, tiers[1].items
    runs, cur = [], []

    def flush():
        while cur and cur[-1][2] == '<SIL>':
            cur.pop()
        while cur and cur[0][2] == '<SIL>':
            cur.pop(0)
        if any(x != '<SIL>' for _, _, x in cur):
            runs.append(list(cur))
        cur.clear()

    for a, b, x in phones:
        if x.startswith('<') and x != '<SIL>':
            flush()
            continue
        if cur and b - cur[0][0] > max_len:
            k = max([i for i, (_, _, y) in enumerate(cur) if y == '<SIL>'], default=-1)
            if k > 0:
                rest = cur[k + 1:]
                del cur[k:]
                flush()
                cur.extend(rest)
            else:
                flush()
                continue
        cur.append((a, b, x))
    flush()
    out = []
    for run in runs:
        ph = [(a, b, x) for a, b, x in run if x != '<SIL>']
        wid = [next((i for i, (wa, wb, _) in enumerate(words) if wa <= (a + b) / 2 <= wb), -1) for a, b, _ in ph]
        out.append(dict(start=run[0][0], end=run[-1][1], phones=ph, words=wid,
                        sils=[(a, b) for a, b, x in run if x == '<SIL>']))
    return out


def pink_noise(n, rng):
    X = np.fft.rfft(rng.standard_normal(n))
    f = np.arange(len(X), dtype=float)
    f[0] = 1
    y = np.fft.irfft(X / np.sqrt(f), n)
    return y / np.std(y)


def main_seoul(args):
    """Pause detection: chunks that contain at least one <SIL>, aligned with the reference phones and words.
    Reports the share of reference pauses found (overlap >= 50%), the share of pauses found that are reference pauses,
    and boundary accuracy overall and at the start and end of pauses."""
    model = CtcModel(args.model, args.threads)
    vocab = model.vocab
    tok = {k: [vocab[t] for t in v.split()] for k, v in SEOUL_TOKENS.items()}
    configs = {'default': Params(), 'spectral pause edges': Params(pause_edges='spectral'),
               'no minimum pause': Params(min_pause=0.0), 'no pauses': Params(pauses=False)}
    rng = np.random.default_rng(1)
    res = {k: dict(all=Scorer(), start=Scorer(), end=Scorer(), ref=0, found=0, hyp=0, ok=0) for k in configs}

    def overlap(a, b, c, d):
        return max(0.0, min(b, d) - max(a, c))

    for tg in sorted(glob.glob(os.path.join(args.data, '*.TextGrid'))):
        wav = tg[:-9] + '.wav'
        if not os.path.exists(wav):
            continue
        stem = os.path.basename(tg)[:-9]
        print('==', stem, file=sys.stderr, flush=True)
        chunks = [c for c in seoul_chunks(read_textgrid(tg)) if c['sils']][:args.per_file]
        wave = load_audio(wav)
        if args.snr is not None:
            db = frame_db(wave, len(wave) // 320)
            active = np.where(db > np.percentile(db, 50))[0]
            rms = math.sqrt(float(np.mean(np.concatenate([wave[i * 320:(i + 1) * 320] for i in active]) ** 2)))
            wave = wave + pink_noise(len(wave), rng) * rms * 10 ** (-args.snr / 20)
        levels = recording_levels(wave)
        for k, c in enumerate(chunks):
            i0, i1 = int(round(c['start'] * SR)), int(round(c['end'] * SR))
            chunk = wave[i0:i1]
            ck = None
            if args.cache:
                os.makedirs(args.cache, exist_ok=True)
                ck = os.path.join(args.cache, '%s_%d%s.npy' % (stem, k, '' if args.snr is None else '_snr%g' % args.snr))
            if ck and os.path.exists(ck):
                logp = np.load(ck)
            else:
                logp = model.log_posteriors(chunk)
                if ck:
                    np.save(ck, logp)
            ph, s0 = c['phones'], c['start']
            starts = {round(a, 4) for a, b in c['sils']}
            ends = {round(b, 4) for a, b in c['sils']}
            cep = mfcc(chunk)
            for name, prm in configs.items():
                out = align_chunk(logp.astype(np.float64), chunk, [(x, tok[x]) for _, _, x in ph], c['words'], 0,
                                  prm, cep=cep, levels=levels)
                if out is None:
                    continue
                hyp = [(s0 + a, s0 + b, lab) for a, b, lab, w, cf in out if lab]
                pauses = [(s0 + a, s0 + b) for a, b, lab, w, cf in out if not lab]
                if len(hyp) != len(ph):
                    continue
                r = res[name]
                r['all'].add(ph, hyp, s0, c['end'])
                for (ra, rb, _), (ha, hb, _) in zip(ph, hyp):
                    if round(rb, 4) in starts:
                        r['start'].err.append(hb - rb)
                    if round(ra, 4) in ends:
                        r['end'].err.append(ha - ra)
                for a, b in c['sils']:
                    r['ref'] += 1
                    r['found'] += any(overlap(a, b, x, y) >= 0.5 * (b - a) for x, y in pauses)
                for x, y in pauses:
                    if x <= s0 + 1e-6 or y >= c['end'] - 1e-6:
                        continue
                    r['hyp'] += 1
                    r['ok'] += any(overlap(a, b, x, y) >= 0.5 * (y - x) for a, b in c['sils'])
    print('%-22s %7s %9s | %-22s | %-24s | %-24s' % ('setting', 'found', 'correct', 'all boundaries 20/50ms',
                                                    'pause start 20ms/signed', 'pause end 20ms/signed'))
    rows = []
    for name, r in res.items():
        A, S, E = r['all'].summary(), r['start'].summary(), r['end'].summary()
        rec = 100 * r['found'] / max(1, r['ref'])
        pre = 100 * r['ok'] / max(1, r['hyp'])
        print('%-22s %6.1f%% %8.1f%% | %9.1f %9.1f    | %9.1f %9.1f ms | %9.1f %9.1f ms' % (
            name, rec, pre, A['<=20ms'], A['<=50ms'], S['<=20ms'], S['mean_signed_ms'], E['<=20ms'],
            E['mean_signed_ms']))
        rows.append(dict(setting=name, found=rec, correct=pre, all=A, pause_start=S, pause_end=E))
    if args.out:
        json.dump(dict(snr=args.snr, results=rows), open(args.out, 'w', encoding='utf-8'), indent=1)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--corpus', default='alec', choices=['alec', 'seoul'])
    ap.add_argument('--data', required=True, help='corpus root (alec: the folder with audio/, Florence/...; seoul: '
                                                  'the folder with the .wav and .TextGrid files)')
    ap.add_argument('--per-file', type=int, default=12, help='seoul: chunks per recording')
    ap.add_argument('--snr', type=float, default=None, help='seoul: add pink noise at this SNR (dB)')
    ap.add_argument('--model', default='facebook/wav2vec2-xlsr-53-espeak-cv-ft')
    ap.add_argument('--cache', default=None, help='folder where posteriors are cached between runs')
    ap.add_argument('--threads', type=int, default=8)
    ap.add_argument('--strip-suffix', default='x', help='suffix removed from reference labels (ALEC: devoicing)')
    ap.add_argument('--max-chunk', type=float, default=40.0, help='skip utterances longer than this (s)')
    ap.add_argument('--limit', type=int, default=0, help='only the first N recordings (for quick runs)')
    ap.add_argument('--out', default=None, help='write the results as JSON here')
    args = ap.parse_args()
    if args.corpus == 'seoul':
        return main_seoul(args)

    files = load_alec(args.data)
    if args.limit:
        files = files[:args.limit]
    model = CtcModel(args.model, args.threads)
    mapper = PhoneMapper(model.vocab, strip_suffix=args.strip_suffix)
    blank = mapper.blank

    # Settings compared. 'default' is what Phonometrica uses (the defaults of Params).
    configs = {'default': Params(), 'default no-pause': Params(pauses=False),
               'default, spectral pause edges': Params(pause_edges='spectral')}
    for split in (0.0, 0.5, 1.0):
        configs['split=%.1f no refine' % split] = Params(split=split, refine=False)
    configs['split=0.5'] = Params(split=0.5)

    scores = {}          # (reference, system, condition) -> Scorer
    unmapped = {}
    stats = {'chunks': 0, 'skipped_unmapped': 0, 'skipped_long': 0, 'failed': 0, 'phones': 0}

    def scorer(key):
        if key not in scores:
            scores[key] = Scorer()
        return scores[key]

    for f in files:
        print('==', f['stem'], file=sys.stderr, flush=True)
        wave = load_audio(f['wav'])
        levels = recording_levels(wave)
        mfa_tiers = read_textgrid(f['mfa']) if f['mfa'] else None
        refs = {k: read_textgrid(v) for k, v in f['refs'].items()}
        # inter-annotator agreement on the Florence chunks
        if 'Florence' in refs and 'Kahina' in refs:
            kph = [(a, b, x.strip()) for (a, b, x) in interval_tier(refs['Kahina'], 2) if x.strip()]
            for (s, e, ph) in ref_chunks(refs['Florence']):
                other = [p for p in kph if s <= (p[0] + p[1]) / 2 <= e]
                la = [tuple(mapper.map(x) or [x]) for (_, _, x) in ph]
                lb = [tuple(mapper.map(x) or [x]) for (_, _, x) in other]
                scorer(('Florence', 'Kahina', '-')).add(ph, other, s, e, same_phones(la, lb))
        for annot, tiers in refs.items():
            for (s, e, ph) in ref_chunks(tiers):
                if e - s > args.max_chunk:
                    stats['skipped_long'] += 1
                    continue
                toks = [mapper.map(x) for (_, _, x) in ph]
                bad = [x for (_, _, x), t in zip(ph, toks) if t is None]
                if bad:
                    for x in bad:
                        unmapped[x] = unmapped.get(x, 0) + 1
                    stats['skipped_unmapped'] += 1
                    continue
                i0, i1 = int(round(s * SR)), int(round(e * SR))
                chunk = wave[i0:i1]
                ck = None
                if args.cache:
                    os.makedirs(args.cache, exist_ok=True)
                    ck = os.path.join(args.cache, '%s_%d_%d.npy' % (f['stem'], i0, i1))
                if ck and os.path.exists(ck):
                    logp = np.load(ck)
                else:
                    logp = model.log_posteriors(chunk)
                    if ck:
                        np.save(ck, logp)
                stats['chunks'] += 1
                stats['phones'] += len(ph)
                cep = mfcc(chunk)
                ref_lab = [tuple(t) for t in toks]
                # MFA on the same chunk
                mph = mwid = None
                if mfa_tiers:
                    mph, mwid = mfa_phones(mfa_tiers, s, e)
                    mtoks = [mapper.map(x) for (_, _, x) in mph]
                    if mph and all(t is not None for t in mtoks):
                        hyp_lab = [tuple(t) for t in mtoks]
                        scorer((annot, 'MFA', 'mfa-phones')).add(ph, mph, s, e, same_phones(ref_lab, hyp_lab))
                    else:
                        mph = None
                for name, prm in configs.items():
                    # condition 'ref': the reference phone sequence; no word information, so pauses are
                    # allowed between any two phones.
                    words = list(range(len(ph)))
                    res = align_chunk(logp, chunk, [(x, t) for (_, _, x), t in zip(ph, toks)], words, blank, prm,
                                      cep=cep, levels=levels)
                    if res is None:
                        stats['failed'] += 1
                    else:
                        hyp = [(s + a, s + b, lab) for (a, b, lab, w, c) in res if lab]
                        scorer((annot, 'CTC ' + name, 'ref-phones')).add(ph, hyp, s, e)
                    if mph:
                        res = align_chunk(logp, chunk, [(x, t) for (_, _, x), t in zip(mph, mtoks)], mwid, blank,
                                          prm, cep=cep, levels=levels)
                        if res is not None:
                            hyp = [(s + a, s + b, lab) for (a, b, lab, w, c) in res if lab]
                            scorer((annot, 'CTC ' + name, 'mfa-phones')).add(
                                ph, hyp, s, e, same_phones(ref_lab, [tuple(t) for t in mtoks]))

    rows = []
    for (ref, sysname, cond), sc in sorted(scores.items()):
        d = sc.summary()
        d.update({'reference': ref, 'system': sysname, 'condition': cond})
        rows.append(d)
    out = {'model': args.model, 'stats': stats, 'unmapped_labels': unmapped,
           'model_seconds': round(model.seconds, 1), 'audio_seconds': round(model.audio, 1), 'results': rows}
    hdr = '%-10s %-34s %-11s %6s %6s %6s %6s %6s %7s %7s %7s' % (
        'reference', 'system', 'condition', 'n', '10ms', '20ms', '25ms', '50ms', 'mean', 'median', 'signed')
    print(hdr)
    for d in rows:
        if d['n'] == 0:
            continue
        print('%-10s %-34s %-11s %6d %6.1f %6.1f %6.1f %6.1f %7.1f %7.1f %7.1f' % (
            d['reference'], d['system'], d['condition'], d['n'], d['<=10ms'], d['<=20ms'], d['<=25ms'],
            d['<=50ms'], d['mean_abs_ms'], d['median_abs_ms'], d['mean_signed_ms']))
    print('stats:', stats)
    print('unmapped labels:', unmapped)
    if model.audio:
        print('PyTorch CPU: %.1f s for %.1f s of audio (RTF %.3f)' % (model.seconds, model.audio,
                                                                       model.seconds / model.audio))
    if args.out:
        json.dump(out, open(args.out, 'w', encoding='utf-8'), ensure_ascii=False, indent=1)


if __name__ == '__main__':
    main()
