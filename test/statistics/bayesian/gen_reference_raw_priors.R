# =====================================================================
# statistics/bayesian/gen_reference_raw_priors.R
# =====================================================================
# Data and exact references of test_raw_priors.phon: Gaussian mixed models
# y ~ x + (1 + x | g) whose variance or LKJ prior is set by the user, with a
# predictor (a year) far from zero.
#
# Such priors are on the covariance D of the effects of the columns as
# written: sd0 is the SD of the effect at x = 0, sd1 that of the slope, cor
# their correlation. Given the hyperparameters the marginal likelihood is
# exact (the fixed effects have normal priors), so that their posterior is an
# integral over four of them, computed here on a dense grid. No sampler.
#
# The posterior can be a thin ridge (sd0 nearly m sd1, cor near -1, m the
# mean of x), a regular region at small SDs, or both. The integral is
# therefore split in two by a smooth partition of unity,
# w = 1 / (1 + (sd0 / (t0 sd0c))^6) with sd0c the SD of the effect at the
# mean of x: w p on a grid over (log sd0, log sd1, atanh cor, log sigma),
# (1 - w) p on a grid over the same parameters of the covariance at the mean
# of x, with the Jacobian. Two pilot passes set the ranges. Changing t0 from 3
# to 6 with steps 1.25 times finer moves the log marginal likelihood by 2e-4,
# the means and SDs by at most 0.13 % and the bounds by at most 0.1 posterior
# SD (case "variance").
#
# Priors: the automatic ones of Phonometrica for what the user did not set,
# s = 2.5 sd(y): intercept at the mean of x N(mean(y), s), slope N(0, s/sd(x)),
# residual SD PC(s, 0.05), sd0 PC(s, 0.05), sd1 PC(s/sd(x), 0.05), LKJ(1).
#
#   lkj       16 speakers x 12, large slopes; set_lkj(p, 2). On the ridge.
#   variance  6 speakers x 9, small slopes; set_variance(p, "half_normal",
#             3000). Most of the posterior at small SDs, the rest on the ridge.
#   regular   the data of test_prior_defaults.phon (year of birth);
#             set_lkj(p, 1). Regular in the parameters of D.
#
# Run from this folder:  LC_ALL=C Rscript --vanilla gen_reference_raw_priors.R
# (R 4.5.0, base R and jsonlite; about 3 minutes, under 6 GB)
# =====================================================================

suppressPackageStartupMessages(library(jsonlite))
out <- file.path("..", "..", "data", "raw_priors")
dir.create(out, showWarnings = FALSE, recursive = TRUE)

# Hyperparameters of y ~ x + (1 + x | g). hn: scale of a half-normal prior on
# both SDs (NULL: the automatic ones); eta: of the LKJ prior.
lse <- function(v) { m <- max(v); m + log(sum(exp(v - m))) }
exact <- function(d, x, hn_scale, eta, scale = 1, t0 = 3, drop = 17, cut = 28) {
  xx <- d[[x]]; m <- mean(xx); xc <- xx - m; y <- d$y - mean(d$y); g <- factor(d$g)
  s <- 2.5 * sd(d$y); sx <- sd(xx); n <- length(y)
  lpc <- function(u) { l <- -log(0.05) / u; function(sd) log(l) - l * sd }
  hn <- function(S) function(sd) log(2) - 0.5 * log(2 * pi) - log(S) - 0.5 * (sd / S)^2
  p0 <- if (is.null(hn_scale)) lpc(s) else hn(hn_scale); p1 <- if (is.null(hn_scale)) lpc(s / sx) else hn(hn_scale); ps <- lpc(s)
  st <- t(sapply(split(seq_len(n), g), function(i) c(length(i), sum(xc[i]), sum(xc[i]^2), sum(y[i]), sum(xc[i] * y[i]), sum(y[i]^2))))
  ll <- function(s0, s1, rc, sg) {      # centred SDs and correlation
    i2 <- 1 / sg^2; a <- s0; b <- rc * s1; cc <- s1 * sqrt(pmax(1 - rc^2, 0))   # Lc = [a 0; b cc]
    M11 <- 1 / s^2; M12 <- 0; M22 <- sx^2 / s^2; v1 <- 0; v2 <- 0; q <- 0; ld <- 0
    for (k in seq_len(nrow(st))) { S11 <- st[k, 1]; S12 <- st[k, 2]; S22 <- st[k, 3]; z1 <- st[k, 4]; z2 <- st[k, 5]
      u11 <- S11 * a + S12 * b; u21 <- S12 * a + S22 * b; u12 <- S12 * cc; u22 <- S22 * cc          # U = S Lc
      A11 <- 1 + i2 * (a * u11 + b * u21); A12 <- i2 * (a * u12 + b * u22); A22 <- 1 + i2 * cc * u22
      dt <- A11 * A22 - A12^2; b1 <- i2 * (a * z1 + b * z2); b2 <- i2 * cc * z2
      h1 <- (A22 * b1 - A12 * b2) / dt; h2 <- (A11 * b2 - A12 * b1) / dt
      ld <- ld + log(dt); q <- q + i2 * st[k, 6] - (b1 * h1 + b2 * h2)
      v1 <- v1 + i2 * (z1 - u11 * h1 - u12 * h2); v2 <- v2 + i2 * (z2 - u21 * h1 - u22 * h2)
      w11 <- (A22 * u11 - A12 * u12) / dt; w12 <- (A11 * u12 - A12 * u11) / dt                       # rows of U A^-1
      w21 <- (A22 * u21 - A12 * u22) / dt; w22 <- (A11 * u22 - A12 * u21) / dt
      M11 <- M11 + i2 * S11 - i2^2 * (w11 * u11 + w12 * u12); M12 <- M12 + i2 * S12 - i2^2 * (w11 * u21 + w12 * u22)
      M22 <- M22 + i2 * S22 - i2^2 * (w21 * u21 + w22 * u22) }
    dM <- M11 * M22 - M12^2
    -0.5 * (n * log(2 * pi) + 2 * n * log(sg) + ld + log(dM) + log(s^2) + log(s^2 / sx^2) + q - (M22 * v1^2 - 2 * M12 * v1 * v2 + M11 * v2^2) / dM)
  }
  lkjc <- (2 * eta - 1) * log(2) + lbeta(eta, eta)
  mid <- function(r, k) r[1] + (r[2] - r[1]) * (seq_len(k) - 0.5) / k
  one <- function(kind, r, k) {
    ax <- Map(mid, r, k); vol <- sum(log(mapply(function(r, k) (r[2] - r[1]) / k, r, k)))
    out <- lapply(ax[[1]], function(t0_) {
      g_ <- expand.grid(t1 = ax[[2]], z = ax[[3]], ls = ax[[4]]); A <- exp(t0_); B <- exp(g_$t1); R <- tanh(g_$z); sg <- exp(g_$ls)
      l1mr <- -2 * log(cosh(g_$z))
      if (kind == "raw") { s0 <- A; s1 <- B; rho <- R
        v <- A^2 + 2 * m * R * A * B + m^2 * B^2; v <- pmax(v, A^2 * exp(l1mr)); s0c <- sqrt(v); rc <- pmin(pmax((R * A + m * B) / s0c, -1), 1); l1 <- l1mr; jac <- 0
      } else { s0c <- A; s1 <- B; rc <- R
        v <- A^2 - 2 * m * R * A * B + m^2 * B^2; s0 <- sqrt(v); rho <- pmin(pmax((R * A - m * B) / s0, -1), 1)
        l1 <- l1mr + 2 * log(s0c) - 2 * log(s0)                       # 1 - rho^2 = det D / (s0 s1)^2, det D = det D_c
        jac <- 3 * (log(s0c) - log(s0)) + l1mr - l1 }
      tt <- (s0 / s0c / t0)^6; lw <- if (kind == "raw") -log1p(tt) else -log1p(1 / tt)
      lp <- ll(s0c, s1, rc, sg) + p0(s0) + log(s0) + p1(s1) + log(s1) + eta * l1 - lkjc + ps(sg) + log(sg) + jac + lw + vol
      list(lp = lp, a1 = t0_ + 0 * lp, a2 = g_$t1, a3 = g_$z, a4 = g_$ls, s0 = s0 + 0 * lp, s1 = s1, rho = rho + 0 * lp, sg = sg) })
    mx <- max(sapply(out, function(o) max(o$lp))); 
    do.call(rbind, lapply(out, function(o) { i <- o$lp > mx - cut; data.frame(lp = o$lp, a1 = o$a1, a2 = o$a2, a3 = o$a3, a4 = o$a4, s0 = o$s0, s1 = o$s1, rho = o$rho, sg = o$sg, raw = kind == "raw")[i, ] }))
  }
  rg <- list(log(c(0.02, 4e4)), log(c(1e-5, 40)), c(-8, 8), log(sd(d$y) * c(0.12, 1.7)))
  k0 <- c(56, 56, 40, 18); k1 <- round(scale * c(48, 48, 40, 18)); rr <- list(raw = rg, cen = rg); a <- one("raw", rg, k0); b <- one("cen", rg, k0)
  for (pass in 1:2) {
    top <- lse(c(a$lp, b$lp))
    for (kind in c("raw", "cen")) { e <- if (kind == "raw") a else b; o <- e$lp > max(e$lp) - drop
      for (j in 1:4) { v <- e[[c("a1", "a2", "a3", "a4")[j]]][o]; r <- rr[[kind]][[j]]; h <- (r[2] - r[1]) / k0[j]
        rr[[kind]][[j]] <- c(max(rg[[j]][1], min(v) - h), min(rg[[j]][2], max(v) + h)) } }
    a <- one("raw", rr$raw, if (pass == 1) k0 else k1); b <- one("cen", rr$cen, if (pass == 1) k0 else k1)
  }
  la <- lse(a$lp); lb <- lse(b$lp); e <- rbind(a, b); lml <- lse(e$lp); w <- exp(e$lp - lml)
  # quantiles: every point is spread over its cell (a low-discrepancy sequence on the four axes)
  al <- c(0.856674883854503, 0.733891856627126, 0.628706721153092, 0.538597257225781)
  jit <- function(k) e[[c("a1", "a2", "a3", "a4")[k]]] + ((seq_along(e$lp) * al[k]) %% 1 - 0.5) *
    ifelse(e$raw, (rr$raw[[k]][2] - rr$raw[[k]][1]) / k1[k], (rr$cen[[k]][2] - rr$cen[[k]][1]) / k1[k])
  A <- exp(jit(1)); js1 <- exp(jit(2)); R <- tanh(jit(3)); jsg <- exp(jit(4)); v0 <- sqrt(A^2 - 2 * m * R * A * js1 + m^2 * js1^2)
  js0 <- ifelse(e$raw, A, v0); jrho <- ifelse(e$raw, R, pmax((R * A - m * js1) / v0, -1))
  q <- function(v, p) { o <- order(v); cw <- cumsum(w[o]) - w[o] / 2; approx(cw, v[o], p, ties = "ordered")$y }
  sm <- function(v, j) c(mean = sum(w * v), sd = sqrt(sum(w * v^2) - sum(w * v)^2), lo = q(j, 0.025), med = q(j, 0.5), hi = q(j, 0.975))
  list(lml = lml, share_ridge = exp(lb - lml), npts = nrow(e), tab = rbind(sd0 = sm(e$s0, js0), sd1 = sm(e$s1, js1), cor = sm(e$rho, jrho), sigma = sm(e$sg, jsg)))
}

sim <- function(seed, J, m, b, su, se) {
  set.seed(seed)
  g <- rep(1:J, each = m); year <- round(runif(J * m, 1940, 1995), 1); u <- rnorm(J, 0, su); v <- rnorm(J, 0, b)
  data.frame(y = round(500 + 1.2 * (year - 1968) + u[g] + v[g] * (year - 1968) + rnorm(J * m, 0, se), 2), year = year, g = sprintf("s%02d", g))
}
w <- function(d, f) write.table(d, file.path(out, f), sep = "\t", quote = FALSE, row.names = FALSE)
lkj <- sim(20270111, 16, 12, 2.5, 25, 20); w(lkj, "lkj.tsv")
variance <- sim(20270112, 6, 9, 0.5, 25, 30); w(variance, "variance.tsv")
regular <- read.delim(file.path("..", "..", "data", "prior_defaults", "main.tsv"))

refs <- list()
add <- function(tag, r) {
  cat(sprintf("%s: log marginal %.4f, share of the ridge %.3f\n", tag, r$lml, r$share_ridge)); print(signif(r$tab, 5))
  refs[[tag]] <<- list(log_marginal = r$lml, share_ridge = r$share_ridge, names = c("sd0", "sd1", "cor", "sigma"),
                       mean = unname(r$tab[, "mean"]), sd = unname(r$tab[, "sd"]), ci_lower = unname(r$tab[, "lo"]), ci_upper = unname(r$tab[, "hi"]))
  invisible(gc())
}
add("lkj", exact(lkj, "year", NULL, 2))
add("variance", exact(variance, "year", 3000, 1))
add("regular", exact(regular, "x", NULL, 1))
writeLines(toJSON(list(models = refs), auto_unbox = TRUE, digits = 8, pretty = TRUE), "reference_raw_priors.json")
