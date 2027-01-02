#!/usr/bin/env python3
# =====================================================================
# summarize_checks.py — summary of the log of a validation suite.
#
#     : > checks.tsv
#     phon_stats -I test/statistics/lib test/statistics/bayesian/run_all.phon
#     python3 test/statistics/summarize_checks.py checks.tsv
#
# The log has one line per check (log_check() in lib/stat_assert.phon).
# Printed:
#   * the number of checks by outcome;
#   * the distribution of error / target, by kind of check, separately for
#     the checks that have a guard wider than their target;
#   * the errors of the posterior summaries in posterior SDs of the
#     reference, and those of LOO-IC, WAIC and the log marginal likelihood;
#   * the checks above a share of their target (75 % by default, --near);
#   * the known gaps and the closed ones.
# Standard library only.
# =====================================================================

import argparse
import csv
import math
from collections import Counter

SUMMARIES = ["mean", "sd", "lower", "upper"]
CRITERIA = ["loo", "waic", "log_marginal"]
SHARES = [0.1, 0.25, 0.5, 0.75, 1.0, math.inf]


def number(text):
    return float(text) if text else math.nan


def read_log(path):
    with open(path, encoding="utf-8", newline="") as f:
        rows = list(csv.DictReader(f, delimiter="\t", quoting=csv.QUOTE_NONE))
    for r in rows:
        for key in ("actual", "expected", "error", "scale", "target", "guard"):
            r[key] = number(r[key])
    return rows


def quantile(values, p):
    x = sorted(values)
    h = (len(x) - 1) * p
    i = math.floor(h)
    return x[i] + (h - i) * (x[min(i + 1, len(x) - 1)] - x[i])


def quantiles(values):
    return "median %.3g, 90th %.3g, 95th %.3g, 99th %.3g, max %.3g" % tuple(
        quantile(values, p) for p in (0.5, 0.9, 0.95, 0.99, 1.0))


def shares(values):
    out, low = [], 0.0
    for high in SHARES:
        n = sum(1 for v in values if (low < v or low == 0.0) and v <= high)
        name = f"above {low:g}" if high == math.inf else f"{low:g}-{high:g}"
        out.append(f"{name}: {100 * n / len(values):.1f} %")
        low = high
    return ", ".join(out)


# The error in the unit that is displayed: the scale if there is one.
def in_unit(r, key):
    return r[key] / r["scale"] if r["scale"] > 0 else r[key]


def describe(r):
    unit = " SD" if r["kind"] in SUMMARIES else ""
    return (f"{in_unit(r, 'error'):.3g}{unit}, target {in_unit(r, 'target'):.3g}, guard {in_unit(r, 'guard'):.3g}"
            f"  {r['test']}: {r['label']}")


def main():
    parser = argparse.ArgumentParser(description="Summary of the log of a validation suite (checks.tsv).")
    parser.add_argument("log")
    parser.add_argument("--near", type=float, default=0.75, help="share of the target above which a check is listed")
    parser.add_argument("--most", type=int, default=40, help="largest number of checks listed (0: all)")
    args = parser.parse_args()

    rows = read_log(args.log)
    outcomes = Counter(r["outcome"] for r in rows)
    print(f"{len(rows)} checks: " + ", ".join(f"{k} {v}" for k, v in outcomes.most_common()))
    measured = [r for r in rows if r["target"] > 0 and not math.isnan(r["error"])]

    print("\nError / target")
    kinds = SUMMARIES + CRITERIA + sorted({r["kind"] for r in measured} - set(SUMMARIES + CRITERIA))
    plain = [r for r in measured if r["guard"] <= r["target"]]
    groups = [("posterior summaries", [r for r in plain if r["kind"] in SUMMARIES])]
    groups += [(kind, [r for r in plain if r["kind"] == kind]) for kind in kinds]
    groups.append(("with a wider guard", [r for r in measured if r["guard"] > r["target"]]))
    for name, group in groups:
        if group:
            ratio = [r["error"] / r["target"] for r in group]
            print(f"  {name}: {len(group)} checks; {quantiles(ratio)}")
            print(f"      {shares(ratio)}")

    print("\nError of the posterior summaries, in posterior SDs of the reference")
    for kind in SUMMARIES:
        x = [in_unit(r, "error") for r in measured if r["kind"] == kind and r["scale"] > 0]
        if x:
            above = sum(1 for v in x if v > 0.1)
            print(f"  {kind}: {len(x)} checks; {quantiles(x)}; above 0.1: {100 * above / len(x):.1f} %")
    print("\nError of the criteria")
    for kind in CRITERIA:
        x = [r["error"] for r in measured if r["kind"] == kind]
        if x:
            print(f"  {kind}: {len(x)} checks; {quantiles(x)}")

    near = [r for r in measured if r["outcome"] == "pass" and r["error"] > args.near * r["target"]]
    near.sort(key=lambda r: -r["error"] / r["target"])
    for title, group in [
        (f"Passes above {100 * args.near:g} % of their target", near),
        ("Known gaps", [r for r in rows if r["outcome"] == "gap"]),
        ("Closed gaps", [r for r in rows if r["outcome"] == "closed"]),
        ("Failures", [r for r in rows if r["outcome"] == "fail"]),
    ]:
        print(f"\n{title}: {len(group)}")
        shown = group if args.most == 0 or title != f"Passes above {100 * args.near:g} % of their target" else group[:args.most]
        for r in shown:
            print("  " + describe(r))


if __name__ == "__main__":
    main()
