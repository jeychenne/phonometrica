#!/usr/bin/env python3
# =====================================================================
# gen_reference_loo_mixed.py — LOO-IC and WAIC of binomial, Poisson and
# negative binomial models with one random term and several predictors,
# for test_loo_mixed.phon.
#
# Writes the data (test/data/loo_mixed/*.tsv) and
# reference_loo_mixed.json. Independent of the engine: the random effects
# of each group are integrated over on a regular grid in units of their
# SD, and the coefficients and the hyperparameters (log SDs, atanh of the
# correlation, log dispersion) by importance sampling from a multivariate
# t (7 degrees of freedom) with the mean and the covariance of the
# posterior, which come from a first sample around its mode. With p_i the
# probability of y_i given the coefficients, the hyperparameters and the
# other rows of its group,
#
#   elpd_loo_i = -log E[1 / p_i]            (posterior expectation)
#   lppd_i     =  log E[p(y_i | eta_i)]
#   p_waic_i   =  Var[log p(y_i | eta_i)]
#
# with the priors of the fit held fixed when an observation is left out.
# "mcse" is the standard error of LOO-IC and of WAIC over 20 batches of
# draws. On the 130 rows of Sonderegger's diatones data (7 coefficients),
# the same calculation gives an elpd of -52.368, and 130 refits in Stan
# without each row in turn -52.363.
#
# Priors: N(0, 5) on the intercept, N(0, 3) on the other coefficients,
# PC(1, 0.05) on the SDs, LKJ(1), Gamma(2, 0.1) on the dispersion.
#
# Run from anywhere: python3 gen_reference_loo_mixed.py (a few minutes)
# Requires numpy and scipy.
# =====================================================================

import json
import os
from multiprocessing import Pool

import numpy as np
from scipy.optimize import minimize
from scipy.special import gammaln, logsumexp

HERE = os.path.dirname(os.path.abspath(__file__))
DATA = os.path.join(HERE, "..", "..", "data", "loo_mixed")
DF = 7
CHUNK = 250

# name: family, rows, groups, predictors, random slope, outlier, draws, step
# of the grid of the random effects
MODELS = {
    "bin_p2": ("binomial", 130, 13, 2, False, False, 160000, 0.25),
    "bin_p6": ("binomial", 130, 13, 6, False, False, 160000, 0.25),
    "bin_p9": ("binomial", 130, 13, 9, False, False, 160000, 0.25),
    "bin_groups_of_4": ("binomial", 200, 50, 4, False, False, 120000, 0.25),
    "pois_p6": ("poisson", 100, 20, 6, False, False, 120000, 0.1),
    "pois_outlier": ("poisson", 100, 20, 6, False, True, 120000, 0.1),
    "negbin": ("negbin", 120, 12, 6, False, False, 120000, 0.1),
    "bin_slope": ("binomial", 200, 20, 4, True, False, 120000, 0.5),
}


def simulate(name, seed):
    family, n, G, q, slope, outlier, _, _ = MODELS[name]
    rng = np.random.default_rng(seed)
    X = np.round(rng.standard_normal((n, q)), 3)
    g = np.repeat(np.arange(G), n // G)
    b = np.where(np.arange(q) % 2 == 0, 1.0, -1.0) * (min(1, 1.6 / np.sqrt(q)) if family == "binomial" else 0.3)
    eta = X @ b + rng.standard_normal(G)[g] * (1.0 if family == "binomial" else 0.6)
    if slope:
        eta = eta + 0.8 * rng.standard_normal(G)[g] * X[:, 0]
    if family == "binomial":
        y = rng.binomial(1, 1 / (1 + np.exp(1.2 - eta)))
    elif family == "poisson":
        y = rng.poisson(np.exp(0.7 + eta))
    else:
        mu = np.exp(1 + eta)
        y = rng.negative_binomial(2, 2 / (2 + mu))
    if outlier:
        y[7] = 30
    return X, g, y


def log_lik(family, y, eta, disp):
    """y: rows; eta: draws x rows x nodes; disp: log dispersion of each draw."""
    y = y[None, :, None]
    if family == "binomial":
        return -np.logaddexp(0, (1 - 2 * y) * eta)
    if family == "poisson":
        return y * eta - np.exp(eta) - gammaln(y + 1)
    size = np.exp(disp)[:, None, None]
    log_total = np.logaddexp(np.log(size), eta)
    return (gammaln(y + size) - gammaln(size) - gammaln(y + 1) + size * (np.log(size) - log_total) + y * (eta - log_total))


class Target:
    def __init__(self, name):
        self.name = name
        self.family, n, self.G, q, self.slope, _, self.draws, step = MODELS[name]
        X, self.g, self.y = simulate(name, 20261231)
        self.X = np.column_stack([np.ones(n), X])
        self.p = q + 1
        self.d = self.p + (3 if self.slope else 1) + (self.family == "negbin")
        z = np.arange(-7, 7 + step / 2, step)
        if self.slope:
            z0, z1 = (a.ravel() for a in np.meshgrid(z, z, indexing="ij"))
            keep = z0 ** 2 + z1 ** 2 < 42
            self.z = np.stack([z0[keep], z1[keep]])
            self.lw = -0.5 * (self.z ** 2).sum(0) - np.log(2 * np.pi) + 2 * np.log(step)
        else:
            self.z = z[None, :]
            self.lw = -0.5 * z ** 2 - 0.5 * np.log(2 * np.pi) + np.log(step)

    def evaluate(self, t, pointwise=True):
        """Log posterior of the draws t (rows), and per draw and observation log p_i, log E[p], E[l], E[l^2]."""
        m, p = len(t), self.p
        rate = -np.log(0.05)
        lp = -0.5 * (t[:, 0] / 5) ** 2 - 0.5 * ((t[:, 1:p] / 3) ** 2).sum(1)
        sd0 = np.exp(t[:, p])
        lp = lp + t[:, p] - rate * sd0
        u = sd0[:, None] * self.z[0][None, :]
        v = None
        if self.slope:
            sd1, rho = np.exp(t[:, p + 1]), np.tanh(t[:, p + 2])
            lp = lp + t[:, p + 1] - rate * sd1 + np.log1p(-rho ** 2)   # LKJ(1): uniform rho
            v = (sd1 * rho)[:, None] * self.z[0][None, :] + (sd1 * np.sqrt(1 - rho ** 2))[:, None] * self.z[1][None, :]
        disp = t[:, -1]
        if self.family == "negbin":
            lp = lp + 2 * disp - 0.1 * np.exp(disp)
        eta0 = t[:, :p] @ self.X.T
        out = [np.empty((m, len(self.y))) for _ in range(4)]
        for k in range(self.G):
            r = np.flatnonzero(self.g == k)
            eta = eta0[:, r, None] + u[:, None, :]
            if self.slope:
                eta = eta + self.X[r, 1][None, :, None] * v[:, None, :]
            ll = log_lik(self.family, self.y[r], eta, disp)
            total = ll.sum(1) + self.lw
            full = logsumexp(total, axis=1)
            lp = lp + full
            if not pointwise:
                continue
            w = np.exp(total - full[:, None])
            for a, i in enumerate(r):
                l = ll[:, a]
                out[0][:, i] = full - logsumexp(total - l, axis=1)
                out[1][:, i] = logsumexp(total - full[:, None] + l, axis=1)
                out[2][:, i] = (w * l).sum(1)
                out[3][:, i] = (w * l * l).sum(1)
        return lp, out


def chunk(args):
    name, seed, m, L, df = args
    target = Target(name)
    rng = np.random.default_rng(seed)
    d = len(m)
    u = rng.standard_normal((CHUNK, d)) * np.sqrt(df / rng.chisquare(df, CHUNK))[:, None]
    t = m + u @ L.T
    lp, out = target.evaluate(t)
    lw = lp + 0.5 * (df + d) * np.log1p((u ** 2).sum(1) / df)
    return t, lw, [logsumexp(lw[:, None] - out[0], axis=0), logsumexp(lw[:, None] + out[1], axis=0)], \
        [np.exp(lw - lw.max()) @ out[2], np.exp(lw - lw.max()) @ out[3]]


def criteria(parts):
    top = max(c[1].max() for c in parts)
    lw = np.concatenate([c[1] for c in parts])
    log_sum = logsumexp(lw)
    loo = logsumexp([c[2][0] for c in parts], axis=0) - log_sum
    lppd = logsumexp([c[2][1] for c in parts], axis=0) - log_sum
    e1, e2 = (sum(np.exp(c[1].max() - top) * c[3][j] for c in parts) / np.exp(log_sum - top) for j in (0, 1))
    w = np.exp(lw - log_sum)
    return 2 * loo, -2 * (lppd - (e2 - e1 ** 2)), 1 / (w ** 2).sum()


def reference(pool, name):
    target = Target(name)
    f = lambda v: -target.evaluate(v[None, :], False)[0][0]
    start = np.zeros(target.d)
    o = minimize(f, start, method="BFGS", options={"gtol": 1e-4})
    m, V = o.x, 2 * o.hess_inv
    for seed in range(3):   # the proposal: mean and covariance of the posterior
        parts = pool.map(chunk, [(name, [1, seed, c], m, np.linalg.cholesky(V), 5) for c in range(24)])
        t, lw = np.concatenate([c[0] for c in parts]), np.concatenate([c[1] for c in parts])
        w = np.exp(lw - logsumexp(lw))
        m = w @ t
        V = 1.15 * (t - m).T @ (w[:, None] * (t - m))
    parts = pool.map(chunk, [(name, [2, c], m, np.linalg.cholesky(V), DF) for c in range(target.draws // CHUNK)])
    loo, waic, ess = criteria(parts)
    size = len(parts) // 20
    batches = [criteria(parts[a * size:(a + 1) * size]) for a in range(20)]
    se = lambda j: float(np.std([b[j].sum() for b in batches], ddof=1) / np.sqrt(20))
    os.makedirs(DATA, exist_ok=True)
    names = ["X%d" % (j + 1) for j in range(target.p - 1)]
    with open(os.path.join(DATA, name + ".tsv"), "w") as out:
        out.write("\t".join(["y"] + names + ["g"]) + "\n")
        for i in range(len(target.y)):
            out.write("\t".join([str(int(target.y[i]))] + ["%g" % v for v in target.X[i, 1:]] + ["g%03d" % target.g[i]]) + "\n")
    print("%-16s LOO-IC %9.3f (%.3f)  WAIC %9.3f (%.3f)  effective sample size %.0f of %d" % (
        name, loo.sum(), se(0), waic.sum(), se(1), ess, len(parts) * CHUNK), flush=True)
    return {"family": target.family, "formula": "y ~ " + " + ".join(names) + (" + (1 + X1 | g)" if target.slope else " + (1 | g)"),
            "n": len(target.y), "loo_ic": float(loo.sum()), "loo_ic_mcse": se(0), "waic": float(waic.sum()), "waic_mcse": se(1),
            "elpd_loo_i": [round(float(-0.5 * v), 4) for v in loo]}


if __name__ == "__main__":
    os.environ.setdefault("OMP_NUM_THREADS", "1")
    with Pool(max(1, min(12, os.cpu_count() - 2))) as pool:
        models = {name: reference(pool, name) for name in MODELS}
    with open(os.path.join(HERE, "reference_loo_mixed.json"), "w") as out:
        json.dump({"models": models}, out, indent=1)
        out.write("\n")
