# =====================================================================
# gen_reference_gam_b15.R — references of test_gam_b15.phon (fix batch 15
# of the GAM audit), from mgcv 1.9-3 and from exact series.
# =====================================================================
# Run:    LC_ALL=C Rscript --vanilla gen_reference_gam_b15.R
#
# Regression tests for audit findings A4-F6, F10, F11 and the notes of the
# audit for the scaled residuals (methods-paper audit, 2026-12-15).
#
# Data (simulated here, written to test/data/gam_b15/; seeds below and in
# the README there):
#   ar_sorted     40 trajectories (token t01..t40, cond a/b alternating) x
#                 12 points, time in [0, 1]; f1 = 600 + 40 [cond b] +
#                 120 sin(pi time) + AR(1) noise (rho 0.6, marginal SD 25).
#                 Seed 15201. ar_shuffled: the same rows in a random order
#                 (seed 15202), with the point number pt.
#   re_slope      12 groups g01..g12, 360 rows; y = 500 + 0.3 dur + group
#                 intercept (SD 30) + group slope in dur (SD 0.15) +
#                 80 sin(pi x) + N(0, 20^2). Seed 15203.
#   re_p          20 groups with 3 to 25 rows; y = 500 + 30 x + intercept
#                 (SD 40) + slope in dur (SD 22) + N(0, 20^2); a random
#                 slope whose p-value is about 1e-8. Seed 15204.
#   pois          200 rows, three covariates; y ~ Poisson(exp(0.5 +
#                 2 sin(2 pi x1) + 1.5 x2^2)), no effect of x3. Seed 15205.
#   traj          8 speakers x 2 conditions (c: A, B) x 2 tokens x 11
#                 points; y = sin(2 pi t) + 0.3 [c = B] t + speaker
#                 intercept and slope + N(0, 0.3^2); z a covariate.
#                 Seed 15206. traj_new: rows with a level C of c.
#   small         12 rows (x, z, y): more coefficients than observations.
#
# References:
#   ar            bam(f1 ~ cond + s(time, bs = "cr"), rho = 0.6, AR.start,
#                 discrete = FALSE, method = "REML") on the sorted rows:
#                 log-likelihood and the s.e. of cond; the number of runs
#                 of token in the shuffled rows (series without a time
#                 column) and of distinct tokens.
#   re_slope      gam(y ~ dur + s(x, bs = "cr") + s(g, bs = "re") +
#                 s(g, by = dur, bs = "re"), method = "REML"): EDF, Ref.df,
#                 F and p of the three smooths (A4-F10: Ref.df of s(g) is
#                 J - 1 = 11).
#   re_p          the same kind of model, y ~ x + dur + s(g, bs = "re") +
#                 s(g, by = dur, bs = "re"): the p-value of each random-effect
#                 smooth computed exactly from the weights of mgcv's reTest
#                 at mgcv's optimum, by Ruben's (1962) series (a mixture of
#                 F tail probabilities with positive weights, no
#                 cancellation; checked against an integration over the
#                 chi-square of the scale). mgcv's own p-value is 0 below
#                 the accuracy of its Davies routine.
#   pois          gam(y ~ s(x1, bs = "cr") + s(x2, bs = "cr") +
#                 s(x3, bs = "cr"), family = poisson, method = "REML"):
#                 at mgcv's tightest tolerance: log10 sp, and the correction of the dispersion test
#                 sum(mu) / sum(mu (1 - 2 h + g)) from mgcv's model matrix,
#                 Vp and fitted values (h_i = mu_i x_i' Vp x_i,
#                 g_i = mu_i x_i' Vp X'WX Vp x_i).
#
# Nothing comes from Phonometrica.
# =====================================================================

suppressPackageStartupMessages({
    library(jsonlite)
    library(mgcv)
})

here <- local({
    f <- sub("--file=", "", grep("--file=", commandArgs(FALSE), value = TRUE)[1])
    if (is.na(f)) getwd() else normalizePath(dirname(f))
})
data_dir <- normalizePath(file.path(here, "..", "..", "data", "gam_b15"), mustWork = FALSE)
dir.create(data_dir, showWarnings = FALSE, recursive = TRUE)
write_tsv <- function(d, name) write.table(d, file.path(data_dir, name), sep = "\t", quote = FALSE, row.names = FALSE)
ref <- list()

# ── AR(1) series ─────────────────────────────────────────────────────
set.seed(15201)
rho <- 0.6
ar <- do.call(rbind, lapply(1:40, function(i) {
    L <- 12; e <- numeric(L); e[1] <- rnorm(1, 0, 25)
    for (t in 2:L) e[t] <- rho * e[t - 1] + rnorm(1, 0, 25 * sqrt(1 - rho^2))
    data.frame(token = sprintf("t%02d", i), pt = 1:L, time = (0:(L - 1)) / (L - 1),
               cond = if (i %% 2 == 0) "a" else "b", e = e)
}))
ar$f1 <- 600 + 40 * (ar$cond == "b") + 120 * sin(pi * ar$time) + ar$e
ar$e <- NULL
ar$start <- c(TRUE, ar$token[-1] != ar$token[-nrow(ar)])
write_tsv(ar[, c("token", "pt", "time", "cond", "f1")], "ar_sorted.tsv")
set.seed(15202)
sh <- ar[sample(nrow(ar)), c("token", "pt", "time", "cond", "f1")]
write_tsv(sh, "ar_shuffled.tsv")
b <- bam(f1 ~ cond + s(time, bs = "cr"), data = ar, rho = rho, AR.start = ar$start, discrete = FALSE, method = "REML")
ref$ar <- list(loglik = as.numeric(logLik(b)), se_cond = summary(b)$se[2],
               runs_shuffled = length(rle(sh$token)$lengths), distinct = length(unique(sh$token)),
               first_broken = local({
                   closed <- character(); prev <- sh$token[1]; first <- NA
                   for (v in sh$token[-1]) {
                       if (v == prev) next
                       closed <- c(closed, prev)
                       if (is.na(first) && v %in% closed) first <- v
                       prev <- v
                   }
                   first
               }))

# ── Random-effect smooths: Ref.df (A4-F10) ───────────────────────────
set.seed(15203)
J <- 12; n <- 360
rs <- data.frame(g = sprintf("g%02d", sample(J, n, TRUE)), dur = runif(n, 50, 250), x = runif(n))
gi <- as.integer(factor(rs$g))
rs$y <- 500 + 0.3 * rs$dur + rnorm(J, 0, 30)[gi] + rnorm(J, 0, 0.15)[gi] * rs$dur + 80 * sin(pi * rs$x) + rnorm(n, 0, 20)
write_tsv(rs, "re_slope.tsv")
rs$g <- factor(rs$g)
m <- gam(y ~ dur + s(x, bs = "cr") + s(g, bs = "re") + s(g, by = dur, bs = "re"), data = rs, method = "REML")
st <- summary(m)$s.table
ref$re_slope <- list(edf = unname(st[, 1]), ref_df = unname(st[, 2]), F = unname(st[, 3]), p = unname(st[, 4]),
                     log10_sp = unname(log10(m$sp)))

# ── Exact p-values of random-effect smooths (A4-F11, item 4) ─────────
# Ruben's series: P(sum w_j z_j^2 > s C / k), C ~ chi2_k, with beta = min w,
#   = sum_m a_m P(F(r + 2m, k) > s / (beta (r + 2m))),
#   a_0 = prod sqrt(beta / w_j), a_m = sum_{i=1..m} G_i a_{m-i} / (2m), G_i = sum_j (1 - beta / w_j)^i.
ruben_F <- function(stat, w, k, nterm = 3000) {
    r <- length(w); beta <- min(w)
    G <- sapply(1:(nterm - 1), function(i) sum((1 - beta / w)^i))
    a <- numeric(nterm); a[1] <- prod(sqrt(beta / w))
    for (mm in 1:(nterm - 1)) a[mm + 1] <- sum(G[mm:1] * a[1:mm]) / (2 * mm)
    nu <- r + 2 * (0:(nterm - 1))
    stopifnot(abs(sum(a) - 1) < 1e-12)
    sum(a * pf(stat / (beta * nu), nu, k, lower.tail = FALSE))
}
re_weights <- function(model, i) {
    env <- new.env(parent = environment(mgcv:::reTest))
    assign("b", model, env); assign("m", i, env)
    res <- eval(body(mgcv:::reTest), env)
    list(stat = res$stat, ev = get("ev", env), rank = res$rank)
}
set.seed(15204)
J <- 20; nj <- sample(3:25, J, TRUE)
rp <- data.frame(g = sprintf("s%02d", rep(1:J, nj)))
rp$x <- runif(nrow(rp), -1, 1); rp$dur <- rnorm(nrow(rp))
gi <- as.integer(factor(rp$g))
rp$y <- 500 + 30 * rp$x + rnorm(J, 0, 40)[gi] + rnorm(J, 0, 22)[gi] * rp$dur + rnorm(nrow(rp), 0, 20)
write_tsv(rp, "re_p.tsv")
rp$g <- factor(rp$g)
m <- gam(y ~ x + dur + s(g, bs = "re") + s(g, by = dur, bs = "re"), data = rp, method = "REML")
k <- round(m$df.residual)
p_exact <- sapply(1:2, function(i) { w <- re_weights(m, i); w$ev <- w$ev[w$ev > max(w$ev) * 1e-9]; ruben_F(w$stat, w$ev, k) })
# Cross-check by integration over the chi-square of the scale, with breakpoints around its peak.
w2 <- re_weights(m, 2); ev2 <- w2$ev[w2$ev > max(w2$ev) * 1e-9]
br <- c(0, seq(k - 12 * sqrt(2 * k), k + 14 * sqrt(2 * k), length.out = 60), Inf); br <- br[br >= 0]
inner <- function(c) sapply(c, function(cc) {
    r <- length(ev2); beta <- min(ev2); nterm <- 1500
    G <- sapply(1:(nterm - 1), function(i) sum((1 - beta / ev2)^i))
    a <- numeric(nterm); a[1] <- prod(sqrt(beta / ev2))
    for (mm in 1:(nterm - 1)) a[mm + 1] <- sum(G[mm:1] * a[1:mm]) / (2 * mm)
    sum(a * pchisq(w2$stat * cc / k / beta, r + 2 * (0:(nterm - 1)), lower.tail = FALSE))
})
p_int <- sum(sapply(seq_len(length(br) - 1), function(i)
    integrate(function(c) dchisq(c, k) * inner(c), br[i], br[i + 1], rel.tol = 1e-10)$value))
stopifnot(abs(p_int / p_exact[2] - 1) < 1e-4)   # the integration is accurate to about 1e-5
ref$re_p <- list(p_exact = p_exact, p_mgcv = unname(summary(m)$s.table[, 4]), log10_sp = unname(log10(m$sp)))

# ── Poisson GAM: penalised-leverage correction of the dispersion test ──
set.seed(15205)
po <- data.frame(x1 = runif(200), x2 = runif(200), x3 = runif(200))
po$y <- rpois(200, exp(0.5 + 2 * sin(2 * pi * po$x1) + 1.5 * po$x2^2))
write_tsv(po, "pois.tsv")
# s(x3) has no effect: its criterion is flat, and mgcv's default tolerance stops 0.02 short in log10 sp; at its
# tightest tolerance the optimum is located to 1e-6.
m <- gam(y ~ s(x1, bs = "cr") + s(x2, bs = "cr") + s(x3, bs = "cr"), family = poisson, data = po, method = "REML",
         control = gam.control(newton = list(conv.tol = 1e-12), epsilon = 1e-12))
X <- model.matrix(m); P <- m$Vp; mu <- fitted(m)
h <- mu * rowSums((X %*% P) * X); XWX <- crossprod(X * sqrt(mu)); g <- mu * rowSums((X %*% P %*% XWX %*% P) * X)
ref$pois <- list(correction = sum(mu) / sum(mu * (1 - 2 * h + g)), log10_sp = unname(log10(m$sp)))

# ── Trajectories (labels, prediction for a new level, scaled residuals) ──
set.seed(15206)
tr <- do.call(rbind, lapply(1:8, function(s) {
    a <- rnorm(1, 0, 0.5); bsl <- rnorm(1, 0, 0.5)
    do.call(rbind, lapply(c("A", "B"), function(cc) do.call(rbind, lapply(1:2, function(tk) {
        t <- seq(0, 1, length.out = 11)
        data.frame(spk = sprintf("s%d", s), c = cc, token = sprintf("s%d%s%d", s, cc, tk), t = t,
                   y = sin(2 * pi * t) + 0.3 * (cc == "B") * t + a + bsl * t + rnorm(11, 0, 0.3))
    }))))
}))
tr$z <- round(runif(nrow(tr), 0, 10), 3)
write_tsv(tr, "traj.tsv")
write_tsv(data.frame(c = c("A", "C", "B", "C"), t = c(0.2, 0.4, 0.6, 0.8), z = 5, spk = "s1"), "traj_new.tsv")

set.seed(15207)
sm <- data.frame(x = round(runif(12), 4), z = round(runif(12), 4))
sm$y <- round(sin(3 * sm$x) + rnorm(12, 0, 0.1), 4)
write_tsv(sm, "small.tsv")

writeLines(toJSON(ref, auto_unbox = TRUE, digits = NA, pretty = TRUE), file.path(here, "reference_gam_b15.json"))
cat("written", file.path(here, "reference_gam_b15.json"), "\n")
