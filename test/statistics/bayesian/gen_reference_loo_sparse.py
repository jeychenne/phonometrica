#!/usr/bin/env python3
# =====================================================================
# gen_reference_loo_sparse.py — exact LOO-IC and WAIC of small binomial
# and Poisson models without random effects, for test_loo_sparse.phon.
#
# Writes the data (test/data/loo_sparse/*.tsv) and
# reference_loo_sparse.json. No sampler: the posterior of one or two
# coefficients under independent normal priors is integrated on a grid
# (a Riemann sum over 9 prior SDs on either side, far finer than the
# posterior), and
#
#   elpd_loo_i = -log E[1 / p(y_i | beta)]         (posterior expectation)
#   lppd_i     =  log E[p(y_i | beta)]
#   p_waic_i   =  Var[log p(y_i | beta)]
#
# so that LOO-IC = -2 sum elpd_loo_i is the exact leave-one-out criterion
# with the priors of the fit held fixed. Models written "y ~ 0 + g" have
# one coefficient per cell and independent priors: their posterior is a
# product over the cells, and the criteria are sums of one-coefficient
# results.
#
# Run from anywhere: python3 gen_reference_loo_sparse.py
# Requires numpy and scipy.
# =====================================================================

import json
import os
from math import log, sqrt

import numpy as np
from scipy.special import expit, gammaln, logsumexp

HERE = os.path.dirname(os.path.abspath(__file__))
DATA = os.path.join(HERE, "..", "..", "data", "loo_sparse")


def pointwise(family, y, eta):
    if family == "binomial":
        return -(y * np.logaddexp(0, -eta) + (1 - y) * np.logaddexp(0, eta))
    return y * eta - np.exp(eta) - gammaln(y + 1)


def exact(family, X, y, prior):
    """LOO-IC and WAIC; X is n x p with p = 1 or 2, prior a list of (mean, sd)."""
    n, p = X.shape
    axes = [np.linspace(m - 9 * s, m + 9 * s, 200001 if p == 1 else 2401) for m, s in prior]
    if p == 1:
        B = axes[0][:, None]
    else:
        b0, b1 = np.meshgrid(axes[0], axes[1], indexing="ij")
        B = np.stack([b0.ravel(), b1.ravel()], 1)
    total = sum(-0.5 * ((B[:, j] - prior[j][0]) / prior[j][1]) ** 2 for j in range(p))
    rows = {}
    for i in range(n):
        rows.setdefault((tuple(X[i]), y[i]), []).append(i)
    ll = {}
    for (x, yy), idx in rows.items():
        ll[(x, yy)] = pointwise(family, yy, B @ np.array(x))
        total = total + len(idx) * ll[(x, yy)]
    post = np.exp(total - total.max())
    post /= post.sum()
    ok = post > 0
    elpd_loo = elpd_waic = 0.0
    for key, idx in rows.items():
        l = ll[key][ok]
        w = post[ok]
        lppd = log(w @ np.exp(l))
        mean = w @ l
        elpd_loo += len(idx) * -logsumexp(np.log(w) - l)
        elpd_waic += len(idx) * (lppd - w @ (l - mean) ** 2)
    return -2 * elpd_loo, -2 * elpd_waic


models = {}


def write(name, columns):
    os.makedirs(DATA, exist_ok=True)
    names = list(columns)
    with open(os.path.join(DATA, name + ".tsv"), "w") as f:
        f.write("\t".join(names) + "\n")
        for i in range(len(columns[names[0]])):
            f.write("\t".join(str(columns[k][i]) for k in names) + "\n")


def add(name, family, formula, columns, loo, waic, prior_mean, prior_sd):
    write(name, columns)
    models[name] = dict(family=family, formula=formula, n=len(columns["y"]), prior_mean=prior_mean, prior_sd=prior_sd,
                        loo_ic=loo, waic=waic)


def intercept_only(name, k, n):
    # The default prior of the engine for this response: centred on the logit
    # of the mean, SD 2.5 times that of the responses on the logit scale, with
    # 0 and 1 taken as 0.001 and 0.999.
    y = np.array([1.0] * k + [0.0] * (n - k))
    centre = log((k / n) / (1 - k / n))
    sd = 2.5 * np.where(y > 0, log(999), -log(999)).std(ddof=1)
    loo, waic = exact("binomial", np.ones((n, 1)), y, [(centre, sd)])
    add(name, "binomial", "y ~ 1", {"y": y.astype(int)}, loo, waic, [centre], [sd])


def two_levels(name, family, ya, yb, sd=5.0):
    y = np.array(list(ya) + list(yb), float)
    X = np.column_stack([np.ones(len(y)), [0.0] * len(ya) + [1.0] * len(yb)])
    loo, waic = exact(family, X, y, [(0, sd), (0, sd)])
    add(name, family, "y ~ g", {"y": y.astype(int), "g": ["a"] * len(ya) + ["b"] * len(yb)}, loo, waic, [0, 0], [sd, sd])


def cells(name, family, groups, sd=10.0):
    loo = waic = 0.0
    for g in groups:
        l, w = exact(family, np.ones((len(g), 1)), np.array(g, float), [(0, sd)])
        loo += l
        waic += w
    y = np.concatenate([np.array(g, int) for g in groups])
    labels = sum([["g%d" % (j + 1)] * len(g) for j, g in enumerate(groups)], [])
    add(name, family, "y ~ 0 + g", {"y": y, "g": labels}, loo, waic, [0] * len(groups), [sd] * len(groups))


# The example of the external review of 2026-12-20: one success in ten.
intercept_only("bin_1_10", 1, 10)
intercept_only("bin_2_20", 2, 20)
# A level with a single success.
two_levels("bin_factor", "binomial", [1] * 10 + [0] * 10, [1] + [0] * 19)
# Four cells with a single success each: without it the cell is separated.
cells("bin_cells", "binomial", [[1] + [0] * 9] * 4)
# A numeric predictor.
rng = np.random.default_rng(7)
x = np.round(rng.standard_normal(30), 3)
yx = (rng.random(30) < expit(-1.0 + 1.5 * x)).astype(float)
loo, waic = exact("binomial", np.column_stack([np.ones(30), x]), yx, [(0, 5.0), (0, 5.0)])
add("bin_x", "binomial", "y ~ x", {"y": yx.astype(int), "x": x}, loo, waic, [0, 0], [5.0, 5.0])
# Counts: a level with a single event, and cells of zeros with one count.
two_levels("pois_factor", "poisson", [2, 3, 1, 4, 2, 0, 3, 2], [0, 0, 0, 1, 0, 0, 0, 0])
cells("pois_cells", "poisson", [[0] * 9 + [1], [3, 5, 2, 4, 6, 3], [0, 0, 0, 0, 7]])

with open(os.path.join(HERE, "reference_loo_sparse.json"), "w") as f:
    json.dump(dict(generator="gen_reference_loo_sparse.py", models=models), f, indent=1)
    f.write("\n")
for name, m in models.items():
    print("%-12s LOO-IC %.4f  WAIC %.4f" % (name, m["loo_ic"], m["waic"]))
