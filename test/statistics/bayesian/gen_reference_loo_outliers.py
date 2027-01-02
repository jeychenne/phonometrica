#!/usr/bin/env python3
# =====================================================================
# gen_reference_loo_outliers.py — LOO-IC of Gaussian mixed models whose
# data contain outliers, for test_loo_outliers.phon.
#
# Writes the data (test/data/loo_outliers/*.tsv) and
# reference_loo_outliers.json. Independent of the engine: given the SDs and
# the correlation (theta), the response has a multivariate normal
# distribution with the coefficients and the random effects integrated out,
# V = s^2 I + sum Z D Z' + X L X', and the density of an observation given
# the others follows from the inverse of V:
#
#   log p(y_i | y_-i, theta) = log N(q_i / k_ii; 0, 1 / k_ii),
#   K = V^-1,  q = K y.
#
# elpd_loo_i = log p(y) - log p(y_-i), where
#
#   p(y_-i) = integral of p(y, theta) / p(y_i | y_-i, theta),
#
# all with the priors of the fit. Two SDs: on a grid wide enough for the
# posterior without any row (mcse 0). More: by importance sampling from a
# mixture of multivariate t, one at the mode of the posterior and one at the
# mode of the posterior without each of the worst rows; "mcse" is the
# standard error of LOO-IC.
#
# "plain_loo_ic": the same model without its random effects.
#
# Checked against 120 fits of the engine without each row in turn, on
# another data set (440.228 and 440.235).
#
# Priors: N(0, 1000) on the intercept, N(0, 30) on the other coefficients,
# PC(5, 0.01) on the SDs of the random effects, PC(10, 0.01) on the residual
# SD, LKJ(2).
#
# Run from anywhere: python3 gen_reference_loo_outliers.py (a few minutes on
# four cores). Requires numpy, scipy and pandas.
# =====================================================================

import json
import os

os.environ.setdefault("OMP_NUM_THREADS", "1")
os.environ.setdefault("OPENBLAS_NUM_THREADS", "1")
from multiprocessing import get_context

import numpy as np
import pandas as pd
from scipy.optimize import minimize
from scipy.special import gammaln, logsumexp

HERE = os.path.dirname(os.path.abspath(__file__))
DATA = os.path.join(HERE, "..", "..", "data", "loo_outliers")
RATE_SD = -np.log(0.01) / 5
RATE_RESIDUAL = -np.log(0.01) / 10
LKJ = 2.0
DRAWS = 60000
DF = 4

INTERCEPT = [("g", None)]
SLOPE = [("g", "x")]
CROSSED = [("g", None), ("it", None)]

# name: seed, rows, groups, terms, outliers (row from 0, size in residual SDs)
MODELS = {
    "none": (11, 120, 10, INTERCEPT, []),
    "one_10sd": (11, 120, 10, INTERCEPT, [(7, 10)]),
    "one_20sd": (11, 120, 10, INTERCEPT, [(7, 20)]),
    "five": (13, 120, 10, INTERCEPT, [(7, 10), (50, -10), (51, 10), (80, 9), (101, -10)]),
    "few_rows": (14, 30, 6, INTERCEPT, [(7, 10)]),
    "own_level": (16, 90, 9, INTERCEPT, [(5, 10)]),
    "slope": (17, 120, 10, SLOPE, [(7, 10)]),
    "crossed": (18, 160, 10, CROSSED, [(7, 10)]),
}


def simulate(name):
    seed, n, groups, terms, outliers = MODELS[name]
    rng = np.random.default_rng(seed)
    g = np.arange(n) % groups
    x, z = rng.normal(size=n), rng.normal(size=n)
    u, b = rng.normal(size=groups) * 0.7, rng.normal(size=groups) * 0.4
    slope = b[g] * x if terms is SLOPE else 0
    y = 5 + 0.8 * x - 0.3 * z + u[g] + slope + rng.normal(size=n)
    df = pd.DataFrame({"y": y, "x": x, "z": z, "g": [f"g{k + 1}" for k in g]})
    if terms is CROSSED:
        item = rng.integers(0, 12, n)
        df["y"] += rng.normal(size=12)[item] * 0.5
        df["it"] = [f"i{k + 1}" for k in item]
    for row, size in outliers:
        df.loc[row, "y"] += size
    if name == "own_level":  # the outlier is the only row of its level
        df.loc[5, "g"] = "alone"
    return df


class Target:
    def __init__(self, df, terms):
        self.y = df["y"].to_numpy(float)
        self.n = len(self.y)
        X = np.column_stack([np.ones(self.n), df["x"], df["z"]]) * np.array([1000.0, 30.0, 30.0])
        self.fixed = X @ X.T
        self.terms = []
        self.d = 1
        for group, slope in terms:
            Z = pd.get_dummies(df[group]).to_numpy(float)
            self.terms.append((Z @ Z.T, None if slope is None else df[slope].to_numpy(float)))
            self.d += 1 if slope is None else 3

    # log p(y, theta) up to a constant, and log p(y_i | y_-i, theta) for every row
    def __call__(self, theta):
        V, lp, p = self.fixed.copy(), 0.0, 0
        for same, x in self.terms:
            if x is None:
                t = np.exp(theta[p])
                V += t * t * same
                lp += theta[p] - RATE_SD * t
                p += 1
            else:
                t1, t2, r = np.exp(theta[p]), np.exp(theta[p + 1]), np.tanh(theta[p + 2])
                V += same * (t1 * t1 + r * t1 * t2 * (x[:, None] + x[None, :]) + t2 * t2 * np.outer(x, x))
                lp += theta[p] + theta[p + 1] - RATE_SD * (t1 + t2) + LKJ * np.log1p(-r * r)
                p += 3
        s = np.exp(theta[p])
        V[np.diag_indices(self.n)] += s * s
        lp += theta[p] - RATE_RESIDUAL * s
        try:
            L = np.linalg.cholesky(V)
        except np.linalg.LinAlgError:
            return -np.inf, np.zeros(self.n)
        K = np.linalg.inv(V)
        q, k = K @ self.y, np.diag(K)
        value = lp - 0.5 * self.y @ q - np.log(np.diag(L)).sum()
        return value, -0.5 * np.log(2 * np.pi) + 0.5 * np.log(k) - 0.5 * q * q / k


def on_grid(target):
    axes = [np.arange(-7, 3, 0.04)] * (target.d - 1) + [np.arange(-2.5, 3.5, 0.04)]
    points = np.stack([a.ravel() for a in np.meshgrid(*axes, indexing="ij")], axis=1)
    f, rows = zip(*(target(t) for t in points))
    f = np.array(f)
    return logsumexp(f) - logsumexp(f[:, None] - np.array(rows), axis=0), 0.0


def hessian(f, x, h=1e-3):
    d, e = len(x), np.eye(len(x)) * h
    H = np.zeros((d, d))
    for i in range(d):
        for j in range(i, d):
            H[i, j] = H[j, i] = (f(x + e[i] + e[j]) - f(x + e[i] - e[j]) - f(x - e[i] + e[j]) + f(x - e[i] - e[j])) / (4 * h * h)
    return H


def sampled(target, seed=1, worst=6):
    d, rng = target.d, np.random.default_rng(seed)

    # -log of the posterior, without row i if i >= 0
    def without(i):
        def f(t):
            if np.any(np.abs(t) > 12):
                return 1e10
            value, rows = target(t)
            return -(value - (rows[i] if i >= 0 else 0.0))
        return f

    options = dict(maxiter=6000, xatol=1e-4, fatol=1e-6, adaptive=True)
    start = np.zeros(d)
    start[-1] = np.log(np.std(target.y))
    mode = minimize(without(-1), start, method="Nelder-Mead", options=options).x
    proposals = []
    for i in [-1] + list(np.argsort(target(mode)[1])[:worst]):
        f = without(i)
        centre = mode if i < 0 else minimize(f, mode, method="Nelder-Mead", options=options).x
        w, Q = np.linalg.eigh(hessian(f, centre))
        proposals.append((centre, Q / np.sqrt(np.maximum(w, 0.1)) * 1.3))
    m = DRAWS // len(proposals)
    T = np.vstack([c + (rng.normal(size=(m, d)) / np.sqrt(rng.chisquare(DF, m) / DF)[:, None]) @ L.T for c, L in proposals])
    q = []
    for c, L in proposals:
        z = np.linalg.solve(L, (T - c).T)
        q.append(gammaln((DF + d) / 2) - gammaln(DF / 2) - 0.5 * d * np.log(DF * np.pi) - np.log(abs(np.linalg.det(L)))
                 - 0.5 * (DF + d) * np.log1p((z * z).sum(0) / DF))
    lw, rows = np.empty(len(T)), np.zeros((len(T), target.n))
    for k, t in enumerate(T):
        lw[k] = -np.inf
        if np.all(np.abs(t) <= 14):
            lw[k], rows[k] = target(t)
    lw -= logsumexp(np.array(q), axis=0)
    full, left_out = logsumexp(lw), logsumexp(lw[:, None] - rows, axis=0)
    gap = (np.exp(lw - full)[:, None] - np.exp(lw[:, None] - rows - left_out)).sum(axis=1)
    return full - left_out, 2 * np.sqrt((gap ** 2).sum())


def reference(name):
    df, terms = simulate(name), MODELS[name][3]
    target = Target(df, terms)
    elpd, mcse = on_grid(target) if target.d == 2 else sampled(target)
    random = " + ".join(f"({'1' if slope is None else '1 + ' + slope} | {group})" for group, slope in terms)
    return name, {"formula": f"y ~ x + z + {random}", "n": len(df), "loo_ic": -2 * float(elpd.sum()), "loo_ic_mcse": float(mcse),
                  "plain_loo_ic": -2 * float(on_grid(Target(df, []))[0].sum())}


if __name__ == "__main__":
    os.makedirs(DATA, exist_ok=True)
    for name in MODELS:
        simulate(name).to_csv(os.path.join(DATA, name + ".tsv"), sep="\t", index=False, float_format="%.17g")
    with get_context("fork").Pool(4) as pool:
        models = dict(pool.map(reference, MODELS, chunksize=1))
    with open(os.path.join(HERE, "reference_loo_outliers.json"), "w") as f:
        json.dump({"models": models}, f, indent=1)
        f.write("\n")
    for name, m in models.items():
        print(name, m)
