#!/usr/bin/env python3
# -*- coding: utf-8 -*-
#
# Copyright (C) 2026 Julien Eychenne
#
# This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public
# License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any
# later version.
#
"""Train the part-of-speech tagger for spoken transcriptions (development tool; Python is not needed at run time).

    python -I tools/train_tagger.py --data ~/Data/tagger-spike/ud --out runs/validation \\
        --train rhap:train ps:train --eval rhap:dev rhap:test ps:dev ps:test

Fine-tunes a pretrained encoder (almanach/camembertv2-base) on the spoken French UD treebanks (Rhapsodie,
ParisStories) with three linear heads on the first subword of each token: UPOS, morphological features (the whole
FEATS string as one class) and lemma rule. Punctuation is removed and there is no sentence segmentation: the tokens
of a recording form one stream, cut into windows, as in the words of a transcribed recording.

Tokens are the surface tokens of the treebanks: a multiword token (du = de + le) is one token whose labels join those
of its parts with '+' (ADP+DET, de+le, _+Definite=Def|...). The rules that split the words of a transcription
(PronunciationDictionary::words() in phon/application/pronunciation.cpp) into these tokens are derived from the train
and dev parts of the treebanks: elided forms are split after the apostrophe (l'homme -> l' homme), enclitics before
the hyphen (est-ce -> est -ce), and forms that the treebanks analyse otherwise are listed as exceptions. The same
rules are implemented in C++ (Tagger::tokenize() in phon/application/tagger.cpp) from the lists stored in the model
file.

A lemma rule turns a form into its lemma: "<case><k>:<suffix>" lowercases the form (case L) or keeps it (case K),
removes its k last characters and appends the suffix. Rules seen fewer than --min-rule times in the training data are
replaced by the identity rule "K0:". The rules of the training forms are kept in a lexicon (class Lexicon), which gives
the lemma of the forms it knows; for the others, a fallback lexicon from a written treebank (UD_French-GSD, all
splits; --fallback), and only then the rule predicted by the model.

Writes to --out:
    model.pt        state dict and metadata (label inventories, lexicon, tokenisation rules, settings), read by
                    tools/convert_tagger.py and tools/tagger_reference.py
    results.json    accuracy per evaluation set (UPOS, features and lemma, per token, punctuation excluded)
    test/           test data for the C++ side (see --write-tests): roundtrip.tsv (sentence text and gold tokens of
                    the six treebank files), wordpiece.tsv (WordPiece ids from Hugging Face for every distinct token
                    and hard cases), and one .tsv per evaluation set with gold tokens and labels

Other French treebanks in the CoNLL-U format can be added with --treebank NAME=PREFIX: their files are
PREFIX-ud-train.conllu, PREFIX-ud-dev.conllu and PREFIX-ud-test.conllu (relative to --data), and NAME:train etc. can be
given to --train and --eval. Files that are not used may be missing.

With --rules-only, derives the tokenisation rules, runs the round-trip test in Python and writes the test files,
without training.
"""

import argparse
import collections
import json
import math
import os
import random
import re
import sys
import time

TREEBANKS = {"rhap": "rhapsodie/fr_rhapsodie", "ps": "parisstories/fr_parisstories"}
TREEBANK_NAMES = {"rhap": "UD_French-Rhapsodie", "ps": "UD_French-ParisStories"}

# Written treebank used only for the fallback lexicon of lemmas (--fallback): never for training, tokenisation rules or
# evaluation. Its classes whose lemma conventions or capitals differ from those of the spoken treebanks are left out:
# PROPN (sentence-initial and other capitals are lowercased: Y -> y), NUM (3 -> 3, not trois), X and SYM (foreign
# words, symbols); on the pairs found in both, the other classes agree on 98 to 100 % of the lemmas.
FALLBACK_TREEBANKS = {"gsd": "gsd/fr_gsd"}
FALLBACK_TREEBANK_NAMES = {"gsd": "UD_French-GSD"}
FALLBACK_EXCLUDED_UPOS = {"PROPN", "NUM", "X", "SYM"}

# Tokenisation rules that the train and dev parts of the treebanks do not attest but that follow the same pattern as
# forms they do: an elided conjunction, the enclitic pronouns and adverbs of French (the data has some of them after
# a verb: -il, -vous, -moi...; the others behave the same), and the demonstrative pronouns, kept whole like celui-là
# and ceux-là. Everything else is derived from the data (derive_rules()).
EXTRA_ELISIONS = ["presqu'", "quoiqu'"]
CLITICS = ["ce", "ci", "là", "y", "en", "je", "tu", "il", "ils", "elle", "elles", "on", "nous", "vous", "moi", "toi",
           "lui", "leur", "eux", "le", "la", "les"]
EXTRA_ENCLITICS = ["-" + c for c in CLITICS] + ["-t-" + c for c in ("il", "ils", "elle", "elles", "on", "en")]
EXTRA_EXCEPTIONS = {w: [w] for w in ("celui-ci", "celle-ci", "ceux-ci", "celles-ci", "celle-là", "celles-là")}


# ----------------------------------------------------------------------------------------------------------------------
# Text handling, mirroring the C++ code
# ----------------------------------------------------------------------------------------------------------------------

def phon_lower(s):
    """utf8_lower() of phon/application/pronunciation.cpp."""
    out = []
    for ch in s:
        c = ord(ch)
        if 0x41 <= c <= 0x5A:
            c += 0x20
        elif 0xC0 <= c <= 0xDE and c != 0xD7:
            c += 0x20
        elif 0x100 <= c <= 0x137 and c % 2 == 0:
            c += 1
        elif c == 0x130:
            c = 0x69
        elif 0x139 <= c <= 0x148 and c % 2 == 1:
            c += 1
        elif 0x14A <= c <= 0x177 and c % 2 == 0:
            c += 1
        elif c == 0x178:
            c = 0xFF
        elif 0x179 <= c <= 0x17E and c % 2 == 1:
            c += 1
        elif 0x391 <= c <= 0x3A9 and c != 0x3A2:
            c += 0x20
        elif 0x410 <= c <= 0x42F:
            c += 0x20
        elif 0x400 <= c <= 0x40F:
            c += 0x50
        out.append(chr(c))
    return "".join(out)


_TILDE_BASES = {0xE3: "a", 0xF5: "o", 0x1EBD: "e", 0x129: "i", 0x169: "u", 0x1EF9: "y"}


def canonical_symbol(s):
    """canonical_symbol() of phon/application/pronunciation.cpp."""
    out = []
    for ch in s:
        c = ord(ch)
        if c in _TILDE_BASES:
            out.append(_TILDE_BASES[c] + "̃")
        elif c in (0x2019, 0x2018, 0x02BC):
            out.append("'")
        elif ch == ":":
            out.append("ː")
        elif c in (0x0361, 0x035C):
            continue
        else:
            out.append(ch)
    return "".join(out)


_SEPARATORS = set(",;:!?\"()[]{}<>«»“”„…—–*\\")
_EDGES = "./-'"
_SPACES = " \t\n\r  "


def words(text):
    """PronunciationDictionary::words() of phon/application/pronunciation.cpp: punctuation separates words and is
    dropped; apostrophes, hyphens and slashes stay inside words."""
    v = list(text)
    for i, ch in enumerate(v):
        if ch in _SEPARATORS:
            v[i] = " "
    v = list(canonical_symbol("".join(v)))
    for i, ch in enumerate(v):
        if ch == ".":
            digits = 0 < i < len(v) - 1 and "0" <= v[i - 1] <= "9" and "0" <= v[i + 1] <= "9"
            if not digits:
                v[i] = " "
    out = []
    for item in re.split("[" + _SPACES + "]+", "".join(v)):
        a, b = 0, len(item)
        while a < b and item[a] in _EDGES:
            a += 1
        while b > a and item[b - 1] in _EDGES and item[b - 1] != "'":
            b -= 1
        if b > a:
            out.append(item[a:b])
    return out


def normalise_form(form):
    """Forms of the treebanks as the tagger sees them: typographic apostrophes become ASCII ones."""
    return form.replace("’", "'").replace("‘", "'").replace("ʼ", "'")


class Rules:
    """Word -> tokens (section 4 of PLAN-pos-tagger.md). Mirrors Tagger::tokenize() in phon/application/tagger.cpp."""

    def __init__(self, elisions, enclitics, exceptions):
        self.elisions = set(elisions)
        self.enclitics = set(enclitics)
        self.exceptions = dict(exceptions)

    def tokenize(self, word):
        lw = phon_lower(word)
        if lw in self.exceptions:
            out, i = [], 0
            for part in self.exceptions[lw]:
                out.append(word[i:i + len(part)])
                i += len(part)
            return out
        i = word.find("'")
        if 0 < i < len(word) - 1 and lw[:i + 1] in self.elisions:
            return [word[:i + 1]] + self.tokenize(word[i + 1:])
        for h in range(1, len(word) - 1):
            if word[h] == "-" and lw[h:] in self.enclitics:
                return self.tokenize(word[:h]) + [word[h:]]
        return [word]

    def to_json(self):
        return {"elisions": sorted(self.elisions), "enclitics": sorted(self.enclitics),
                "exceptions": {k: self.exceptions[k] for k in sorted(self.exceptions)}}

    @staticmethod
    def from_json(d):
        return Rules(d["elisions"], d["enclitics"], d["exceptions"])


# ----------------------------------------------------------------------------------------------------------------------
# Lemma rules
# ----------------------------------------------------------------------------------------------------------------------

IDENTITY_RULE = "K0:"


def lemma_rule(form, lemma):
    """The shortest rule that turns `form` into `lemma` (ties: lowercasing first)."""
    best = None
    for case, f in (("L", phon_lower(form)), ("K", form)):
        n = 0
        while n < min(len(f), len(lemma)) and f[n] == lemma[n]:
            n += 1
        cost = (len(f) - n) + (len(lemma) - n)
        if best is None or cost < best[0]:
            best = (cost, "%s%d:%s" % (case, len(f) - n, lemma[n:]))
    return best[1]


def apply_rule(rule, form):
    case, rest = rule[0], rule[1:]
    k, suffix = rest.split(":", 1)
    f = phon_lower(form) if case == "L" else form
    k = int(k)
    return (f[:len(f) - k] if k <= len(f) else "") + suffix


class Lexicon:
    """The lemma rules of the forms of the training data: (lowercased form, UPOS) -> [(rule, count), ...], most
    frequent first (ties: rule order). A token whose form and predicted UPOS are in the lexicon takes the lemma of its
    most frequent rule, the lemma head's scores breaking ties; other tokens look in the fallback lexicon (written
    French, see --fallback) the same way, then take the rule predicted by the head (lexicon_rule()). Keys
    are at the level of the tokens (du: ADP+DET -> L1:e+le), as the lemma head. Stored in the model file as lines
    "form<TAB>UPOS<TAB>rule<TAB>count[<TAB>rule<TAB>count...]" (Tagger::parse_lexicon() in
    phon/application/tagger.cpp)."""

    def __init__(self, entries=None):
        self.entries = entries or {}

    @staticmethod
    def build(tokens, excluded_upos=()):
        """Lexicon of `tokens`; tokens one of whose UPOS (joint labels: any part) is in `excluded_upos` are left out."""
        counts = collections.defaultdict(collections.Counter)
        for t in tokens:
            if excluded_upos and any(u in excluded_upos for u in t["upos"].split("+")):
                continue
            counts[(phon_lower(t["form"]), t["upos"])][lemma_rule(t["form"], t["lemma"])] += 1
        return Lexicon({k: sorted(c.items(), key=lambda x: (-x[1], x[0])) for k, c in counts.items()})

    def rule(self, form, upos, score=None):
        """The rule of (form, upos), or None if the lexicon does not have it. `score(rule)` gives the lemma head's
        score of a rule (None for a rule outside its inventory) to break ties between the most frequent rules."""
        cands = self.entries.get((phon_lower(form), upos))
        if not cands:
            return None
        best = cands[0]
        if score is not None:
            best_score = None
            for r, n in cands:
                if n < cands[0][1]:
                    break
                s = score(r)
                if s is not None and (best_score is None or s > best_score):
                    best, best_score = (r, n), s
        return best[0]

    def to_lines(self):
        return ["%s\t%s\t%s" % (f, u, "\t".join("%s\t%d" % rc for rc in self.entries[(f, u)]))
                for f, u in sorted(self.entries)]

    @staticmethod
    def from_lines(lines):
        entries = {}
        for line in lines:
            c = line.split("\t")
            entries[(c[0], c[1])] = [(c[i], int(c[i + 1])) for i in range(2, len(c) - 1, 2)]
        return Lexicon(entries)

    def __len__(self):
        return len(self.entries)


def lexicon_rule(lexicons, form, upos, score=None):
    """The rule of the first lexicon (not None) that has (form, upos), or None."""
    for lex in lexicons:
        if lex is not None:
            r = lex.rule(form, upos, score)
            if r is not None:
                return r
    return None


def fallback_lexicon(data, splits):
    """Fallback lexicon from the given splits of FALLBACK_TREEBANKS ("gsd:train"...), without the excluded classes."""
    return Lexicon.build((t for spec in splits for s in load_split(data, spec) for t in s["tokens"]),
                         FALLBACK_EXCLUDED_UPOS)


def fallback_source(splits, version):
    names = collections.OrderedDict()
    for spec in splits:
        tb, split = spec.split(":")
        names.setdefault(FALLBACK_TREEBANK_NAMES[tb], []).append(split)
    return "%s (%s), CC BY-SA 4.0; UPOS other than %s" % (
        ", ".join("%s %s" % (k, ", ".join(v)) for k, v in names.items()), version,
        ", ".join(sorted(FALLBACK_EXCLUDED_UPOS)))


def checkpoint_lexicon(meta, data, splits, none=False):
    """The lexicon of a checkpoint (meta["lexicon"]), or one built from the given splits of the treebanks (for
    checkpoints written before the lexicon existed: give their training splits). None with none=True."""
    if none:
        return None
    if splits:
        return Lexicon.build(t for spec in splits for s in load_split(os.path.expanduser(data), spec)
                             for t in s["tokens"])
    if "lexicon" in meta:
        return Lexicon.from_lines(meta["lexicon"])
    raise SystemExit("the checkpoint has no lexicon: give the splits it was trained on (--lexicon rhap:train ...) or "
                     "--no-lexicon")


FALLBACK_VERSION = "UD master, commit 7110d46 of 2026-11-10, downloaded 2026-12-09"


def checkpoint_fallback(meta, data, splits, version=FALLBACK_VERSION, none=False):
    """(fallback lexicon, its source) of a checkpoint, or built from the given splits of FALLBACK_TREEBANKS;
    (None, None) if there is none."""
    if none:
        return None, None
    if splits:
        return fallback_lexicon(data, splits), fallback_source(splits, version)
    if meta.get("fallback_lexicon"):
        return Lexicon.from_lines(meta["fallback_lexicon"]), meta["fallback_source"]
    return None, None


# ----------------------------------------------------------------------------------------------------------------------
# Treebanks
# ----------------------------------------------------------------------------------------------------------------------

def read_conllu(path):
    """Sentences of a CoNLL-U file: {doc, sent_id, text, tokens}, where tokens are the surface tokens without
    punctuation, each {form, upos, lemma, feats}; a multiword token joins the labels of its parts with '+'."""
    sentences = []
    sent = None

    def flush():
        nonlocal sent
        if sent and (sent["tokens"] or sent["text"]):
            sentences.append(sent)
        sent = None

    def new():
        return {"sent_id": "", "text": "", "tokens": [], "_mwt": None}

    with open(path, encoding="utf-8") as f:
        for line in f:
            line = line.rstrip("\n")
            if not line:
                flush()
                continue
            if sent is None:
                sent = new()
            if line.startswith("#"):
                if line.startswith("# sent_id"):
                    sent["sent_id"] = line.split("=", 1)[1].strip()
                elif line.startswith("# text ="):
                    sent["text"] = line.split("=", 1)[1].strip()
                continue
            c = line.split("\t")
            if "." in c[0]:
                continue
            if "-" in c[0]:
                a, b = (int(x) for x in c[0].split("-"))
                sent["_mwt"] = {"form": c[1], "last": b, "parts": []}
                continue
            word = {"form": c[1], "upos": c[3], "lemma": c[2], "feats": c[5]}
            m = sent["_mwt"]
            if m is not None:
                m["parts"].append(word)
                if int(c[0]) == m["last"]:
                    parts = [p for p in m["parts"] if p["upos"] != "PUNCT"]
                    if parts:
                        sent["tokens"].append({"form": normalise_form(m["form"]),
                                               "upos": "+".join(p["upos"] for p in parts),
                                               "lemma": "+".join(p["lemma"] for p in parts),
                                               "feats": "+".join(p["feats"] for p in parts)})
                    sent["_mwt"] = None
                continue
            if word["upos"] == "PUNCT":
                continue
            word["form"] = normalise_form(word["form"])
            sent["tokens"].append(word)
    flush()
    for s in sentences:
        s.pop("_mwt", None)
        s["doc"] = re.split(r"[-_](?=\d+$)", s["sent_id"])[0]
    return sentences


def split_path(data, spec):
    tb, split = spec.split(":")
    path = TREEBANKS.get(tb) or FALLBACK_TREEBANKS[tb]
    return os.path.join(os.path.expanduser(data), "%s-ud-%s.conllu" % (os.path.expanduser(path), split))


def load_split(data, spec):
    return read_conllu(split_path(data, spec))


def streams(sentences, prefix=""):
    """Token streams per recording, in file order: {doc: [token, ...]}."""
    docs = collections.OrderedDict()
    for s in sentences:
        docs.setdefault(prefix + s["doc"], []).extend(s["tokens"])
    return docs


# ----------------------------------------------------------------------------------------------------------------------
# Tokenisation rules from the treebanks
# ----------------------------------------------------------------------------------------------------------------------

def word_analyses(sentences):
    """For each word of the `# text` of a sentence (as words() splits it), the treebank's tokens. Sentences whose
    text does not spell the tokens are skipped."""
    out = collections.defaultdict(collections.Counter)
    for s in sentences:
        gold = [t["form"] for t in s["tokens"]]
        ws = words(s["text"])
        if "".join(gold) != "".join(ws):
            continue
        i = 0
        for w in ws:
            acc, spelled = [], ""
            while len(spelled) < len(w) and i < len(gold):
                spelled += gold[i]
                acc.append(gold[i])
                i += 1
            if spelled != w:
                break
            out[phon_lower(w)][tuple(phon_lower(x) for x in acc)] += 1
    return out


def derive_rules(sentences, log=print):
    analyses = word_analyses(sentences)
    elision_counts = collections.Counter()
    enclitic_hosts = collections.defaultdict(set)
    for w, counter in analyses.items():
        parts = counter.most_common(1)[0][0]
        for k, p in enumerate(parts[:-1]):
            if p.endswith("'") and not p.startswith("-"):
                elision_counts[p] += counter[parts]
        for k, p in enumerate(parts):
            if k > 0 and p.startswith("-"):
                enclitic_hosts[p].add(parts[k - 1])
    log("elided forms split in the data: %s" % dict(elision_counts.most_common()))
    log("hyphenated forms split in the data: %s" % {k: sorted(v) for k, v in enclitic_hosts.items()})

    # Elisions: forms ending in an apostrophe split off at least twice. Enclitics: hyphenated forms split off that
    # are clitic pronouns or adverbs; the others (grand -chose, là -même) are lexical and become exceptions.
    elisions = sorted(set(p for p, n in elision_counts.items() if n >= 2) | set(EXTRA_ELISIONS))
    clitic = re.compile(r"^-(t-)?(%s)$" % "|".join(CLITICS))
    enclitics = sorted(set(p for p in enclitic_hosts if clitic.match(p)) | set(EXTRA_ENCLITICS))

    rules = Rules(elisions, enclitics, {})
    exceptions = {}
    for w, counter in sorted(analyses.items()):
        majority = list(counter.most_common(1)[0][0])
        if counter.most_common(2)[-1][1] == counter.most_common(1)[0][1] and len(counter) > 1:
            continue     # a tie: keep the general rule
        if [phon_lower(x) for x in rules.tokenize(w)] == majority:
            continue
        # Only splits after an apostrophe or before a hyphen: anything else is a typing error in the text.
        cuts_ok = all(majority[k].endswith("'") or majority[k + 1].startswith("-") for k in range(len(majority) - 1))
        if cuts_ok:
            exceptions[w] = majority
    for w, parts in EXTRA_EXCEPTIONS.items():
        exceptions.setdefault(w, parts)
    rules.exceptions = exceptions
    log("elisions: %s" % elisions)
    log("enclitics: %s" % enclitics)
    log("exceptions: %s" % exceptions)
    return rules


def roundtrip(rules, sentences):
    """Sentences whose text, split into words and then into tokens, gives the treebank's tokens."""
    same, diffs = 0, []
    for s in sentences:
        gold = [t["form"] for t in s["tokens"]]
        got = [t for w in words(s["text"]) for t in rules.tokenize(w)]
        if got == gold:
            same += 1
        else:
            diffs.append((s["sent_id"], got, gold))
    return same, diffs


def show_diff(got, gold):
    import difflib
    sm = difflib.SequenceMatcher(a=got, b=gold, autojunk=False)
    parts = []
    for op, a1, a2, b1, b2 in sm.get_opcodes():
        if op != "equal":
            parts.append("%s -> %s" % (" ".join(got[a1:a2]) or "(nothing)", " ".join(gold[b1:b2]) or "(nothing)"))
    return "; ".join(parts)


# ----------------------------------------------------------------------------------------------------------------------
# Windows (same algorithm as Tagger in phon/application/tagger.cpp)
# ----------------------------------------------------------------------------------------------------------------------

def plan_windows(sublens, length, stride, max_subwords):
    """Windows [a, b) over a stream of tokens whose subword counts are `sublens`: `length` tokens every `stride`
    tokens; a window that has more than `max_subwords` subwords with [CLS] and [SEP] is cut in two, recursively."""
    n = len(sublens)
    out = []

    def add(a, b):
        if b - a > 1 and sum(sublens[a:b]) + 2 > max_subwords:
            m = (a + b) // 2
            add(a, m)
            add(m, b)
        else:
            out.append((a, b))

    start = 0
    while start < n:
        b = min(n, start + length)
        add(start, b)
        if b == n:
            break
        start += stride
    return out


def assign_windows(n, wins):
    """For each token, the window in which it is furthest from the edges (the first one on a tie)."""
    best = [(-1, -1)] * n
    for w, (a, b) in enumerate(wins):
        for i in range(a, b):
            d = min(i - a, b - 1 - i)
            if d > best[i][0]:
                best[i] = (d, w)
    return [w for _, w in best]


# ----------------------------------------------------------------------------------------------------------------------
# Model
# ----------------------------------------------------------------------------------------------------------------------

def make_model(encoder, n_upos, n_feats, n_lemma):
    import torch
    from torch import nn

    class TaggerModel(nn.Module):
        def __init__(self):
            super().__init__()
            self.encoder = encoder
            h = encoder.config.hidden_size
            self.drop = nn.Dropout(0.1)
            self.upos = nn.Linear(h, n_upos)
            self.feats = nn.Linear(h, n_feats)
            self.lemma = nn.Linear(h, n_lemma)

        def forward(self, input_ids, attention_mask, first):
            """Logits for the tokens whose first subword is at `first` (a [batch, tokens] index, -1 for none)."""
            h = self.encoder(input_ids=input_ids, attention_mask=attention_mask).last_hidden_state
            idx = first.clamp(min=0).unsqueeze(-1).expand(-1, -1, h.shape[-1])
            h = self.drop(torch.gather(h, 1, idx))
            return self.upos(h), self.feats(h), self.lemma(h)

    return TaggerModel()


class SubwordCache:
    def __init__(self, tokenizer, max_subwords):
        self.tok = tokenizer
        self.cache = {}
        self.max_subwords = max_subwords

    def __call__(self, form):
        ids = self.cache.get(form)
        if ids is None:
            ids = self.tok(form, add_special_tokens=False)["input_ids"] or [self.tok.unk_token_id]
            ids = ids[:self.max_subwords - 2]
            self.cache[form] = ids
        return ids


def make_batch(subwords, windows_tokens, cls_id, sep_id, pad_id, max_subwords):
    """windows_tokens: list of lists of forms. Returns input_ids, attention_mask, first ([batch, max tokens])."""
    import torch
    seqs, firsts = [], []
    for forms in windows_tokens:
        ids, first = [cls_id], []
        for f in forms:
            sw = subwords(f)
            if len(ids) + len(sw) + 1 > max_subwords:     # only in training windows (evaluation windows are cut)
                first.append(-1)
                continue
            first.append(len(ids))
            ids.extend(sw)
        ids.append(sep_id)
        seqs.append(ids)
        firsts.append(first)
    T = max(len(s) for s in seqs)
    N = max(len(f) for f in firsts)
    input_ids = torch.full((len(seqs), T), pad_id, dtype=torch.long)
    mask = torch.zeros((len(seqs), T), dtype=torch.long)
    first = torch.full((len(seqs), N), -1, dtype=torch.long)
    for i, (s, f) in enumerate(zip(seqs, firsts)):
        input_ids[i, :len(s)] = torch.tensor(s)
        mask[i, :len(s)] = 1
        first[i, :len(f)] = torch.tensor(f, dtype=torch.long)
    return input_ids, mask, first


class Labels:
    def __init__(self, upos, feats, rules):
        self.upos, self.feats, self.rules = upos, feats, rules
        self.upos_ix = {x: i for i, x in enumerate(upos)}
        self.feats_ix = {x: i for i, x in enumerate(feats)}
        self.rule_ix = {x: i for i, x in enumerate(rules)}

    def targets(self, tok):
        return (self.upos_ix.get(tok["upos"], -100), self.feats_ix.get(tok["feats"], -100),
                self.rule_ix.get(lemma_rule(tok["form"], tok["lemma"]), self.rule_ix[IDENTITY_RULE]))


def build_labels(docs, min_rule):
    upos, feats, rules = collections.Counter(), collections.Counter(), collections.Counter()
    for toks in docs.values():
        for t in toks:
            upos[t["upos"]] += 1
            feats[t["feats"]] += 1
            rules[lemma_rule(t["form"], t["lemma"])] += 1
    kept = [r for r, n in rules.most_common() if n >= min_rule]
    if IDENTITY_RULE not in kept:
        kept.append(IDENTITY_RULE)
    labels = Labels([u for u, _ in upos.most_common()], [f for f, _ in feats.most_common()], kept)
    # Applying the gold rule to the gold form must give the gold lemma whenever the rule was kept.
    for toks in docs.values():
        for t in toks:
            r = lemma_rule(t["form"], t["lemma"])
            if r in labels.rule_ix:
                assert apply_rule(r, t["form"]) == t["lemma"], (t, r)
    return labels, sum(n for r, n in rules.items() if r not in labels.rule_ix)


def predict(model, subwords, labels, docs, args, ids, logits_out=None, lexicon=None, fallback=None):
    """Labels for every token of `docs`: {doc: [(upos, feats, lemma), ...]}. With logits_out (a dict), also stores
    the logits of each token there. With a lexicon (and a fallback lexicon), the lemma of a token in it comes from the
    lexicon."""
    import torch
    model.eval()
    out = {}
    with torch.no_grad():
        for name, toks in docs.items():
            forms = [t["form"] for t in toks]
            sublens = [len(subwords(f)) for f in forms]
            wins = plan_windows(sublens, args.eval_length, args.eval_stride, args.max_subwords)
            owner = assign_windows(len(forms), wins)
            res = [None] * len(forms)
            lg = [None] * len(forms) if logits_out is not None else None
            for s in range(0, len(wins), args.batch * 2):
                chunk = wins[s:s + args.batch * 2]
                input_ids, mask, first = make_batch(subwords, [forms[a:b] for a, b in chunk], *ids,
                                                    args.max_subwords)
                u, f, l = model(input_ids, mask, first)
                for k, (a, b) in enumerate(chunk):
                    for i in range(a, b):
                        if owner[i] != s + k:
                            continue
                        j = i - a
                        r = labels.rules[int(l[k, j].argmax())]
                        pu = labels.upos[int(u[k, j].argmax())]
                        if lexicon is not None or fallback is not None:
                            scores = l[k, j]
                            r = lexicon_rule((lexicon, fallback), forms[i], pu,
                                             lambda x: (float(scores[labels.rule_ix[x]])
                                                        if x in labels.rule_ix else None)) or r
                        res[i] = (pu, labels.feats[int(f[k, j].argmax())], apply_rule(r, forms[i]))
                        if lg is not None:
                            lg[i] = (u[k, j].tolist(), f[k, j].tolist(), l[k, j].tolist())
            out[name] = res
            if logits_out is not None:
                logits_out[name] = lg
    model.train()
    return out


def score(docs, pred):
    n = upos = feats = lemma = 0
    syn_n = syn_ok = 0
    confusion = collections.Counter()
    for name, toks in docs.items():
        for t, (pu, pf, pl) in zip(toks, pred[name]):
            n += 1
            upos += pu == t["upos"]
            feats += pf == t["feats"]
            lemma += pl == t["lemma"]
            if pu != t["upos"]:
                confusion[(t["upos"], pu)] += 1
            g, p = t["upos"].split("+"), pu.split("+")
            syn_n += len(g)
            if len(g) == len(p):
                syn_ok += sum(a == b for a, b in zip(g, p))
    pct = lambda x, d: round(100.0 * x / max(1, d), 3)
    return {"tokens": n, "upos": pct(upos, n), "feats": pct(feats, n), "lemma": pct(lemma, n),
            "upos_syntactic_words": pct(syn_ok, syn_n),
            "upos_confusions": [["%s>%s" % k, v] for k, v in confusion.most_common(15)]}


# ----------------------------------------------------------------------------------------------------------------------
# Test files for the C++ side
# ----------------------------------------------------------------------------------------------------------------------

HARD_CASES = [
    "anticonstitutionnellement", "intergouvernementalisation", "abcdefghijklmnopq", "abcdefghijklmnop",
    "l’homme", "aujourd’hui", "qu’il", "l'homme", "jusqu'à", "c'est-à-dire", "it's", "we'll",
    "L'Homme", "QU'IL", "été", "Ça", "garçon", "œuvre", "Œdipe", "naïf", "Noël", "été", "1789", "3,14",
    "12.5", "2e", "XVIIe", "😀", "👍🏽", "❤️", "™", "a b", "a b", "x​z", "­tiret", "€", "$100",
    "...", "?!", "«", "»", "—", "a/b", "#tag", "@nom", "日本語", "Ελληνικά", "русский", "عربى", "\U0001F600abc",
    "a~", "c'e~", "--", "-ce", "-t-il", "'", "''", "x" * 40, "é" * 20, "ab́", " ", "Ǆ", "ﬁ",
]


def write_tests(out, tokenizer, all_sentences, eval_sets):
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, "roundtrip.tsv"), "w", encoding="utf-8") as f:
        for s in all_sentences:
            if "\t" in s["text"] or any(" " in t["form"] or "\t" in t["form"] for t in s["tokens"]):
                raise SystemExit("unexpected space or tab in %s" % s["sent_id"])
            f.write("%s\t%s\t%s\n" % (s["sent_id"], s["text"], " ".join(t["form"] for t in s["tokens"])))
    forms = sorted({t["form"] for s in all_sentences for t in s["tokens"]})
    with open(os.path.join(out, "wordpiece.tsv"), "w", encoding="utf-8") as f:
        for form in forms + HARD_CASES:
            ids = tokenizer(form, add_special_tokens=False)["input_ids"]
            f.write("%s\t%s\n" % (form.encode("unicode_escape").decode("ascii"), " ".join(map(str, ids))))
    for name, sentences in eval_sets.items():
        with open(os.path.join(out, name + ".tsv"), "w", encoding="utf-8") as f:
            f.write("# doc\tsent_id\ttext / form\tupos\tlemma\tfeats\n")
            for s in sentences:
                f.write("S\t%s\t%s\t%s\n" % (s["doc"], s["sent_id"], s["text"]))
                for t in s["tokens"]:
                    f.write("T\t%s\t%s\t%s\t%s\n" % (t["form"], t["upos"], t["lemma"], t["feats"]))


# ----------------------------------------------------------------------------------------------------------------------

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--data", required=True,
                    help="folder with rhapsodie/, parisstories/ and, for --fallback, gsd/ (UD CoNLL-U files)")
    ap.add_argument("--out", required=True)
    ap.add_argument("--treebank", action="append", default=[], metavar="NAME=PREFIX",
                    help="another treebank: PREFIX-ud-train.conllu, -dev and -test, relative to --data")
    ap.add_argument("--train", nargs="+", default=["rhap:train", "ps:train"])
    ap.add_argument("--eval", nargs="*", default=["rhap:dev", "rhap:test", "ps:dev", "ps:test"])
    ap.add_argument("--model", default="almanach/camembertv2-base")
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--epochs", type=int, default=8)
    ap.add_argument("--batch", type=int, default=8)
    ap.add_argument("--length", type=int, default=80, help="training windows, in tokens")
    ap.add_argument("--eval-length", type=int, default=96)
    ap.add_argument("--eval-stride", type=int, default=64)
    ap.add_argument("--max-subwords", type=int, default=256)
    ap.add_argument("--lr", type=float, default=5e-5)
    ap.add_argument("--head-lr", type=float, default=1e-3)
    ap.add_argument("--min-rule", type=int, default=2)
    ap.add_argument("--threads", type=int, default=8)
    ap.add_argument("--ud-version", default="UD master, downloaded 2026-12-09")
    ap.add_argument("--fallback", nargs="*", default=["gsd:train", "gsd:dev", "gsd:test"],
                    help="splits of the written treebank for the fallback lexicon of lemmas (none: no fallback)")
    ap.add_argument("--fallback-version", default=FALLBACK_VERSION)
    ap.add_argument("--rules-only", action="store_true")
    ap.add_argument("--write-tests", action="store_true", help="write the test files to OUT/test")
    ap.add_argument("--limit", type=int, default=0, help="keep only this many training windows (smoke test)")
    args = ap.parse_args()

    os.makedirs(args.out, exist_ok=True)
    data = os.path.expanduser(args.data)
    logf = open(os.path.join(args.out, "log.txt"), "a", encoding="utf-8")

    def log(*a):
        msg = " ".join(str(x) for x in a)
        print(msg, flush=True)
        logf.write(msg + "\n")
        logf.flush()

    log("=== %s %s" % (time.strftime("%Y-%m-%d %H:%M:%S"), " ".join(sys.argv[1:])))
    for item in args.treebank:
        name, sep, prefix = item.partition("=")
        if not sep or not re.match(r"^\w+$", name) or name in TREEBANKS or name in FALLBACK_TREEBANKS:
            raise SystemExit("--treebank %s: expected NAME=PREFIX, with a new name" % item)
        TREEBANKS[name] = prefix
        TREEBANK_NAMES[name] = os.path.basename(prefix)
    all_specs = ["%s:%s" % (tb, sp) for tb in TREEBANKS for sp in ("train", "dev", "test")]
    missing = [spec for spec in all_specs if not os.path.exists(split_path(data, spec))]
    for spec in args.train + args.eval:
        if spec not in all_specs:
            raise SystemExit("unknown treebank or split: %s" % spec)
        if spec in missing:
            raise SystemExit("file not found: %s" % split_path(data, spec))
    if missing:
        log("files not found, left out: %s" % ", ".join(missing))
    all_specs = [spec for spec in all_specs if spec not in missing]
    loaded = {spec: load_split(data, spec) for spec in all_specs}

    # Tokenisation rules: from train and dev (never from the test sets); round trip on all six files.
    rules = derive_rules([s for spec in all_specs if not spec.endswith(":test") for s in loaded[spec]], log)
    total, same = 0, 0
    diffs = []
    for spec in all_specs:
        ok, d = roundtrip(rules, loaded[spec])
        total += len(loaded[spec])
        same += ok
        diffs += [(spec,) + x for x in d]
        log("round trip %-10s %d / %d sentences identical" % (spec, ok, len(loaded[spec])))
    log("round trip: %d / %d sentences identical (%.2f%%)" % (same, total, 100.0 * same / total))
    for spec, sid, got, gold in diffs:
        log("  %s %s: %s" % (spec, sid, show_diff(got, gold)))

    from transformers import AutoTokenizer
    tokenizer = AutoTokenizer.from_pretrained(args.model)
    eval_sets = {spec.replace(":", "_"): loaded[spec] for spec in args.eval}
    if args.write_tests or args.rules_only:
        write_tests(os.path.join(args.out, "test"), tokenizer, [s for spec in all_specs for s in loaded[spec]],
                    eval_sets)
        with open(os.path.join(args.out, "test", "rules.json"), "w", encoding="utf-8") as f:
            json.dump(rules.to_json(), f, ensure_ascii=False, indent=1)
    if args.rules_only:
        return

    import torch
    from torch import nn
    from transformers import AutoModel

    torch.set_num_threads(args.threads)
    torch.manual_seed(args.seed)
    random.seed(args.seed)

    train = collections.OrderedDict()
    for spec in args.train:
        train.update(streams(loaded[spec], spec.split(":")[0] + ":"))
    evals = {name: streams(sents) for name, sents in eval_sets.items()}
    labels, dropped = build_labels(train, args.min_rule)
    lexicon = Lexicon.build(t for toks in train.values() for t in toks)
    fallback = fallback_lexicon(data, args.fallback) if args.fallback else None
    n_train = sum(len(t) for t in train.values())
    log("train: %d recordings, %d tokens; %d UPOS labels, %d feature labels, %d lemma rules (%d tokens with a rare "
        "rule mapped to the identity)" % (len(train), n_train, len(labels.upos), len(labels.feats), len(labels.rules),
                                          dropped))
    log("lexicon: %d (form, UPOS) pairs; fallback lexicon: %s" % (len(lexicon), len(fallback) if fallback else "none"))
    log("eval: " + ", ".join("%s %d" % (k, sum(len(t) for t in v.values())) for k, v in evals.items()))

    encoder = AutoModel.from_pretrained(args.model, add_pooling_layer=False)
    model = make_model(encoder, len(labels.upos), len(labels.feats), len(labels.rules))
    model.train()
    subwords = SubwordCache(tokenizer, args.max_subwords)
    ids = (tokenizer.cls_token_id, tokenizer.sep_token_id, tokenizer.pad_token_id)

    enc_params = list(model.encoder.parameters())
    enc_ids = {id(p) for p in enc_params}
    head_params = [p for p in model.parameters() if id(p) not in enc_ids]
    opt = torch.optim.AdamW([{"params": enc_params, "lr": args.lr}, {"params": head_params, "lr": args.head_lr}],
                            weight_decay=0.01)
    rng = random.Random(args.seed)

    def train_windows():
        out = []
        for name in train:
            toks = train[name]
            start = -rng.randrange(args.length)
            while start < len(toks):
                a, b = max(0, start), min(len(toks), start + args.length)
                if b > a:
                    out.append(toks[a:b])
                start += args.length
        return out

    n_windows = sum(math.ceil(len(t) / args.length) + 1 for t in train.values())
    steps_per_epoch = math.ceil((args.limit or n_windows) / args.batch)
    total = steps_per_epoch * args.epochs
    warmup = max(1, total // 10)
    sched = torch.optim.lr_scheduler.LambdaLR(
        opt, lambda s: (s + 1) / warmup if s < warmup else max(0.0, (total - s) / max(1, total - warmup)))
    ce = nn.CrossEntropyLoss(ignore_index=-100)

    step, t0 = 0, time.time()
    for epoch in range(args.epochs):
        wins = train_windows()
        rng.shuffle(wins)
        if args.limit:
            wins = wins[:args.limit]
        running = 0.0
        for s in range(0, len(wins), args.batch):
            chunk = wins[s:s + args.batch]
            input_ids, mask, first = make_batch(subwords, [[t["form"] for t in w] for w in chunk], *ids,
                                                args.max_subwords)
            tgt = torch.full((3,) + first.shape, -100, dtype=torch.long)
            for i, w in enumerate(chunk):
                for j, t in enumerate(w):
                    if first[i, j] >= 0:
                        tgt[:, i, j] = torch.tensor(labels.targets(t))
            outs = model(input_ids, mask, first)
            loss = sum(ce(o.reshape(-1, o.shape[-1]), tgt[k].reshape(-1)) for k, o in enumerate(outs))
            loss.backward()
            nn.utils.clip_grad_norm_(model.parameters(), 1.0)
            opt.step()
            sched.step()
            opt.zero_grad()
            running += loss.item()
            step += 1
            if step % 10 == 0:
                log("epoch %d step %d/%d loss %.4f %.2f s/step" % (epoch + 1, step, total,
                                                                    running / (s // args.batch + 1),
                                                                    (time.time() - t0) / step))
        if (epoch + 1) % 2 == 0 and epoch + 1 < args.epochs and not args.limit and "rhap_dev" in evals:
            r = score(evals["rhap_dev"], predict(model, subwords, labels, evals["rhap_dev"], args, ids,
                                                 lexicon=lexicon, fallback=fallback))
            log("epoch %d rhap_dev upos %.3f feats %.3f lemma %.3f" % (epoch + 1, r["upos"], r["feats"], r["lemma"]))

    results = {"args": vars(args), "train_seconds": round(time.time() - t0), "train_tokens": n_train}
    for name, docs in evals.items():
        r = score(docs, predict(model, subwords, labels, docs, args, ids, lexicon=lexicon, fallback=fallback))
        results[name] = r
        log(name, json.dumps(r, ensure_ascii=False))
    with open(os.path.join(args.out, "results.json"), "w", encoding="utf-8") as f:
        json.dump(results, f, indent=1, ensure_ascii=False)

    meta = {
        "encoder": args.model,
        "encoder_url": "https://huggingface.co/" + args.model,
        "language": "fr",
        "training_data": "%s (%s)" % (", ".join(sorted({TREEBANK_NAMES[s.split(':')[0]] + " " + s.split(':')[1]
                                                         for s in args.train})), args.ud_version),
        "upos": labels.upos, "feats": labels.feats, "lemma_rules": labels.rules, "lexicon": lexicon.to_lines(),
        "fallback_lexicon": fallback.to_lines() if fallback else None,
        "fallback_source": fallback_source(args.fallback, args.fallback_version) if fallback else None,
        "tokenizer_rules": rules.to_json(),
        "window_length": args.eval_length, "window_stride": args.eval_stride, "max_subwords": args.max_subwords,
        "results": {k: {m: v[m] for m in ("upos", "feats", "lemma")} for k, v in results.items() if k in evals},
    }
    torch.save({"state_dict": model.state_dict(), "meta": meta}, os.path.join(args.out, "model.pt"))
    log("saved %s" % os.path.join(args.out, "model.pt"))


if __name__ == "__main__":
    main()
