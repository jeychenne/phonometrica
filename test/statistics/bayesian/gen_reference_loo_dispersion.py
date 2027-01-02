#!/usr/bin/env python3
# =====================================================================
# gen_reference_loo_dispersion.py — LOO-IC of negative binomial, beta and
# Student-t models whose data contain an outlier, for
# test_loo_dispersion.phon.
#
# Writes the data (test/data/loo_dispersion/*.tsv) and
# reference_loo_dispersion.json. Independent of the engine: the effect of each
# level of g is integrated over by the trapezoidal rule, on a grid that covers
# its conditional posterior with all its rows and without each influential
# one; the coefficients, the effects of the items (if any), the logs of the SDs and of
# the dispersion parameters by importance sampling from a mixture of
# multivariate t, one at the mode of the posterior and one at the mode of the
# posterior without each of the most sensitive rows. With items, this mixture
# is then replaced three times by another with the means and covariances of the same
# posteriors. Then
#
#   elpd_loo_i = log p(y) - log p(y_-i),
#   p(y_-i) = integral of p(y, parameters) / p(y_i | y_-i, parameters),
#
# all with the priors of the fit. "mcse" is the standard error of LOO-IC.
#
# The row with the outlier is the 8th: a response of tail probability 1e-10
# under the model ("extreme"; 12 units for Student-t), or an error of another
# order ("gross": a count of 500, a proportion of 0.001, 100 units).
#
# Priors: N(0, 5) on the intercept, N(0, 3) on the other coefficients,
# PC(1, 0.05) on the SDs of the random effects, Gamma(2, 0.1) on theta,
# Gamma(2, 0.05) on phi, PC(5, 0.01) on sigma, Gamma(2, 0.1) on nu, restricted
# to [2, 1000].
#
# Run from anywhere: python3 gen_reference_loo_dispersion.py (about ten minutes).
# Requires numpy, scipy, pandas and numba.
# =====================================================================

import json
import math
import os

import numpy as np
import pandas as pd
from numba import njit, prange
from scipy import stats
from scipy.optimize import minimize
from scipy.special import gammaln, logsumexp

HERE = os.path.dirname(os.path.abspath(__file__))
DATA = os.path.join(HERE, "..", "..", "data", "loo_dispersion")
NEGBIN, BETA, STUDENT = 0, 1, 2
FAMILIES = {"negbin": NEGBIN, "beta": BETA, "student": STUDENT}
LEVELS = {40: 5, 120: 10}
ITEMS = 12

# family, structure (plain, random: (1 | g), crossed: (1 | g) + (1 | it)), rows, outlier, seed
MODELS = [
    ("negbin", "plain", 120, "none", 1), ("negbin", "plain", 40, "extreme", 2), ("negbin", "plain", 120, "gross", 1),
    ("negbin", "random", 120, "none", 1), ("negbin", "random", 40, "extreme", 3), ("negbin", "random", 120, "gross", 2),
    ("negbin", "crossed", 120, "none", 1), ("negbin", "crossed", 120, "gross", 2),
    ("beta", "plain", 40, "none", 1), ("beta", "plain", 40, "gross", 1),
    ("beta", "random", 120, "none", 1), ("beta", "random", 40, "extreme", 2), ("beta", "random", 120, "gross", 3),
    ("beta", "crossed", 120, "none", 1), ("beta", "crossed", 120, "gross", 2),
    ("student", "plain", 40, "none", 2), ("student", "plain", 120, "extreme", 3), ("student", "plain", 120, "gross", 3),
    ("student", "plain", 40, "gross", 2),
    ("student", "random", 120, "none", 1), ("student", "random", 120, "extreme", 3), ("student", "random", 40, "gross", 3),
    ("student", "crossed", 120, "none", 1), ("student", "crossed", 120, "gross", 2),
]
FORMULAS = {"plain": "y ~ x + z", "random": "y ~ x + z + (1 | g)", "crossed": "y ~ x + z + (1 | g) + (1 | it)"}


def simulate(family, structure, n, outlier, seed):
    code = FAMILIES[family]
    rng = np.random.default_rng([seed, n, code, int(structure != "plain")])
    g = np.arange(n) % LEVELS[n]
    x, z = rng.normal(size=n), rng.normal(size=n)
    x[7], z[7] = 0.3, -0.2
    eta = (1.5, 0.3, 5)[code] + 0.5 * x - 0.3 * z + (rng.normal(size=LEVELS[n]) * 0.5)[g] * (structure != "plain")
    df = pd.DataFrame({"y": 0.0, "x": x, "z": z, "g": [f"g{k + 1}" for k in g]})
    if structure == "crossed":
        item = rng.integers(0, ITEMS, n)
        eta = eta + (rng.normal(size=ITEMS) * 0.4)[item]
        df["it"] = [f"i{k + 1}" for k in item]
    tail = 1e-10 if outlier == "extreme" else 0
    if code == NEGBIN:
        mu, theta = np.exp(eta), 3
        y = rng.negative_binomial(theta, theta / (theta + mu)).astype(float)
        if outlier != "none":
            y[7] = stats.nbinom.isf(tail, theta, theta / (theta + mu[7])) if tail else 500
    elif code == BETA:
        mu, phi = 1 / (1 + np.exp(-eta)), 30
        y = np.clip(rng.beta(mu * phi, (1 - mu) * phi), 1e-4, 1 - 1e-4)
        if outlier != "none":
            y[7] = stats.beta.ppf(tail, mu[7] * phi, (1 - mu[7]) * phi) if tail else 0.001
    else:
        y = eta + rng.standard_t(8, size=n)
        if outlier != "none":
            y[7] = eta[7] + (12 if tail else 100)
    df["y"] = y
    return df


@njit(cache=True)
def polygammas(x):  # digamma and trigamma
    a = b = 0.0
    while x < 8.0:
        a -= 1 / x
        b += 1 / (x * x)
        x += 1
    f = 1 / (x * x)
    return (a + math.log(x) - 0.5 / x - f * (1 / 12 - f * (1 / 120 - f * (1 / 252 - f / 240))),
            b + 1 / x + 0.5 * f + f / x * (1 / 6 - f * (1 / 30 - f * (1 / 42 - f / 30))))


@njit(cache=True)
def constant(family, y, a, b):
    if family == NEGBIN:
        return math.lgamma(y + a) - math.lgamma(a) - math.lgamma(y + 1)
    if family == BETA:
        return math.lgamma(a)
    return math.lgamma(0.5 * (b + 1)) - math.lgamma(0.5 * b) - 0.5 * math.log(b * math.pi * a * a)


@njit(cache=True)
def loglik(family, y, ly, l1y, eta, a, b, c):  # a, b: theta; phi; sigma and nu
    if family == NEGBIN:
        la = math.log(a)
        lt = max(eta, la) + math.log1p(math.exp(-abs(eta - la)))
        return c + a * (la - lt) + y * (eta - lt)
    if family == BETA:
        eta = max(-27.0, min(27.0, eta))
        p, q = a / (1 + math.exp(-eta)), a / (1 + math.exp(eta))
        return c - math.lgamma(p) - math.lgamma(q) + (p - 1) * ly + (q - 1) * l1y
    r = (y - eta) / a
    return c - 0.5 * (b + 1) * math.log1p(r * r / b)


@njit(cache=True)
def score(family, y, ly, l1y, eta, a, b):  # and a positive weight
    if family == NEGBIN:
        mu = math.exp(eta)
        return a * (y - mu) / (mu + a), a * mu * (y + a) / ((mu + a) * (mu + a))
    if family == BETA:
        eta = max(-27.0, min(27.0, eta))
        mu = 1 / (1 + math.exp(-eta))
        p0, p1 = polygammas(mu * a)
        q0, q1 = polygammas(a / (1 + math.exp(eta)))
        v = mu * (1 - mu)
        return a * v * (ly - l1y - p0 + q0), a * a * v * v * (p1 + q1)
    r = y - eta
    w = (b + 1) / (b * a * a + r * r)
    return w * r, w


@njit(cache=True)
def level_mode(family, y, ly, l1y, e0, first, last, skip, a, b, precision, u):
    h = 0.0
    for _ in range(60):
        g, h = -precision * u, precision
        for i in range(first, last):
            if i != skip:
                s, w = score(family, y[i], ly[i], l1y[i], e0[i] + u, a, b)
                g += s
                h += w
        step = max(-1.0, min(1.0, g / h))
        u += step
        if abs(step) * math.sqrt(h) < 1e-3:
            break
    return u, 1 / math.sqrt(h)


# For each vector of parameters: log p(y, parameters) up to a constant, and log p(y_i | y_-i, parameters) for each row.
# The parameters: coefficients; effects of the items in units of their SD; log SDs of g and of the items; log dispersions.
@njit(parallel=True, cache=True)
def evaluate(family, T, X, y, ly, l1y, first_of, random, item, items, lp, rows):
    n, p = X.shape
    for k in prange(T.shape[0]):
        t = T[k]
        e0, c = np.zeros(n), np.empty(n)
        value = -0.5 * (t[0] / 5) ** 2
        for j in range(1, p):
            value -= 0.5 * (t[j] / 3) ** 2
        for i in range(n):
            for j in range(p):
                e0[i] += X[i, j] * t[j]
        at, tau = p + items, 1.0
        rate = -math.log(0.05)
        if random:
            tau = math.exp(t[at])
            value += t[at] - rate * tau
            at += 1
        if items:
            tau_item = math.exp(t[at])
            value += t[at] - rate * tau_item
            at += 1
            for j in range(items):
                value -= 0.5 * t[p + j] ** 2
            for i in range(n):
                e0[i] += tau_item * t[p + item[i]]
        a, b = math.exp(t[at]), 1.0
        if family == NEGBIN:
            value += 2 * t[at] - 0.1 * a
        elif family == BETA:
            value += 2 * t[at] - 0.05 * a
        else:
            b = math.exp(t[at + 1])
            value += t[at] + a * math.log(0.01) / 5 + 2 * t[at + 1] - 0.1 * b
            if b < 2 or b > 1000:
                lp[k] = -np.inf
                rows[k, :] = 0
                continue
        for i in range(n):
            c[i] = constant(family, y[i], a, b)
        if not random:
            for i in range(n):
                rows[k, i] = loglik(family, y[i], ly[i], l1y[i], e0[i], a, b, c[i])
                value += rows[k, i]
            lp[k] = value
            continue
        precision = 1 / (tau * tau)
        for g in range(len(first_of) - 1):
            first, last = first_of[g], first_of[g + 1]
            u, s = level_mode(family, y, ly, l1y, e0, first, last, -1, a, b, precision, 0.0)
            lo, hi, smallest = u - 9 * s, u + 9 * s, s
            for i in range(first, last):
                d, w = score(family, y[i], ly[i], l1y[i], e0[i] + u, a, b)
                if abs(d) * s > 0.7 or w * s * s > 0.5 or family == STUDENT:
                    ui, si = level_mode(family, y, ly, l1y, e0, first, last, i, a, b, precision, u)
                    lo, hi, smallest = min(lo, ui - 9 * si), max(hi, ui + 9 * si), min(smallest, si)
            m = min(int((hi - lo) / (0.45 * smallest)) + 2, 1500)
            h = (hi - lo) / (m - 1)
            L, S = np.empty((last - first, m)), np.empty(m)
            top = -np.inf
            for j in range(m):
                v = lo + j * h
                S[j] = -0.5 * precision * v * v - math.log(tau) - 0.5 * math.log(2 * math.pi) + math.log(h)
                for i in range(first, last):
                    L[i - first, j] = loglik(family, y[i], ly[i], l1y[i], e0[i] + v, a, b, c[i])
                    S[j] += L[i - first, j]
                top = max(top, S[j])
            total = 0.0
            for j in range(m):
                total += math.exp(S[j] - top)
            full = top + math.log(total)
            value += full
            for i in range(last - first):
                top = -np.inf
                for j in range(m):
                    top = max(top, S[j] - L[i, j])
                total = 0.0
                for j in range(m):
                    total += math.exp(S[j] - L[i, j] - top)
                rows[k, first + i] = full - top - math.log(total)
        lp[k] = value


class Target:
    def __init__(self, family, structure, df):
        self.random, self.items = structure != "plain", ITEMS if structure == "crossed" else 0
        df = df.copy()
        df["level"] = df["g"].str[1:].astype(int)
        if self.random:
            df = df.sort_values("level", kind="stable")
        self.family, self.n = FAMILIES[family], len(df)
        self.X = np.ascontiguousarray(np.column_stack([np.ones(self.n), df["x"], df["z"]]))
        self.y = df["y"].to_numpy(float)
        self.ly, self.l1y = (np.log(self.y), np.log1p(-self.y)) if self.family == BETA else (np.zeros(self.n),) * 2
        self.first = np.append(np.unique(df["level"], return_index=True)[1], self.n).astype(np.int64)
        self.item = df["it"].str[1:].to_numpy(int) - 1 if self.items else np.zeros(self.n, int)
        self.d = 3 + self.items + self.random + (self.items > 0) + (2 if self.family == STUDENT else 1)

    def __call__(self, T):
        T = np.ascontiguousarray(np.atleast_2d(T))
        lp, rows = np.empty(len(T)), np.empty((len(T), self.n))
        evaluate(self.family, T, self.X, self.y, self.ly, self.l1y, self.first, self.random, self.item, self.items, lp, rows)
        lp[~np.isfinite(lp)] = -np.inf
        return lp, rows

    def start(self):
        t = np.zeros(self.d)
        link = (np.log(self.y + 0.5), self.ly - self.l1y, self.y)[self.family]
        t[:3] = np.linalg.lstsq(self.X, link, rcond=None)[0]
        scales = 3 + self.items
        t[scales:scales + self.random + (self.items > 0)] = -0.7
        if self.family == STUDENT:
            t[-2:] = np.log(np.std(link - self.X @ t[:3])), 1.5
        else:
            t[-1] = 1.0 if self.family == NEGBIN else 2.5
        return t


def gradient(f, x, h=1e-4):
    steps, d = np.eye(len(x)) * h, len(x)
    v = f(np.vstack([x[None], x + steps, x - steps]))
    return v[0], (v[1:d + 1] - v[d + 1:]) / (2 * h)


def hessian(f, x, h=3e-3):
    d, e = len(x), np.eye(len(x)) * h
    pairs = [(i, j) for i in range(d) for j in range(i, d)]
    v = f(np.array([p for i, j in pairs for p in (x + e[i] + e[j], x + e[i] - e[j], x - e[i] + e[j], x - e[i] - e[j])])).reshape(-1, 4)
    H = np.zeros((d, d))
    for (i, j), row in zip(pairs, v):
        H[i, j] = H[j, i] = (row[0] - row[1] - row[2] + row[3]) / (4 * h * h)
    return H


def reference(target, draws, seed=1, each=4, rounds=2):
    d, student, rng = target.d, target.family == STUDENT, np.random.default_rng(seed)
    df = 5 if target.items == 0 else 12
    bounds = [(-12, 12)] * d
    if student:
        bounds[-1] = (math.log(2) + 0.001, math.log(1000) - 0.001)

    # -log of the posterior, without row i if i >= 0
    def without(i):
        def f(T):
            lp, rows = target(T)
            v = rows[:, i] - lp if i >= 0 else -lp
            return np.where(np.isfinite(v), v, 1e10)
        return f

    def mode(f, x):
        return minimize(lambda t: gradient(f, t), x, jac=True, method="L-BFGS-B", bounds=bounds,
                        options=dict(maxiter=500, ftol=1e-12, gtol=1e-5)).x

    def proposal(f, x):
        x = x.copy()
        if student:  # the differences of the Hessian within the bounds of nu
            x[-1] = np.clip(x[-1], math.log(2) + 0.35, math.log(1000) - 0.35)
        w, Q = np.linalg.eigh(hessian(f, x))
        return x, Q / np.sqrt(np.maximum(w, 0.15)) * 1.15

    # With `centred`, the proposals are for the effects of the items themselves, not in units of their SD.
    def sample(proposals, count, centred=False):
        m = count // len(proposals)
        T = np.vstack([c + (rng.normal(size=(m, d)) / np.sqrt(rng.chisquare(df, m) / df)[:, None]) @ L.T for c, L in proposals])
        q = []
        for c, L in proposals:
            z = np.linalg.solve(L, (T - c).T)
            q.append(gammaln((df + d) / 2) - gammaln(df / 2) - 0.5 * d * np.log(df * np.pi) - np.linalg.slogdet(L)[1]
                     - 0.5 * (df + d) * np.log1p((z * z).sum(0) / df))
        lw = -logsumexp(np.array(q), axis=0)
        if centred:
            T[:, effects] /= np.exp(T[:, scale])[:, None]
            lw -= target.items * T[:, scale]
        inside = np.all(np.abs(T) < 14, axis=1)
        lp, rows = target(np.where(inside[:, None], T, 0))
        return np.where(inside, lp, -np.inf) + lw, rows, T

    effects, scale = slice(3, 3 + target.items), 4 + target.items
    x = mode(without(-1), target.start())
    proposals, used = [proposal(without(-1), x)], set()
    lw, rows, _ = sample(proposals, 4000)
    for r in range(rounds):  # the rows whose weights are the least even
        a = lw[:, None] - rows
        ess = 1 / np.exp(2 * (a - logsumexp(a, axis=0))).sum(0)
        for i in [i for i in np.argsort(ess) if i not in used][:each]:
            used.add(i)
            proposals.append(proposal(without(i), mode(without(i), x)))
        lw, rows, T = sample(proposals, 4000 if r < rounds - 1 else draws)
    for _ in range(3 if target.items else 0):
        T[:, effects] *= np.exp(T[:, scale])[:, None]
        proposals = []
        for i in [-1] + sorted(used):
            a = lw - rows[:, i] if i >= 0 else lw
            w = np.exp(a - logsumexp(a))
            centre = w @ T
            proposals.append((centre, np.linalg.cholesky((T - centre).T @ ((T - centre) * w[:, None])) * 1.1))
        lw, rows, T = sample(proposals, draws, True)
    full, left_out = logsumexp(lw), logsumexp(lw[:, None] - rows, axis=0)
    gap = (np.exp(lw - full)[:, None] - np.exp(lw[:, None] - rows - left_out)).sum(axis=1)
    return -2 * float((full - left_out).sum()), 2 * float(np.sqrt((gap ** 2).sum()))


if __name__ == "__main__":
    os.makedirs(DATA, exist_ok=True)
    models = {}
    for family, structure, n, outlier, seed in MODELS:
        name = f"{family}_{structure}_{n}_{outlier}"
        df = simulate(family, structure, n, outlier, seed)
        df.to_csv(os.path.join(DATA, name + ".tsv"), sep="\t", index=False, float_format="%.17g")
        draws = 54000 if structure != "crossed" else 400000 if family == "student" else 150000
        loo_ic, mcse = reference(Target(family, structure, df), draws)
        models[name] = {"family": family, "formula": FORMULAS[structure], "loo_ic": loo_ic, "loo_ic_mcse": mcse}
        print(name, models[name], flush=True)
    with open(os.path.join(HERE, "reference_loo_dispersion.json"), "w") as f:
        json.dump({"models": models}, f, indent=1)
        f.write("\n")
