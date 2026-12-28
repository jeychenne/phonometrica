#!/usr/bin/env python3
# =====================================================================
# gen_reference_sparse_groups.py — exact posteriors of binomial and
# Poisson models with a random intercept and few rows per speaker, for
# test_sparse_groups.phon (external audit of 2026-12-28).
#
# Writes the data (test/data/sparse_groups/*.tsv) and
# reference_sparse_groups.json. No sampler and no random numbers.
#
# The model is y ~ x + (1 | sp), x = -0.5 for the speakers of one dialect
# and +0.5 for those of the other, with the priors
#
#   Intercept ~ N(0, 1.5),   x ~ N(0, 3),   SD of the speakers ~ half-normal(2).
#
# The linear predictors of the two dialects, a0 = Intercept - x/2 and
# a1 = Intercept + x/2, are then independent N(0, 4.5) a priori
# (variance 1.5^2 + 3^2 / 4, covariance 1.5^2 - 3^2 / 4 = 0), and given the
# SD tau of the speakers the posterior is a product over the dialects:
#
#   p(a0, a1, tau | y) = p(tau) prod_j [ N(a_j; 0, 4.5) prod_s L_s(a_j, tau) ],
#   L_s(a, tau) = integral of p(y_s | a + tau z) N(z; 0, 1) dz.
#
# L_s depends on the rows of a speaker through their number m and a count k
# only (the successes, or the total of the counts), so that a dialect is a
# table of the number of speakers with each k. L_s is integrated by
# Gauss-Legendre on z in (-9, 9), each a_j on a regular grid over (-17, 17)
# (8 prior SDs), and tau by Gauss-Legendre on (0, 14) (7 prior scales). The
# coefficient of x is a1 - a0: its moments are sums over the two dialects,
# and its quantiles come from the convolution of their densities. Each
# reference is computed on two grids; the largest difference between them
# is stored ("refinement"; below 0.005 in every model).
#
# Checked against Stan (rstan 2.32.7, 4 chains of 10,000 draws) on two of
# the models: bin_160x2, coefficient 4.444 (MCSE 0.008) for 4.452 here, its
# SD 1.096 for 1.088, the mean of tau 5.095 (0.006) for 5.108; bin_40x2,
# 3.109 (0.011) for 3.111, 1.474 for 1.478, 4.026 (0.007) for 4.031.
#
# Run from anywhere: python3 gen_reference_sparse_groups.py
# Requires numpy and scipy.
# =====================================================================

import json
import os

import numpy as np
from scipy.signal import fftconvolve
from scipy.special import log_expit, logsumexp, roots_legendre

HERE = os.path.dirname(os.path.abspath(__file__))
DATA = os.path.join(HERE, "..", "..", "data", "sparse_groups")

# For each model: the family, the rows per speaker, and for each dialect the
# number of speakers with each count. Binomial: a list, speakers with 0, 1,
# ..., m successes. Poisson: a table {total of the counts: speakers}.
MODELS = {
    # The fixtures of the audit: most speakers give the same response in
    # every row (the mean of tau is 4 to 5 on the logit scale).
    "bin_40x2": ("binomial", 2, [[13, 2, 5], [6, 2, 12]]),
    "bin_160x2": ("binomial", 2, [[52, 8, 20], [24, 8, 48]]),
    "bin_160x4": ("binomial", 4, [[40, 8, 8, 4, 20], [20, 4, 8, 8, 40]]),
    # 160 speakers per dialect with 12 rows each, simulated once with tau = 5.
    "bin_320x12": ("binomial", 12, [[60, 10, 8, 10, 2, 3, 5, 9, 4, 6, 5, 7, 31],
                                    [31, 10, 6, 2, 5, 6, 2, 5, 7, 9, 6, 9, 62]]),
    # Speakers who differ less: the case that needs no more than the Laplace
    # approximation and a few nodes.
    "bin_40x4_regular": ("binomial", 4, [[5, 5, 4, 4, 2], [2, 4, 4, 5, 5]]),
    # Counts, 160 speakers per dialect with 2 rows each, simulated once with
    # tau = 1.5 and log means of -1 and 0.
    "pois_320x2": ("poisson", 2, [
        {0: 69, 1: 46, 2: 16, 3: 6, 4: 1, 5: 4, 6: 4, 7: 6, 8: 1, 10: 1, 11: 1, 13: 1, 14: 1, 16: 1, 25: 1, 44: 1},
        {0: 42, 1: 26, 2: 21, 3: 10, 4: 7, 5: 10, 6: 4, 7: 6, 8: 6, 9: 4, 11: 2, 12: 3, 13: 1, 14: 2, 15: 1, 16: 3,
         18: 2, 19: 1, 20: 1, 24: 1, 34: 1, 41: 1, 43: 1, 51: 1, 52: 1, 65: 1, 172: 1}]),
}

PRIOR = {"intercept_sd": 1.5, "slope_sd": 3.0, "speaker_sd_scale": 2.0}


def tables(family, dialects):
    if family == "binomial":
        return [{k: n for k, n in enumerate(d) if n} for d in dialects]
    return [dict(d) for d in dialects]


def rows_of(family, m, k):
    """The m rows of a speaker with count k."""
    if family == "binomial":
        return [1 if r < k else 0 for r in range(m)]
    return [k // m + (1 if r < k % m else 0) for r in range(m)]   # the total split evenly


def posterior(family, m, groups, fine):
    """Mean, SD and 2.5 % and 97.5 % quantiles of the coefficient of x; mean and SD of tau."""
    z, w = roots_legendre(700 if fine else 400)
    z = 9 * z
    lw = np.log(w) - z * z / 2
    lw -= logsumexp(lw)
    a = np.linspace(-17, 17, 1201 if fine else 601)
    t, u = roots_legendre(141 if fine else 81)
    t = 7 * (1 + t)
    prior_var = PRIOR["intercept_sd"] ** 2 + PRIOR["slope_sd"] ** 2 / 4

    def log_lik(tau, table):
        eta = a[:, None] + tau * z
        out = np.zeros(len(a))
        with np.errstate(over="ignore"):
            for k, n in table.items():
                if family == "binomial":
                    ll = k * log_expit(eta) + (m - k) * log_expit(-eta)
                else:
                    ll = k * eta - m * np.exp(eta)
                out += n * logsumexp(ll + lw, axis=1)
        return out

    log_w, mean, second, density = [], [], [], []
    for tau in t:
        f, s, top = [], [], []
        for table in groups:
            h = log_lik(tau, table) - a * a / (2 * prior_var)
            top.append(h.max())
            f.append(np.exp(h - h.max()))
            s.append(f[-1].sum())
        mu = [f[j] @ a / s[j] for j in range(2)]
        var = [f[j] @ (a * a) / s[j] - mu[j] ** 2 for j in range(2)]
        d = mu[1] - mu[0]
        log_w.append(np.log(s[0]) + np.log(s[1]) + top[0] + top[1] - tau * tau / (2 * PRIOR["speaker_sd_scale"] ** 2))
        mean.append(d)
        second.append(var[0] + var[1] + d * d)
        density.append(fftconvolve(f[1], f[0][::-1]) / (s[0] * s[1]))
    log_w = np.array(log_w)
    wt = u * np.exp(log_w - log_w.max())
    wt /= wt.sum()
    b = wt @ np.array(mean)
    probs = wt @ np.array(density)
    grid = np.arange(1 - len(a), len(a)) * (a[1] - a[0])
    cdf = probs.cumsum() - 0.5 * probs
    lower, upper = np.interp([0.025, 0.975], cdf, grid)
    tau_mean = wt @ t
    return np.array([b, np.sqrt(wt @ np.array(second) - b * b), lower, upper, tau_mean, np.sqrt(wt @ (t * t) - tau_mean ** 2)])


def main():
    os.makedirs(DATA, exist_ok=True)
    out = {"prior": PRIOR, "formula": "y ~ x + (1 | sp)", "models": {}}
    for name, (family, m, dialects) in MODELS.items():
        groups = tables(family, dialects)
        with open(os.path.join(DATA, name + ".tsv"), "w") as f:
            f.write("sp\tx\ty\n")
            speaker = 0
            for j, table in enumerate(groups):
                for k in sorted(table):
                    for _ in range(table[k]):
                        speaker += 1
                        for y in rows_of(family, m, k):
                            f.write("s%d\t%s\t%d\n" % (speaker, "-0.5" if j == 0 else "0.5", y))
        fine = posterior(family, m, groups, True)
        coarse = posterior(family, m, groups, False)
        out["models"][name] = {
            "family": family,
            "speakers": speaker,
            "rows_per_speaker": m,
            "slope_mean": fine[0], "slope_sd": fine[1], "slope_lower": fine[2], "slope_upper": fine[3],
            "speaker_sd_mean": fine[4], "speaker_sd_sd": fine[5],
            "refinement": float(np.abs(fine - coarse).max()),
        }
        print("%-18s slope %.4f (SD %.4f) [%.4f, %.4f], speaker SD %.4f (SD %.4f), refinement %.1e"
              % (name, fine[0], fine[1], fine[2], fine[3], fine[4], fine[5], out["models"][name]["refinement"]))
    with open(os.path.join(HERE, "reference_sparse_groups.json"), "w") as f:
        json.dump(out, f, indent=2)
        f.write("\n")


if __name__ == "__main__":
    main()
