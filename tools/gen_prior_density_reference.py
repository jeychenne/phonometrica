#!/usr/bin/env python3
"""Reference values for tools/test_prior_density.cpp: the prior of the covariance of a random term on the engine's
parameters theta = (log SDs, then the stick-breaking coordinates omega of the Cholesky factor of the correlation
matrix, by rows), computed with mpmath in as many digits as the point needs.

The values follow the definition, not the closed form of prior.hpp: the factor L_R is built from omega, the LKJ
density is evaluated on it with the Jacobian of the transform, and a prior stated on D_c = T D T' goes through the
Cholesky factorization of D_c (raw(theta_c) - K(theta_c) + K(theta)). The points are given by exact formulas that
the test repeats, so that both sides evaluate the same doubles.

    python3 tools/gen_prior_density_reference.py > tools/prior_density_reference.inc

Needs mpmath (1.3.0 when the file was written).
"""
import math
import mpmath as mp

# ---- the points (repeated in test_prior_density.cpp: prior_ref_tau, prior_ref_omega, prior_ref_T) ----

def tau(t, q):
    return mp.mpf(((t * 29 + 7 * q) % 32) - 16) / 8


def omega(c, q, s):
    return mp.mpf(s) * (mp.mpf((c * 37 + 11 * q) % 64) - mp.mpf('31.5')) / 16


def T_entry(i, j, q, m):
    return mp.mpf(m * (((i * 5 + j * 3 + q) % 7) - 3)) if j > i else mp.mpf(1 if i == j else 0)


# A point met by a fit with six correlated effects (external audit of 2026-12-28): log SDs, then omega.
AUDIT_POINT = [
    -2.5286495441355, -0.4103527228310163, -0.964802996448766, -1.383847469810821, -0.2190600781571165,
    -1.186144119032863, 0.6350313820055546, 5.453938751061785, -2.067769696649878, 1.467841067809435,
    0.8960317932225311, 2.042756455797044, 1.004657863382072, -1.848122450202116, -1.967022375806839,
    3.913329338255877, 0.8429018940071951, 1.717992587117691, 1.564563128693663, 7.12320428543098,
    12.08085432827223]

# ---- the SD priors (VariancePrior in prior.hpp), param 1.3 (and alpha = 0.05 for the PC prior) ----

PARAM = mp.mpf(1.3)


def log_sd_prior(kind, sd):
    if kind == 0:      # PC: exponential with rate -log(alpha) / u
        lam = -mp.log(mp.mpf(0.05)) / PARAM
        return mp.log(lam) - lam * sd
    if kind == 1:      # half-normal
        return mp.log(2 / mp.pi) / 2 - mp.log(PARAM) - sd * sd / (2 * PARAM * PARAM)
    return mp.log(2 / mp.pi) - mp.log(PARAM) - mp.log(1 + (sd / PARAM) ** 2)   # half-Cauchy

# ---- the definitions ----


def corr_factor(om, q):
    """L_R from omega (stick-breaking, z = tanh omega, by rows)."""
    L = mp.zeros(q, q)
    L[0, 0] = mp.mpf(1)
    k = 0
    for i in range(1, q):
        rem = mp.mpf(1)
        for j in range(i):
            z = mp.tanh(om[k])
            k += 1
            L[i, j] = z * mp.sqrt(rem)
            rem -= L[i, j] ** 2
        L[i, i] = mp.sqrt(rem)
    return L


def stick_breaking(L, q):
    """log |dL_R / d omega| (Stan Reference Manual)."""
    lp = mp.mpf(0)
    for i in range(1, q):
        ss = mp.mpf(0)
        for j in range(i):
            v = 1 - ss
            z = L[i, j] / mp.sqrt(v)
            lp += mp.log(1 - z * z) + mp.log(v) / 2
            ss += L[i, j] ** 2
    return lp


def raw(sd, L, q, eta, kind):
    """SD priors with the Jacobian of log SD, the LKJ density on L_R, and the stick-breaking Jacobian."""
    lp = sum(log_sd_prior(kind, s) + mp.log(s) for s in sd)
    lp += sum((q - i - 1 + 2 * (eta - 1)) * mp.log(L[i, i]) for i in range(1, q))
    return lp + stick_breaking(L, q)


def K(sd, L, q):
    """log |dD / d theta| without q log 2."""
    k = (q + 1) * sum(mp.log(s) for s in sd)
    k += sum((q - i - 1) * mp.log(L[i, i]) for i in range(1, q))
    return k + stick_breaking(L, q)


def factors(D, q):
    """SDs and L_R of a covariance matrix, by its Cholesky factorization."""
    sd = [mp.sqrt(D[t, t]) for t in range(q)]
    C = mp.cholesky(D)
    L = mp.zeros(q, q)
    for i in range(q):
        for j in range(i + 1):
            L[i, j] = C[i, j] / sd[i]
    return sd, L


def digits_for(om):
    """Working digits: the smallest pivot of D is about exp(-2 sum |omega|) of the largest."""
    return 80 + int(2.2 * sum(abs(float(o)) for o in om) / math.log(10))


def point(q, s):
    om = [omega(c, q, s) for c in range(q * (q - 1) // 2)]
    return [tau(t, q) for t in range(q)], om


def value(kind_of_case, q, eta, s, m, prior):
    th, om = point(q, s)
    mp.mp.dps = digits_for(om)
    th, om = point(q, s)
    eta = mp.mpf(eta)
    sd = [mp.exp(t) for t in th]
    L = corr_factor(om, q)
    if kind_of_case == 'RAW':
        return raw(sd, L, q, eta, prior)
    if kind_of_case == 'JACOBIAN':
        return K(sd, L, q)
    S = mp.diag(sd)
    D = S * L * L.T * S
    T = mp.matrix(q, q)
    for i in range(q):
        for j in range(q):
            T[i, j] = T_entry(i, j, q, m)
    sdc, Lc = factors(T * D * T.T, q)
    if kind_of_case == 'CENTRED_PARAMS':     # PriorSpec::density_of_centred
        return raw(sdc, Lc, q, eta, prior)
    return raw(sdc, Lc, q, eta, prior) - K(sdc, Lc, q) + K(sd, L, q)     # TRANSFORMED


def main():
    rows = []
    n = 0
    for q in (2, 3, 4, 5, 6, 8):
        for eta in (0.5, 1, 2, 4):
            for s in (0.5, 2, 6, 12):
                rows.append(('RAW', q, eta, s, 0, n % 3))
                n += 1
    for q in (2, 4):
        for eta in (0.5, 1, 4):
            rows.append(('RAW', q, eta, 400, 0, n % 3))
            n += 1
    for q in (2, 3, 4, 6):
        for eta in (0.5, 1, 2):
            for s, m in ((0.5, 1), (2, 1), (2, 50), (6, 50), (12, 1)):
                rows.append(('TRANSFORMED', q, eta, s, m, n % 3))
                n += 1
    for q in (2, 3, 4):
        for eta in (1, 2):
            for s, m in ((0.5, 1), (2, 1)):
                rows.append(('CENTRED_PARAMS', q, eta, s, m, n % 3))
                n += 1
    for q in (2, 3, 4, 5, 6):
        for s in (0.5, 2, 6, 12):
            rows.append(('JACOBIAN', q, 1, s, 0, 0))
    print('// Written by tools/gen_prior_density_reference.py (mpmath %s): do not edit.' % mp.__version__)
    print('// kind, q, eta, scale of omega, scale of T, SD prior (0 PC, 1 half-normal, 2 half-Cauchy), value')
    for kind, q, eta, s, m, prior in rows:
        v = value(kind, q, eta, s, m, prior)
        print('{PriorRef::%s, %d, %s, %s, %d, %d, %s},' % (kind, q, repr(float(eta)), repr(float(s)), m, prior, mp.nstr(v, 20)))
    # The audit's point with its omegas scaled: q = 6, eta = 1, half-normal SD priors of scale 2.
    print('// AUDIT: the point of the external audit of 2026-12-28, its omegas multiplied by the scale; q = 6, eta = 1,')
    print('// half-normal priors of scale 2 on the SDs.')
    for scale in (0.0, 0.1, 0.5, 0.75, 0.85, 1.0, 1.25):
        mp.mp.dps = 200
        th = [mp.mpf(v) for v in AUDIT_POINT[:6]]
        om = [mp.mpf(v) * mp.mpf(scale) for v in AUDIT_POINT[6:]]
        sd = [mp.exp(t) for t in th]
        L = corr_factor(om, 6)
        two = mp.mpf(2)
        v = sum(mp.log(2 / mp.pi) / 2 - mp.log(two) - s * s / (2 * two * two) + mp.log(s) for s in sd)
        v += sum((6 - i - 1) * mp.log(L[i, i]) for i in range(1, 6)) + stick_breaking(L, 6)
        print('{PriorRef::AUDIT, 6, 1.0, %s, 0, 1, %s},' % (repr(scale), mp.nstr(v, 20)))


if __name__ == '__main__':
    main()
