# =====================================================================
# gen_reference_external_audit.R -- exact posteriors for the findings of
# the external audit of the statistical code of 2026-12-26
# (audit-ledger.md) that concern the WAIC and LOO-IC of Bayesian fits.
# =====================================================================
# Run:    Rscript --vanilla gen_reference_external_audit.R
#
# Writes test/data/external_audit/beta_tails.tsv and zero_rows.tsv, and
# reference_external_audit.json. Base R only: nothing comes from
# Phonometrica. Every posterior is integrated by Gauss-Legendre quadrature
# in each dimension, with two numbers of nodes; the generator stops if they
# differ by more than 1e-6 on any criterion.
#
# 03  beta regression y ~ 1, 60 values of which 8 lie within 1e-10 of a
#     bound: b ~ N(0, 2.5^2), phi ~ Gamma(1, 0.01).
# 08  y ~ 0 + x with x = 0 in a sixth of the rows, whose linear predictor is
#     0 whatever the coefficient: Poisson and negative binomial, b ~ N(0,
#     2.5^2), theta ~ Gamma(1, 0.01); and Poisson with a random slope,
#     y ~ 0 + x + (0 + x | g), its SD ~ half-normal(1).
# =====================================================================

suppressPackageStartupMessages(library(jsonlite))
self_dir <- (function() {
    args <- commandArgs(trailingOnly = FALSE)
    file_arg <- grep("^--file=", args, value = TRUE)
    if (length(file_arg) > 0L) return(normalizePath(dirname(gsub("~+~", " ", sub("^--file=", "", file_arg[1]), fixed = TRUE))))
    getwd()
})()
data_dir <- file.path(self_dir, "..", "..", "data", "external_audit")

# Nodes and log weights of Gauss-Legendre quadrature on [a, b] (Golub & Welsch 1969).
legendre <- function(m, a, b) {
    i <- 1:(m - 1)
    off <- i / sqrt(4 * i^2 - 1)
    J <- matrix(0, m, m)
    J[cbind(i, i + 1)] <- J[cbind(i + 1, i)] <- off
    e <- eigen(J, symmetric = TRUE)
    list(x = (a + b) / 2 + (b - a) / 2 * e$values, lw = log((b - a) * e$vectors[1, ]^2))
}
lse <- function(v) { m <- max(v); m + log(sum(exp(v - m))) }

# From the pointwise log-likelihoods (n x nodes) and the log posterior weights of the nodes, not normalized.
criteria <- function(L, lw, mean_of) {
    log_ml <- lse(lw)
    lw <- lw - log_ml
    w <- exp(lw)
    lppd <- apply(L, 1, function(l) lse(l + lw))
    e1 <- drop(L %*% w)
    p <- drop(L^2 %*% w) - e1^2
    loo <- apply(L, 1, function(l) -lse(lw - l))
    list(log_marginal = log_ml, waic = -2 * sum(lppd - p), loo = -2 * sum(loo), mean = sum(w * mean_of),
         sd = sqrt(sum(w * mean_of^2) - sum(w * mean_of)^2))
}
# The same reference with two numbers of nodes.
stable <- function(f, m1, m2) {
    a <- f(m1); b <- f(m2)
    d <- max(abs(unlist(a) - unlist(b)))
    if (d > 1e-6) stop("two numbers of nodes differ by ", signif(d, 3))
    b
}

out <- list(r_version = R.version.string)

# ── 03 ────────────────────────────────────────────────────────────────
set.seed(20261226)
y <- pmin(pmax(rbeta(60, 0.09, 0.08), 1e-280), 1 - 2^-53)
text <- sprintf("%.17g", y)
write.table(data.frame(y = text), file.path(data_dir, "beta_tails.tsv"), sep = "\t", row.names = FALSE, quote = FALSE)
y <- as.numeric(text)
stopifnot(sum(y < 1e-10) >= 3, sum(y > 1 - 1e-10) >= 3)
out$beta <- stable(function(m) {
    b <- legendre(m, -4, 4); f <- legendre(m, log(0.03), log(3))
    g <- expand.grid(i = 1:m, j = 1:m)
    mu <- plogis(b$x[g$i]); phi <- exp(f$x[g$j]); s1 <- mu * phi; s2 <- (1 - mu) * phi
    L <- outer(log(y), s1 - 1) + outer(log1p(-y), s2 - 1) + rep(lgamma(phi) - lgamma(s1) - lgamma(s2), each = length(y))
    lw <- colSums(L) + b$lw[g$i] + f$lw[g$j] + dnorm(b$x[g$i], 0, 2.5, log = TRUE) + dgamma(phi, 1, 0.01, log = TRUE) + log(phi)
    criteria(L, lw, b$x[g$i])
}, 200, 240)
out$beta$near_bounds <- sum(y < 1e-10 | y > 1 - 1e-10)

# ── 08 ────────────────────────────────────────────────────────────────
set.seed(808)
n <- 60
x <- round(rnorm(n), 3)
x[seq(1, n, by = 6)] <- 0
g <- rep(1:10, each = 6)
slope <- rnorm(10, 0.5, 0.4)
pois <- rpois(n, exp(slope[g] * x))
nb <- rnbinom(n, mu = exp(0.5 * x), size = 1.5)
write.table(data.frame(x, g = sprintf("g%02d", g), pois, nb), file.path(data_dir, "zero_rows.tsv"), sep = "\t", row.names = FALSE, quote = FALSE)
out$poisson <- stable(function(m) {
    b <- legendre(m, -1.5, 2.5)
    L <- sapply(b$x, function(v) dpois(pois, exp(v * x), log = TRUE))
    criteria(L, colSums(L) + b$lw + dnorm(b$x, 0, 2.5, log = TRUE), b$x)
}, 200, 240)
out$negbin <- stable(function(m) {
    b <- legendre(m, -1.5, 2.5); f <- legendre(m, log(0.05), log(5000))
    q <- expand.grid(i = 1:m, j = 1:m)
    L <- mapply(function(i, j) dnbinom(nb, mu = exp(b$x[i] * x), size = exp(f$x[j]), log = TRUE), q$i, q$j)
    lw <- colSums(L) + b$lw[q$i] + f$lw[q$j] + dnorm(b$x[q$i], 0, 2.5, log = TRUE) + dgamma(exp(f$x[q$j]), 1, 0.01, log = TRUE) + f$x[q$j]
    criteria(L, lw, b$x[q$i])
}, 200, 240)
# The random slopes u_g ~ N(0, tau^2) of the groups are independent given (b, tau): one integral per group, and per
# group and observation for the predictive density without this observation and the moments of the log-likelihood.
out$poisson_slope <- stable(function(m) {
    b <- legendre(m, -1, 2); s <- legendre(m, 0, 3.5); z <- legendre(m + 40, -8, 8)
    q <- expand.grid(i = 1:m, j = 1:m)
    lz <- z$lw + dnorm(z$x, log = TRUE)
    M <- nrow(q)
    log_lik <- numeric(M)
    lp <- le <- e1 <- e2 <- matrix(0, n, M)   # per node of (b, tau): log E[p], log E[1/p], E[log p], E[(log p)^2]
    for (k in 1:M) {
        eta <- b$x[q$i[k]] + s$x[q$j[k]] * z$x
        for (h in 1:10) {
            rows <- which(g == h)
            l <- sapply(rows, function(r) pois[r] * x[r] * eta - exp(x[r] * eta) - lgamma(pois[r] + 1))   # nodes x rows
            v <- lz + rowSums(l)
            total <- lse(v)
            log_lik[k] <- log_lik[k] + total
            w <- exp(v - total)
            for (c in seq_along(rows)) {
                lp[rows[c], k] <- lse(v - total + l[, c])
                le[rows[c], k] <- lse(v - total - l[, c])
                e1[rows[c], k] <- sum(w * l[, c])
                e2[rows[c], k] <- sum(w * l[, c]^2)
            }
        }
    }
    lw <- log_lik + b$lw[q$i] + s$lw[q$j] + dnorm(b$x[q$i], 0, 2.5, log = TRUE) + log(2) + dnorm(s$x[q$j], log = TRUE)
    log_ml <- lse(lw)
    lw <- lw - log_ml
    w <- exp(lw)
    lppd <- apply(lp, 1, function(l) lse(l + lw))
    p <- drop(e2 %*% w) - drop(e1 %*% w)^2
    loo <- -apply(le, 1, function(l) lse(l + lw))
    list(log_marginal = log_ml, waic = -2 * sum(lppd - p), loo = -2 * sum(loo), mean = sum(w * b$x[q$i]))
}, 90, 120)

write_json(out, file.path(self_dir, "reference_external_audit.json"), auto_unbox = TRUE, digits = NA, pretty = TRUE)
