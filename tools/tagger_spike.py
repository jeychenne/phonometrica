#!/usr/bin/env python3
"""Feasibility spike for a spoken-language tagger: does word timing (pauses, word duration) help?

Fine-tunes a pretrained encoder on the spoken French UD treebanks (Rhapsodie, ParisStories) with punctuation removed
and no sentence segmentation: the input is a stream of words cut into windows, as in an aligned transcription. Three
labels per word: UPOS, end of sentence (last word of a UD sentence), and disfluency (filled pause / inside a
reparandum, both read off the dependency relations). Two conditions share everything but the input:

    text    word forms only
    timing  word forms + pause before, pause after and duration per character, each bucketed and embedded, added to
            the input embedding of the word's first subword (embeddings start at zero, so training starts from the
            text-only model)

Timing comes from WordAlignmentBegin/End in MISC (milliseconds); words without it fall in an "unknown" bucket.

Usage:
    python tagger_spike.py --data ~/Data/tagger-spike/ud --out runs/text-s1 --condition text --seed 1
"""

import argparse
import json
import math
import os
import random
import re
import time

import torch
from torch import nn

UPOS = ["ADJ", "ADP", "ADV", "AUX", "CCONJ", "DET", "INTJ", "NOUN", "NUM", "PART", "PRON", "PROPN", "SCONJ", "SYM",
        "VERB", "X"]
DISF = ["O", "FIL", "REP"]
PAUSE_EDGES = [0, 20, 100, 200, 400, 800]        # ms; bucket 0 = unknown, 1 = overlap (< 0), 2 = none (< 20) ...
RATE_EDGES = [30, 50, 70, 100, 150, 250]         # ms per character; bucket 0 = unknown
N_PAUSE = len(PAUSE_EDGES) + 2
N_RATE = len(RATE_EDGES) + 2


def bucket(value, edges, first):
	"""Index of `value` among `edges`, starting at `first`; 0 is reserved for unknown values."""
	if value is None:
		return 0
	i = first
	for e in edges:
		if value < e:
			return i
		i += 1
	return i


def misc_dict(field):
	return dict(kv.split("=", 1) for kv in field.split("|") if "=" in kv)


def alignment(misc):
	b, e = misc.get("WordAlignmentBegin"), misc.get("WordAlignmentEnd")
	if b is None or e is None:
		return None
	return int(b), int(e)


def read_conllu(path):
	"""Return documents: {doc id: list of words}, words in file order, punctuation removed."""
	docs = {}
	sent = []
	sent_id = speaker = None
	ranges = {}

	def flush():
		nonlocal sent, ranges
		if not sent:
			return
		doc = re.split(r"[-_](?=\d+$)", sent_id)[0]
		heads = {t["id"]: t["head"] for t in sent}
		rels = {t["id"]: t["deprel"] for t in sent}
		words = []
		for t in sent:
			# Inside a reparandum: the word or one of its ancestors is attached with that relation.
			node, rep, guard = t["id"], False, 0
			while node and guard < 200:
				if rels.get(node, "").startswith("reparandum"):
					rep = True
					break
				node = heads.get(node, 0)
				guard += 1
			if t["upos"] == "PUNCT":
				continue
			disf = "FIL" if t["deprel"] == "discourse:filler" else ("REP" if rep else "O")
			words.append({"form": t["form"], "upos": t["upos"], "disf": disf, "eos": 0, "begin": t["begin"],
			              "end": t["end"], "rate": t["rate"], "speaker": speaker})
		if words:
			words[-1]["eos"] = 1
			docs.setdefault(doc, []).extend(words)
		sent, ranges = [], {}

	with open(path, encoding="utf-8") as f:
		for line in f:
			line = line.rstrip("\n")
			if not line:
				flush()
			elif line.startswith("# sent_id"):
				sent_id = line.split("=", 1)[1].strip()
				speaker = None
			elif line.startswith("# speaker_id") or (line.startswith("# speaker =") and speaker is None):
				speaker = line.split("=", 1)[1].strip()
			elif line[0].isdigit():
				c = line.split("\t")
				if "." in c[0]:
					continue
				if "-" in c[0]:
					a, b = c[0].split("-")
					al = alignment(misc_dict(c[9]))
					for i in range(int(a), int(b) + 1):
						ranges[i] = (al, len(c[1]), int(a), int(b))
					continue
				i = int(c[0])
				al = alignment(misc_dict(c[9]))
				begin = end = rate = None
				if al:
					begin, end = al
					rate = (end - begin) / max(1, len(c[1]))
				elif i in ranges and ranges[i][0]:
					# Part of a contraction (du = de + le): the parts share the time span of the whole.
					(rb, re_), nchar, a, b = ranges[i]
					begin = rb if i == a else re_
					end = re_ if i == b else rb
					if a == b:
						begin, end = rb, re_
					rate = (re_ - rb) / max(1, nchar)
				upos = c[3] if c[3] in UPOS or c[3] == "PUNCT" else "X"
				sent.append({"id": i, "form": c[1], "upos": upos, "head": int(c[6]) if c[6].isdigit() else 0,
				             "deprel": c[7], "begin": begin, "end": end, "rate": rate})
	flush()

	for words in docs.values():
		for k, w in enumerate(words):
			prev = words[k - 1] if k > 0 else None
			gap = None
			if prev and w["begin"] is not None and prev["end"] is not None:
				gap = w["begin"] - prev["end"]
			w["pause_before"] = 0 if gap is None else (1 if gap < 0 else bucket(gap, PAUSE_EDGES[1:], 2))
			w["turn"] = int(prev is not None and prev["speaker"] != w["speaker"])
			w["rate_bucket"] = bucket(w["rate"], RATE_EDGES, 1)
		for k, w in enumerate(words):
			w["pause_after"] = words[k + 1]["pause_before"] if k + 1 < len(words) else 0
	return docs


def windows(docs, length, stride, offset_rng=None):
	"""Cut each document into windows of `length` words. Returns (words, first scored index, end scored index)."""
	out = []
	margin = (length - stride) // 2
	for name in sorted(docs):
		words = docs[name]
		start = -offset_rng.randrange(stride) if offset_rng else 0
		while start < len(words):
			a, b = max(0, start), min(len(words), start + length)
			if b > a:
				lo = 0 if a == 0 else margin
				hi = (b - a) if b == len(words) else (b - a) - margin
				if stride == length:
					lo, hi = 0, b - a
				if hi > lo:
					out.append((words[a:b], lo, hi))
			if b == len(words):
				break
			start += stride
	return out


class Tagger(nn.Module):
	def __init__(self, encoder, timing):
		super().__init__()
		self.encoder = encoder
		h = encoder.config.hidden_size
		self.timing = timing
		self.turn = nn.Embedding(2, h, padding_idx=0)
		self.pause_before = nn.Embedding(N_PAUSE, h, padding_idx=0)
		self.pause_after = nn.Embedding(N_PAUSE, h, padding_idx=0)
		self.rate = nn.Embedding(N_RATE, h, padding_idx=0)
		for e in (self.turn, self.pause_before, self.pause_after, self.rate):
			nn.init.zeros_(e.weight)
		self.drop = nn.Dropout(0.1)
		self.upos = nn.Linear(h, len(UPOS))
		self.eos = nn.Linear(h, 2)
		self.disf = nn.Linear(h, len(DISF))

	def forward(self, batch, use_timing=True):
		x = self.encoder.get_input_embeddings()(batch["input_ids"])
		x = x + self.turn(batch["turn"])
		if self.timing and use_timing:
			x = x + self.pause_before(batch["pause_before"]) + self.pause_after(batch["pause_after"])
			x = x + self.rate(batch["rate"])
		h = self.encoder(inputs_embeds=x, attention_mask=batch["attention_mask"]).last_hidden_state
		h = self.drop(h)
		return self.upos(h), self.eos(h), self.disf(h)


def encode(tokenizer, batch_windows, max_length):
	"""Tokenise windows; features and labels sit on the first subword of each word, -100 / 0 elsewhere."""
	enc = tokenizer([[w["form"] for w in ws] for ws, _, _ in batch_windows], is_split_into_words=True,
	                truncation=True, max_length=max_length, padding=True, return_tensors="pt")
	n, t = enc["input_ids"].shape
	feats = {k: torch.zeros((n, t), dtype=torch.long) for k in ("turn", "pause_before", "pause_after", "rate")}
	labels = {k: torch.full((n, t), -100, dtype=torch.long) for k in ("upos", "eos", "disf")}
	scored = torch.zeros((n, t), dtype=torch.bool)
	lost = 0
	for i, (ws, lo, hi) in enumerate(batch_windows):
		seen = set()
		for j, wid in enumerate(enc.word_ids(i)):
			if wid is None or wid in seen:
				continue
			seen.add(wid)
			w = ws[wid]
			feats["turn"][i, j] = w["turn"]
			feats["pause_before"][i, j] = w["pause_before"]
			feats["pause_after"][i, j] = w["pause_after"]
			feats["rate"][i, j] = w["rate_bucket"]
			labels["upos"][i, j] = UPOS.index(w["upos"])
			labels["eos"][i, j] = w["eos"]
			labels["disf"][i, j] = DISF.index(w["disf"])
			scored[i, j] = lo <= wid < hi
		lost += sum(1 for k in range(lo, hi) if k not in seen)
	batch = {"input_ids": enc["input_ids"], "attention_mask": enc["attention_mask"], **feats}
	return batch, labels, scored, lost


def prf(tp, fp, fn):
	p = tp / (tp + fp) if tp + fp else 0.0
	r = tp / (tp + fn) if tp + fn else 0.0
	f = 2 * p * r / (p + r) if p + r else 0.0
	return {"p": round(100 * p, 2), "r": round(100 * r, 2), "f": round(100 * f, 2)}


@torch.no_grad()
def evaluate(model, tokenizer, docs, args, use_timing=True):
	model.eval()
	wins = windows(docs, args.eval_length, args.eval_stride)
	gold = {k: [] for k in ("upos", "eos", "disf")}
	pred = {k: [] for k in ("upos", "eos", "disf")}
	lost = 0
	for s in range(0, len(wins), args.batch * 2):
		batch, labels, scored, l = encode(tokenizer, wins[s:s + args.batch * 2], args.max_length)
		lost += l
		outs = model(batch, use_timing)
		for k, o in zip(("upos", "eos", "disf"), outs):
			pred[k] += o.argmax(-1)[scored].tolist()
			gold[k] += labels[k][scored].tolist()
	n = len(gold["upos"])
	res = {"words": n, "lost": lost,
	       "upos": round(100 * sum(g == p for g, p in zip(gold["upos"], pred["upos"])) / max(1, n + lost), 3)}
	per = {}
	for u in ("INTJ", "ADV", "CCONJ", "SCONJ", "PRON", "DET", "ADP", "AUX", "VERB", "NOUN", "ADJ"):
		i = UPOS.index(u)
		per[u] = prf(sum(g == i and p == i for g, p in zip(gold["upos"], pred["upos"])),
		             sum(g != i and p == i for g, p in zip(gold["upos"], pred["upos"])),
		             sum(g == i and p != i for g, p in zip(gold["upos"], pred["upos"])))["f"]
	res["upos_f"] = per
	g, p = gold["eos"], pred["eos"]
	res["eos"] = prf(sum(a == 1 and b == 1 for a, b in zip(g, p)), sum(a == 0 and b == 1 for a, b in zip(g, p)),
	                 sum(a == 1 and b == 0 for a, b in zip(g, p)))
	for name in ("FIL", "REP"):
		i = DISF.index(name)
		g, p = gold["disf"], pred["disf"]
		res[name] = prf(sum(a == i and b == i for a, b in zip(g, p)), sum(a != i and b == i for a, b in zip(g, p)),
		                sum(a == i and b != i for a, b in zip(g, p)))
	res["_pred"] = pred
	res["_gold"] = gold
	model.train()
	return res


def main():
	ap = argparse.ArgumentParser()
	ap.add_argument("--data", required=True)
	ap.add_argument("--out", required=True)
	ap.add_argument("--condition", choices=["text", "timing"], required=True)
	ap.add_argument("--model", default="almanach/camembertv2-base")
	ap.add_argument("--seed", type=int, default=1)
	ap.add_argument("--epochs", type=int, default=8)
	ap.add_argument("--batch", type=int, default=8)
	ap.add_argument("--length", type=int, default=80)
	ap.add_argument("--eval-length", type=int, default=96)
	ap.add_argument("--eval-stride", type=int, default=64)
	ap.add_argument("--max-length", type=int, default=256)
	ap.add_argument("--lr", type=float, default=5e-5)
	ap.add_argument("--head-lr", type=float, default=1e-3)
	ap.add_argument("--threads", type=int, default=8)
	ap.add_argument("--limit", type=int, default=0, help="keep only this many training windows (smoke test)")
	args = ap.parse_args()

	from transformers import AutoModel, AutoTokenizer

	torch.set_num_threads(args.threads)
	torch.manual_seed(args.seed)
	random.seed(args.seed)
	os.makedirs(args.out, exist_ok=True)
	data = os.path.expanduser(args.data)

	def load(tb, split):
		sub = {"rhap": "rhapsodie/fr_rhapsodie", "ps": "parisstories/fr_parisstories"}[tb]
		return read_conllu(os.path.join(data, f"{sub}-ud-{split}.conllu"))

	train = {}
	for tb in ("rhap", "ps"):
		for name, words in load(tb, "train").items():
			train[tb + ":" + name] = words
	evals = {f"{tb}_{split}": load(tb, split) for tb in ("rhap", "ps") for split in ("dev", "test")}
	n_train = sum(len(w) for w in train.values())
	print(f"train: {len(train)} docs, {n_train} words; eval: "
	      + ", ".join(f"{k} {sum(len(w) for w in v.values())}" for k, v in evals.items()), flush=True)

	tokenizer = AutoTokenizer.from_pretrained(args.model)
	model = Tagger(AutoModel.from_pretrained(args.model), args.condition == "timing")
	model.train()

	enc_params = list(model.encoder.parameters())
	enc_ids = {id(p) for p in enc_params}
	new_params = [p for p in model.parameters() if id(p) not in enc_ids]
	opt = torch.optim.AdamW([{"params": enc_params, "lr": args.lr}, {"params": new_params, "lr": args.head_lr}],
	                        weight_decay=0.01)
	rng = random.Random(args.seed)
	steps_per_epoch = math.ceil(len(windows(train, args.length, args.length)) / args.batch)
	if args.limit:
		steps_per_epoch = math.ceil(args.limit / args.batch)
	total = steps_per_epoch * args.epochs
	warmup = max(1, total // 10)
	sched = torch.optim.lr_scheduler.LambdaLR(
		opt, lambda s: (s + 1) / warmup if s < warmup else max(0.0, (total - s) / max(1, total - warmup)))
	ce = nn.CrossEntropyLoss(ignore_index=-100)

	step, t0 = 0, time.time()
	for epoch in range(args.epochs):
		wins = windows(train, args.length, args.length, rng)
		rng.shuffle(wins)
		if args.limit:
			wins = wins[:args.limit]
		running = 0.0
		for s in range(0, len(wins), args.batch):
			batch, labels, _, _ = encode(tokenizer, wins[s:s + args.batch], args.max_length)
			outs = model(batch)
			loss = sum(ce(o.view(-1, o.shape[-1]), labels[k].view(-1)) for k, o in zip(("upos", "eos", "disf"), outs))
			loss.backward()
			nn.utils.clip_grad_norm_(model.parameters(), 1.0)
			opt.step()
			sched.step()
			opt.zero_grad()
			running += loss.item()
			step += 1
			if step % 10 == 0:
				print(f"epoch {epoch + 1} step {step}/{total} loss {running / (s // args.batch + 1):.4f} "
				      f"{(time.time() - t0) / step:.2f} s/step", flush=True)
		if (epoch + 1) % 2 == 0 and epoch + 1 < args.epochs and not args.limit:
			r = evaluate(model, tokenizer, evals["rhap_dev"], args)
			print(f"epoch {epoch + 1} rhap_dev upos {r['upos']} eos {r['eos']['f']} FIL {r['FIL']['f']} "
			      f"REP {r['REP']['f']}", flush=True)

	results = {"args": vars(args), "train_seconds": round(time.time() - t0)}
	preds = {}
	for name, docs in evals.items():
		if args.limit and name != "rhap_dev":
			continue
		r = evaluate(model, tokenizer, docs, args)
		preds[name] = {"pred": r.pop("_pred"), "gold": r.pop("_gold")}
		results[name] = r
		print(name, json.dumps(r), flush=True)
		if args.condition == "timing":
			r = evaluate(model, tokenizer, docs, args, use_timing=False)
			r.pop("_pred"), r.pop("_gold")
			results[name + "_timing_off"] = r
			print(name + "_timing_off", json.dumps(r), flush=True)
	with open(os.path.join(args.out, "results.json"), "w") as f:
		json.dump(results, f, indent=1)
	with open(os.path.join(args.out, "predictions.json"), "w") as f:
		json.dump(preds, f)


if __name__ == "__main__":
	main()
