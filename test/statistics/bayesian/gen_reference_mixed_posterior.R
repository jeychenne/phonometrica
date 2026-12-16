# =====================================================================
# statistics/bayesian/gen_reference_mixed_posterior.R
# =====================================================================
# Data and exact references of test_mixed_posterior.phon (fix batch 18,
# audit A5a-F3): in a Bayesian mixed model the posterior of the
# hyperparameters theta (variance parameters, dispersion parameters) is
# p(theta | y), with the fixed effects beta integrated out, not the joint
# density of (beta, theta) at the conditional mode of beta.
#
# Writes the simulated data into test/data/mixed_posterior/ and the
# references into reference_mixed_posterior.json. No sampler: every
# reference is computed here from the definition of the model, under the
# priors Phonometrica states (fix batch 16):
#   s = 2.5 sd(y) (identity link) or max(2.5, 2.5 sd(link y)) (logit: y
#   clamped to [0.001, 0.999]; log: log(y + 0.5)); the intercept prior
#   N(centre, s) is on the linear predictor at the means of the columns
#   (centre: mean(y), or the link of the mean of y); each numeric slope
#   N(0, s / sd(x)); the SD of each random intercept and sd(residual)
#   PC(s, 0.05); NB theta Gamma(1, 0.01). Positive parameters are on the log
#   scale, with the Jacobian of the log.
#
#   1. Gaussian random intercepts (one factor, or two crossed): with beta
#      and the speaker effects integrated out, y ~ N(X m0, V + X L^-1 X'),
#      so M(theta) = log p(y, theta) is exact. Its mode, the Laplace log
#      marginal likelihood (what the engine computes, from the same M and a
#      finite-difference Hessian with the engine's steps) and, for one factor,
#      the exact posterior on a 241 x 161 grid of (log sd, log sigma), beta
#      normal given theta: mean and SD of each coefficient, mean and
#      equal-tailed interval of sd(g) and sd(residual), log marginal.
#   2. Binomial, Poisson and negative binomial models with a random
#      intercept: (a) the Laplace approximation of p(theta | y) in (beta, u)
#      jointly (INLA's, the engine's target), its mode, the conditional mode
#      of beta there and its Laplace log marginal likelihood; (b) the exact
#      posterior: beta integrated by adaptive Gauss-Hermite quadrature
#      (11 x 11 nodes, at the Laplace mode and curvature), each speaker
#      effect by adaptive Gauss-Hermite quadrature (25 nodes), on a grid of
#      theta (121 points of log sd; 41 x 31 for the negative binomial).
#
# Run from this folder:  LC_ALL=C Rscript --vanilla gen_reference_mixed_posterior.R
# (R 4.5.0, base R and jsonlite; about 4 minutes, under 300 MB)
# =====================================================================

suppressPackageStartupMessages(library(jsonlite))
out <- file.path("..", "..", "data", "mixed_posterior")
dir.create(out, showWarnings = FALSE, recursive = TRUE)
w <- function(d, f) write.table(d, file.path(out, f), sep = "\t", quote = FALSE, row.names = FALSE)
refs <- list()

pc_lp <- function(t, U, a = 0.05) { lam <- -log(a) / U; log(lam) - lam * exp(t) + t }   # on t = log sd, with the Jacobian

# The fixed-effect prior: independent normals on C beta (C unit triangular; the intercept row has the column means).
fixed_prior <- function(X, s, centre) {
  p <- ncol(X); C <- diag(p); cm <- colMeans(X)
  if (p > 1) C[1, -1] <- cm[-1]
  sdv <- c(s, if (p > 1) s / apply(X[, -1, drop = FALSE], 2, sd)); m <- c(centre, rep(0, p - 1))
  L <- t(C) %*% diag(1 / sdv^2, p) %*% C
  list(L = L, m0 = solve(C, m), logdet = -2 * sum(log(sdv)))
}

# Finite-difference Hessian of -f with the engine's steps (1e-4 max(|x|, 1)).
fd_hess <- function(f, x) {
  d <- length(x); h <- 1e-4 * pmax(abs(x), 1); H <- matrix(0, d, d)
  for (a in 1:d) for (b in a:d) {
    ea <- replace(numeric(d), a, h[a]); eb <- replace(numeric(d), b, h[b])
    H[a, b] <- H[b, a] <- -(f(x + ea + eb) - f(x + ea - eb) - f(x - ea + eb) + f(x - ea - eb)) / (4 * h[a] * h[b])
  }
  H
}
maximise <- function(f, x0) {
  if (length(x0) == 1) {
    x <- optimize(function(t) -f(t), x0 + c(-8, 8), tol = 1e-12)$minimum
  } else {
    o <- optim(x0, function(t) -f(t), method = "BFGS", control = list(reltol = 1e-14, maxit = 2000))
    o <- optim(o$par, function(t) -f(t), method = "Nelder-Mead", control = list(reltol = 1e-16, maxit = 20000))
    x <- o$par
  }
  for (it in 1:30) {   # Newton polish
    d <- length(x); h <- 1e-5 * pmax(abs(x), 1); G <- sapply(1:d, function(a) { e <- replace(numeric(d), a, h[a]); (f(x + e) - f(x - e)) / (2 * h[a]) })
    st <- solve(fd_hess(f, x), G); if (!all(is.finite(st)) || f(x + st) < f(x)) break; x <- x + st; if (max(abs(st)) < 1e-11) break
  }
  x
}

# ---------------------------------------------------------------------
# 1. Gaussian
# ---------------------------------------------------------------------
gauss_case <- function(tag, d, f, gnames = "g", grid = TRUE) {
  X <- model.matrix(as.formula(paste("~", f)), d); colnames(X)[1] <- "Intercept"; y <- d$y; n <- length(y); p <- ncol(X)
  ZZ <- lapply(gnames, function(gn) { gi <- as.integer(factor(d[[gn]])); outer(gi, gi, "==") * 1 })
  s <- 2.5 * sd(y); pr <- fixed_prior(X, s, mean(y)); Li <- solve(pr$L); XLX <- X %*% Li %*% t(X); K <- length(gnames)
  Vof <- function(th) { V <- exp(2 * th[K + 1]) * diag(n); for (k in 1:K) V <- V + exp(2 * th[k]) * ZZ[[k]]; V }
  M <- function(th) { if (any(abs(th - log(sd(y))) > 15)) return(-1e300)
    R <- tryCatch(chol(Vof(th) + XLX), error = function(e) NULL); if (is.null(R)) return(-1e300)
    r <- backsolve(R, y - X %*% pr$m0, transpose = TRUE)
    -0.5 * n * log(2 * pi) - sum(log(diag(R))) - 0.5 * sum(r^2) + sum(sapply(th, pc_lp, U = s)) }
  # The engine's former target, for the record: J = M + 1/2 log|X'V^-1 X + L| - 1/2 log|L| - p/2 log 2 pi
  cond <- function(th) { Vi <- solve(Vof(th)); H <- t(X) %*% Vi %*% X + pr$L; Hi <- solve(H)
    list(b = as.numeric(Hi %*% (t(X) %*% Vi %*% y + pr$L %*% pr$m0)), V = Hi, ldH = determinant(H)$modulus[1]) }
  th <- maximise(M, rep(log(sd(y) / 2), K + 1)); H <- fd_hess(M, th)
  lap <- M(th) + 0.5 * (K + 1) * log(2 * pi) - 0.5 * determinant(H)$modulus[1]
  J <- function(t) M(t) + 0.5 * cond(t)$ldH - 0.5 * pr$logdet - 0.5 * p * log(2 * pi)
  thJ <- maximise(J, th)
  r <- list(formula = paste("y ~", f, paste0("+ (1|", gnames, ")", collapse = " ")), family = "gaussian", coef_names = colnames(X),
            mode_sd = exp(th[1:K]), mode_sigma = exp(th[K + 1]), mode_beta = cond(th)$b, laplace_log_marginal = lap,
            mode_sd_J = exp(thJ[1:K]))
  msg <- sprintf("%-10s mode sd %s sigma %.5f (J: sd %s) | Laplace log marginal %.6f", tag, paste(sprintf("%.5f", exp(th[1:K])), collapse = " "),
                 exp(th[K + 1]), paste(sprintf("%.4f", exp(thJ[1:K])), collapse = " "), lap)
  if (grid && K == 1) {
    sdt <- sqrt(diag(solve(H)))
    a1 <- seq(th[1] - 9 * sdt[1], th[1] + 6 * sdt[1], length.out = 241); a2 <- seq(th[2] - 7 * sdt[2], th[2] + 7 * sdt[2], length.out = 161)
    lw <- matrix(0, 241, 161); B <- array(0, c(241, 161, p)); VV <- array(0, c(241, 161, p))
    for (i in 1:241) for (j in 1:161) { t2 <- c(a1[i], a2[j]); lw[i, j] <- M(t2); cc <- cond(t2); B[i, j, ] <- cc$b; VV[i, j, ] <- diag(cc$V) }
    edge <- max(exp(c(lw[1, ], lw[241, ], lw[, 1], lw[, 161]) - max(lw)))
    wt <- exp(lw - max(lw)); lmarg <- max(lw) + log(sum(wt) * (a1[2] - a1[1]) * (a2[2] - a2[1])); wt <- wt / sum(wt)
    mb <- sapply(1:p, function(k) sum(wt * B[, , k])); sb <- sapply(1:p, function(k) sqrt(sum(wt * (VV[, , k] + B[, , k]^2)) - mb[k]^2))
    q <- function(x, v, pr) exp(approx(cumsum(v), x, pr, ties = "ordered")$y)
    wu <- rowSums(wt); we <- colSums(wt)
    r <- c(r, list(mean = mb, sd = sb, sd_g_mean = sum(wu * exp(a1)), sd_g_lower = q(a1, wu, 0.025), sd_g_upper = q(a1, wu, 0.975),
                   sigma_mean = sum(we * exp(a2)), sigma_lower = q(a2, we, 0.025), sigma_upper = q(a2, we, 0.975), log_marginal = lmarg))
    msg <- paste0(msg, sprintf("\n           exact: SD %s | sd(g) %.3f [%.3f, %.3f] | sigma %.3f | log marginal %.6f (grid edge %.0e)",
                               paste(sprintf("%.4f", sb), collapse = " "), r$sd_g_mean, r$sd_g_lower, r$sd_g_upper, r$sigma_mean, lmarg, edge))
  }
  cat(msg, "\n")
  refs[[tag]] <<- r
}
gsim <- function(seed, J, m, between = 0, xm = 0, xs = 1, sd_u = 40, sd_e = 25) {
  set.seed(seed)
  d <- data.frame(g = rep(sprintf("s%02d", 1:J), each = m)); d$x <- round(rnorm(J * m, xm, xs), 3)
  gi <- as.integer(factor(d$g)); eta <- 500 + 30 * (d$x - xm) / xs + rnorm(J, 0, sd_u)[gi]
  if (between > 0) for (k in 1:between) { v <- round(rnorm(J), 3); d[[paste0("w", k)]] <- v[gi]; eta <- eta + 10 * v[gi] }
  d$y <- round(eta + rnorm(J * m, 0, sd_e), 2)
  d
}
cat("== Gaussian\n")
d <- gsim(1801, 6, 5, between = 3); w(d, "g6_between.tsv"); gauss_case("g6_between", d, "x + w1 + w2 + w3")
d <- gsim(1802, 6, 5, xm = 50, xs = 10); gauss_case("g6_far", d, "x")
# For the invariance checks (no reference needed): x in other units and origins, y in other units.
d$x_k <- d$x / 1000; d$x_c <- d$x - 50; d$y_k <- d$y / 1000; w(d, "g6_far.tsv")
d <- gsim(1803, 12, 4, between = 2); w(d, "g12_between.tsv"); gauss_case("g12_between", d, "x + w1 + w2")
d <- gsim(1804, 40, 10, between = 1); w(d, "g40.tsv"); gauss_case("g40", d, "x + w1")
# No speaker variance (sd_u = 0), for the comparison of the log marginal with and without (1|g).
d <- gsim(1806, 10, 6, sd_u = 0); w(d, "g10_zero.tsv"); gauss_case("g10_zero", d, "x")
# ... and its exact log marginal likelihood without the random intercept (sigma integrated by quadrature)
local({
  X <- model.matrix(~x, d); y <- d$y; n <- length(y); s <- 2.5 * sd(y); pr <- fixed_prior(X, s, mean(y)); XLX <- X %*% solve(pr$L) %*% t(X)
  M0 <- function(t) { R <- chol(exp(2 * t) * diag(n) + XLX); r <- backsolve(R, y - X %*% pr$m0, transpose = TRUE)
    -0.5 * n * log(2 * pi) - sum(log(diag(R))) - 0.5 * sum(r^2) + pc_lp(t, s) }
  ts <- seq(log(sd(y)) - 3, log(sd(y)) + 2, length.out = 4001); lv <- sapply(ts, M0)
  refs$g10_zero$log_marginal_without <<- max(lv) + log(sum(exp(lv - max(lv))) * (ts[2] - ts[1]))
  cat(sprintf("           without (1|g): exact log marginal %.6f\n", refs$g10_zero$log_marginal_without))
})
# Crossed speakers and items, 8 x 6, no replication.
set.seed(1805); d <- expand.grid(g = sprintf("s%02d", 1:8), item = sprintf("i%02d", 1:6), stringsAsFactors = FALSE)
d$x <- round(rnorm(48), 3); d$y <- round(500 + 30 * d$x + rnorm(8, 0, 30)[as.integer(factor(d$g))] + rnorm(6, 0, 20)[as.integer(factor(d$item))] + rnorm(48, 0, 25), 2)
w(d, "crossed.tsv"); gauss_case("crossed", d, "x", c("g", "item"), grid = FALSE)

# ---------------------------------------------------------------------
# 2. Binomial, Poisson, negative binomial with a random intercept
# ---------------------------------------------------------------------
# Per observation: log density, and its first and second derivatives in eta (the observed information is -d2).
fams <- list(
  binomial = list(ll = function(y, e, k) y * e - (pmax(e, 0) + log1p(exp(-abs(e)))), d1 = function(y, e, k) y - plogis(e),
                  d2 = function(y, e, k) { m <- plogis(e); -m * (1 - m) }, link_y = function(y) qlogis(pmin(pmax(y, 0.001), 0.999)),
                  centre = function(y) qlogis(min(max(mean(y), 0.001), 0.999))),
  poisson = list(ll = function(y, e, k) y * e - exp(e) - lgamma(y + 1), d1 = function(y, e, k) y - exp(e), d2 = function(y, e, k) -exp(e),
                 link_y = function(y) log(y + 0.5), centre = function(y) log(max(mean(y), 0.001))),
  negbin = list(ll = function(y, e, k) dnbinom(y, mu = exp(e), size = k, log = TRUE),
                d1 = function(y, e, k) { m <- exp(e); y - (y + k) * m / (k + m) }, d2 = function(y, e, k) { m <- exp(e); -(y + k) * m * k / (k + m)^2 },
                link_y = function(y) log(y + 0.5), centre = function(y) log(max(mean(y), 0.001))))
gh <- function(K) {   # Gauss-Hermite nodes and weights (Golub-Welsch)
  j <- 1:(K - 1); A <- matrix(0, K, K); A[cbind(j, j + 1)] <- sqrt(j / 2); A[cbind(j + 1, j)] <- sqrt(j / 2)
  e <- eigen(A, symmetric = TRUE); list(x = e$values, w = sqrt(pi) * e$vectors[1, ]^2)
}
GH_U <- gh(25); GH_B <- gh(11)

glmm_case <- function(tag, d, fam, ngrid = 121) {
  F <- fams[[fam]]; X <- cbind(Intercept = 1, x = d$x); y <- d$y; n <- length(y); p <- 2
  gi <- as.integer(factor(d$g)); J <- max(gi); Z <- outer(gi, 1:J, "==") * 1
  s <- max(2.5, 2.5 * sd(F$link_y(y))); pr <- fixed_prior(X, s, F$centre(y))
  nb <- fam == "negbin"
  lpr_beta <- function(b) -0.5 * p * log(2 * pi) + 0.5 * pr$logdet - 0.5 * sum((b - pr$m0) * (pr$L %*% (b - pr$m0)))
  lp_theta <- function(th) pc_lp(th[1], s) + if (nb) dgamma(exp(th[2]), 1, rate = 0.01, log = TRUE) + th[2] else 0
  kof <- function(th) if (nb) exp(th[2]) else 1
  # (a) joint conditional mode of (beta, u) and the Laplace approximation in (beta, u)
  xmode <- function(th, x0 = NULL) {
    su <- exp(th[1]); k <- kof(th); W <- cbind(X, Z); P <- matrix(0, p + J, p + J); P[1:p, 1:p] <- pr$L; P[cbind(p + 1:J, p + 1:J)] <- 1 / su^2
    pm <- c(pr$m0, rep(0, J)); x <- if (is.null(x0)) c(pr$m0, rep(0, J)) else x0
    obj <- function(x) sum(F$ll(y, as.numeric(W %*% x), k)) - 0.5 * sum((x - pm) * (P %*% (x - pm)))
    for (it in 1:200) {
      e <- as.numeric(W %*% x); g <- crossprod(W, F$d1(y, e, k)) - P %*% (x - pm); Hx <- crossprod(W, -F$d2(y, e, k) * W) + P
      st <- solve(Hx, g); t <- 1; f0 <- obj(x); while (obj(x + t * st) < f0 - 1e-12 && t > 1e-10) t <- t / 2
      x <- x + t * as.numeric(st); if (sum(st * g) < 1e-20) break
    }
    e <- as.numeric(W %*% x); Hx <- crossprod(W, -F$d2(y, e, k) * W) + P
    list(x = x, H = Hx, val = sum(F$ll(y, e, k)) + lpr_beta(x[1:p]) + sum(dnorm(x[p + 1:J], 0, su, log = TRUE)))
  }
  last <- NULL
  ML <- function(th) { r <- xmode(th, last); last <<- r$x
    r$val + lp_theta(th) - 0.5 * determinant(r$H)$modulus[1] + 0.5 * (p + J) * log(2 * pi) }
  th <- maximise(ML, c(log(0.5), if (nb) log(2))); xm <- xmode(th); Hth <- fd_hess(ML, th)
  lap <- ML(th) + 0.5 * length(th) * log(2 * pi) - 0.5 * determinant(Hth)$modulus[1]
  # (b) exact: log p(y | beta, theta) with each u_j by AGHQ, then beta by AGHQ at the Laplace mode and curvature
  ll_beta <- function(b, su, k) {   # sum over speakers of log int p(y_j | b, u) N(u; 0, su) du
    e0 <- as.numeric(X %*% b); u <- rep(0, J)
    for (it in 1:50) { e <- e0 + u[gi]; g1 <- rowsum(F$d1(y, e, k), gi)[, 1] - u / su^2; g2 <- rowsum(F$d2(y, e, k), gi)[, 1] - 1 / su^2
      st <- -g1 / g2; u <- u + st; if (max(abs(st)) < 1e-10) break }
    e <- e0 + u[gi]; c2 <- -(rowsum(F$d2(y, e, k), gi)[, 1] - 1 / su^2); sc <- sqrt(2 / c2)
    tot <- 0
    for (j in 1:J) { r <- which(gi == j); uu <- u[j] + sc[j] * GH_U$x
      fv <- sapply(uu, function(v) sum(F$ll(y[r], e0[r] + v, k))) + dnorm(uu, 0, su, log = TRUE) + GH_U$x^2
      mx <- max(fv); tot <- tot + mx + log(sum(GH_U$w * exp(fv - mx))) + log(sc[j]) }
    tot
  }
  exact_at <- function(th) {   # log p(y, theta) and E[beta | theta, y], E[beta^2 | theta, y]
    r <- xmode(th); b0 <- r$x[1:p]; S <- solve(r$H)[1:p, 1:p]; Lc <- t(chol(S)) * sqrt(2)
    nodes <- as.matrix(expand.grid(GH_B$x, GH_B$x)); wts <- as.vector(outer(GH_B$w, GH_B$w))
    lv <- numeric(nrow(nodes)); bs <- matrix(0, nrow(nodes), p)
    for (k in 1:nrow(nodes)) { b <- b0 + as.numeric(Lc %*% nodes[k, ]); bs[k, ] <- b; lv[k] <- ll_beta(b, exp(th[1]), kof(th)) + lpr_beta(b) + sum(nodes[k, ]^2) }
    mx <- max(lv); ww <- wts * exp(lv - mx)
    list(lp = mx + log(sum(ww)) + determinant(Lc)$modulus[1] + lp_theta(th), m1 = colSums(ww * bs) / sum(ww), m2 = colSums(ww * bs^2) / sum(ww))
  }
  sdt <- sqrt(diag(solve(Hth)))
  if (!nb) {
    a1 <- seq(th[1] - 12 * sdt[1], th[1] + 6 * sdt[1], length.out = ngrid); pts <- matrix(a1, ncol = 1)
  } else {
    a1 <- seq(th[1] - 10 * sdt[1], th[1] + 5 * sdt[1], length.out = 41); a2 <- seq(th[2] - 5 * sdt[2], th[2] + 6 * sdt[2], length.out = 31)
    pts <- as.matrix(expand.grid(a1, a2))
  }
  ex <- lapply(1:nrow(pts), function(i) exact_at(pts[i, ]))
  lw <- sapply(ex, `[[`, "lp"); wt <- exp(lw - max(lw)); cell <- if (nb) (a1[2] - a1[1]) * (a2[2] - a2[1]) else a1[2] - a1[1]
  lmarg <- max(lw) + log(sum(wt) * cell)
  edge <- if (nb) max(wt[pts[, 1] %in% range(a1) | pts[, 2] %in% range(a2)]) / max(wt) else max(wt[c(1, ngrid)]) / max(wt); wt <- wt / sum(wt)
  m1 <- colSums(wt * t(sapply(ex, `[[`, "m1"))); m2 <- colSums(wt * t(sapply(ex, `[[`, "m2")))
  q <- function(x, v, pr) { o <- order(x); exp(approx(cumsum(v[o]), x[o], pr, ties = "ordered")$y) }
  wu <- if (nb) tapply(wt, pts[, 1], sum) else wt
  r <- list(formula = "y ~ x + (1|g)", family = fam, coef_names = colnames(X), mode_sd = exp(th[1]), mode_beta = xm$x[1:p],
            laplace_log_marginal = lap, mean = m1, sd = sqrt(m2 - m1^2),
            sd_g_mean = sum(wu * exp(a1)), sd_g_lower = q(a1, wu, 0.025), sd_g_upper = q(a1, wu, 0.975), log_marginal = lmarg)
  msg <- sprintf("%-10s mode sd(g) %.5f%s | beta(theta*) %s | Laplace log marginal %.6f\n           exact: mean %s SD %s | sd(g) %.4f [%.4f, %.4f]",
                 tag, exp(th[1]), if (nb) sprintf(" theta %.5f", exp(th[2])) else "", paste(sprintf("%.6f", xm$x[1:p]), collapse = " "), lap,
                 paste(sprintf("%.4f", m1), collapse = " "), paste(sprintf("%.4f", r$sd), collapse = " "), r$sd_g_mean, r$sd_g_lower, r$sd_g_upper)
  if (nb) {
    wk <- tapply(wt, pts[, 2], sum)
    r <- c(r, list(mode_theta = exp(th[2]), theta_mean = sum(wk * exp(a2)), theta_lower = q(a2, wk, 0.025), theta_upper = q(a2, wk, 0.975)))
    msg <- paste0(msg, sprintf(" | theta %.4f [%.4f, %.4f]", r$theta_mean, r$theta_lower, r$theta_upper))
  }
  cat(msg, sprintf("| log marginal %.6f (grid edge %.0e)\n", lmarg, edge))
  refs[[tag]] <<- r
}
nsim <- function(seed, J, m, fam, sd_u, b) {
  set.seed(seed); d <- data.frame(g = rep(sprintf("s%02d", 1:J), each = m)); d$x <- round(rnorm(J * m), 3)
  eta <- b[1] + b[2] * d$x + rnorm(J, 0, sd_u)[as.integer(factor(d$g))]
  d$y <- switch(fam, binomial = rbinom(J * m, 1, plogis(eta)), poisson = rpois(J * m, exp(eta)), negbin = rnbinom(J * m, mu = exp(eta), size = 2))
  d
}
cat("== Binomial, Poisson, negative binomial\n")
d <- nsim(1811, 10, 8, "binomial", 1, c(0.3, 0.8)); glmm_case("bin_g10", d, "binomial"); d$x_k <- 1000 * d$x + 500; w(d, "bin_g10.tsv")
d <- nsim(1812, 12, 6, "poisson", 0.6, c(0.2, 0.4)); w(d, "pois_g12.tsv"); glmm_case("pois_g12", d, "poisson")
d <- nsim(1813, 10, 10, "negbin", 0.5, c(1, 0.4)); w(d, "nb_g10.tsv"); glmm_case("nb_g10", d, "negbin")

writeLines(toJSON(list(generator = "gen_reference_mixed_posterior.R", R = R.version.string, models = refs), digits = NA, auto_unbox = TRUE, pretty = TRUE),
           "reference_mixed_posterior.json")
cat("Wrote reference_mixed_posterior.json\n")
