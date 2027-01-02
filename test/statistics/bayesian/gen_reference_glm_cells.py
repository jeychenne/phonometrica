#!/usr/bin/env python3
# =====================================================================
# gen_reference_glm_cells.py — exact posteriors of the coefficients of
# binomial and Poisson models whose predictors are the indicators of
# separate cells, for test_glm_cells.phon.
#
# With a formula such as y ~ 0 + a + b, where a and b are the indicators
# of two sets of rows, and independent normal priors, the posterior is the
# product of those of the cells: the coefficient of a cell with k events in
# m rows under N(0, s^2) has the log density
#
#     k b - m A(b) - b^2 / (2 s^2),   A(b) = log(1 + e^b) or e^b,
#
# whatever the other cells contain. It is integrated on a grid of 400,001
# points between the two values at which it is 60 below its maximum; the
# bounds are interpolated in its distribution function.
#
# LOO-IC is exact too: the log predictive density of a row of the cell
# given the others is the logarithm of the ratio of that integral to the
# integral of the cell without the row, and the rows of a cell that have
# the same response share it.
#
# Writes reference_glm_cells.json. No data file: the test writes the rows
# of each model itself.
#
# Run from anywhere: python3 gen_reference_glm_cells.py
# Requires numpy (a few seconds).
# =====================================================================

import json
import os

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
POINTS = 400001


def log_normaliser(family):
    return (lambda b: np.logaddexp(0, b)) if family == "binomial" else np.exp


def grid(k, m, s, family):
    """The points of the integration and the log density of the coefficient at them."""
    A = log_normaliser(family)
    lp = lambda b: k * b - m * A(b) - b * b / (2 * s * s)
    # The mode, by Newton's method with steps of 2 at most.
    b = 0.0
    for _ in range(500):
        e = np.exp(b)
        if family == "binomial":
            p = e / (1 + e)
            g, h = k - m * p - b / s**2, m * p * (1 - p) + 1 / s**2
        else:
            g, h = k - m * e - b / s**2, m * e + 1 / s**2
        step = float(np.clip(g / h, -2, 2))
        b += step
        if abs(step) < 1e-14:
            break
    top, width = lp(b), h**-0.5
    edges = []
    for sign in (-1, 1):
        w = width
        while lp(b + sign * w) > top - 60:
            w *= 1.5
        edges.append(b + sign * w)
    x = np.linspace(edges[0], edges[1], POINTS)
    return x, lp(x) - top


def posterior(k, m, s, family):
    x, l = grid(k, m, s, family)
    w = np.exp(l)
    w /= w.sum()
    mean = float((w * x).sum())
    sd = float(np.sqrt((w * (x - mean) ** 2).sum()))
    cdf = np.cumsum(w) - 0.5 * w
    lower, upper = np.interp([0.025, 0.975], cdf, x)
    return {"mean": mean, "sd": sd, "lower": float(lower), "upper": float(upper)}


def log_integral(k, m, s, family):
    """Logarithm of the integral of exp(k b - m A(b) - b^2 / (2 s^2))."""
    x, l = grid(k, m, s, family)
    A = log_normaliser(family)
    mode = x[np.argmax(l)]
    top = k * mode - m * A(mode) - mode * mode / (2 * s * s)
    return float(top - l.max() + np.log(np.exp(l - l.max()).sum() * (x[1] - x[0])))


def cell_elpd(k, m, s, family):
    """Sum over the m rows of a cell, k of which are 1 and the others 0, of the log predictive density of the
    row given the other rows. A response of 0 or 1 has no constant in the Poisson density."""
    whole = log_integral(k, m, s, family)
    total = 0.0
    if k > 0:
        total += k * (whole - log_integral(k - 1, m - 1, s, family))
    if k < m:
        total += (m - k) * (whole - log_integral(k, m - 1, s, family))
    return total


def two_cells(k, rows_a, n, s, family):
    """LOO-IC of y ~ 0 + a + b on n rows: k ones then zeros in the rows_a rows of the first cell, and ones and
    zeros in turn, a one first, in the other rows."""
    m = n - rows_a
    return -2 * (cell_elpd(k, rows_a, s, family) + cell_elpd((m + 1) // 2, m, s, family))


def main():
    ref = {"generator": "gen_reference_glm_cells.py"}

    # A cell of 20 rows without an event (separated data) under priors of increasing width.
    ref["separated"] = {"rows": 20, "events": 0, "prior_sd": [5, 10, 20]}
    for family in ("binomial", "poisson"):
        ref["separated"][family] = [posterior(0, 20, s, family) for s in ref["separated"]["prior_sd"]]

    # A cell of 20 rows with one event under N(0, 5^2), beside the separated cell: its posterior does not
    # depend on the prior of the other one.
    ref["independent"] = {"rows": 20, "events": 1, "prior_sd": 5, "other_prior_sd": [5, 10, 20, 50]}
    for family in ("binomial", "poisson"):
        ref["independent"][family] = posterior(1, 20, 5, family)

    # The same cell beside a second one that grows: its posterior cannot depend on the number of rows.
    #   rare, balanced   20 rows with 1 and 10 events, under N(0, 5^2): far from normal;
    #   large            400 rows with 200 events: close to normal.
    ref["invariance"] = {"prior_sd": 5, "sizes": [5000, 5001, 20000], "cells": {"rare": [20, 1], "balanced": [20, 10], "large": [400, 200]}}
    for family in ("binomial", "poisson"):
        ref["invariance"][family] = {}
        for name, (rows, events) in ref["invariance"]["cells"].items():
            r = posterior(events, rows, 5, family)
            r["loo_ic"] = [two_cells(events, rows, n, 5, family) for n in ref["invariance"]["sizes"]]
            ref["invariance"][family][name] = r

    with open(os.path.join(HERE, "reference_glm_cells.json"), "w") as f:
        json.dump(ref, f, indent=2)
        f.write("\n")


if __name__ == "__main__":
    main()
