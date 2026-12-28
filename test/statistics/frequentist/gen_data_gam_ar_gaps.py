#!/usr/bin/env python3
# =====================================================================
# gen_data_gam_ar_gaps.py — the data of test_gam_ar_gaps.phon: AR(1)
# series whose time column has gaps or repeated values (external audit of
# 2026-12-28).
#
# Reads test/data/gam_b15/ar_sorted.tsv (40 simulated trajectories of 12
# points; see the README of that folder) and writes, into
# test/data/gam_ar_gaps/, without random numbers:
#
#   full.tsv     every row, with two more columns: pt_uneven, the point
#                number moved by -0.1 to 0.1 (steps of 0.85 and 1.1), and
#                pair, which groups the tokens two by two (p01 = t01 and
#                t02, ...), so that a pair has two rows at each point
#   gaps.tsv     the tokens of condition b without their points 5 to 8: 20
#                of the 40 series go from point 4 to point 9, five steps
#   one_gap.tsv  token t07 without its point 6: one series with a step of 2
#
# Run from anywhere: python3 gen_data_gam_ar_gaps.py
# =====================================================================
import os

HERE = os.path.dirname(os.path.abspath(__file__))
SOURCE = os.path.join(HERE, "..", "..", "data", "gam_b15", "ar_sorted.tsv")
OUT = os.path.join(HERE, "..", "..", "data", "gam_ar_gaps")

with open(SOURCE) as f:
    header = f.readline().rstrip("\n").split("\t")
    rows = [dict(zip(header, line.rstrip("\n").split("\t"))) for line in f]


def write(name, columns, kept):
    with open(os.path.join(OUT, name), "w") as f:
        f.write("\t".join(columns) + "\n")
        for r in kept:
            f.write("\t".join(r[c] for c in columns) + "\n")


os.makedirs(OUT, exist_ok=True)
for r in rows:
    token, pt = int(r["token"][1:]), int(r["pt"])
    r["pt_uneven"] = "%g" % (pt + 0.05 * ((pt * 7 + token * 3) % 5 - 2))
    r["pair"] = "p%02d" % ((token + 1) // 2)
write("full.tsv", header + ["pt_uneven", "pair"], rows)
write("gaps.tsv", header, [r for r in rows if not (r["cond"] == "b" and 5 <= int(r["pt"]) <= 8)])
write("one_gap.tsv", header, [r for r in rows if not (r["token"] == "t07" and r["pt"] == "6")])
