#!/usr/bin/env python3
# =====================================================================
# gen_reference_gauss_hermite.py — the Gauss-Hermite rules for the standard
# normal density with 2 to 203 nodes, computed with mpmath (50 digits), for
# the ctest case family_numerics (tools/test_family_numerics.cpp), which
# compares them with gauss_hermite_rule (phon/statistics/hyper_rule.hpp).
#
# The nodes are the zeros of the orthonormal Hermite polynomial p_m
# (p_0 = 1, p_1 = x, sqrt(j + 1) p_{j+1} = x p_j - sqrt(j) p_{j-1}), found by
# Newton's method from the eigenvalues of the Jacobi matrix; the weights are
# the Christoffel numbers 1 / sum_{j<m} p_j(x)^2.
#
# Writes test/data/family_numerics/gauss_hermite.tsv: m, node, log weight.
# Run from anywhere: python3 gen_reference_gauss_hermite.py
# Requires numpy and mpmath.
# =====================================================================
import os

import mpmath as mp
import numpy as np

mp.mp.dps = 50
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "..", "data", "family_numerics", "gauss_hermite.tsv")


def hermite(m, t):
    """p_{m-1}(t), p_m(t) and the sum of p_j(t)^2 for j < m."""
    p0, p1, total = mp.mpf(1), t, mp.mpf(1)
    for j in range(1, m):
        total += p1 * p1
        p0, p1 = p1, (t * p1 - mp.sqrt(j) * p0) / mp.sqrt(j + 1)
    return p0, p1, total


with open(OUT, "w") as f:
    f.write("m\tnode\tlog_weight\n")
    for m in (2, 3, 7, 15, 21, 31, 51, 101, 203):
        J = np.zeros((m, m))
        for k in range(1, m):
            J[k, k - 1] = J[k - 1, k] = np.sqrt(k)
        total = mp.mpf(0)
        for k, start in enumerate(np.linalg.eigvalsh(J)):
            t = mp.mpf(float(start))
            for _ in range(8):
                last, value, _ = hermite(m, t)
                t -= value / (mp.sqrt(m) * last)
            # The middle node of a rule with an odd number of nodes is zero.
            if m % 2 == 1 and k == m // 2:
                assert abs(t) < mp.mpf(10) ** -40, (m, t)
                t = mp.mpf(0)
            _, _, ss = hermite(m, t)
            total += 1 / ss
            f.write("%d\t%s\t%s\n" % (m, mp.nstr(t, 20), mp.nstr(-mp.log(ss), 20)))
        assert abs(total - 1) < mp.mpf(10) ** -40, (m, total)
