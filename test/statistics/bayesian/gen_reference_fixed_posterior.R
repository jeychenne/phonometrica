# =====================================================================
# statistics/bayesian/gen_reference_fixed_posterior.R
# =====================================================================
# Data and exact references of test_fixed_posterior.phon (fix batch 17:
# Bayesian models without random effects, audit A5a-F5, F6, F7, F8, and
# the priors of NB theta and beta phi in mixed models).
#
# Writes the simulated data into test/data/fixed_posterior/ and the
# references into reference_fixed_posterior.json. No sampler: every
# reference is an exact computation under the priors Phonometrica states
# (fix batch 16), written here from their definition:
#   s = 2.5 sd(y) (identity link) or max(2.5, 2.5 sd(link y)) (logit:
#   y clamped to [0.001, 0.999]; log: log(y + 0.5)); the intercept prior
#   N(centre, s) is on the linear predictor at the means of the columns
#   (centre: mean(y); logit or log of the mean of y); the slope of x has
#   N(0, s / sd(x)); sd(residual) and the SD of a random intercept
#   PC(s, 0.05); theta and phi Gamma(1, 0.01). A prior set by name is on
#   the coefficient itself.
#
#   1. Gaussian: the posterior with sigma integrated out, by quadrature
#      over log sigma (4001 points; given sigma the posterior of beta is
#      normal): mean, SD and equal-tailed interval of each coefficient,
#      of sd(residual), and the log marginal likelihood.
#   2. Binomial and Poisson: the posterior mode (Newton's method), the
#      engine's approximation written from its definition (the normal
#      approximation at the mode, its mean moved by the simplified Laplace
#      correction, limited to 2.5 SDs at the mode), and the exact posterior by
#      quadrature on a 1001 x 1001 grid (mean, SD, interval).
#   3. Negative binomial and beta: the mode of the posterior of log theta
#      or log phi (and of the log SD of the speakers) with the Gamma prior,
#      the coefficients (and speaker effects) integrated out by the Laplace
#      approximation in (beta, u) jointly, with the observed information
#      (the engine's target since fix batch 18, audit A5a-F3), and the
#      conditional mode of beta there. (Batch 17 had the joint mode of
#      (beta, theta), which the engine located then.)
#
# Run from this folder:  LC_ALL=C Rscript --vanilla gen_reference_fixed_posterior.R
# (about 30 seconds)
# =====================================================================

suppressPackageStartupMessages(library(jsonlite))
out <- file.path("..", "..", "data", "fixed_posterior")
dir.create(out, showWarnings = FALSE, recursive = TRUE)
w <- function(d, f) write.table(d, file.path(out, f), sep = "\t", quote = FALSE, row.names = FALSE)
refs <- list()

pc_lp <- function(s, U, a = 0.05) { lam <- -log(a) / U; log(lam) - lam * s }
hc_lp <- function(s, scale) log(2) - log(pi) - log(scale) - log1p((s / scale)^2)

# The fixed-effect prior: independent normals on C beta. `means` are the
# column means of the rows used; `user` a list name -> c(mean, sd).
fixed_prior <- function(X, s, centre, sdx, user = list(), level_cols = character()) {
  p <- ncol(X); nm <- colnames(X); C <- diag(p); m <- rep(0, p); sdv <- rep(s, p)
  cm <- colMeans(X)
  for (j in seq_len(p)) {
    if (nm[j] == "Intercept" || nm[j] %in% level_cols) {
      m[j] <- centre
      others <- setdiff(seq_len(p), c(j, match(level_cols, nm)))
      C[j, others] <- cm[others]
    } else if (!is.null(sdx[[nm[j]]])) sdv[j] <- s / sdx[[nm[j]]]
  }
  for (k in names(user)) { j <- match(k, nm); C[j, ] <- 0; C[j, j] <- 1; m[j] <- user[[k]][1]; sdv[j] <- user[[k]][2] }
  L <- t(C) %*% diag(1 / sdv^2, p) %*% C
  list(C = C, m = m, sd = sdv, L = L, Lm = as.numeric(t(C) %*% (m / sdv^2)))
}
lp_fixed <- function(b, pr) sum(dnorm(as.numeric(pr$C %*% b), pr$m, pr$sd, log = TRUE))

# ---------------------------------------------------------------------
# 1. Gaussian
# ---------------------------------------------------------------------
gauss_exact <- function(X, y, pr, lp_sigma, ng = 4001) {
  n <- nrow(X); p <- ncol(X); XtX <- crossprod(X); Xty <- as.numeric(crossprod(X, y)); c0 <- sum((pr$m / pr$sd)^2)
  s0 <- summary(lm(y ~ X - 1))$sigma
  g <- function(t) { e2 <- exp(-2 * t); H <- XtX * e2 + pr$L; R <- chol(H); b <- Xty * e2 + pr$Lm; mu <- backsolve(R, forwardsolve(t(R), b))
    -0.5 * n * log(2 * pi) - n * t - sum(log(pr$sd)) - sum(log(diag(R))) - 0.5 * (sum(y^2) * e2 + c0 - sum(b * mu)) + lp_sigma(exp(t)) + t }
  tm <- optimize(g, log(s0) + c(-3, 3), maximum = TRUE, tol = 1e-12)$maximum
  st <- 1 / sqrt(-(g(tm + 1e-3) - 2 * g(tm) + g(tm - 1e-3)) / 1e-6)   # posterior SD of log sigma, roughly
  lo <- tm - 6 * st; hi <- tm + 6 * st
  while (g(lo) > g(tm) - 40) lo <- lo - st
  while (g(hi) > g(tm) - 40) hi <- hi + st
  ts <- seq(lo, hi, length.out = ng); h <- ts[2] - ts[1]
  M <- matrix(0, ng, p); V <- matrix(0, ng, p); lg <- numeric(ng)
  for (i in 1:ng) {
    e2 <- exp(-2 * ts[i]); H <- XtX * e2 + pr$L; S <- solve(H); M[i, ] <- S %*% (Xty * e2 + pr$Lm); V[i, ] <- diag(S); lg[i] <- g(ts[i])
  }
  wt <- exp(lg - max(lg)) * c(0.5, rep(1, ng - 2), 0.5); Z <- sum(wt); wt <- wt / Z
  m <- colSums(wt * M); sdv <- sqrt(colSums(wt * (V + M^2)) - m^2)
  qmix <- function(k, q) uniroot(function(x) sum(wt * pnorm(x, M[, k], sqrt(V[, k]))) - q, m[k] + c(-30, 30) * sdv[k], tol = 1e-12)$root
  # sd(residual): the CDF in t by the trapezoidal rule, linear between the nodes (step about 0.004 posterior SD of t)
  cdf <- c(0, cumsum((wt[-1] + wt[-ng]) / 2 / (sum((wt[-1] + wt[-ng]) / 2))))
  qs <- function(q) { i <- which(cdf >= q)[1]; exp(ts[i - 1] + (q - cdf[i - 1]) / (cdf[i] - cdf[i - 1]) * h) }
  sg <- exp(ts); ms <- sum(wt * sg)
  list(mean = m, sd = sdv, lower = sapply(1:p, qmix, q = 0.025), upper = sapply(1:p, qmix, q = 0.975),
       pd = sapply(1:p, function(k) { pp <- 1 - sum(wt * pnorm(0, M[, k], sqrt(V[, k]))); if (m[k] >= 0) pp else 1 - pp }),
       sigma_mean = ms, sigma_sd = sqrt(sum(wt * sg^2) - ms^2), sigma_lower = qs(0.025), sigma_upper = qs(0.975),
       log_marginal = max(lg) + log(Z * h),
       plugin_sd = sqrt(diag(solve(XtX / s0^2 + pr$L))))
}
gauss_case <- function(tag, d, f, user = list(), residual = NULL, levels = character()) {
  X <- model.matrix(as.formula(sub("^y", "", f)), d)
  colnames(X)[colnames(X) == "(Intercept)"] <- "Intercept"
  s <- 2.5 * sd(d$y)
  sdx <- list(x = sd(d$x), z = sd(d$z))
  pr <- fixed_prior(X, s, mean(d$y), sdx, user, levels)
  lp_sigma <- if (is.null(residual)) function(v) pc_lp(v, s) else residual
  ex <- gauss_exact(X, d$y, pr, lp_sigma)
  cat(sprintf("%-14s mean %s | SD %s | sigma %.4f [%.4f, %.4f] | log marginal %.6f | SD / plug-in SD %s\n", tag,
              paste(sprintf("%.4f", ex$mean), collapse = " "), paste(sprintf("%.4f", ex$sd), collapse = " "),
              ex$sigma_mean, ex$sigma_lower, ex$sigma_upper, ex$log_marginal, paste(sprintf("%.3f", ex$sd / ex$plugin_sd), collapse = " ")))
  refs[[tag]] <<- c(list(formula = f, family = "gaussian", coef_names = colnames(X)), ex[setdiff(names(ex), "plugin_sd")])
}
gdat <- function(n, seed) { set.seed(seed); d <- data.frame(x = rnorm(n), z = rnorm(n)); d$y <- 500 + 30 * d$x - 10 * d$z + rnorm(n, 0, 40); d }
cat("== Gaussian\n")
for (cs in list(c(10, 301), c(20, 302), c(200, 303))) {
  d <- gdat(cs[1], cs[2]); w(d, sprintf("gauss_n%d.tsv", cs[1]))
  gauss_case(sprintf("gauss_n%d", cs[1]), d, "y ~ x + z")
}
# The audit's informative case (A5a-F7): N(0, 10) on x by name, PC(5, 0.05) on sigma.
d <- gdat(20, 302)
gauss_case("gauss_n20_pc5", d, "y ~ x + z", list(x = c(0, 10)), function(v) pc_lp(v, 5))
# A half-Cauchy(20) residual prior.
gauss_case("gauss_n10_hc20", gdat(10, 301), "y ~ x + z", residual = function(v) hc_lp(v, 20))
# Level means without an intercept (y ~ 0 + f, y ~ 0 + f + x): prior N(mean(y), s) on each level mean at the mean of x.
set.seed(17101); n <- 15; d <- data.frame(f = rep(c("a", "b", "c"), each = 5), x = round(rnorm(n), 3))
d$y <- round(c(800, 850, 900)[as.integer(factor(d$f))] + 20 * d$x + rnorm(n, 0, 60), 2); w(d, "levels.tsv")
gauss_case("levels", d, "y ~ 0 + f", levels = c("fa", "fb", "fc"))
gauss_case("levels_x", d, "y ~ 0 + f + x", levels = c("fa", "fb", "fc"))

# ---------------------------------------------------------------------
# 2. Binomial and Poisson
# ---------------------------------------------------------------------
fams <- list(
  binomial = list(ll = function(y, e) y * e - (pmax(e, 0) + log1p(exp(-abs(e)))), d1 = function(y, e) y - plogis(e),
                  w = function(e) { m <- plogis(e); m * (1 - m) }, d3 = function(y, e) { m <- plogis(e); -m * (1 - m) * (1 - 2 * m) },
                  link_y = function(y) qlogis(pmin(pmax(y, 0.001), 0.999)), centre = function(y) qlogis(min(max(mean(y), 0.001), 0.999))),
  poisson = list(ll = function(y, e) y * e - exp(e) - lgamma(y + 1), d1 = function(y, e) y - exp(e), w = function(e) exp(e),
                 d3 = function(y, e) -exp(e), link_y = function(y) log(y + 0.5), centre = function(y) log(max(mean(y), 0.001))))
glm_case <- function(tag, d, fam, user = list(), ng = 1001) {
  F <- fams[[fam]]; X <- cbind(Intercept = 1, x = d$x); y <- d$y
  s <- max(2.5, 2.5 * sd(F$link_y(y)))
  pr <- fixed_prior(X, s, F$centre(y), list(x = sd(d$x)), user)
  lp <- function(b) sum(F$ll(y, as.numeric(X %*% b))) + lp_fixed(b, pr)
  b <- solve(pr$L, pr$Lm)
  for (it in 1:500) {
    e <- as.numeric(X %*% b); g <- crossprod(X, F$d1(y, e)) - pr$L %*% b + pr$Lm; H <- crossprod(X, F$w(e) * X) + pr$L
    st <- solve(H, g); t <- 1; f0 <- lp(b)
    while (lp(b + t * st) < f0 && t > 1e-12) t <- t / 2
    b <- b + t * st; if (max(abs(t * st)) < 1e-13 * (1 + max(abs(b)))) break
  }
  b <- as.numeric(b); e <- as.numeric(X %*% b); H <- crossprod(X, F$w(e) * X) + pr$L; S <- solve(H)
  A <- X %*% S; delta <- as.numeric(t(A) %*% (0.5 * F$d3(y, e) * rowSums(A * X)))
  delta_ratio <- max(abs(delta) / sqrt(diag(S)))
  if (delta_ratio > 2.5) delta <- delta * 2.5 / delta_ratio   # the bound of the engine
  # exact: grid on (b0, b1) wide enough that the marginals are below 1e-14 of their maximum at the edges
  sdv <- sqrt(diag(S)); rng <- list(b[1] + c(-12, 12) * sdv[1], b[2] + c(-12, 12) * sdv[2])
  for (pass in 1:6) {
    a1 <- seq(rng[[1]][1], rng[[1]][2], length.out = ng); a2 <- seq(rng[[2]][1], rng[[2]][2], length.out = ng)
    LP <- matrix(0, ng, ng)
    for (i in seq_along(y)) LP <- LP + F$ll(y[i], outer(a1, a2 * X[i, 2], "+"))
    B1 <- matrix(a1, ng, ng); B2 <- matrix(a2, ng, ng, byrow = TRUE)
    LP <- LP + dnorm(pr$C[1, 1] * B1 + pr$C[1, 2] * B2, pr$m[1], pr$sd[1], log = TRUE) + dnorm(pr$C[2, 1] * B1 + pr$C[2, 2] * B2, pr$m[2], pr$sd[2], log = TRUE)
    W <- exp(LP - max(LP)); W <- W / sum(W); w1 <- rowSums(W); w2 <- colSums(W)
    edge <- max(w1[c(1, ng)] / max(w1), w2[c(1, ng)] / max(w2))
    if (edge > 1e-14) { rng <- list(range(a1) + c(-0.5, 0.5) * diff(range(a1)), range(a2) + c(-0.5, 0.5) * diff(range(a2))); next }
    kp <- function(a, wt) { r <- range(a[wt > 1e-15 * max(wt)]); r + c(-0.02, 0.02) * diff(r) }
    nr <- list(kp(a1, w1), kp(a2, w2))
    if (pass >= 3 && all(abs(unlist(nr) - unlist(rng)) < 0.05 * c(diff(rng[[1]]), diff(rng[[1]]), diff(rng[[2]]), diff(rng[[2]])))) break
    rng <- nr
  }
  marg <- function(a, wt) { mu <- sum(wt * a); cw <- cumsum(wt)
    q <- function(p) { i <- which(cw >= p)[1]; a[i - 1] + (p - cw[i - 1]) / (cw[i] - cw[i - 1]) * (a[i] - a[i - 1]) + (a[2] - a[1]) / 2 }
    c(mean = mu, sd = sqrt(sum(wt * a^2) - mu^2), lower = q(0.025), upper = q(0.975)) }
  ex <- rbind(marg(a1, w1), marg(a2, w2))
  cat(sprintf("%-22s mode %s | mode + delta %s | Laplace SD %s | exact mean %s SD %s interval [%s] [%s] | edge %.0e\n", tag,
              paste(sprintf("%.6f", b), collapse = " "), paste(sprintf("%.6f", b + delta), collapse = " "), paste(sprintf("%.5f", sdv), collapse = " "),
              paste(sprintf("%.4f", ex[, 1]), collapse = " "), paste(sprintf("%.4f", ex[, 2]), collapse = " "),
              paste(sprintf("%.3f", ex[1, 3:4]), collapse = ", "), paste(sprintf("%.3f", ex[2, 3:4]), collapse = ", "), edge))
  refs[[tag]] <<- list(formula = "y ~ x", family = fam, coef_names = colnames(X), prior_sd = pr$sd, prior_mean = pr$m,
                       mode = b, sla_mean = b + delta, delta_ratio = delta_ratio, laplace_sd = sdv, log_posterior_at_mode = lp(b),
                       exact_mean = ex[, 1], exact_sd = ex[, 2], exact_lower = ex[, 3], exact_upper = ex[, 4])
}
cat("== Binomial and Poisson\n")
set.seed(311); d <- data.frame(x = rnorm(200)); d$y <- rbinom(200, 1, plogis(-0.5 + 0.8 * d$x)); w(d, "bin_n200.tsv"); glm_case("bin_n200", d, "binomial")
set.seed(312); d <- data.frame(x = rnorm(25)); d$y <- rbinom(25, 1, plogis(-0.5 + 1.5 * d$x)); w(d, "bin_n25.tsv"); glm_case("bin_n25", d, "binomial")
glm_case("bin_n25_x05", d, "binomial", list(x = c(0, 0.5)))
set.seed(313); d <- data.frame(x = c(rnorm(12, -1), rnorm(12, 1))); d$y <- rep(0:1, each = 12); d$y[which.max(d$x[1:12])] <- 1; d$y[12 + which.min(d$x[13:24])] <- 0
w(d, "bin_nearsep.tsv"); glm_case("bin_nearsep", d, "binomial")
d <- data.frame(x = c(seq(-2, -0.2, length.out = 12), seq(0.2, 2, length.out = 12)), y = rep(0:1, each = 12)); w(d, "bin_sep.tsv")
glm_case("bin_sep", d, "binomial")
s_sep <- 2.5 * sd(qlogis(pmin(pmax(d$y, 0.001), 0.999)))
# The priors of the audit (before fix batch 16), set by name: its mode 12.46.
glm_case("bin_sep_audit", d, "binomial", list(Intercept = c(mean(qlogis(pmin(pmax(d$y, 0.001), 0.999))), s_sep), x = c(0, s_sep)))
# N(0, 2.5) on both coefficients: the audit's mode 3.905.
glm_case("bin_sep_2.5", d, "binomial", list(Intercept = c(0, 2.5), x = c(0, 2.5)))
# Wide priors on separated data: the correction of the mean is bounded (2.5 SDs at the mode).
glm_case("bin_sep_100", d, "binomial", list(Intercept = c(0, 100), x = c(0, 100)))
glm_case("bin_sep_1000", d, "binomial", list(Intercept = c(0, 1000), x = c(0, 1000)))
set.seed(314); d <- data.frame(x = rnorm(30)); d$y <- rpois(30, exp(-1.5 + 0.7 * d$x)); w(d, "pois_n30.tsv"); glm_case("pois_n30", d, "poisson")
set.seed(315); d <- data.frame(x = rnorm(300)); d$y <- rpois(300, exp(1 + 0.3 * d$x)); w(d, "pois_n300.tsv"); glm_case("pois_n300", d, "poisson")
# A level whose counts are all 0 (x = 1), N(0, 1000) on both coefficients.
set.seed(17202); d <- data.frame(x = rep(0:1, each = 12)); d$y <- c(rpois(12, 2), rep(0, 12)); w(d, "pois_zeros.tsv")
glm_case("pois_zeros_1000", d, "poisson", list(Intercept = c(0, 1000), x = c(0, 1000)))

# ---------------------------------------------------------------------
# 3. Negative binomial and beta: the mode with the Gamma prior
# ---------------------------------------------------------------------
llf <- list(negbin = function(y, e, k) dnbinom(y, mu = exp(e), size = k, log = TRUE),
            beta = function(y, e, k) { m <- plogis(e); dbeta(y, m * k, (1 - m) * k, log = TRUE) })
link_y <- list(negbin = function(y) log(y + 0.5), beta = function(y) qlogis(pmin(pmax(y, 0.001), 0.999)))
centre_y <- list(negbin = function(y) log(max(mean(y), 0.001)), beta = function(y) qlogis(min(max(mean(y), 0.001), 0.999)))
# The Laplace approximation of p(theta | y) in x = (beta, u) jointly: the joint conditional mode of x by Newton's
# method, and -1/2 log|H_x|, H_x the observed information (second derivatives in eta by central differences).
disp_case <- function(tag, d, fam, gamma = c(1, 0.01), random = FALSE) {
  X <- cbind(Intercept = 1, x = d$x); y <- d$y; ll <- llf[[fam]]; n <- length(y); p <- 2
  s <- max(2.5, 2.5 * sd(link_y[[fam]](y)))
  pr <- fixed_prior(X, s, centre_y[[fam]](y), list(x = sd(d$x)))
  gi <- if (random) as.integer(factor(d$g)) else rep(1L, n); J <- if (random) max(gi) else 0
  W <- if (random) cbind(X, outer(gi, 1:J, "==") * 1) else X
  d12 <- function(e, k, h = 1e-4) { f0 <- ll(y, e, k); fp <- ll(y, e + h, k); fm <- ll(y, e - h, k); list(d1 = (fp - fm) / (2 * h), d2 = (fp - 2 * f0 + fm) / h^2) }
  last <- NULL
  xmode <- function(su, k) {
    P <- matrix(0, p + J, p + J); P[1:p, 1:p] <- pr$L; if (J > 0) P[cbind(p + 1:J, p + 1:J)] <- 1 / su^2
    pm <- c(as.numeric(solve(pr$L, pr$Lm)), rep(0, J)); x <- if (is.null(last)) pm else last
    obj <- function(x) sum(ll(y, as.numeric(W %*% x), k)) - 0.5 * sum((x - pm) * (P %*% (x - pm)))
    for (it in 1:200) {
      dd <- d12(as.numeric(W %*% x), k); g <- crossprod(W, dd$d1) - P %*% (x - pm); H <- crossprod(W, -dd$d2 * W) + P
      st <- as.numeric(solve(H, g)); t <- 1; f0 <- obj(x); while (obj(x + t * st) < f0 - 1e-12 && t > 1e-10) t <- t / 2
      x <- x + t * st; if (sum(st * g) < 1e-20) break
    }
    dd <- d12(as.numeric(W %*% x), k); H <- crossprod(W, -dd$d2 * W) + P
    last <<- x
    list(x = x, val = sum(ll(y, as.numeric(W %*% x), k)) + lp_fixed(x[1:p], pr) + (if (J > 0) sum(dnorm(x[p + 1:J], 0, su, log = TRUE)) else 0)
                     - 0.5 * determinant(H)$modulus[1] + 0.5 * (p + J) * log(2 * pi))
  }
  lp <- function(par) {
    lk <- par[length(par)]; k <- exp(lk); lsu <- if (random) par[1] else 0
    if (abs(lsu) > 6 || abs(lk) > 12) return(-1e300)
    v <- dgamma(k, gamma[1], rate = gamma[2], log = TRUE) + lk + (if (random) pc_lp(exp(lsu), s) + lsu else 0)
    v + xmode(exp(lsu), k)$val
  }
  st <- c(if (random) log(0.5), log(if (fam == "negbin") 2 else 8))
  if (length(st) == 1) {
    o <- optimize(function(t) -lp(t), st + c(-6, 8), tol = 1e-12); par <- o$minimum
  } else {
    o <- optim(st, function(p) -lp(p), method = "BFGS", control = list(reltol = 1e-15, maxit = 5000))
    for (it in 1:4) o <- optim(o$par, function(p) -lp(p), method = if (it %% 2) "Nelder-Mead" else "BFGS", control = list(reltol = 1e-16, maxit = 20000))
    par <- o$par
  }
  # Newton polish on numerical derivatives
  np <- length(par)
  for (it in 1:20) {
    h <- 1e-4; G <- numeric(np); H <- matrix(0, np, np)
    for (a in 1:np) { ea <- replace(numeric(np), a, h); G[a] <- (lp(par + ea) - lp(par - ea)) / (2 * h)
      for (bb in a:np) { eb <- replace(numeric(np), bb, h); H[a, bb] <- H[bb, a] <- (lp(par + ea + eb) - lp(par + ea - eb) - lp(par - ea + eb) + lp(par - ea - eb)) / (4 * h^2) } }
    stp <- -solve(H, G); if (lp(par + stp) < lp(par)) break; par <- par + stp; if (max(abs(stp)) < 1e-10) break
  }
  b <- xmode(if (random) exp(par[1]) else 1, exp(par[np]))$x[1:p]
  cat(sprintf("%-22s mode beta %s%s, %s %.6f | log posterior %.8f\n", tag, paste(sprintf("%.7f", b), collapse = " "),
              if (random) sprintf(", sd_u %.6f", exp(par[1])) else "", if (fam == "negbin") "theta" else "phi", exp(par[np]), lp(par)))
  refs[[tag]] <<- list(formula = if (random) "y ~ x + (1|g)" else "y ~ x", family = fam, gamma = gamma, mode = b,
                       sd_u = if (random) exp(par[1]) else NA, dispersion = exp(par[np]))
}
sim <- function(seed, J, m, fam, su, b) {
  set.seed(seed); d <- data.frame(g = rep(sprintf("s%02d", 1:J), each = m)); d$x <- rnorm(J * m)
  eta <- b[1] + b[2] * d$x + if (J > 1) rnorm(J, 0, su)[as.integer(factor(d$g))] else 0
  d$y <- switch(fam, negbin = rnbinom(J * m, mu = exp(eta), size = 2), beta = { mu <- plogis(eta); rbeta(J * m, mu * 8, (1 - mu) * 8) })
  d
}
cat("== Negative binomial and beta\n")
d <- sim(401, 1, 60, "negbin", 0, c(1, 0.4)); w(d, "nb_n60.tsv")
disp_case("nb_n60", d, "negbin"); disp_case("nb_n60_g400", d, "negbin", c(400, 100))
d <- sim(402, 1, 40, "beta", 0, c(0, 0.6)); d$y <- round(d$y, 6); w(d, "beta_n40.tsv")
disp_case("beta_n40", d, "beta"); disp_case("beta_n40_g400", d, "beta", c(400, 100))
d <- sim(415, 10, 10, "negbin", 0.5, c(1, 0.4)); w(d, "nb_g10.tsv")
disp_case("nb_g10", d, "negbin", random = TRUE); disp_case("nb_g10_g400", d, "negbin", c(400, 100), random = TRUE)
d <- sim(416, 10, 8, "beta", 0.5, c(0, 0.6)); d$y <- round(d$y, 6); w(d, "beta_g10.tsv")
disp_case("beta_g10", d, "beta", random = TRUE); disp_case("beta_g10_g400", d, "beta", c(400, 100), random = TRUE)

writeLines(toJSON(list(generator = "gen_reference_fixed_posterior.R", R = R.version.string, models = refs), digits = NA, auto_unbox = TRUE, pretty = TRUE),
           "reference_fixed_posterior.json")
cat("Wrote reference_fixed_posterior.json\n")
