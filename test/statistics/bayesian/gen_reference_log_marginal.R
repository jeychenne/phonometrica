# =====================================================================
# statistics/bayesian/gen_reference_log_marginal.R
# =====================================================================
# Data and exact references of test_log_marginal.phon (fix batch 24,
# audit A6-F6 and A6-F7): the log marginal likelihood log p(y) of Bayesian
# models, on which Bayes factors rest.
#
# Writes the simulated data into test/data/log_marginal/ and the references
# into reference_log_marginal.json. No sampler: every reference is an
# integral computed here from the definition of the model, under priors
# given explicitly in the test (fixed effects N(0, 10^2), the intercept
# included and not centred; SDs PC(2, 0.05); LKJ(eta); for the families
# without random effects N(0, 2.5^2), Gamma(2, 0.1) on theta and phi, and on
# nu restricted to [2, 1000], renormalised there). Positive parameters are on
# the log scale with the Jacobian of the log, correlations on atanh.
#
#   1. Gaussian mixed models: with beta and the random effects integrated
#      out, y | theta ~ N(0, V(theta) + X S X'), so log p(y, theta) is exact,
#      and log p(y) is its integral over theta on a lattice in the
#      coordinates of the Laplace approximation at the mode (step 0.25 with
#      two hyperparameters, 0.6 with three or four; every point within 16
#      (or 12) of the mode; |z| <= 15). Random intercepts (three data
#      sets, one with a speaker SD of 0.02), crossed intercepts, and a
#      random slope, correlated under LKJ(1), LKJ(2), LKJ(4), and
#      uncorrelated: (1|g) + (0 + x|g). The model without random effects, by
#      quadrature over log sigma. y_k = 1000 y and x_k = 1000 x, for the
#      test of units.
#   2. Negative binomial, beta and Student-t models without random
#      effects, y ~ x: the integral over all the parameters, on a lattice of
#      step 0.4 in the coordinates of the Laplace approximation at the mode.
#   3. Binary and Poisson models with a random intercept (30 speakers x 6,
#      40 x 3): each speaker's effect by the trapezoid rule, then a lattice
#      of step 0.5 over (beta, log sd(g)).
#
# Run from this folder:  LC_ALL=C Rscript --vanilla gen_reference_log_marginal.R
# (R 4.5.0, base R and jsonlite; about 4 minutes, under 300 MB)
# =====================================================================

suppressPackageStartupMessages(library(jsonlite))
out <- file.path("..", "..", "data", "log_marginal")
dir.create(out, showWarnings = FALSE, recursive = TRUE)
w <- function(d, f) write.table(d, file.path(out, f), sep = "\t", quote = FALSE, row.names = FALSE)
refs <- list()

lse <- function(x) { m <- max(x); m + log(sum(exp(x - m))) }
pc <- function(sd, u = 2, a = 0.05) { l <- -log(a) / u; log(l) - l * sd }

# log of the integral of exp(lp) over R^d: lattice of step h around the mode,
# in the coordinates of the Laplace approximation (curvature floored at 1/25).
integral <- function(lp, th0, h, drop, zmax = 15) {
  nl <- function(t) { v <- tryCatch(-lp(t), error = function(e) 1e10); if (is.finite(v)) v else 1e10 }
  o <- optim(th0, nl, control = list(reltol = 1e-12, maxit = 5000))
  o <- optim(o$par, nl, method = "BFGS", control = list(reltol = 1e-15, maxit = 1000))
  d <- length(th0); H <- optimHess(o$par, nl, control = list(ndeps = rep(1e-3, d)))
  ev <- eigen(H, symmetric = TRUE); Tm <- ev$vectors %*% diag(1 / sqrt(pmax(ev$values, 1 / 25)), d)
  key <- function(i) paste(i, collapse = ","); seen <- new.env(); Q <- list(rep(0L, d)); assign(key(Q[[1]]), 1, seen)
  v <- numeric(0); qi <- 1
  while (qi <= length(Q)) {
    i <- Q[[qi]]; qi <- qi + 1; l <- -nl(o$par + drop(Tm %*% (h * i)))
    if (l < -o$value - drop) next
    v <- c(v, l)
    for (j in 1:d) for (s in c(-1L, 1L)) { k <- i; k[j] <- k[j] + s
      if (max(abs(k)) * h <= zmax && is.null(seen[[key(k)]])) { assign(key(k), 1, seen); Q[[length(Q) + 1]] <- k } }
  }
  lse(v) + d * log(h) + as.numeric(determinant(Tm)$modulus)
}

# ── 1. Gaussian mixed models ─────────────────────────────────────────
gauss_lp <- function(y, X, Zs) {
  n <- length(y); P <- 100 * tcrossprod(X)
  function(V) { R <- chol(V); -0.5 * n * log(2 * pi) - sum(log(diag(R))) - 0.5 * sum(backsolve(R, y, transpose = TRUE)^2) }
}
set.seed(20261224)
mk <- function(J, m, su, se = 0.5) {
  g <- rep(sprintf("s%02d", 1:J), each = m); x <- round(rnorm(J * m), 3)
  data.frame(y = round(1 + 0.4 * x + rnorm(J, 0, su)[as.integer(factor(g))] + rnorm(J * m, 0, se), 4), x = x, g = g)
}
ri_case <- function(tag, d) {
  w(transform(d, y_k = y * 1000, x_k = x * 1000), paste0(tag, ".tsv")); n <- nrow(d); X <- cbind(1, d$x); A <- tcrossprod(model.matrix(~ 0 + factor(g), d)); P <- 100 * tcrossprod(X)
  base <- gauss_lp(d$y, X)
  lp <- function(t) { V <- P + exp(2 * t[1]) * A; diag(V) <- diag(V) + exp(2 * t[2]); base(V) + sum(t) + pc(exp(t[1])) + pc(exp(t[2])) }
  lp0 <- function(t) { V <- P; diag(V) <- diag(V) + exp(2 * t); base(V) + t + pc(exp(t)) }
  q <- sapply(seq(-5, 3, by = 0.002), lp0)
  refs[[tag]] <<- list(log_marginal = integral(lp, c(-1, -1), 0.25, 16), log_marginal_without = lse(q) + log(0.002))
}
ri_case("ri_j5", mk(5, 8, 0.5))
ri_case("ri_j8_small", mk(8, 8, 0.02))
ri_case("ri_j20", mk(20, 5, 0.8))

d <- mk(8, 6, 0.5); d$item <- rep(sprintf("i%d", 1:6), 8); d$y <- round(d$y + rnorm(6, 0, 0.4)[rep(1:6, 8)], 4); w(transform(d, y_k = y * 1000, x_k = x * 1000), "crossed.tsv")
{
  X <- cbind(1, d$x); P <- 100 * tcrossprod(X); A <- tcrossprod(model.matrix(~ 0 + factor(g), d)); B <- tcrossprod(model.matrix(~ 0 + factor(item), d))
  base <- gauss_lp(d$y, X)
  lp <- function(t) { V <- P + exp(2 * t[1]) * A + exp(2 * t[2]) * B; diag(V) <- diag(V) + exp(2 * t[3]); base(V) + sum(t) + pc(exp(t[1])) + pc(exp(t[2])) + pc(exp(t[3])) }
  refs[["crossed"]] <- list(log_marginal = integral(lp, c(-1, -1, -1), 0.6, 12))
}

d <- mk(12, 8, 0.5); d$y <- round(d$y + rnorm(12, 0, 0.3)[as.integer(factor(d$g))] * d$x, 4); w(d, "slope.tsv")
{
  n <- nrow(d); X <- cbind(1, d$x); P <- 100 * tcrossprod(X); Z0 <- model.matrix(~ 0 + factor(g), d)
  A <- tcrossprod(Z0); B <- tcrossprod(Z0 * d$x); C <- tcrossprod(Z0, Z0 * d$x); C <- C + t(C); base <- gauss_lp(d$y, X)
  lpu <- function(t) { V <- P + exp(2 * t[1]) * A + exp(2 * t[2]) * B; diag(V) <- diag(V) + exp(2 * t[3]); base(V) + sum(t) + pc(exp(t[1])) + pc(exp(t[2])) + pc(exp(t[3])) }
  refs[["slope_uncorrelated"]] <- list(log_marginal = integral(lpu, c(-1, -1, -1), 0.6, 12))
  for (eta in c(1, 2, 4)) {
    logc <- (2 * eta - 1) * log(2) + lbeta(eta, eta)    # LKJ(eta), q = 2: density of rho (1 - rho^2)^(eta - 1) / c
    lp <- function(t) { r <- tanh(t[3]); V <- P + exp(2 * t[1]) * A + exp(2 * t[2]) * B + r * exp(t[1] + t[2]) * C; diag(V) <- diag(V) + exp(2 * t[4])
      base(V) + t[1] + t[2] + t[4] + pc(exp(t[1])) + pc(exp(t[2])) + pc(exp(t[4])) + eta * log1p(-r^2) - logc }
    refs[[paste0("slope_lkj", eta)]] <- list(log_marginal = integral(lp, c(-1, -1, 0, -1), 0.6, 12), log_c = logc)
  }
}

# ── 2. Families without random effects ──────────────────────────────
ig <- function(v) dgamma(v, 2, 0.1, log = TRUE)
nu_mass <- log(pgamma(1000, 2, 0.1) - pgamma(2, 2, 0.1))
fam <- list(
  negbin = list(st = c(0.5, 0, 1), ll = function(y, e, t) dnbinom(y, mu = exp(e), size = exp(t[3]), log = TRUE), pr = function(t) ig(exp(t[3])) + t[3]),
  beta = list(st = c(0, 0, 2), ll = function(y, e, t) { m <- plogis(e); p <- exp(t[3]); dbeta(y, m * p, (1 - m) * p, log = TRUE) }, pr = function(t) ig(exp(t[3])) + t[3]),
  student = list(st = c(1, 0.4, -0.7, 1.2), ll = function(y, e, t) dt((y - e) / exp(t[3]), exp(t[4]), log = TRUE) - t[3],
                 pr = function(t) if (t[4] < log(2) || t[4] > log(1000)) -Inf else pc(exp(t[3])) + t[3] + ig(exp(t[4])) + t[4] - nu_mass))
set.seed(20261225); x <- round(rnorm(50), 3)
ys <- list(negbin = rnbinom(50, mu = exp(0.8 + 0.4 * x), size = 2),
           beta = round(pmin(pmax(rbeta(50, plogis(0.3 * x) * 8, (1 - plogis(0.3 * x)) * 8), 0.001), 0.999), 5),
           student = round(1 + 0.4 * x + 0.5 * rt(50, 3), 5))
for (f in names(fam)) {
  y <- ys[[f]]; w(data.frame(y = y, x = x), paste0("nore_", f, ".tsv")); F <- fam[[f]]
  lp <- function(t) { v <- sum(F$ll(y, t[1] + t[2] * x, t)) + sum(dnorm(t[1:2], 0, 2.5, log = TRUE)) + F$pr(t); if (is.finite(v)) v else -1e10 }
  refs[[paste0("nore_", f)]] <- list(log_marginal = integral(lp, F$st, 0.4, 14, 20))
}

# ── 3. Binary and Poisson random intercepts ─────────────────────────
# beta ~ N(0, 2.5^2) (intercept included), sd(g) ~ PC(1, 0.05). Each
# speaker's effect integrated by the trapezoid rule over u / sd (201 nodes
# on [-7, 7]), then a lattice over (beta_0, beta_1, log sd).
glmm_lml <- function(d, fam) {
  G <- as.integer(factor(d$g)); uz <- seq(-7, 7, by = 0.07); lw <- dnorm(uz, log = TRUE) + log(0.07)
  ll <- if (fam == "poisson") function(e) d$y * e - exp(e) - lgamma(d$y + 1) else function(e) d$y * e - log1p(exp(e))
  rl <- function(M) { m <- apply(M, 1, max); m + log(rowSums(exp(M - m))) }
  lp <- function(t) { if (abs(t[3]) > 6 || max(abs(t[1:2])) > 50) return(-1e10)
    S <- rowsum(ll(outer(t[1] + t[2] * d$x, exp(t[3]) * uz, "+")), G)
    sum(rl(sweep(S, 2, lw, "+"))) + sum(dnorm(t[1:2], 0, 2.5, log = TRUE)) + pc(exp(t[3]), 1) + t[3] }
  integral(lp, c(0, 0, -0.5), 0.5, 12)
}
# WAIC and LOO-IC of the same models, exact (fix batch 25, audit A6-F5): on
# a lattice of step 0.5 in the frame of the Laplace approximation of
# (beta_0, beta_1, log sd), grown until the log density has dropped by 12,
# the pointwise moments of each speaker's effect by the same trapezoid rule;
# LOO by the harmonic mean of p(y_i | theta, beta, the speaker's other rows).
glmm_waic_loo <- function(d, fam, step = 0.5, drop = 12) {
  G <- as.integer(factor(d$g)); n <- nrow(d); uz <- seq(-7, 7, by = 0.07); lw <- dnorm(uz, log = TRUE) + log(0.07)
  ll <- if (fam == "poisson") function(e) { e <- pmin(e, 30); d$y * e - exp(e) - lgamma(d$y + 1) } else function(e) d$y * e - log1p(exp(e))
  core <- function(t) { L <- ll(outer(t[1] + t[2] * d$x, exp(t[3]) * uz, "+")); list(L = L, S = rowsum(L, G)) }
  pr <- function(t) sum(dnorm(t[1:2], 0, 2.5, log = TRUE)) + pc(exp(t[3]), 1) + t[3]
  rl <- function(M) { m <- apply(M, 1, max); m + log(rowSums(exp(M - m))) }
  nl <- function(t) { if (abs(t[3]) > 6 || max(abs(t[1:2])) > 50) return(1e10); -(sum(rl(sweep(core(t)$S, 2, lw, "+"))) + pr(t)) }
  o <- optim(c(0, 0, -0.5), nl, control = list(reltol = 1e-11, maxit = 3000)); o <- optim(o$par, nl, method = "BFGS", control = list(reltol = 1e-14))
  ev <- eigen(optimHess(o$par, nl)); Tm <- ev$vectors %*% diag(1 / sqrt(pmax(ev$values, 0.04)))
  key <- function(i) paste(i, collapse = ","); seen <- new.env(); Q <- list(c(0L, 0L, 0L)); assign(key(Q[[1]]), 1, seen); qi <- 1
  W <- 0; p1 <- m1 <- m2 <- ic <- rep(0, n)
  while (qi <= length(Q)) { i <- Q[[qi]]; qi <- qi + 1; t <- o$par + drop(Tm %*% (step * i)); c0 <- core(t); A <- sweep(c0$S, 2, lw, "+"); lg <- rl(A)
    l <- sum(lg) + pr(t); if (!is.finite(l) || l < -o$value - drop) next; w <- exp(l + o$value); W <- W + w
    P <- exp(A - lg)[G, ]; p1 <- p1 + w * rowSums(P * exp(c0$L)); m1 <- m1 + w * rowSums(P * c0$L); m2 <- m2 + w * rowSums(P * c0$L^2)
    ic <- ic + w * rowSums(exp(A[G, ] - lg[G] - c0$L))
    for (j in 1:3) for (s in c(-1L, 1L)) { k <- i; k[j] <- k[j] + s; if (max(abs(k)) * step <= 15 && is.null(seen[[key(k)]])) { assign(key(k), 1, seen); Q[[length(Q) + 1]] <- k } } }
  pw <- m2 / W - (m1 / W)^2
  list(waic = -2 * sum(log(p1 / W) - pw), loo_ic = 2 * sum(log(ic / W)))
}
set.seed(20261226)
mkg <- function(J, m, su) { g <- rep(sprintf("s%02d", 1:J), each = m); x <- round(rnorm(J * m), 3); list(g = g, x = x, e = 0.4 * x + rnorm(J, 0, su)[as.integer(factor(g))]) }
q <- mkg(30, 6, 1); d <- data.frame(y = rbinom(180, 1, plogis(0.3 + q$e)), x = q$x, g = q$g); w(d, "binary_ri.tsv")
refs[["binary_ri"]] <- c(list(log_marginal = glmm_lml(d, "binomial")), glmm_waic_loo(d, "binomial"))
q <- mkg(40, 3, 1); d <- data.frame(y = rpois(120, exp(0.5 + q$e)), x = q$x, g = q$g); w(d, "poisson_ri.tsv")
refs[["poisson_ri"]] <- c(list(log_marginal = glmm_lml(d, "poisson")), glmm_waic_loo(d, "poisson"))

writeLines(toJSON(list(generator = "gen_reference_log_marginal.R", models = refs), auto_unbox = TRUE, digits = 10, pretty = TRUE),
           "reference_log_marginal.json")
for (k in names(refs)) cat(sprintf("%-20s %s\n", k, paste(sprintf("%.5f", unlist(refs[[k]])), collapse = " ")))
