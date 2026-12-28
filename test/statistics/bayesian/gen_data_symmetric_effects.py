#!/usr/bin/env python3
# =====================================================================
# statistics/bayesian/gen_data_symmetric_effects.py
# =====================================================================
# Writes the data of section 4 of test_bayesian_range.phon into
# test/data/bayesian_range/symmetric.tsv: a design whose posterior is
# unchanged by a permutation of the coefficients (external audit of
# 2026-12-28). No random numbers.
#
# 8 speakers, 8 rows each. The intercept and x1 to x4 are the first five
# columns of the Hadamard matrix of order 8, so that X'X = 8 I within a
# speaker. The effects of speaker i are row i of H C', H columns 2 to 6 of
# the same matrix (mean zero over the speakers, orthogonal) and C the
# Cholesky factor of the matrix with 1 on the diagonal and 0.9 elsewhere:
# over the speakers, the five effects have mean zero, the same sum of
# squares and the same cross-products. The residual is the last column of
# the Hadamard matrix (orthogonal to the design), scaled by sqrt(3/8).
# The speaker scores thus have a mean and a scatter matrix that a
# permutation of the five coefficients leaves unchanged; with priors that
# treat the coefficients alike, the five SDs of the speaker effects have
# the same posterior, and so have their ten correlations.
#
# Run from this folder:  python3 gen_data_symmetric_effects.py
# Needs numpy.
# =====================================================================
import os
import numpy as np

q, n, rho = 5, 8, 0.9
h2 = np.array([[1, 1], [1, -1]])
h8 = np.kron(np.kron(h2, h2), h2)
x = h8[:, :q]
scores = h8[:, 1:q + 1] @ np.linalg.cholesky((1 - rho) * np.eye(q) + rho * np.ones((q, q))).T
y = scores @ x.T + h8[:, -1] * np.sqrt((8 - q) / 8)

out = os.path.join('..', '..', 'data', 'bayesian_range')
os.makedirs(out, exist_ok=True)
with open(os.path.join(out, 'symmetric.tsv'), 'w') as f:
    f.write('\t'.join(['sp'] + ['x%d' % k for k in range(1, q)] + ['y']) + '\n')
    for i in range(n):
        for j in range(8):
            f.write('\t'.join(['s%d' % i] + [str(int(v)) for v in x[j, 1:]] + [repr(float(y[i, j]))]) + '\n')
