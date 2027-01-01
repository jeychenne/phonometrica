# =====================================================================
# gen_reference_family_numerics.R — high-precision references for the
# pointwise functions of phon/statistics/family.hpp checked by the ctest
# case family_numerics (tools/test_family_numerics.cpp).
# =====================================================================
# Run:    Rscript --vanilla gen_reference_family_numerics.R
#
# Regression test for audit findings A1-F3, A1-F7 and A1-F8 (methods-paper
# audit, 2026-12-10; fix batch 5), at the level of the family functions,
# which the phon test scripts cannot reach:
#   * negbin.tsv: the NB2 log-density log f(y; μ, θ) on a grid of y and μ
#     from 0 to 1e6 and θ from 1e-3 to 1e15, from lgamma and log in 300-bit
#     arithmetic (Rmpfr). (R's dnbinom is not the reference: it is off by up
#     to 0.5 on this grid, where it drops the μ²/2θ term for y < 1e-10 θ.)
#     The old evaluation had errors of 2.6e-5 at θ = 1e10 and of order 1 at
#     1e14 (A1-F3); required now: below 1e-9 where 1e-9 is above the
#     resolution of a double at the value (|log f| < 4e6), and within 4 ulp
#     of the value elsewhere.
#   * bernoulli.tsv: the Bernoulli log-likelihood, score y − μ, weight
#     μ(1 − μ) and third derivative −μ(1 − μ)(1 − 2μ), as functions of η
#     from −800 to 800 for y = 0 and 1, in 300-bit arithmetic. The old
#     functions clamped μ to [1e-10, 1 − 1e-10] and formed 1 − μ from μ
#     (A1-F7); required now: relative error below 1e-14.
#   * beta_d3.tsv: the third derivative in η of the beta log-likelihood at
#     200 random points (|η| ≤ 15, φ from 0.1 to 1e5, 40 responses within
#     1e-3 to 1e-14 of a bound), as a central third difference of the
#     log-density with h = 1e-25 in 400-bit arithmetic. The old function was
#     a double-precision third difference with h = 1e-4 (A1-F8: relative
#     errors of 1e-3 and more); required now: relative error below 1e-10.
#
# Writes test/data/family_numerics/*.tsv.
# =====================================================================

suppressPackageStartupMessages(library(Rmpfr))

self_dir <- (function() {
    args <- commandArgs(trailingOnly = FALSE)
    file_arg <- grep("^--file=", args, value = TRUE)
    if (length(file_arg) > 0L) return(normalizePath(dirname(gsub("~+~", " ", sub("^--file=", "", file_arg[1]), fixed = TRUE))))
    getwd()
})()
out_dir <- file.path(self_dir, "..", "..", "data", "family_numerics")
dir.create(out_dir, showWarnings = FALSE, recursive = TRUE)
num <- function(x) trimws(formatC(x, digits = 17, format = "g"))
put <- function(d, name) {
    d[] <- lapply(d, num)
    write.table(d, file.path(out_dir, name), sep = "\t", quote = FALSE, row.names = FALSE)
}

# NB2
g <- expand.grid(y = c(0, 1, 2, 5, 17, 100, 1e3, 1e5, 1e6), mu = c(1e-8, 1e-3, 0.1, 1, 3.7, 50, 1e3, 1e5, 1e6),
                 theta = c(1e-3, 1e-2, 0.1, 0.5, 1, 2.5, 10, 100, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e10, 1e12, 1e14, 1e15))
y <- mpfr(g$y, 300); th <- mpfr(g$theta, 300); m <- mpfr(g$mu, 300)
g$logf <- as.numeric(lgamma(y + th) - lgamma(th) - lgamma(y + 1) + th * log(th / (th + m)) + y * log(m / (th + m)))
put(g, "negbin.tsv")

# Bernoulli, from eta
g <- expand.grid(y = c(0, 1), eta = c(-800, -100, -40, -36.8, -30, -25, -23.1, -20, -5, -0.5, 0, 0.5, 5, 20,
                                      23.1, 25, 30, 36.8, 40, 100, 800))
e <- mpfr(g$eta, 300); yy <- mpfr(g$y, 300)
mu <- 1 / (1 + exp(-e)); mu1 <- 1 / (1 + exp(e))
g$loglik <- as.numeric(-yy * log1p(exp(-e)) - (1 - yy) * log1p(exp(e)))
g$score <- as.numeric(yy * mu1 - (1 - yy) * mu)
g$weight <- as.numeric(mu * mu1)
g$d3 <- as.numeric(-mu * mu1 * (mu1 - mu))
put(g, "bernoulli.tsv")

# Beta third derivative
set.seed(20261211)
N <- 200
p <- data.frame(y = runif(N, 0.001, 0.999), eta = runif(N, -15, 15), phi = 10^runif(N, -1, 5))
p$y[1:20] <- 10^runif(20, -14, -3); p$y[21:40] <- 1 - 10^runif(20, -14, -3)
p$y <- as.numeric(num(p$y)); p$eta <- as.numeric(num(p$eta)); p$phi <- as.numeric(num(p$phi))
ll_eta <- function(e, y, phi) { mu <- 1 / (1 + exp(-e)); a <- mu * phi; b <- (1 - mu) * phi
    lgamma(phi) - lgamma(a) - lgamma(b) + (a - 1) * log(y) + (b - 1) * log1p(-y) }
p$d3 <- sapply(seq_len(N), function(i) {
    e <- mpfr(p$eta[i], 400); y <- mpfr(p$y[i], 400); phi <- mpfr(p$phi[i], 400); h <- mpfr(1e-25, 400)
    as.numeric((ll_eta(e + 2 * h, y, phi) - 2 * ll_eta(e + h, y, phi) + 2 * ll_eta(e - h, y, phi) - ll_eta(e - 2 * h, y, phi)) / (2 * h^3))
})
put(p, "beta_d3.tsv")
cat("wrote", out_dir, "\n")
