#!/usr/bin/env python3
# =====================================================================
# gen_reference_few_levels.py — exact posteriors of two Gaussian mixed
# models with a random slope on a factor of five levels, for
# test_few_levels.phon.
#
# Writes the data (test/data/few_levels/few_levels.tsv, simulated: 12
# subjects x 5 vowels x 8 repetitions, a predictor between subjects coded
# -0.5 / 0.5, and the same with its sign reversed) and
# reference_few_levels.json. No Phonometrica code and no Markov chain: the
# coefficients and the random effects are integrated out in closed form,
# and the hyperparameters by importance sampling, from Student t kernels
# on the points of three pilot stages (ESS above 60,000). The standard
# errors of the bounds ("se_lower", "se_upper") are below 0.03 posterior SD.
#
# Priors: normal(0, 10) on both coefficients, half-Cauchy(10) on every
# standard deviation, LKJ(2) on the correlation.
#
# Run from anywhere: python3 gen_reference_few_levels.py (30 s)
# Requires numpy and scipy.
# =====================================================================

import json
import os
import random

import numpy as np
from scipy.special import gammaln, logsumexp
from scipy.stats import norm

HERE = os.path.dirname(os.path.abspath(__file__))
DATA = os.path.join(HERE, "..", "..", "data", "few_levels")


def write_data(path):
    random.seed(20261223)
    vowels = "aeiou"
    subjects = [f"s{i:02d}" for i in range(1, 13)]
    u = {s: random.gauss(0, 0.02) for s in subjects}
    v0 = {v: random.gauss(0, 0.06) for v in vowels}
    v1 = {v: -0.4 * 0.05 / 0.06 * v0[v] + random.gauss(0, 0.045) for v in vowels}
    sv = {(s, v): random.gauss(0, 0.035) for s in subjects for v in vowels}
    with open(path, "w") as f:
        f.write("distance\tgender\tflipped\tsubj\tvowel\tsv\n")
        for i, s in enumerate(subjects):
            g = 0.5 if i % 2 else -0.5
            for v in vowels:
                for _ in range(8):
                    y = 0.16 - 0.04 * g + u[s] + v0[v] + v1[v] * g + sv[s, v] + random.gauss(0, 0.08)
                    f.write(f"{y:.5f}\t{g}\t{-g}\t{s}\t{v}\t{s}_{v}\n")


def indicators(values):
    levels = sorted(set(values))
    return np.array([[a == b for b in levels] for a in values], float)


class Posterior:
    """The model distance ~ gender + (1|subj) + (1 + gender|vowel), with (1|sv) if `crossed`."""

    # Coordinates: log sd(subj), log sd(Intercept|vowel), log sd(gender|vowel), atanh(cor), log sd(residual),
    # and log sd(sv).
    NAMES = ["sd(Intercept|subj)", "sd(Intercept|vowel)", "sd(gender|vowel)", "cor(Intercept,gender|vowel)",
             "sd(residual)", "sd(Intercept|sv)"]
    START = [-4.3, -2.9, -3.2, 0.0, -2.45, -3.75]
    SPREAD = [0.8, 0.7, 0.7, 0.9, 0.05, 0.4]

    def __init__(self, path, crossed):
        rows = [line.rstrip("\n").split("\t") for line in open(path)]
        col = lambda name: [r[rows[0].index(name)] for r in rows[1:]]
        y, x = np.array(col("distance"), float), np.array(col("gender"), float)
        zs, zv, zi = indicators(col("subj")), indicators(col("vowel")), indicators(col("sv"))
        w = np.column_stack([np.ones(len(y)), x, zs, zv, zv * x[:, None]] + ([zi] if crossed else []))
        self.n, self.q, self.crossed, self.dim = len(y), w.shape[1], crossed, 6 if crossed else 5
        self.ns, self.nv, self.ni = zs.shape[1], zv.shape[1], zi.shape[1]
        self.gram, self.wy, self.yy = w.T @ w, w.T @ y, y @ y

    def evaluate(self, t):
        """log p(y, theta), and the means and variances of the coefficients given theta."""
        # Points out of range (a correlation of 1 to double precision, SDs a factor of 3,000 away from the start)
        # count as zero: the posterior holds nothing there, and the factorisation can fail.
        far = np.abs(t - np.array(self.START[:self.dim])).max(1) > 8
        t = np.where(far[:, None], np.array(self.START[:self.dim]), t)
        b, q = len(t), self.q
        ss, a0, a1, z, s = t[:, :5].T
        rho, om = np.tanh(z), 1 / np.cosh(z) ** 2
        half_cauchy = lambda ls: ls - np.log1p((np.exp(ls) / 10) ** 2) + np.log(2 / np.pi / 10)
        lp = half_cauchy(ss) + half_cauchy(a0) + half_cauchy(a1) + half_cauchy(s) + 2 * np.log(om) + np.log(0.75)
        prec = np.zeros((b, q, q))
        prec[:, 0, 0] = prec[:, 1, 1] = 0.01
        k = np.arange(2, 2 + self.ns)
        prec[:, k, k] = np.exp(-2 * ss)[:, None]
        k0 = np.arange(2 + self.ns, 2 + self.ns + self.nv)
        k1 = k0 + self.nv
        prec[:, k0, k0] = (np.exp(-2 * a0) / om)[:, None]
        prec[:, k1, k1] = (np.exp(-2 * a1) / om)[:, None]
        prec[:, k0, k1] = prec[:, k1, k0] = (-rho * np.exp(-a0 - a1) / om)[:, None]
        log_det = 2 * np.log(0.01) - 2 * self.ns * ss - self.nv * (2 * a0 + 2 * a1 + np.log(om))
        if self.crossed:
            lp += half_cauchy(t[:, 5])
            k = np.arange(2 + self.ns + 2 * self.nv, q)
            prec[:, k, k] = np.exp(-2 * t[:, 5])[:, None]
            log_det -= 2 * self.ni * t[:, 5]
        s2 = np.exp(2 * s)
        chol = np.linalg.cholesky(self.gram[None] / s2[:, None, None] + prec)
        rhs = np.zeros((b, q, 3))
        rhs[:, :, 0] = self.wy[None] / s2[:, None]
        rhs[:, 0, 1] = rhs[:, 1, 2] = 1
        sol = np.linalg.solve(chol, rhs)
        h, e = sol[:, :, 0], sol[:, :, 1:]
        lp += (-self.n * s - 0.5 * self.yy / s2 + 0.5 * log_det
               - np.log(np.diagonal(chol, axis1=1, axis2=2)).sum(1) + 0.5 * (h ** 2).sum(1))
        lp[far] = -np.inf
        return lp, np.einsum("bij,bi->bj", e, h), (e ** 2).sum(1)


def kernel_log_density(x, centres, chol, df):
    d = x.shape[1]
    inv = np.linalg.inv(chol)
    const = (gammaln((df + d) / 2) - gammaln(df / 2) - d / 2 * np.log(df * np.pi) - np.linalg.slogdet(chol)[1]
             - np.log(len(centres)))
    a, c = x @ inv.T, centres @ inv.T
    out = []
    for i in range(0, len(a), 4000):
        d2 = ((a[i:i + 4000, None, :] - c[None]) ** 2).sum(2)
        out.append(logsumexp(-(df + d) / 2 * np.log1p(d2 / df), axis=1) + const)
    return np.concatenate(out)


def summarize(post, n_final, seed):
    rng = np.random.default_rng(seed)
    d = post.dim
    centres, chol, df = np.array([post.START[:d]]), np.diag(post.SPREAD[:d]), 4
    for n in (4000, 8000, 8000, n_final):
        k = rng.integers(len(centres), size=n)
        x = centres[k] + (rng.standard_normal((n, d)) @ chol.T) / np.sqrt(rng.chisquare(df, n) / df)[:, None]
        parts = [post.evaluate(x[i:i + 2000]) for i in range(0, n, 2000)]
        lp, mean, var = [np.concatenate(p) for p in zip(*parts)]
        lw = lp - kernel_log_density(x, centres, chol, df)
        w = np.exp(lw - logsumexp(lw))
        if n != n_final:
            cut = np.minimum(w, 100 / n)
            centres = x[rng.choice(n, 600, p=cut / cut.sum())]
            m = w @ x
            chol, df = 0.8 * np.linalg.cholesky((x - m).T @ (w[:, None] * (x - m))), 5
    ess = 1 / (w ** 2).sum()

    def bound(v, p):
        o = np.argsort(v)
        c = np.cumsum(w[o])
        at = lambda a: v[o][min(np.searchsorted(c, min(max(a, 0), 1)), n - 1)]
        se = np.sqrt((w ** 2 * ((v <= at(p)) - p) ** 2).sum())
        return at(p), (at(p + se) - at(p - se)) / 2

    out = {}
    for j in range(d):
        v = np.tanh(x[:, j]) if j == 3 else np.exp(x[:, j])
        m = w @ v
        (lo, slo), (hi, shi) = bound(v, 0.025), bound(v, 0.975)
        out[post.NAMES[j]] = dict(mean=m, sd=np.sqrt(w @ (v - m) ** 2), lower=lo, upper=hi, se_lower=slo, se_upper=shi)
    for j, name in enumerate(["Intercept", "gender"]):
        m = w @ mean[:, j]
        sd = np.sqrt(w @ (var[:, j] + (mean[:, j] - m) ** 2))
        cdf = lambda c: w @ norm.cdf((c - mean[:, j]) / np.sqrt(var[:, j]))
        bounds = []
        for p in (0.025, 0.975):
            a, b = m - 20 * sd, m + 20 * sd
            for _ in range(60):
                c = (a + b) / 2
                a, b = (c, b) if cdf(c) < p else (a, c)
            bounds.append((a + b) / 2)
        out[name] = dict(mean=m, sd=sd, lower=bounds[0], upper=bounds[1])
    return ess, out


os.makedirs(DATA, exist_ok=True)
path = os.path.join(DATA, "few_levels.tsv")
write_data(path)
models = {}
for name, crossed, n in (("vowel", False, 300000), ("vowel_sv", True, 200000)):
    ess, params = summarize(Posterior(path, crossed), n, 1)
    print(name, "ESS", round(ess))
    models[name] = dict(ess=round(ess), parameters={k: {a: float(f"{b:.5g}") for a, b in v.items()} for k, v in params.items()})
with open(os.path.join(HERE, "reference_few_levels.json"), "w") as f:
    json.dump(dict(generator="gen_reference_few_levels.py", models=models), f, indent=1)
    f.write("\n")
