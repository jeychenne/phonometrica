#!/usr/bin/env python3
# =====================================================================
# gen_reference_loo_several.py — second step of gen_reference_loo_several.R
# (which runs it): reference_loo_several.json from the draws of Stan.
#
#   python3 gen_reference_loo_several.py <folder of the draws>
#
# LOO-IC. The ratios 1/p(y_i | draw) have a heavy tail where the level of an
# observation has few rows. So, for each random intercept in turn, the effect
# of the level of the observation is integrated over by quadrature given the
# rest of the draw, which gives 1/p(y_i | the rest of the level, the other
# effects); the estimate with the lowest Pareto k is kept (that without
# integration included). On two models, refitting without each observation in
# turn gave the same LOO-IC within 0.2.
#
# WAIC: from the draws. SDs of the random effects: their posterior mean and SD.
#
# Log marginal likelihood of bin_nested, where the two terms are nested: both
# integrated over by quadrature, the coefficients and the SDs by importance
# sampling from a t distribution with 5 degrees of freedom.
#
# The standard errors (*_mcse) are those of 20 batches of draws.
#
# No part of Phonometrica is used.
# =====================================================================

import glob, json, os, sys
from math import lgamma, log, pi
import numba as nb
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
DATA = os.path.join(HERE, "..", "..", "data", "loo_several")
BINOMIAL, POISSON, NEGBIN = 1, 2, 3


def nodes(m):
    x, w = np.polynomial.hermite_e.hermegauss(m)
    return x, np.log(w / w.sum())


@nb.njit
def loglik(fam, y, eta, disp, lgy):
    if fam == BINOMIAL:
        t = (1 - 2 * y) * eta
        return -(t + np.log1p(np.exp(-t))) if t > 0 else -np.log1p(np.exp(t))
    if fam == POISSON:
        return y * eta - np.exp(eta) - lgy
    hi, lo = max(np.log(disp), eta), min(np.log(disp), eta)
    total = hi + np.log1p(np.exp(lo - hi))
    return lgamma(y + disp) - lgamma(disp) - lgy + disp * (np.log(disp) - total) + y * (eta - total)


@nb.njit
def score_info(fam, y, eta, disp):
    if fam == BINOMIAL:
        p = 1 / (1 + np.exp(-eta))
        return y - p, p * (1 - p)
    mu = np.exp(eta)
    if fam == POISSON:
        return y - mu, mu
    return (y - mu) * disp / (disp + mu), (y + disp) * disp * mu / (disp + mu) ** 2


@nb.njit(parallel=True)
def pointwise(fam, y, eta, disp, lgy):
    S, n = eta.shape
    out = np.empty((n, S))
    for s in nb.prange(S):
        for i in range(n):
            out[i, s] = loglik(fam, y[i], eta[s, i], disp[s], lgy[i])
    return out


@nb.njit(parallel=True)
def level_integrated(fam, y, eta, u, sd, disp, lgy, order, start, gx, glw):
    """log p(y_i | the other rows of its level, the other effects), for every row and draw."""
    S, n = eta.shape
    J, M = len(start) - 1, len(gx)
    out = np.empty((n, S))
    for s in nb.prange(S):
        h = np.empty(M)
        for j in range(J):
            rows = order[start[j]:start[j + 1]]
            nr = len(rows)
            at = np.empty((nr, M))
            base, mode, whole = u[s, j], u[s, j], 0.0
            large = nr > 12   # one rule for the level, divided by the row
            for skip in range(-1, 0 if large else nr):
                v, H = mode, 1.0
                for _ in range(60):
                    g, H = -v / sd[s] ** 2, 1 / sd[s] ** 2
                    for b in range(nr):
                        if b != skip:
                            a1, a2 = score_info(fam, y[rows[b]], eta[s, rows[b]] - base + v, disp[s])
                            g += a1
                            H += a2
                    step = max(-2.0, min(2.0, g / H))
                    v += step
                    if abs(step) < 1e-9:
                        break
                if skip == -1:
                    mode = v
                scale = 1 / np.sqrt(H)
                for m in range(M):
                    t = v + scale * gx[m]
                    h[m] = glw[m] + 0.5 * gx[m] ** 2 - 0.5 * (t / sd[s]) ** 2
                    for b in range(nr):
                        if b != skip:
                            at[b, m] = loglik(fam, y[rows[b]], eta[s, rows[b]] - base + t, disp[s], lgy[rows[b]])
                            h[m] += at[b, m]
                top = h.max()
                value = top + np.log(np.exp(h - top).sum()) + np.log(scale)
                if skip >= 0:
                    out[rows[skip], s] = whole - value
                    continue
                whole = value
                if large:
                    for b in range(nr):
                        t2 = (h - at[b]).max()
                        out[rows[b], s] = value - (t2 + np.log(np.exp(h - at[b] - t2).sum()) + np.log(scale))
    return out


def gpd_fit(x):
    """Zhang & Stephens (2009), with the prior of Vehtari et al. (2024)."""
    n, M = len(x), 30 + int(len(x) ** 0.5)
    theta = 1 / x[-1] + (1 - np.sqrt(M / (np.arange(1, M + 1) - 0.5))) / 3 / x[int(n / 4 + 0.5) - 1]
    k = np.array([np.mean(np.log1p(-t * x)) for t in theta])
    l = n * (np.log(-theta / k) - k - 1)
    w = np.array([1 / np.exp(l - v).sum() for v in l])
    t = (theta * w).sum()
    k = np.mean(np.log1p(-t * x))
    return (k * n + 5) / (n + 10), -k / t


def psis(logp):
    """The smoothed log ratios of leaving the row out, and their Pareto k."""
    lr = -logp - (-logp).max()
    S = len(lr)
    M = int(np.ceil(min(0.2 * S, 3 * np.sqrt(S))))
    order = np.argsort(lr)
    cut, tail = np.exp(lr[order[S - M - 1]]), order[S - M:]
    k, sigma = gpd_fit(np.exp(lr[tail]) - cut)
    q = (np.arange(M) + 0.5) / M
    lr[tail] = np.minimum(np.log(sigma * np.expm1(-k * np.log1p(-q)) / k + cut), 0)
    return lr, k


def lse(a):
    return a.max() + np.log(np.exp(a - a.max()).sum())


def read_set(work, name, info):
    raw = open(os.path.join(work, name + ".bin"), "rb").read()
    S, C, P, K, fam, corr = np.frombuffer(raw[:24], np.int32)
    a = np.frombuffer(raw[24:], np.float64).reshape(C, S).T
    rows = [l.rstrip("\n").split("\t") for l in open(os.path.join(DATA, name + ".tsv"))]
    col = {c: [r[j] for r in rows[1:]] for j, c in enumerate(rows[0])}
    y = np.array(col["y"], float)
    X = np.column_stack([np.ones(len(y))] + [np.array(col[f"X{j + 1}"], float) for j in range(P - 1)])
    index = [np.unique(col[c], return_inverse=True)[1] for c in info["terms"]]
    Z, single = [np.ones(len(y)) for _ in index], [True] * len(index)
    if corr:   # the slope of X1 is the second block
        index, Z, single = [index[0]] + index, [Z[0], X[:, 1]] + Z[1:], [False, False] + single[1:]
    J = [i.max() + 1 for i in index]
    at = np.cumsum([P + K] + J)
    u = [np.ascontiguousarray(a[:, at[k]:at[k + 1]]) for k in range(K)]
    eta = a[:, :P] @ X.T
    for k in range(K):
        eta += u[k][:, index[k]] * Z[k]
    disp = a[:, -1].copy() if fam == NEGBIN else np.ones(S)
    return dict(fam=int(fam), y=y, X=X, eta=eta, u=u, beta=a[:, :P], sd=a[:, P:P + K], disp=disp, index=index, single=single)


def criteria(d):
    fam, y, eta = d["fam"], d["y"], d["eta"]
    S, n = eta.shape
    lgy = np.array([lgamma(v + 1) for v in y]) if fam != BINOMIAL else np.zeros(n)
    gx, glw = nodes(21)
    L = pointwise(fam, y, eta, d["disp"], lgy)
    estimates = [L]
    for k, idx in enumerate(d["index"]):
        if d["single"][k]:
            start = np.concatenate([[0], np.cumsum(np.bincount(idx))])
            estimates.append(level_integrated(fam, y, eta, d["u"][k], d["sd"][:, k].copy(), d["disp"], lgy,
                                              np.argsort(idx, kind="stable"), start, gx, glw))
    mix = np.arange(S).reshape(4, -1).T.ravel()   # the four chains interleaved
    elpd, batches, kmax = np.empty(n), np.empty((20, n)), -np.inf
    for i in range(n):
        lr, k, A = min(((*psis(A[i]), A[i]) for A in estimates), key=lambda t: t[1])
        elpd[i], kmax = lse(lr + A) - lse(lr), max(kmax, k)
        b = -A[mix].reshape(20, -1)
        m = b.max(1, keepdims=True)
        batches[:, i] = -(m[:, 0] + np.log(np.exp(b - m).mean(1)))
    lppd = np.array([lse(l) for l in L]) - log(S)
    Lb = L[:, mix].reshape(n, 20, -1)
    wb = -2 * (np.log(np.exp(Lb).mean(2)) - Lb.var(2)).sum(0)
    return dict(loo_ic=-2 * elpd.sum(), loo_ic_mcse=2 * batches.sum(1).std(ddof=1) / 20 ** 0.5,
                waic=-2 * (lppd - L.var(1)).sum(), waic_mcse=wb.std(ddof=1) / 20 ** 0.5, max_pareto_k=kmax)


@nb.njit(parallel=True)
def nested_loglik(beta, sd, X, y, inner, outer, gx, glw):
    """log p(y | β, SDs) of a binomial model: `inner` the level of each row, `outer` the level of each inner level."""
    N, M, W, G = len(beta), len(gx), len(outer), outer.max() + 1
    out = np.empty(N)
    for s in nb.prange(N):
        by_outer = np.zeros((G, M))
        for m in range(M):
            h = np.zeros((W, M))
            for i in range(len(y)):
                eta = sd[s, 0] * gx[m]
                for j in range(X.shape[1]):
                    eta += X[i, j] * beta[s, j]
                for r in range(M):
                    h[inner[i], r] += loglik(BINOMIAL, y[i], eta + sd[s, 1] * gx[r], 1.0, 0.0)
            for j in range(W):
                v = h[j] + glw
                by_outer[outer[j], m] += v.max() + np.log(np.exp(v - v.max()).sum())
        total = 0.0
        for g in range(G):
            v = by_outer[g] + glw
            total += v.max() + np.log(np.exp(v - v.max()).sum())
        out[s] = total
    return out


def nested_log_marginal(d, draws=40000):
    outer_of_row, inner = d["index"]
    outer = np.array([outer_of_row[inner == j][0] for j in range(inner.max() + 1)])
    assert all((outer_of_row[inner == j] == outer[j]).all() for j in range(len(outer)))
    P = d["X"].shape[1]
    T = np.column_stack([d["beta"], np.log(d["sd"])])
    dim, mu, L = T.shape[1], T.mean(0), 1.1 * np.linalg.cholesky(np.cov(T.T))
    rng = np.random.default_rng(20270110)
    t = rng.standard_normal((draws, dim)) / np.sqrt(rng.chisquare(5, draws) / 5)[:, None]
    D = mu + t @ L.T
    beta, sd = np.ascontiguousarray(D[:, :P]), np.exp(D[:, P:])
    log_q = lgamma((5 + dim) / 2) - lgamma(2.5) - dim / 2 * log(5 * pi) - np.log(np.diag(L)).sum() \
        - (5 + dim) / 2 * np.log1p((t ** 2).sum(1) / 5)
    scale, rate = np.array([5.0] + [3.0] * (P - 1)), -log(0.05)
    prior = (-0.5 * (beta / scale) ** 2 - np.log(scale) - 0.5 * log(2 * pi)).sum(1) + (log(rate) - rate * sd + D[:, P:]).sum(1)
    l = nested_loglik(beta, sd, d["X"], d["y"], inner, outer, *nodes(41)) + prior - log_q
    w = np.exp(l - l.max())
    return dict(log_marginal=l.max() + log(w.mean()), log_marginal_mcse=w.std() / w.mean() / draws ** 0.5)


def main(work):
    info = {}
    for f in sorted(glob.glob(os.path.join(work, "info_*.json"))):
        info.update(json.load(open(f)))
    models = {}
    for name in sorted(info):
        d = read_set(work, name, info[name])
        r = dict(family=info[name]["family"], formula=info[name]["formula"], n=len(d["y"]), **criteria(d))
        labels = [f"sd(Intercept|{c})" for c in info[name]["terms"]]
        if not d["single"][0]:
            labels.insert(1, f"sd(X1|{info[name]['terms'][0]})")
        r["hyper"] = {l: dict(mean=d["sd"][:, k].mean(), sd=d["sd"][:, k].std(ddof=1)) for k, l in enumerate(labels)}
        if name == "bin_nested":
            r.update(nested_log_marginal(d))
        models[name] = r
        print(name, {k: (round(v, 3) if isinstance(v, float) else v) for k, v in r.items() if k not in ("formula", "hyper")}, flush=True)
    with open(os.path.join(HERE, "reference_loo_several.json"), "w") as f:
        json.dump(dict(models=models), f, indent=1)
        f.write("\n")


if __name__ == "__main__":
    main(sys.argv[1])
