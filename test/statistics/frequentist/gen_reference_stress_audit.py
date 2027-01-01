#!/usr/bin/env python3
# =====================================================================
# gen_reference_stress_audit.py — data and references of
# test_stress_audit.phon and ../bayesian/test_stress_audit.phon.
#
# Origin: the offline checks of the external stress-test audit of
# 2026-12-31 (quick/reference.py), which are independent of the engine.
# The calculations, the random seed and the order of the draws are those
# of the audit, so that the data and the targets are the audit's; only the
# format of the files and the two sets of variants (marked below) were
# added.
#
# Writes test/data/stress_audit/*.tsv and reference_stress_audit.json:
#
#  gasoline    Prater's gasoline yields (32 rows; GasolineYield of the R
#              package betareg), Yield ~ Batch + Temp: maximum likelihood
#              of the beta regression. Variants: the fifth yield replaced
#              by 0, by 1 and by 1e-10.
#  separation  The two-way table of the endometrial cancer data (79
#              women, NV x HG): every woman with NV = 1 has HG = 1, so the
#              data are separated. The limit of the maximum likelihood
#              estimates, and the posterior of HG ~ NV under independent
#              N(0, 2.5) priors by integration on a grid. Variant: one
#              response of the group NV = 1 set to 0, a saturated model
#              whose estimates are log odds (control).
#  pitch       300 simulated log-F0 values in semitones, with 9 errors of
#              one octave in the second condition: least squares on the
#              clean and the observed values, and maximum likelihood of a
#              Student t regression on the observed values.
#  sparse      120 simulated speakers with two binary responses in each of
#              two conditions, given as a table of counts: the adaptive
#              Gauss-Hermite rule with 1 (Laplace), 9, 25, 51 and 101
#              nodes, checked at the last against adaptive integration.
#
# Another version of numpy may draw other values for "pitch", and then
# other references with them.
#
# Run from anywhere: python3 gen_reference_stress_audit.py
# Requires numpy and scipy.
# =====================================================================

import json
import os

import numpy as np
from scipy.integrate import quad_vec, simpson
from scipy.interpolate import PchipInterpolator
from scipy.optimize import brentq, minimize, root
from scipy.special import betaln, digamma, expit, logit, roots_hermitenorm
from scipy.stats import t

HERE = os.path.dirname(os.path.abspath(__file__))
DATA = os.path.join(HERE, "..", "..", "data", "stress_audit")

# Yield and temperature by batch of crude oil.
GASOLINE = {
    "A01": [(0.122, 205), (0.223, 275), (0.347, 345), (0.457, 407)],
    "A02": [(0.08, 218), (0.131, 273), (0.266, 347)],
    "A03": [(0.074, 212), (0.182, 272), (0.304, 340)],
    "A04": [(0.069, 235), (0.152, 300), (0.26, 365), (0.336, 410)],
    "A05": [(0.144, 307), (0.268, 367), (0.349, 395)],
    "A06": [(0.1, 267), (0.248, 360), (0.317, 402)],
    "A07": [(0.028, 235), (0.064, 275), (0.161, 358), (0.278, 416)],
    "A08": [(0.05, 285), (0.176, 365), (0.321, 444)],
    "A09": [(0.14, 351), (0.232, 424)],
    "A10": [(0.085, 365), (0.147, 379), (0.18, 428)],
}


def save(name, columns, rows):
    with open(os.path.join(DATA, name + ".tsv"), "w", newline="") as f:
        f.write("\t".join(columns) + "\n")
        for row in rows:
            f.write("\t".join(str(v) for v in row) + "\n")


# ── Beta regression ─────────────────────────────────────────────────

def gasoline():
    rows = [(y, temp, batch) for batch, v in GASOLINE.items() for y, temp in v]
    columns = ["Yield", "Temp", "Batch"]
    save("gasoline", columns, rows)
    # Variants: a response on a bound of the support, and one close to it.
    for name, value in (("zero", "0"), ("one", "1"), ("tiny", "1e-10")):
        save("gasoline_" + name, columns, [(value,) + r[1:] if i == 4 else r for i, r in enumerate(rows)])

    # Centered coordinates, with one intercept per batch.
    y = np.array([r[0] for r in rows])
    temp = np.array([r[1] for r in rows])
    batch = np.array([r[2] for r in rows])
    X = np.column_stack([np.eye(10)[np.unique(batch, return_inverse=True)[1]], (temp - 300) / 100])

    def objective(par):
        mu = expit(X @ par[:-1])
        phi = np.exp(par[-1])
        a, b = phi * mu, phi * (1 - mu)
        ll = ((a - 1) * np.log(y) + (b - 1) * np.log1p(-y) - betaln(a, b)).sum()
        da = np.log(y) - digamma(a) + digamma(phi)
        db = np.log1p(-y) - digamma(b) + digamma(phi)
        return -ll, -np.r_[X.T @ (phi * mu * (1 - mu) * (da - db)), (a * da + b * db).sum()]

    p0 = np.r_[np.linalg.lstsq(X, logit(y), rcond=None)[0], np.log(200)]
    opt = minimize(objective, p0, jac=True, method="BFGS")
    p = root(lambda q: objective(q)[1], opt.x, tol=1e-11).x
    assert max(abs(objective(p)[1])) < 1e-7 and abs(p[-2] / 100 - .010967) < 1e-6
    return {"intercept_A01": p[0] - 3 * p[-2], "temp": p[-2] / 100, "phi": np.exp(p[-1]), "loglik": -objective(p)[0]}


# ── Separated binary data ───────────────────────────────────────────

def posterior(step):
    """Mean, SD, 2.5 %, 50 % and 97.5 % quantiles of the intercept and of NV."""
    a = np.linspace(-6, 4, round(10 / step) + 1)
    b = np.linspace(-12, 25, round(37 / step) + 1)

    def log_posterior(a, b):
        return (17 * a - 66 * np.logaddexp(0, a) - 13 * np.logaddexp(0, -a - b)
                - (a * a + b * b) / (2 * 2.5**2))

    joint = np.exp(log_posterior(a[:, None], b[None, :]) + 40)

    def moments(x, density):
        w = density / simpson(density, x=x)
        m = simpson(x * w, x=x)
        sd = np.sqrt(simpson((x - m)**2 * w, x=x))
        cdf = PchipInterpolator(x, w).antiderivative()
        return [m, sd] + [brentq(lambda z: cdf(z) - q, x[0], x[-1]) for q in [.025, .5, .975]]

    return np.array([moments(a, simpson(joint, x=b, axis=1)), moments(b, simpson(joint, x=a, axis=0))])


def separation():
    rows = [(0, 0)] * 49 + [(0, 1)] * 17 + [(1, 1)] * 13
    save("separation", ["NV", "HG"], rows)
    save("separation_control", ["NV", "HG"], rows[:-1] + [(1, 0)])
    ref = posterior(.01)
    assert np.max(abs(ref - posterior(.02))) < 1e-5
    names = ["mean", "sd", "lower", "median", "upper"]
    return {"ml_intercept": np.log(17 / 49),
            "control": {"intercept": np.log(17 / 49), "NV": np.log(12) - np.log(17 / 49)},
            "posterior": {"prior_sd": 2.5,
                          "intercept": dict(zip(names, ref[0])),
                          "NV": dict(zip(names, ref[1]))}}


# ── Pitch with octave errors ────────────────────────────────────────

def pitch():
    rng = np.random.default_rng(9162)
    c = np.tile([0, 1], 150)
    x = np.round(rng.normal(size=len(c)), 5)
    clean = np.round(6 + 1.2 * c - .7 * x + rng.normal(0, 1.5, len(c)), 5)
    err = np.zeros(len(c), int)
    err[rng.choice(np.where(c == 1)[0], size=9, replace=False)] = 12
    observed = np.round(clean + err, 5)
    save("pitch", ["Condition", "Rate", "Clean", "Observed", "ErrorST"], zip(c, x, clean, observed, err))
    D = np.column_stack([np.ones(len(c)), c, x])
    names = ["intercept", "condition", "rate"]
    out = {}
    for label, response in [("clean", clean), ("observed", observed)]:
        coef = np.linalg.lstsq(D, response, rcond=None)[0]
        out[label] = dict(zip(names, coef))

    def loss(p):
        return -t.logpdf(observed, p[4], loc=D @ p[:3], scale=np.exp(p[3])).sum()

    fits = [minimize(loss, np.r_[coef, 0., df], method="L-BFGS-B",
                     bounds=[(None, None)] * 3 + [(-5, 5), (2, 1000)],
                     options=dict(ftol=1e-14, gtol=1e-7)) for df in [3., 10., 50.]]
    assert np.ptp([fit.fun for fit in fits]) < 1e-6
    fit = min(fits, key=lambda f: f.fun)
    p = fit.x
    out["student"] = dict(zip(names, p[:3])) | {"scale": np.exp(p[3]), "nu": p[4], "loglik": -fit.fun}
    return out


# ── Binary responses, four per speaker ──────────────────────────────

def sparse():
    # Rows: successes in condition 0, columns: successes in condition 1.
    counts = np.array([[31, 12, 8], [7, 8, 14], [2, 6, 32]])
    rows = []
    for i, j in np.ndindex(3, 3):
        for _ in range(counts[i, j]):
            speaker = "S%03d" % (len(rows) // 4 + 1)
            rows += [(speaker, c, int(r < s)) for c, s in enumerate((i, j)) for r in range(2)]
    save("sparse", ["Speaker", "Condition", "Realized"], rows)
    i, j = np.indices((3, 3)).reshape(2, -1, 1)

    def objective(p, nodes, adaptive=True):
        a, b, logsd = p
        sd = np.exp(logsd)

        def logp(u):
            return i * (a + u) + j * (a + b + u) - 2 * np.logaddexp(0, a + u) - 2 * np.logaddexp(0, a + b + u)

        if adaptive:
            u = np.zeros_like(i, dtype=float)
            for _ in range(30):
                f, g = expit(a + u), expit(a + b + u)
                h = 1 / sd**2 + 2 * (f * (1 - f) + g * (1 - g))
                delta = (i + j - 2 * (f + g) - u / sd**2) / h
                u += np.clip(delta, -1, 1)
                if np.max(abs(delta)) < 1e-13:
                    break
            assert np.max(abs(delta)) < 1e-10
            z, w = roots_hermitenorm(nodes)
            v = u + z / np.sqrt(h)
            integral = (np.exp(logp(v) - .5 * (v / sd)**2 + .5 * z * z) @ w) / (sd * np.sqrt(2 * np.pi * h[:, 0]))
        else:
            def kernel(u):
                return (np.exp(logp(u) - .5 * (u / sd)**2) / (np.sqrt(2 * np.pi) * sd)).ravel()
            integral = quad_vec(kernel, -np.inf, np.inf, epsabs=1e-12, epsrel=1e-12)[0]
        return -(np.log(integral) @ counts.ravel())

    out = []
    for nodes in [1, 9, 25, 51, 101]:
        fit = minimize(objective, [-.4, 1, .8], args=(nodes,), method="Nelder-Mead",
                       options=dict(xatol=1e-9, fatol=1e-10, maxiter=1000))
        assert fit.success
        p = fit.x
        out.append({"nodes": nodes, "intercept": p[0], "condition": p[1], "sd": np.exp(p[2]), "loglik": -fit.fun})
    # The last rule against adaptive integration: same value, and a maximum.
    assert abs(objective(p, 101, False) - fit.fun) < 1e-7
    eps = 1e-5
    grad = np.array([(objective(p + d, 101, False) - objective(p - d, 101, False)) / (2 * eps)
                     for d in eps * np.eye(3)])
    assert np.max(abs(grad)) < 1e-4
    return out


def main():
    os.makedirs(DATA, exist_ok=True)
    ref = {"gasoline": gasoline(), "separation": separation(), "pitch": pitch(), "sparse": sparse()}
    with open(os.path.join(HERE, "reference_stress_audit.json"), "w") as f:
        json.dump(ref, f, indent=2)
        f.write("\n")


if __name__ == "__main__":
    main()
