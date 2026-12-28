#!/usr/bin/env python3
# =====================================================================
# gen_reference_quadrature.py — references for test_quadrature.phon: the
# likelihood of frequentist mixed models by adaptive Gauss-Hermite
# quadrature (the "quadrature" option of fit()).
#
# Writes the data (test/data/quadrature/*.tsv) and
# reference_quadrature.json, with two kinds of values, both computed here
# without the engine and without lme4:
#
#  "exact"     The maximum-likelihood estimates with the random intercept
#              integrated by a rule that does not depend on the data: 600
#              Gauss-Legendre nodes over 9 SDs on either side, the same for
#              every speaker (no mode, no curvature). The estimates, their
#              standard errors (from the Hessian of that log-likelihood, by
#              central differences) and the log-likelihood.
#  "adaptive"  The estimates of the adaptive Gauss-Hermite rule itself with
#              a given number of nodes, written again from its definition:
#              the mode of each speaker by root finding to rounding, the
#              curvature there, numpy's nodes. For the sets on which the
#              rule has not converged (lme4 centres its nodes on modes
#              found to a looser tolerance, and its estimates then differ
#              in the fourth digit).
#
# Models: y ~ x + (1 | sp) for the binomial sets, x = -0.5 or 0.5 by group
# of speakers; cnt ~ x + w + offset(log_exposure) + (1 | sp) (Poisson) and
# nb ~ x + w + (1 | sp) (negative binomial) for the counts.
#
# The binomial sets are tables of counts (no random numbers). The counts
# are simulated here with numpy's default_rng(11): another version of numpy
# may give other data, and then other references with them.
#
# Run from anywhere: python3 gen_reference_quadrature.py
# Requires numpy and scipy. The lme4 values of the same data are written by
# gen_reference_quadrature_lme4.R, to be run after this script.
# =====================================================================

import json
import os

import numpy as np
from numpy.polynomial.hermite_e import hermegauss
from scipy.optimize import brentq, minimize
from scipy.special import expit, gammaln, log_expit, logsumexp, roots_legendre

HERE = os.path.dirname(os.path.abspath(__file__))
DATA = os.path.join(HERE, "..", "..", "data", "quadrature")

# Speakers with 0, 1, ..., m successes, for each of the two groups.
BINOMIAL = {
    # Most speakers give the same response in both rows (the audit's set).
    "bin_clustered": [[13, 2, 5], [6, 2, 12]],
    # Rare events.
    "bin_rare": [[17, 2, 1], [12, 3, 5]],
    # Four rows per speaker.
    "bin_four": [[10, 2, 2, 1, 5], [5, 1, 2, 2, 10]],
    # Speakers who differ little: the Laplace approximation is close.
    "bin_regular": [[5, 5, 4, 4, 2], [2, 4, 4, 5, 5]],
    # Two rows per speaker, moderate clustering (the audit's set).
    "bin_moderate": [[11, 6, 3], [6, 6, 8]],
}
# The adaptive rule with few nodes, where it has not converged.
ADAPTIVE = [("bin_clustered", 15), ("bin_four", 7), ("bin_rare", 7)]

Z, WZ = roots_legendre(600)
Z = 9 * Z
LW = np.log(WZ) - Z * Z / 2
LW -= logsumexp(LW)


def hessian(f, x0, h=1e-4):
    n = len(x0)
    H = np.zeros((n, n))
    for i in range(n):
        for j in range(i, n):
            ei = np.zeros(n)
            ej = np.zeros(n)
            ei[i] = h
            ej[j] = h
            H[i, j] = H[j, i] = (f(x0 + ei + ej) - f(x0 + ei - ej) - f(x0 - ei + ej) + f(x0 - ei - ej)) / (4 * h * h)
    return H


def best(f, starts):
    out = None
    for s in starts:
        r = minimize(f, s, method="Nelder-Mead", options=dict(xatol=1e-9, fatol=1e-13, maxiter=40000, maxfev=40000))
        r = minimize(f, r.x, method="BFGS", options=dict(gtol=1e-9))
        r = minimize(f, r.x, method="Nelder-Mead", options=dict(xatol=1e-10, fatol=1e-13, maxiter=40000, maxfev=40000))
        if out is None or r.fun < out.fun:
            out = r
    return out


# ---- binomial: a speaker is (group, successes of m rows) ----

def binomial_exact_nll(par, counts):
    alpha, beta, tau = par[0], par[1], np.exp(par[2])
    m = len(counts[0]) - 1
    total = 0.0
    for a, ns in zip((alpha - beta / 2, alpha + beta / 2), counts):
        eta = a + tau * Z
        for k, N in enumerate(ns):
            if N:
                total += N * logsumexp(k * log_expit(eta) + (m - k) * log_expit(-eta) + LW)
    return -total


def binomial_adaptive_nll(par, counts, x, lw):
    alpha, beta, tau = par[0], par[1], np.exp(par[2])
    m = len(counts[0]) - 1
    total = 0.0
    for a, ns in zip((alpha - beta / 2, alpha + beta / 2), counts):
        for k, N in enumerate(ns):
            if not N:
                continue
            mode = brentq(lambda u: k - m * expit(a + u) - u / tau ** 2, -m * tau ** 2 - 1, m * tau ** 2 + 1,
                          xtol=1e-15, rtol=1e-15)
            p = expit(a + mode)
            s = 1 / np.sqrt(m * p * (1 - p) + 1 / tau ** 2)
            u = mode + s * x
            h = k * log_expit(a + u) + (m - k) * log_expit(-(a + u)) - 0.5 * u * u / tau ** 2
            total += N * (np.log(np.sqrt(2 * np.pi) * s) + logsumexp(h + 0.5 * x * x + lw) - 0.5 * np.log(2 * np.pi * tau ** 2))
    return -total


def summary(r, f, names):
    se = np.sqrt(np.diag(np.linalg.inv(hessian(f, r.x))))
    out = {"loglik": float(-r.fun)}
    for i, nm in enumerate(names):
        out[nm] = float(r.x[i])
        out[nm + "_se"] = float(se[i])
    return out


def main():
    os.makedirs(DATA, exist_ok=True)
    ref = {"exact": {}, "adaptive": {}}
    starts3 = ([0.0, 1.0, np.log(2.0)], [0.0, 5.0, np.log(5.0)], [0.0, 8.0, np.log(8.0)])

    for name, counts in BINOMIAL.items():
        m = len(counts[0]) - 1
        with open(os.path.join(DATA, name + ".tsv"), "w") as f:
            f.write("sp\tx\ty\n")
            speaker = 0
            for j, ns in enumerate(counts):
                for k, N in enumerate(ns):
                    for _ in range(N):
                        speaker += 1
                        for row in range(m):
                            f.write("s%d\t%s\t%d\n" % (speaker, "-0.5" if j == 0 else "0.5", 1 if row < k else 0))
        fun = lambda par, counts=counts: binomial_exact_nll(par, counts)
        r = best(fun, starts3)
        e = summary(r, fun, ["intercept", "x", "log_sd"])
        e["sd"] = float(np.exp(e.pop("log_sd")))
        e.pop("log_sd_se")
        ref["exact"][name] = e
        print("%-14s exact: x %.6f (SE %.6f), SD %.6f, logLik %.6f" % (name, e["x"], e["x_se"], e["sd"], e["loglik"]))

    for name, nodes in ADAPTIVE:
        x, w = hermegauss(nodes)
        lw = np.log(w / w.sum())
        fun = lambda par, c=BINOMIAL[name], x=x, lw=lw: binomial_adaptive_nll(par, c, x, lw)
        r = best(fun, starts3)
        ref["adaptive"]["%s_%d" % (name, nodes)] = {"nodes": nodes, "data": name, "intercept": float(r.x[0]), "x": float(r.x[1]),
                                                    "sd": float(np.exp(r.x[2])), "loglik": float(-r.fun)}
        print("%-14s %d nodes: x %.6f, SD %.6f, logLik %.6f" % (name, nodes, r.x[1], np.exp(r.x[2]), -r.fun))

    # ---- counts: 120 speakers with 3 rows, a predictor between speakers and one within, an exposure ----
    rng = np.random.default_rng(11)
    sp, xs, ws, ex, cnt, nb = [], [], [], [], [], []
    for i in range(120):
        x = -0.5 if i < 60 else 0.5
        u = 1.3 * rng.normal()
        for _ in range(3):
            w = round(float(rng.normal()), 6)
            e = round(float(rng.uniform(0.5, 2.0)), 6)
            mu = e * np.exp(-0.8 + 0.7 * x + 0.3 * w + u)
            cnt.append(int(rng.poisson(mu)))
            nb.append(int(rng.negative_binomial(1.5, 1.5 / (1.5 + mu))))
            sp.append(i)
            xs.append(x)
            ws.append(w)
            ex.append(e)
    with open(os.path.join(DATA, "counts.tsv"), "w") as f:
        f.write("sp\tx\tw\tlog_exposure\tcnt\tnb\n")
        for i in range(len(sp)):
            f.write("s%d\t%s\t%.6f\t%.10f\t%d\t%d\n" % (sp[i], xs[i], ws[i], np.log(ex[i]), cnt[i], nb[i]))
    sp = np.array(sp)
    xs = np.array(xs)
    ws = np.array(ws)
    off = np.array([float("%.10f" % np.log(v)) for v in ex])
    cnt = np.array(cnt, float)
    nb = np.array(nb, float)

    def per_speaker(ll):
        per = np.zeros((sp.max() + 1, len(Z)))
        np.add.at(per, sp, ll)
        return -logsumexp(per + LW, axis=1).sum()

    def poisson_nll(par):
        eta = (par[0] + par[1] * xs + par[2] * ws + off)[:, None] + np.exp(par[3]) * Z[None, :]
        return per_speaker(cnt[:, None] * eta - np.exp(eta) - gammaln(cnt + 1)[:, None])

    def negbin_nll(par):
        th = np.exp(par[4])
        eta = (par[0] + par[1] * xs + par[2] * ws)[:, None] + np.exp(par[3]) * Z[None, :]
        y = nb[:, None]
        return per_speaker(gammaln(y + th) - gammaln(th) - gammaln(y + 1) + th * np.log(th) + y * eta
                           - (y + th) * np.log(np.exp(eta) + th))

    r = best(poisson_nll, ([-0.8, 0.7, 0.3, 0.0],))
    e = summary(r, poisson_nll, ["intercept", "x", "w", "log_sd"])
    e["sd"] = float(np.exp(e.pop("log_sd")))
    e.pop("log_sd_se")
    ref["exact"]["counts_poisson"] = e
    print("counts, Poisson exact: x %.6f (SE %.6f), w %.6f (SE %.6f), SD %.6f, logLik %.6f"
          % (e["x"], e["x_se"], e["w"], e["w_se"], e["sd"], e["loglik"]))
    r = best(negbin_nll, ([-0.2, 0.7, 0.2, 0.0, 0.4],))
    e = summary(r, negbin_nll, ["intercept", "x", "w", "log_sd", "log_theta"])
    e["sd"] = float(np.exp(e.pop("log_sd")))
    e["theta"] = float(np.exp(e.pop("log_theta")))
    e.pop("log_sd_se")
    e.pop("log_theta_se")
    ref["exact"]["counts_negbin"] = e
    print("counts, negative binomial exact: x %.6f (SE %.6f), w %.6f (SE %.6f), SD %.6f, theta %.6f, logLik %.6f"
          % (e["x"], e["x_se"], e["w"], e["w_se"], e["sd"], e["theta"], e["loglik"]))

    with open(os.path.join(HERE, "reference_quadrature.json"), "w") as f:
        json.dump(ref, f, indent=2)
        f.write("\n")


if __name__ == "__main__":
    main()
