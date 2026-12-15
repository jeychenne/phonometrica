#!/usr/bin/env python3
"""Speaker separation spike (PLAN-diarization.md, section 4): speech regions, windows, embeddings, clustering into K
speakers, speaker turns, scored on the PFC conversations by diarize_eval.py.

Stages, each cached in --cache:
    prep                  cropped 16 kHz mono audio and Silero speech regions of each recording
    embed --model M       one embedding per window, for model M (see MODELS)
    tokens                Whisper tokens of WORD_SUBSET (tools/whisper_tokens.cpp), for word attribution
    eval                  clustering and turn variants for the models given with --model, scored

Environment: ~/Data/diarization-spike/venv (torch 2.11 + torchaudio 2.11, CPU).
"""

import argparse
import json
import math
import os
import sys
import time

import numpy as np
import soundfile as sf
from scipy.signal import resample_poly

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import diarize_eval as ev  # noqa: E402

SR = 16000
SPIKE = os.path.expanduser('~/Data/diarization-spike')

MODELS = {
    'resnet34-lm': ('onnx', 'models/wespeaker-voxceleb-resnet34-LM/voxceleb_resnet34_LM.onnx'),
    'resnet34': ('onnx', 'models/wespeaker-voxceleb-resnet34/voxceleb_resnet34.onnx'),
    'campplus-lm': ('onnx', 'models/wespeaker-voxceleb-campplus-LM/voxceleb_CAM++_LM.onnx'),
    'ecapa': ('speechbrain', 'models/spkrec-ecapa-voxceleb'),
}

# Silero settings of the transcription dialog (SpeechDetector::Options defaults).
VAD = dict(threshold=0.5, min_speech_duration_ms=250, min_silence_duration_ms=100, speech_pad_ms=30)


# ---------------------------------------------------------------------------------------------------------------------
# Preparation

def load_audio(ref):
    with sf.SoundFile(ref.audio) as f:
        sr = f.samplerate
        f.seek(int(ref.start * sr))
        x = f.read(int((ref.end - ref.start) * sr), dtype='float32', always_2d=True)
    x = x.mean(axis=1)
    if sr != SR:
        g = math.gcd(sr, SR)
        x = resample_poly(x, SR // g, sr // g).astype(np.float32)
    return np.clip(x, -1, 1)


def normalize_regions(regions, duration):
    out = []
    for s, e in sorted(regions):
        s, e = max(0.0, s), min(duration, e)
        if e <= s:
            continue
        if out and s <= out[-1][1]:
            out[-1][1] = max(out[-1][1], e)
        else:
            out.append([s, e])
    return out


def prep(refs, cache):
    import torch
    from silero_vad import load_silero_vad, get_speech_timestamps
    torch.set_num_threads(8)
    model = load_silero_vad(onnx=True)
    for r in refs:
        wav_path = os.path.join(cache, r.name + '.npy')
        vad_path = os.path.join(cache, r.name + '.vad.json')
        if os.path.exists(wav_path) and os.path.exists(vad_path):
            continue
        x = load_audio(r)
        np.save(wav_path, x)
        ts = get_speech_timestamps(torch.from_numpy(x), model, sampling_rate=SR, return_seconds=True, **VAD)
        regions = normalize_regions([(t['start'], t['end']) for t in ts], len(x) / SR)
        json.dump(regions, open(vad_path, 'w'))
        print(f'{r.name}: {len(x) / SR:.0f}s, {len(regions)} regions, '
              f'{sum(e - s for s, e in regions):.0f}s of speech', flush=True)


# ---------------------------------------------------------------------------------------------------------------------
# Windows and embeddings

def make_windows(regions, win, step, min_region):
    """Windows (start, end) in seconds relative to the cropped audio: `win` long every `step` inside each region; a
    region shorter than `win` is one window; regions shorter than `min_region` get none."""
    out = []
    for s, e in regions:
        d = e - s
        if d < min_region:
            continue
        if d <= win:
            out.append((s, e))
            continue
        n = int(math.floor((d - win) / step)) + 1
        starts = [s + i * step for i in range(n)]
        if starts[-1] + win < e - 1e-6:
            starts.append(e - win)
        out.extend((t, t + win) for t in starts)
    return out


class Embedder:
    def __init__(self, name, threads=8):
        import torch
        torch.set_num_threads(threads)
        kind, path = MODELS[name]
        path = os.path.join(SPIKE, path)
        self.kind = kind
        if kind == 'onnx':
            import onnxruntime as ort
            so = ort.SessionOptions()
            so.intra_op_num_threads = threads
            self.sess = ort.InferenceSession(path, so)
        else:
            from speechbrain.inference.speaker import EncoderClassifier
            self.model = EncoderClassifier.from_hparams(source=path, savedir=path)

    @staticmethod
    def fbank(x):
        """WeSpeaker front end: Kaldi fbank of 16-bit scaled samples, Hamming window, no dither, mean subtracted."""
        import torch
        import torchaudio.compliance.kaldi as kaldi
        f = kaldi.fbank(torch.from_numpy(x).unsqueeze(0) * (1 << 15), num_mel_bins=80, frame_length=25,
                        frame_shift=10, dither=0.0, sample_frequency=SR, window_type='hamming', use_energy=False)
        return (f - f.mean(dim=0)).numpy()

    def embed(self, x, windows, batch=64):
        """L2-normalised embeddings of the windows, in order. Windows of the same length are batched."""
        import torch
        segs = [x[int(round(s * SR)):int(round(e * SR))] for s, e in windows]
        out = [None] * len(segs)
        by_len = {}
        for i, seg in enumerate(segs):
            by_len.setdefault(len(seg), []).append(i)
        for _, idx in by_len.items():
            for b in range(0, len(idx), batch):
                ids = idx[b:b + batch]
                if self.kind == 'onnx':
                    feats = np.stack([self.fbank(segs[i]) for i in ids]).astype(np.float32)
                    e = self.sess.run(None, {'feats': feats})[0]
                else:
                    with torch.no_grad():
                        w = torch.from_numpy(np.stack([segs[i] for i in ids]))
                        e = self.model.encode_batch(w).squeeze(1).numpy()
                for i, v in zip(ids, e):
                    out[i] = v
        e = np.stack(out).astype(np.float32)
        return e / np.linalg.norm(e, axis=1, keepdims=True)


def emb_path(cache, name, model, win, step):
    return os.path.join(cache, f'{name}.{model}.w{win:g}s{step:g}.npz')


def embed(refs, cache, models, win, step, min_region, threads):
    for m in models:
        emb = Embedder(m, threads)
        t0, total = time.time(), 0.0
        for r in refs:
            p = emb_path(cache, r.name, m, win, step)
            if os.path.exists(p):
                continue
            x = np.load(os.path.join(cache, r.name + '.npy'))
            regions = json.load(open(os.path.join(cache, r.name + '.vad.json')))
            windows = make_windows(regions, win, step, min_region)
            e = emb.embed(x, windows)
            np.savez(p, windows=np.array(windows, dtype=np.float64).reshape(-1, 2), emb=e)
            total += len(x) / SR
        if total:
            print(f'{m}: {total / 3600:.2f} h of audio in {time.time() - t0:.0f} s', flush=True)


# ---------------------------------------------------------------------------------------------------------------------
# Clustering

def first_appearance(labels):
    order = {}
    for l in labels:
        order.setdefault(int(l), len(order))
    return np.array([order[int(l)] for l in labels])


def refine(e, labels, k, iters=20):
    """Reassign each embedding to the nearest centroid (cosine) until stable."""
    for _ in range(iters):
        c = np.zeros((k, e.shape[1]))
        for j in range(k):
            if (labels == j).any():
                c[j] = e[labels == j].mean(axis=0)
        c /= np.maximum(np.linalg.norm(c, axis=1, keepdims=True), 1e-9)
        new = np.argmax(e @ c.T, axis=1)
        if (new == labels).all():
            break
        labels = new
    return labels


def ahc(e, k):
    from scipy.cluster.hierarchy import linkage, fcluster
    if len(e) <= k:
        return np.arange(len(e))
    z = linkage(e, 'average', metric='cosine')
    return fcluster(z, k, 'maxclust') - 1


def spectral(e, k, deterministic=False):
    """Spectral clustering of the cosine affinity, pruned to the p nearest neighbours of each row (binarised and
    symmetrised); p chosen as in NME-SC (Park et al. 2019) with the eigengap at the known k."""
    from sklearn.cluster import KMeans
    n = len(e)
    if n <= k:
        return np.arange(n)
    s = e @ e.T
    best = None
    for p in sorted(set(max(2, int(n * f)) for f in (0.01, 0.02, 0.03, 0.05, 0.08, 0.12, 0.18, 0.25))):
        if p >= n:
            continue
        a = np.zeros_like(s)
        idx = np.argsort(-s, axis=1)[:, :p]
        np.put_along_axis(a, idx, 1.0, axis=1)
        a = 0.5 * (a + a.T)
        lap = np.diag(a.sum(axis=1)) - a
        w, v = np.linalg.eigh(lap)
        gap = (w[k] - w[k - 1]) / max(w[-1], 1e-9)
        ratio = (p / n) / max(gap, 1e-9)
        if best is None or ratio < best[0]:
            best = (ratio, v[:, :k])
    vec = best[1]
    if deterministic == 'fp':
        return kmeans_fp(vec, k)
    if deterministic:
        return kmeans_pp(vec, k, seed=int(deterministic))
    return KMeans(k, n_init=10, random_state=0).fit_predict(vec)


def lloyd(x, c, iters=100):
    labels = None
    for _ in range(iters):
        new = np.argmin(((x[:, None, :] - c[None, :, :]) ** 2).sum(axis=2), axis=1)
        if labels is not None and (new == labels).all():
            break
        labels = new
        for j in range(len(c)):
            if (labels == j).any():
                c[j] = x[labels == j].mean(axis=0)
    return labels, float(((x - c[labels]) ** 2).sum())


def kmeans_pp(x, k, seed, n_init=10):
    """k-means++ seeding with a fixed generator, n_init starts, lowest inertia kept (as scikit-learn, own generator)."""
    rng = np.random.default_rng(seed)
    best = None
    for _ in range(n_init):
        c = [x[rng.integers(len(x))]]
        d = ((x - c[0]) ** 2).sum(axis=1)
        for _ in range(1, k):
            i = int(rng.choice(len(x), p=d / d.sum())) if d.sum() > 0 else int(rng.integers(len(x)))
            c.append(x[i])
            d = np.minimum(d, ((x - x[i]) ** 2).sum(axis=1))
        labels, inertia = lloyd(x, np.array(c))
        if best is None or inertia < best[0]:
            best = (inertia, labels)
    return best[1]


def capped(e, k, cap):
    """Spectral clustering of at most cap evenly spaced windows; every window then goes to the nearest centroid
    (cosine) of those clusters. Windows of the sample keep their label."""
    n = len(e)
    if n <= cap:
        return spectral(e, k, 1)
    idx = np.unique(np.round(np.linspace(0, n - 1, cap)).astype(int))
    sub = spectral(e[idx], k, 1)
    c = np.array([e[idx][sub == j].mean(axis=0) if (sub == j).any() else np.zeros(e.shape[1]) for j in range(k)])
    c /= np.maximum(np.linalg.norm(c, axis=1, keepdims=True), 1e-9)
    labels = np.argmax(e @ c.T, axis=1)
    labels[idx] = sub
    return labels


def kmeans_fp(x, k, iters=100):
    """Lloyd's k-means seeded deterministically: the first point, then repeatedly the point farthest from the chosen
    centres (what the C++ will do)."""
    centres = [x[0]]
    d = ((x - x[0]) ** 2).sum(axis=1)
    for _ in range(1, k):
        i = int(np.argmax(d))
        centres.append(x[i])
        d = np.minimum(d, ((x - x[i]) ** 2).sum(axis=1))
    c = np.array(centres)
    labels = None
    for _ in range(iters):
        new = np.argmin(((x[:, None, :] - c[None, :, :]) ** 2).sum(axis=2), axis=1)
        if labels is not None and (new == labels).all():
            break
        labels = new
        for j in range(k):
            if (labels == j).any():
                c[j] = x[labels == j].mean(axis=0)
    return labels


CLUSTERINGS = {
    'ahc': lambda e, k: refine(e, ahc(e, k), k),
    'ahc-raw': ahc,
    'sc': lambda e, k: refine(e, spectral(e, k), k),
    'sc-raw': spectral,
    'sc-fp': lambda e, k: spectral(e, k, 'fp'),
    'sc-pp1': lambda e, k: spectral(e, k, 1),
    'sc-cap1000': lambda e, k: capped(e, k, 1000),
    'sc-cap2000': lambda e, k: capped(e, k, 2000),
    'sc-cap300': lambda e, k: capped(e, k, 300),
    'sc-pp2': lambda e, k: spectral(e, k, 2),
}


# ---------------------------------------------------------------------------------------------------------------------
# Turns

def make_turns(regions, windows, labels, k, min_turn, per_region=False):
    """Speaker turns (start, end, speaker) relative to the cropped audio. Frames of 10 ms inside each region take the
    label with most windows covering them (ties: the window whose centre is nearest); regions without windows take the
    label of the nearest window; runs shorter than min_turn are merged into their longer neighbour within the region.
    With per_region, each region gets the majority label of its frames."""
    f = ev.FRAME
    centres = (windows[:, 0] + windows[:, 1]) / 2 if len(windows) else np.zeros(0)
    turns = []
    for s, e in regions:
        n = max(1, int(round((e - s) / f)))
        t = s + (np.arange(n) + 0.5) * f
        inside = np.where((windows[:, 1] > s) & (windows[:, 0] < e))[0] if len(windows) else []
        if len(inside) == 0:
            if len(centres) == 0:
                continue
            j = int(np.argmin(np.abs(centres - (s + e) / 2)))
            turns.append((s, e, int(labels[j])))
            continue
        votes = np.zeros((n, k))
        near = np.full((n, k), np.inf)
        for j in inside:
            cov = (t >= windows[j, 0]) & (t < windows[j, 1])
            votes[cov, labels[j]] += 1
            near[:, labels[j]] = np.minimum(near[:, labels[j]], np.abs(t - centres[j]))
        score = votes - 1e-3 * np.minimum(near, 1e3)
        lab = np.argmax(score, axis=1)
        if per_region:
            lab[:] = np.bincount(lab, minlength=k).argmax()
        runs = []  # [start_frame, end_frame, label]
        for i, l in enumerate(lab):
            if runs and runs[-1][2] == l:
                runs[-1][1] = i + 1
            else:
                runs.append([i, i + 1, int(l)])
        min_frames = int(round(min_turn / f))
        while len(runs) > 1:
            short = [i for i, r in enumerate(runs) if r[1] - r[0] < min_frames]
            if not short:
                break
            i = min(short, key=lambda i: runs[i][1] - runs[i][0])
            left = runs[i - 1] if i > 0 else None
            right = runs[i + 1] if i + 1 < len(runs) else None
            if right is None or (left is not None and left[1] - left[0] >= right[1] - right[0]):
                left[1] = runs[i][1]
            else:
                right[0] = runs[i][0]
            del runs[i]
            merged = []
            for r in runs:
                if merged and merged[-1][2] == r[2]:
                    merged[-1][1] = r[1]
                else:
                    merged.append(r)
            runs = merged
        for a, b, l in runs:
            turns.append((s + a * f, min(e, s + b * f), l))
    return turns


# ---------------------------------------------------------------------------------------------------------------------
# Words

WHISPER_TOKENS = os.path.join(SPIKE, 'whisper_tokens')
WHISPER_MODEL = os.path.expanduser('~/.local/share/phonometrica/Models/ggml-large-v3-turbo-q5_0.bin')
VAD_MODEL = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'phon', 'third_party', 'whisper', 'models',
                         'ggml-silero-v6.2.0.bin')

# Recordings transcribed with Whisper for word attribution: a spread of surveys and numbers of speakers.
WORD_SUBSET = ['31aab1gg', '31acb1lg', '31agc1lg', '31atc1gg', '64aab1lg', '64ajc1gg', '64ama3lg', '64api1lg',
               '75ccm1lg', '75ccr1gg', '75cgn1gg', '75clc1lg']


def tokens(refs, cache, threads):
    import subprocess
    for r in refs:
        out = os.path.join(cache, r.name + '.tokens.tsv')
        if os.path.exists(out):
            continue
        t0 = time.time()
        res = subprocess.run([WHISPER_TOKENS, WHISPER_MODEL, VAD_MODEL, 'fr', os.path.join(cache, r.name + '.npy'),
                              str(threads)], capture_output=True, text=True, check=True)
        open(out, 'w').write(res.stdout)
        print(f'{r.name}: {r.end - r.start:.0f}s in {time.time() - t0:.0f}s', flush=True)


def group_tokens_into_words(toks):
    """Port of group_tokens_into_words() (transcriber.cpp): toks are (segment, start, end, text)."""
    words, segment = [], -1
    for seg, a, b, txt in toks:
        if not txt:
            continue
        punctuation = all(ord(c) < 0x80 and not c.isalnum() for c in txt)
        new_segment = seg != segment
        segment = seg
        if punctuation and words:
            words[-1][2] += txt
        elif txt[0] == ' ' or new_segment or not words:
            words.append([a, b, txt])
        else:
            words[-1][1] = max(words[-1][1], b)
            words[-1][2] += txt
    return [(a, b, t.strip()) for a, b, t in words if t.strip()]


def load_words(cache, name):
    p = os.path.join(cache, name + '.tokens.tsv')
    if not os.path.exists(p):
        return None
    toks = []
    for line in open(p, encoding='utf-8'):
        seg, a, b, txt = line.rstrip('\n').split('\t', 3)
        toks.append((int(seg), float(a), float(b), txt))
    return group_tokens_into_words(toks)


def word_scores(ref, words, turns, mapping):
    """Words (relative times) placed in the turn containing their midpoint, or the nearest one, as in
    split_words_at_pauses(); a word counts if its reference speaker (at its midpoint) is known."""
    if not turns:
        return 0, 0
    starts = np.array([a for a, _, _ in turns])
    n = ok = 0
    for a, b, _ in words:
        mid = ref.start + (a + b) / 2
        truth = ev.speaker_at(ref, mid)
        if truth is None:
            continue
        i = int(np.searchsorted(starts, mid, side='right')) - 1
        cands = [j for j in (i, i + 1) if 0 <= j < len(turns)]
        dist = lambda j: 0.0 if turns[j][0] <= mid < turns[j][1] else min(abs(mid - turns[j][0]), abs(mid - turns[j][1]))
        j = min(cands, key=dist)
        n += 1
        ok += mapping.get(turns[j][2]) == truth
    return n, ok


# ---------------------------------------------------------------------------------------------------------------------
# Evaluation

def dump(refs, cache, model, win, step, out):
    """Write the inputs of tools/diarize_turns.cpp: for each recording, NAME.emb (float32 windows x dim), NAME.win and
    NAME.regions (float64 pairs, seconds relative to the cropped audio), and the reference labels of the spike's
    clustering (NAME.pylabels, int32); index.txt has one line per recording: NAME k windows dim start end audio (the
    crop of the recording in the audio file, in seconds, and the path of the file, which may contain spaces)."""
    os.makedirs(out, exist_ok=True)
    lines = []
    for r in refs:
        d = np.load(emb_path(cache, r.name, model, win, step))
        windows, e = d['windows'], d['emb']
        regions = json.load(open(os.path.join(cache, r.name + '.vad.json')))
        labels = first_appearance(CLUSTERINGS['sc-cap1000'](e, r.k)) if len(e) else np.zeros(0, int)
        e.astype(np.float32).tofile(os.path.join(out, r.name + '.emb'))
        np.asarray(windows, dtype=np.float64).tofile(os.path.join(out, r.name + '.win'))
        np.asarray(regions, dtype=np.float64).reshape(-1, 2).tofile(os.path.join(out, r.name + '.regions'))
        np.asarray(labels, dtype=np.int32).tofile(os.path.join(out, r.name + '.pylabels'))
        lines.append(f'{r.name} {r.k} {len(e)} {e.shape[1] if len(e) else 0} {r.start!r} {r.end!r} {r.audio}')
    open(os.path.join(out, 'index.txt'), 'w').write('\n'.join(lines) + '\n')


def load_cpp_turns(directory, name):
    """Turns written by tools/diarize_turns.cpp: start, end (seconds relative to the cropped audio), speaker."""
    turns = []
    for line in open(os.path.join(directory, name + '.turns.tsv')):
        a, b, l = line.split()
        turns.append((float(a), float(b), int(l)))
    return turns


def evaluate(refs, lenient_refs, cache, models, clusterings, min_turns, win, step, per_region, by_k, cpp_turns=None):
    rows = []
    for m in models:
        for c in clusterings:
            for mt in min_turns:
                for pr in ([False, True] if per_region else [False]):
                    strict, lenient = [], []
                    for r, rl in zip(refs, lenient_refs):
                        d = np.load(emb_path(cache, r.name, m, win, step))
                        windows, e = d['windows'], d['emb']
                        regions = json.load(open(os.path.join(cache, r.name + '.vad.json')))
                        if cpp_turns:
                            turns = load_cpp_turns(cpp_turns, r.name)
                        else:
                            labels = first_appearance(CLUSTERINGS[c](e, r.k)) if len(e) else np.zeros(0, int)
                            turns = make_turns(regions, windows, labels, r.k, mt, pr)
                        turns = [(r.start + a, r.start + b, l) for a, b, l in turns]
                        st = ev.score(r, turns)
                        words = load_words(cache, r.name)
                        if words is not None:
                            st['words'], st['words_ok'] = word_scores(r, words, turns, st['mapping'])
                        strict.append((r.k, st))
                        lenient.append((r.k, ev.score(rl, turns)))
                    groups = [('all', None)] + ([(f'K={k}', k) for k in (2, 3, 4)] if by_k else [])
                    for g, k in groups:
                        s = ev.summarise([x for kk, x in strict if k is None or kk == k])
                        l = ev.summarise([x for kk, x in lenient if k is None or kk == k])
                        rows.append((m, c, mt, 'region' if pr else 'frame', g, s, l))
                        print(f'{m:12s} {c:8s} min_turn={mt:<4g} {"region" if pr else "frame":6s} {g:5s} '
                              f'files={s["files"]:2d} | strict: spk_err={s["speaker_error"]:5.2f} '
                              f'DER={s["der"]:5.2f} (miss {s["miss"]:4.1f} fa {s["fa"]:4.1f} conf {s["confusion"]:4.1f}) '
                              f'| lenient: spk_err={l["speaker_error"]:5.2f} DER={l["der"]:5.2f} '
                              f'| target first {s["target_first"]:5.1f}% | words {s["words"]:5.1f}% '
                              f'({s["n_words"]})', flush=True)
    return rows


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('stage', choices=['prep', 'embed', 'tokens', 'eval', 'dump'])
    ap.add_argument('--pfc', default=os.path.expanduser('~/Data/Enquêtes PFC'))
    ap.add_argument('--cache', default=os.path.join(SPIKE, 'cache'))
    ap.add_argument('--model', action='append', choices=list(MODELS))
    ap.add_argument('--clustering', action='append', choices=list(CLUSTERINGS))
    ap.add_argument('--min-turn', type=float, action='append')
    ap.add_argument('--win', type=float, default=1.5)
    ap.add_argument('--step', type=float, default=0.75)
    ap.add_argument('--min-region', type=float, default=0.4)
    ap.add_argument('--threads', type=int, default=8)
    ap.add_argument('--per-region', action='store_true', help='also score one speaker per speech region')
    ap.add_argument('--by-k', action='store_true', help='also report by number of speakers')
    ap.add_argument('--only', help='comma-separated recording names')
    ap.add_argument('--out', help='dump: output folder')
    ap.add_argument('--cpp-turns', help='eval: score the turns written by tools/diarize_turns.cpp in this folder')
    a = ap.parse_args()

    os.makedirs(a.cache, exist_ok=True)
    refs = ev.load_references(a.pfc)
    if a.only:
        keep = set(a.only.split(','))
        refs = [r for r in refs if r.name in keep]
    models = a.model or list(MODELS)
    if a.stage == 'prep':
        prep(refs, a.cache)
    elif a.stage == 'tokens':
        keep = set(a.only.split(',')) if a.only else set(WORD_SUBSET)
        tokens([r for r in refs if r.name in keep], a.cache, a.threads)
    elif a.stage == 'dump':
        dump(refs, a.cache, (a.model or ['resnet34'])[0], a.win, a.step, a.out)
    elif a.stage == 'embed':
        embed(refs, a.cache, models, a.win, a.step, a.min_region, a.threads)
    else:
        lenient = {r.name: r for r in ev.load_references(a.pfc, lenient=True)}
        evaluate(refs, [lenient[r.name] for r in refs], a.cache, models, a.clustering or ['ahc', 'sc'],
                 a.min_turn or [0.5], a.win, a.step, a.per_region, a.by_k, a.cpp_turns)


if __name__ == '__main__':
    main()
