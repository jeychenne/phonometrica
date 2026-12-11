#!/usr/bin/env python3
"""Reference speaker turns from the PFC conversations, and scoring of a diarization against them.

Part of the speaker separation spike (PLAN-diarization.md, section 4).

The PFC conversation TextGrids (*gg.TextGrid, *lg.TextGrid) have a first tier with one interval per turn, whose text
starts with the speaker's code ("E : ...", "CM : ..."); overlapping speech is written inside "<CODE : ...>". Each
interval is attributed to the speaker of its prefix. Intervals with overlap, with several speakers, without a code or
whose speaker says too little to count (see MIN_SHARE, MIN_INTERVALS) are excluded from scoring. In lenient mode,
an interval whose only other speech is overlap inside <...> (mostly backchannels: "<E : Hum>") is attributed to its
leading speaker instead of being excluded. Empty intervals are
non-speech. Only the transcribed span (first to last non-empty interval) is used.

Run as a script, it prints the files found and their speakers.
"""

import collections
import glob
import os
import re
import sys

import hashlib

import numpy as np
import soundfile as sf
from scipy.optimize import linear_sum_assignment

FRAME = 0.01                 # scoring resolution in seconds
COLLAR = 0.25                # seconds excluded on each side of reference boundaries
MIN_SHARE = 0.03             # a main speaker has at least this share of the labelled speech...
MIN_INTERVALS = 3            # ...and at least this many intervals

NONSPEECH = -1
EXCLUDED = -2

CODE = r'[A-Z][A-Z0-9]{0,3}'
LEADING = re.compile(r'^\s*(' + CODE + r')\s*:')
ANY_CODE = re.compile(r'(?:^|[\s<(])(' + CODE + r')\s*:')


def read_text(path):
    b = open(path, 'rb').read()
    for bom, enc in ((b'\xfe\xff', 'utf-16-be'), (b'\xff\xfe', 'utf-16-le'), (b'\xef\xbb\xbf', 'utf-8-sig')):
        if b.startswith(bom):
            return b[len(bom):].decode(enc)
    try:
        return b.decode('utf-8')
    except UnicodeDecodeError:
        return b.decode('latin-1')


def first_tier(path):
    """Intervals (start, end, text) of the first tier of a long-format TextGrid."""
    text = read_text(path).replace('\r\n', '\n')
    parts = re.split(r'item \[\d+\]:', text)
    tier = parts[1] if len(parts) > 1 else text
    pat = re.compile(r'xmin = ([\d.eE+-]+)\s*\n\s*xmax = ([\d.eE+-]+)\s*\n\s*text = "((?:[^"]|"")*)"', re.S)
    return [(float(a), float(b), t.replace('""', '"')) for a, b, t in pat.findall(tier)]


def target_code(name, codes):
    """Code of the speaker under study: the PFC file name is <survey:3><speaker:2><n:1>..., e.g. 75ccm1."""
    stem = name[3:5].upper()
    cands = [c for c in codes if c.startswith(stem)]
    if not cands:
        return None
    exact = [c for c in cands if c in (stem, stem + name[5])]
    pool = exact or cands
    return max(pool, key=lambda c: codes[c])


class Reference:
    def __init__(self, tg_path, lenient=False):
        self.textgrid = tg_path
        self.name = os.path.basename(tg_path)[:-len('.TextGrid')]
        self.audio = tg_path[:-len('g.TextGrid')] + 'w.flac'
        intervals = first_tier(tg_path)
        nonempty = [iv for iv in intervals if iv[2].strip()]
        self.start, self.end = nonempty[0][0], nonempty[-1][1]

        segs = []
        dur = collections.Counter()
        count = collections.Counter()
        for s, e, t in nonempty:
            m = LEADING.match(t)
            outside = re.sub(r'<[^>]*>?', ' ', t)
            codes = set(ANY_CODE.findall(outside if lenient else t))
            if m:
                # Speakers are counted on every turn with a code, whatever the mode, so that K does not depend on it.
                dur[m.group(1)] += e - s
                count[m.group(1)] += 1
            if not m or (not lenient and '<' in t) or len(codes) > 1:
                segs.append((s, e, None))
                continue
            segs.append((s, e, m.group(1)))

        total = sum(dur.values())
        self.speakers = sorted(c for c in dur if dur[c] >= MIN_SHARE * total and count[c] >= MIN_INTERVALS)
        self.duration_of = {c: dur[c] for c in self.speakers}
        self.segments = [(s, e, c if c in self.speakers else None) for s, e, c in segs]
        self.target = target_code(self.name, {c: dur[c] for c in self.speakers})

    @property
    def k(self):
        return len(self.speakers)

    def frames(self):
        """Reference label of each frame of [start, end): speaker index, NONSPEECH or EXCLUDED; and the frames within
        the collar of a boundary."""
        n = int(round((self.end - self.start) / FRAME))
        ref = np.full(n, NONSPEECH, dtype=np.int32)
        collar = np.zeros(n, dtype=bool)
        c = int(round(COLLAR / FRAME))
        for s, e, code in self.segments:
            a = max(0, int(round((s - self.start) / FRAME)))
            b = min(n, int(round((e - self.start) / FRAME)))
            ref[a:b] = EXCLUDED if code is None else self.speakers.index(code)
            for x in (a, b):
                collar[max(0, x - c):min(n, x + c)] = True
        return ref, collar

    def key(self):
        """Fingerprint of the audio: recordings shared by several speakers' folders (free conversations) appear more
        than once, sometimes with transcriptions of different spans."""
        with sf.SoundFile(self.audio) as f:
            head = f.read(min(f.frames, f.samplerate * 20), dtype='int16')
            return (f.frames, f.samplerate, hashlib.md5(head.tobytes()).hexdigest())


def load_references(root, lenient=False):
    """One reference per recording with at least two speakers; of several transcriptions of a recording, the one
    with the longest span."""
    best = {}
    for tg in sorted(glob.glob(os.path.join(root, '*', '*', '*[gl]g.TextGrid'))):
        r = Reference(tg, lenient)
        if not os.path.exists(r.audio) or r.k < 2:
            continue
        k = r.key()
        if k not in best or r.end - r.start > best[k].end - best[k].start:
            best[k] = r
    return sorted(best.values(), key=lambda r: r.name)


def hyp_frames(ref, turns):
    """Frame labels of a hypothesis given as (start, end, speaker) turns in absolute time."""
    n = int(round((ref.end - ref.start) / FRAME))
    hyp = np.full(n, NONSPEECH, dtype=np.int32)
    for s, e, k in turns:
        a = max(0, int(round((s - ref.start) / FRAME)))
        b = min(n, int(round((e - ref.start) / FRAME)))
        if b > a:
            hyp[a:b] = k
    return hyp


def score(ref, turns):
    """Scores of `turns` (start, end, hypothesis speaker 0..K-1) against the reference. Durations in seconds:
    speech (scored reference speech), miss, false alarm, confusion. Also whether the hypothesis speaker with the most
    speech is the target speaker."""
    r, collar = ref.frames()
    h = hyp_frames(ref, turns)
    keep = ~collar & (r != EXCLUDED)
    r, h = r[keep], h[keep]
    k = max(ref.k, int(h.max()) + 1 if h.size else 0)

    both = (r >= 0) & (h >= 0)
    m = np.zeros((k, k))
    np.add.at(m, (r[both], h[both]), 1)
    rows, cols = linear_sum_assignment(-m)
    mapping = {c: rr for rr, c in zip(rows, cols)}

    speech = float((r >= 0).sum())
    miss = float(((r >= 0) & (h < 0)).sum())
    fa = float(((r == NONSPEECH) & (h >= 0)).sum())
    correct = float(m[rows, cols].sum())
    confusion = float(both.sum()) - correct

    # Hypothesis speaker with most speech (over the whole span, not only the scored frames).
    hall = hyp_frames(ref, turns)
    hdur = np.bincount(hall[hall >= 0], minlength=k)
    top = int(np.argmax(hdur))
    target_first = (ref.target is not None and top in mapping and ref.speakers[mapping[top]] == ref.target)

    return dict(speech=speech * FRAME, miss=miss * FRAME, fa=fa * FRAME, confusion=confusion * FRAME,
                matched=float(both.sum()) * FRAME, target_first=target_first, has_target=ref.target is not None,
                mapping=mapping)


def speaker_at(ref, t):
    """Reference speaker index at absolute time t, or None (non-speech or excluded)."""
    for s, e, code in ref.segments:
        if s <= t < e:
            return None if code is None else ref.speakers.index(code)
    return None


def summarise(scores):
    s = {x: sum(d[x] for d in scores) for x in ('speech', 'miss', 'fa', 'confusion', 'matched')}
    t = [d['target_first'] for d in scores if d['has_target']]
    return dict(
        der=100 * (s['miss'] + s['fa'] + s['confusion']) / s['speech'],
        miss=100 * s['miss'] / s['speech'],
        fa=100 * s['fa'] / s['speech'],
        confusion=100 * s['confusion'] / s['speech'],
        speaker_error=100 * s['confusion'] / s['matched'],
        target_first=100 * sum(t) / len(t) if t else float('nan'),
        words=100 * sum(d.get('words_ok', 0) for d in scores) / max(1, sum(d.get('words', 0) for d in scores)),
        n_words=sum(d.get('words', 0) for d in scores),
        files=len(scores),
    )


if __name__ == '__main__':
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    root = args[0] if args else os.path.expanduser('~/Data/Enquêtes PFC')
    refs = load_references(root, lenient='--lenient' in sys.argv)
    total = 0.0
    for r in refs:
        excl = sum(e - s for s, e, c in r.segments if c is None)
        print(f'{r.name:12s} K={r.k} span={r.end - r.start:6.0f}s excluded={excl:5.0f}s target={r.target} '
              f'{ {c: round(d) for c, d in r.duration_of.items()} }')
        total += r.end - r.start
    print(f'{len(refs)} recordings, {total / 3600:.2f} h; by K:', collections.Counter(r.k for r in refs))
