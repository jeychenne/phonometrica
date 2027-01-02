#!/usr/bin/env python3
# =====================================================================
# gen_reference_glm_large.py — exact posteriors, LOO-IC and WAIC of a
# Poisson model with 3900 rows and of a binomial model with 5000 rows and
# 12 successes, and posterior of a binomial model with 1000 rows and 30
# coefficients, for test_glm_large.phon.
#
# Writes the data (test/data/glm_large/*.tsv) and
# reference_glm_large.json. The first two, without a sampler: the
# posterior of the two coefficients under independent normal priors is integrated on a grid
# (the trapezoidal rule over 9 posterior SDs on either side, along each
# coefficient; the grid of the other one follows its conditional mean).
# The bounds come from the distribution function of each coefficient, a
# spline of its marginal density. The criteria are those of
# gen_reference_loo_sparse.py. The third one, by importance sampling: 1.2
# million draws of a multivariate t around the mode, written here
# independently of the engine (effective size about 490,000, error of a bound
# below 0.01 SD).
#
# Run from anywhere: python3 gen_reference_glm_large.py
# Requires numpy and scipy (about a minute).
# =====================================================================

import json
import os

import numpy as np
from scipy.interpolate import CubicSpline
from scipy.special import expit, gammaln

HERE = os.path.dirname(os.path.abspath(__file__))
DATA = os.path.join(HERE, "..", "..", "data", "glm_large")
PRIOR_SD = np.array([5.0, 5.0])
MANY_PRIOR_SD = 2.5


def pointwise(family, y, eta):
    if family == "binomial":
        return y * eta - np.logaddexp(0, eta)
    return y * eta - np.exp(eta) - gammaln(y + 1)


def log_posterior(family, x, y, b0, b1):
    """At the points (b0, b1), without constants; rows with the same x and y are counted once."""
    rows, count = np.unique(np.stack([x, y]), axis=1, return_counts=True)
    total = -0.5 * ((b0 / PRIOR_SD[0]) ** 2 + (b1 / PRIOR_SD[1]) ** 2)
    for (xi, yi), c in zip(rows.T, count):
        total = total + c * pointwise(family, yi, b0 + b1 * xi)
    return total


def exact(family, x, y):
    X = np.stack([np.ones_like(x), x], 1)
    b = np.array([np.log(y.mean() / (1 - y.mean() if family == "binomial" else 1)), 0.0])
    for _ in range(100):
        eta = X @ b
        mu = expit(eta) if family == "binomial" else np.exp(eta)
        w = mu * (1 - mu) if family == "binomial" else mu
        H = (X.T * w) @ X + np.diag(1 / PRIOR_SD**2)
        b = b + np.linalg.solve(H, X.T @ (y - mu) - b / PRIOR_SD**2)
    V = np.linalg.inv(H)
    sd = np.sqrt(np.diag(V))
    z = np.linspace(-9, 9, 181)
    out = {"mean": [], "sd": [], "lower": [], "upper": []}
    for j in (0, 1):
        k = 1 - j
        a = b[j] + sd[j] * z
        cond_sd = np.sqrt(V[k, k] - V[k, j] ** 2 / V[j, j])
        other = b[k] + V[k, j] / V[j, j] * (a[:, None] - b[j]) + cond_sd * z[None, :]
        A = np.broadcast_to(a[:, None], other.shape)
        lp = log_posterior(family, x, y, *((A, other) if j == 0 else (other, A)))
        post = np.exp(lp - lp.max())
        density = post.sum(1)
        mean = (density * a).sum() / density.sum()
        cdf = CubicSpline(a, density).antiderivative()
        fine = np.linspace(a[0], a[-1], 400001)
        q = np.interp([0.025, 0.975], cdf(fine) / cdf(a[-1]), fine)
        out["mean"].append(mean)
        out["sd"].append(np.sqrt((density * (a - mean) ** 2).sum() / density.sum()))
        out["lower"].append(q[0])
        out["upper"].append(q[1])
    # The criteria, on the last grid (b0 along the columns, b1 along the rows).
    post /= post.sum()
    loo = waic = 0.0
    rows, count = np.unique(np.stack([x, y]), axis=1, return_counts=True)
    for (xi, yi), c in zip(rows.T, count):
        ll = pointwise(family, yi, other + A * xi)
        m = (post * ll).sum()
        loo += -2 * c * -np.log((post * np.exp(-ll)).sum())
        waic += -2 * c * (np.log((post * np.exp(ll)).sum()) - (post * (ll - m) ** 2).sum())
    out["loo_ic"], out["waic"] = loo, waic
    return out


def sampled(X, y, rng):
    """Binomial, prior N(0, MANY_PRIOR_SD) on every coefficient: mean, SD and bounds."""
    n, p = X.shape
    b = np.zeros(p)
    for _ in range(50):
        mu = expit(X @ b)
        H = (X.T * (mu * (1 - mu))) @ X + np.eye(p) / MANY_PRIOR_SD**2
        b = b + np.linalg.solve(H, X.T @ (y - mu) - b / MANY_PRIOR_SD**2)
    L = np.linalg.cholesky(np.linalg.inv(H))
    draws, log_w = [], []
    for _ in range(120):
        u = rng.normal(size=(5000, p)) / np.sqrt(rng.chisquare(5, 5000) / 5)[:, None]
        u = np.vstack([u, -u])
        B = b + u @ L.T
        eta = B @ X.T
        lp = eta @ y - np.logaddexp(0, eta).sum(1) - 0.5 * (B**2).sum(1) / MANY_PRIOR_SD**2
        draws.append(B)
        log_w.append(lp + 0.5 * (5 + p) * np.log1p((u**2).sum(1) / 5))
    B, w = np.vstack(draws), np.concatenate(log_w)
    w = np.exp(w - w.max())
    w /= w.sum()
    print("effective size", 1 / (w**2).sum())
    mean = w @ B
    out = {"mean": mean, "sd": np.sqrt(w @ (B - mean) ** 2), "lower": [], "upper": []}
    for j in range(p):
        o = np.argsort(B[:, j])
        q = np.interp([0.025, 0.975], np.cumsum(w[o]) - w[o] / 2, B[o, j])
        out["lower"].append(q[0])
        out["upper"].append(q[1])
    return out


def main():
    os.makedirs(DATA, exist_ok=True)
    rng = np.random.default_rng(20270101)
    models = {}
    x = np.round(rng.normal(size=3900), 1)
    models["pois_n3900"] = ("poisson", x, rng.poisson(np.exp(0.3 + 0.2 * x)))
    x = np.round(rng.normal(size=5000), 1)
    y = np.zeros(5000, int)
    y[rng.choice(5000, 12, replace=False, p=np.exp(0.5 * x) / np.exp(0.5 * x).sum())] = 1
    models["bin_rare"] = ("binomial", x, y)
    refs = {}
    for name, (family, x, y) in models.items():
        with open(os.path.join(DATA, name + ".tsv"), "w", newline="\n") as f:
            f.write("y\tx\n" + "".join(f"{b}\t{a:g}\n" for a, b in zip(x, y)))
        r = exact(family, x + 0.0, y.astype(float))
        refs[name] = {"formula": "y ~ x", "family": family, "prior_sd": PRIOR_SD.tolist()}
        refs[name].update({k: np.round(v, 12).tolist() if isinstance(v, list) else round(float(v), 10) for k, v in r.items()})
        print(name, int(y.sum()), refs[name])
    X = np.round(rng.normal(size=(1000, 29)), 1) + 0.0
    y = (rng.random(1000) < expit(X @ (0.3 * rng.normal(size=29)))).astype(int)
    names = [f"x{j}" for j in range(1, 30)]
    with open(os.path.join(DATA, "bin_p30.tsv"), "w", newline="\n") as f:
        f.write("y\t" + "\t".join(names) + "\n")
        f.write("".join(f"{b}\t" + "\t".join(f"{v:g}" for v in a) + "\n" for a, b in zip(X, y)))
    r = sampled(np.column_stack([np.ones(1000), X]), y.astype(float), rng)
    refs["bin_p30"] = {"formula": "y ~ " + " + ".join(names), "family": "binomial", "prior_sd": [MANY_PRIOR_SD] * 30}
    refs["bin_p30"].update({k: np.round(v, 5).tolist() for k, v in r.items()})
    with open(os.path.join(HERE, "reference_glm_large.json"), "w", newline="\n") as f:
        json.dump({"generator": "gen_reference_glm_large.py", "models": refs}, f, indent=2)
        f.write("\n")


main()
