#!/usr/bin/env python3
"""References of test_large_covariance.phon, called by gen_reference_large_covariance.R:

    python3 gen_reference_large_covariance.py <folder with the draws from Stan>

Writes reference_large_covariance.json:
- mean, SD and 95 % interval of the coefficients, SDs and correlations, from the draws of Stan;
- for the binary and count models, LOO-IC and WAIC as calculated in R from the same draws;
- for the Gaussian models, LOO-IC and WAIC, exact given each draw of the SDs and correlations (4,000 of them), and the log
  marginal likelihood, by importance sampling (40,000 draws) from a multivariate t fitted to the draws of Stan, in the
  logarithms of the SDs and the coordinates of the partial correlations, each one bent to have the marginal distribution of
  these draws. The coefficients and the random effects are integrated exactly.

No part of Phonometrica is used.
"""
import glob
import json
import os
import re
import sys
from concurrent.futures import ProcessPoolExecutor

os.environ.setdefault("OPENBLAS_NUM_THREADS", "1")
import numpy as np
import pandas as pd
from scipy.linalg import solve_triangular
from scipy.special import gammaln, logsumexp
from scipy.stats import norm

HERE = os.path.dirname(os.path.abspath(__file__))
DATA = os.environ.get("LARGE_COVARIANCE_DATA", os.path.join(HERE, "..", "..", "data", "large_covariance"))
RATE = -np.log(0.05)   # of the exponential priors of the SDs
ETA = 2.0              # of the LKJ priors


class Gaussian:
    """log p(y, SDs, correlations) of a Gaussian model, and LOO and WAIC given them."""

    def __init__(self, name, q):
        d = pd.read_csv(os.path.join(DATA, name + ".tsv"), sep="\t")
        self.y = d.y.values
        self.q = q
        X = np.column_stack([np.ones(len(d))] + [d[c].values for c in d.columns if re.match(r"X\d", c)])
        # V = s2 I + A A', A = F C: F holds the columns of the coefficients and of the effects of every level, C the
        # Cholesky factors of their prior covariances.
        self.n, self.p = X.shape
        self.levels = [d[g].nunique() for g in ("s", "w")]
        F = [X]
        for g, k in zip(("s", "w"), q):
            at = pd.factorize(d[g], sort=True)[0]
            F.append(np.concatenate([X[:, :k] * (at == j)[:, None] for j in range(at.max() + 1)], axis=1))
        self.F = np.concatenate(F, axis=1)
        self.FF, self.Fy, self.yy = self.F.T @ self.F, self.F.T @ self.y, self.y @ self.y
        self.prior_sd = np.array([5.0] + [3.0] * (self.p - 1))

    def factor(self, sds, cors):
        C = np.zeros((self.F.shape[1],) * 2)
        C[np.arange(self.p), np.arange(self.p)] = self.prior_sd
        pos = self.p
        for J, q, sd, R in zip(self.levels, self.q, sds, cors):
            L = sd[:, None] * np.linalg.cholesky(R)
            for _ in range(J):
                C[pos:pos + q, pos:pos + q] = L
                pos += q
        return C

    def unpack(self, t):
        """SDs, correlation matrices, residual SD and log Jacobian (with the priors) from unbounded coordinates."""
        sds, cors, pos, lp = [], [], 0, 0.0
        for q in self.q:
            sd = np.exp(t[pos:pos + q])
            lp += t[pos:pos + q].sum() + q * np.log(RATE) - RATE * sd.sum()
            pos += q
            # Canonical partial correlations: under LKJ(eta), each (1 + r) / 2 is Beta(b, b), all independent
            # (Lewandowski, Kurowicka & Joe 2009).
            L = np.zeros((q, q))
            L[0, 0] = 1.0
            for i in range(1, q):
                left = 1.0
                for j in range(i):
                    r = np.tanh(t[pos])
                    b = ETA + 0.5 * (q - 2 - j)
                    lp += b * (np.log1p(r) + np.log1p(-r)) - (2 * b - 1) * np.log(2.0) + gammaln(2 * b) - 2 * gammaln(b)
                    L[i, j] = r * np.sqrt(left)
                    left -= L[i, j] ** 2
                    pos += 1
                L[i, i] = np.sqrt(max(left, 0.0))
            sds.append(sd)
            cors.append(L @ L.T)
        sigma = np.exp(t[pos])
        return sds, cors, sigma, lp + t[pos] + np.log(RATE) - RATE * sigma

    def log_density(self, t):
        sds, cors, sigma, lp = self.unpack(t)
        C, s2 = self.factor(sds, cors), sigma ** 2
        L = np.linalg.cholesky(np.eye(len(C)) + C.T @ self.FF @ C / s2)
        e = solve_triangular(L, C.T @ self.Fy, lower=True) / sigma
        log_det = self.n * np.log(s2) + 2 * np.log(np.diag(L)).sum()
        return lp - 0.5 * ((self.yy - e @ e) / s2 + log_det + self.n * np.log(2 * np.pi))

    def criteria(self, t):
        """log p(y_i | the other observations), and the log of the mean, the mean and the variance of p and log p(y_i | eta)."""
        sds, cors, sigma, _ = self.unpack(t)
        C, s2 = self.factor(sds, cors), sigma ** 2
        L = np.linalg.cholesky(np.eye(len(C)) + C.T @ self.FF @ C / s2)
        B = solve_triangular(L, (self.F @ C).T, lower=True) / sigma   # V⁻¹ = (I − B'B) / s2
        a, v = (self.y - B.T @ (B @ self.y)) / s2, s2 / (1 - (B ** 2).sum(0))
        loo = -0.5 * np.log(2 * np.pi * v) - 0.5 * (a * v) ** 2 / v
        e, w = s2 * a, np.maximum(s2 - s2 ** 2 / v, 0)   # y − E(eta | y), Var(eta | y)
        density = -0.5 * np.log(2 * np.pi * (w + s2)) - 0.5 * e ** 2 / (w + s2)
        mean = -0.5 * np.log(2 * np.pi * s2) - (e ** 2 + w) / (2 * s2)
        return np.stack([loo, density, mean, (w ** 2 + 2 * w * e ** 2) / (2 * s2 ** 2)])


def coordinates(a, q):
    """The unbounded coordinates of the draws of Stan."""
    out = []
    for g, k in zip("sw", q):
        names = ["Intercept"] + [f"X{i}" for i in range(1, k)]
        out += [np.log(a[f"sd({n}|{g})"].values) for n in names]
        if k == 1:
            continue
        R = np.ones((len(a), k, k))
        for i in range(k):
            for j in range(i):
                R[:, i, j] = R[:, j, i] = a[f"cor({names[j]},{names[i]}|{g})"].values
        L = np.linalg.cholesky(R)
        for i in range(1, k):
            left = np.ones(len(a))
            for j in range(i):
                out.append(np.arctanh(L[:, i, j] / np.sqrt(left)))
                left = left - L[:, i, j] ** 2
    out.append(np.log(a["sd(residual)"].values))
    return np.column_stack(out)


def init(name, q):
    global MODEL
    MODEL = Gaussian(name, q)


def density(t):
    return MODEL.log_density(t)


def criteria(t):
    return MODEL.criteria(t)


def log_marginal(pool, T, rng, draws=40000, df=20):
    knots = np.linspace(-2.5, 2.5, 11)
    q = np.quantile(T, norm.cdf(knots), axis=0)
    h = knots[1] - knots[0]
    slope = np.vstack([q[1:2] - q[:1], np.diff(q, axis=0), q[-1:] - q[-2:-1]]) / h

    def piece(x, at):
        return np.stack([np.searchsorted(at[:, j], x[:, j]) for j in range(x.shape[1])], 1)

    col = np.arange(T.shape[1])

    def back(x):
        k = piece(x, q)
        base = np.maximum(k - 1, 0)
        s = slope[k, col]
        return knots[base] + (x - q[base, col]) / s, -np.log(s).sum(1)

    z, _ = back(T)
    m, L = z.mean(0), np.linalg.cholesky(np.cov(z.T))
    d = len(m)
    e = rng.standard_normal((draws, d)) / np.sqrt(rng.chisquare(df, draws) / df)[:, None]
    z = m + e @ L.T
    k = np.searchsorted(knots, z)
    base = np.maximum(k - 1, 0)
    x = q[base, col] + (z - knots[base]) * slope[k, col]
    lq = (gammaln((df + d) / 2) - gammaln(df / 2) - d / 2 * np.log(df * np.pi) - np.log(np.diag(L)).sum()
          - (df + d) / 2 * np.log1p((e ** 2).sum(1) / df) + back(x)[1])
    r = np.array(list(pool.map(density, x, chunksize=100))) - lq
    w = np.exp(r - r.max())
    return logsumexp(r) - np.log(draws), w.std() / w.mean() / np.sqrt(draws), w.sum() ** 2 / (w ** 2).sum()


def main(work):
    info = {}
    for f in glob.glob(os.path.join(work, "info_*.json")):
        info.update(json.load(open(f)))
    path = os.path.join(HERE, "reference_large_covariance.json")
    out = json.load(open(path)) if os.path.exists(path) else {"models": {}}
    for name, model in sorted(info.items()):
        a = pd.read_csv(os.path.join(work, name + ".tsv"), sep="\t")
        ref = {"family": model["family"], "formula": model["formula"], "coef": {}, "hyper": {}}
        for c in a.columns:
            part, key = ("coef", c[2:]) if c.startswith("b ") else ("hyper", c)
            lo, hi = np.quantile(a[c], [0.025, 0.975])
            ref[part][key] = [round(float(v), 6) for v in (a[c].mean(), a[c].std(), lo, hi)]
        if model["family"] == "gaussian":
            q = (model["q1"], model["q2"])
            T = coordinates(a, q)
            with ProcessPoolExecutor(initializer=init, initargs=(name, q)) as pool:
                C = np.array(list(pool.map(criteria, T[:: len(T) // 4000], chunksize=50)))
                # A value per quarter of the draws (a chain each), for the error.
                def ic(C):
                    S = np.log(len(C))
                    loo = -(logsumexp(-C[:, 0], axis=0) - S).sum()
                    waic = (logsumexp(C[:, 1], axis=0) - S).sum() - (C[:, 3].mean(0) + C[:, 2].var(0)).sum()
                    return -2 * np.array([loo, waic])
                whole, parts = ic(C), np.array([ic(c) for c in np.array_split(C, 4)])
                lml, se, ess = log_marginal(pool, T, np.random.default_rng(20270101))
            mcse = parts.std(0, ddof=1) / 2
            ref.update(loo_ic=round(float(whole[0]), 3), loo_ic_mcse=round(float(mcse[0]), 3), waic=round(float(whole[1]), 3),
                       log_marginal=round(float(lml), 4), log_marginal_se=round(float(se), 4))
            print(name, "LOO-IC %.2f (%.2f) WAIC %.2f (%.2f) log marginal %.3f (SE %.3f, ESS %.0f)" % (whole[0], mcse[0], whole[1], mcse[1], lml, se, ess))
        else:
            ref.update({k: model[k] for k in ("loo_ic", "loo_ic_mcse", "waic")})
        out["models"][name] = ref
    with open(path, "w") as f:
        json.dump(out, f, indent=1, sort_keys=True)
        f.write("\n")


if __name__ == "__main__":
    main(sys.argv[1])
