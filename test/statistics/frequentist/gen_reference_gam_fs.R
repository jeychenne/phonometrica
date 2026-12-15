# =====================================================================
# gen_reference_gam_fs.R — generates reference_gam_fs.json for
# test_gam_fs.phon (random smooths s(x, g, bs=fs); fix batch 13b), and
# the data files of test/data/gam_fs/.
#
# Phonometrica's s(x, g, bs=fs, k=K) is mgcv's factor-smooth interaction
# on the cubic regression spline basis, s(x, g, bs = "fs", xt = "cr",
# k = K): a curve of x per level of g, uncentred, with three penalties
# (the wiggliness and a ridge on each of the two straight-line directions
# of the penalty's null space), hence three smoothing parameters per term.
# mgcv lists the two ridges in an order that depends on the rounding of two
# zero eigenvalues; Phonometrica always puts first the direction that is
# the least-squares line through the first raw basis function over the
# data. log10_sp below is written in Phonometrica's order (fs_same_order).
#
#   F1  y ~ s(t) + s(t, spk, bs=fs, k=5), REML and GCV, and k = 10
#   F2  y ~ c + s(t) + s(t, by=c) + s(t, spk, bs=fs)   (Wieling's m5-like:
#       a difference smooth with a random smooth; mgcv with c ordered)
#   F3  y ~ c + s(t, by=c) + s(t, spk, by=c, bs=fs, k=5)   (a random smooth
#       per level of c)
#   F4  the random reference/difference pair (Soskuthy 2021):
#       s(t, spk, bs=fs, k=5) + s(t, spk, by=c, bs=fs, k=5), mgcv with c
#       ordered
#   F5  two random smooths, speakers and words
#   F6  AR(1) residuals, against bam(rho, AR.start, discrete = FALSE)
#   F7  Poisson (REML, UBRE), F8 binomial (REML)
#   F9  Student t, scat(min.df = 2), in two units of the response
# Each model has predict.gam(type = "link", se.fit = TRUE) at rows of new
# data, with the random smooths (a speaker not seen in the fit gets the
# population curve in Phonometrica and NA in mgcv: the reference is then
# mgcv's prediction with the random smooths excluded), and without them
# (exclude =, Phonometrica's re_smooths = "none").
#
# Every data file is simulated here (trajectories over normalised time in
# the manner of Soskuthy 2021); none is real speech data.
#
# Run from: test/statistics/frequentist/  (LC_ALL=C Rscript --vanilla ...)
# =====================================================================

suppressPackageStartupMessages({ library(mgcv); library(jsonlite) })
options(contrasts = c("contr.treatment", "contr.treatment"))

data_dir <- file.path("..", "..", "data", "gam_fs")
dir.create(data_dir, showWarnings = FALSE)
write_tsv <- function(d, name) write.table(d, file.path(data_dir, name), sep = "\t", quote = FALSE, row.names = FALSE)

# ── Data ─────────────────────────────────────────────────────────────
# 20 speakers x 2 conditions (c: A, B) x 3 repetitions x 11 points; 6
# words; speaker curves with a random intercept, slope and wiggle; word
# curves; AR(1) errors within each trajectory (y_ar); counts, binary and
# heavy-tailed responses from the same linear predictor.
set.seed(1313)
nsp <- 20; nrep <- 3; nt <- 11
d <- expand.grid(t = seq(0, 1, length = nt), rep = 1:nrep, c = c("A", "B"), spk = 1:nsp)
d$spk <- sprintf("s%02d", d$spk)
d$w <- sprintf("w%d", ((d$rep - 1) + (d$c == "B") * nrep) %% 6 + 1)
i <- as.integer(factor(d$spk)); j <- as.integer(factor(d$w))
a <- rnorm(nsp, 0, 1); b <- rnorm(nsp, 0, 1); ph <- runif(nsp, 0, 2 * pi); am <- rnorm(nsp, 0, 0.5)
wa <- rnorm(6, 0, 0.5); wb <- rnorm(6, 0, 0.5)
eta <- sin(2 * pi * d$t) + 0.3 * (d$c == "B") * d$t^2 + a[i] + b[i] * d$t + am[i] * sin(2 * pi * d$t + ph[i]) +
  wa[j] + wb[j] * cos(pi * d$t)
d$y <- round(eta + rnorm(nrow(d), 0, 0.5), 6)
d$start <- ifelse(d$t == 0, "TRUE", "FALSE")
e <- numeric(nrow(d))
for (r in seq_len(nrow(d))) e[r] <- if (d$t[r] == 0) rnorm(1) else 0.6 * e[r - 1] + rnorm(1, 0, sqrt(1 - 0.36))
d$y_ar <- round(eta + 0.5 * e, 6)
d$cnt <- rpois(nrow(d), exp(0.5 + 0.5 * eta))
d$bin <- rbinom(nrow(d), 1, plogis(eta))
d$hz <- round(500 + 100 * (eta + 0.4 * rt(nrow(d), 3)), 4)
d$hz10 <- 10 * d$hz
d$rep <- NULL
write_tsv(d, "traj.tsv")
d <- read.delim(file.path(data_dir, "traj.tsv"), stringsAsFactors = FALSE)
d$start <- as.logical(d$start)
for (v in c("c", "spk", "w")) d[[v]] <- factor(d[[v]])
d$c.ord <- factor(d$c, levels = c("A", "B"), ordered = TRUE)

# New data: rows of the data (every speaker, word and condition) and a speaker not in the fit ("s99").
nd <- d[seq(1, nrow(d), by = 53), c("t", "c", "spk", "w")]
nd <- rbind(nd, data.frame(t = c(0.15, 0.5, 0.85), c = c("A", "B", "B"), spk = "s99", w = "w1"))
nd$spk <- as.character(nd$spk); nd$c <- as.character(nd$c); nd$w <- as.character(nd$w)
write_tsv(nd, "pred_traj.tsv")
# The reference grid of marginal means: t at its mean (0.5), each level of c.
write_tsv(data.frame(t = 0.5, c = c("A", "B"), spk = "s01", w = "w1"), "grid_emm.tsv")

# ── Helpers ──────────────────────────────────────────────────────────
# TRUE if mgcv's two straight-line ridges of fs smooth i are in Phonometrica's order.
fs_same_order <- function(m, i, dd) {
  sm <- m$smooth[[i]]; K <- sm$base$bs.dim; x <- dd[[sm$base$term]]
  raw <- smoothCon(s(x, bs = "cr", k = K), data = data.frame(x = x), absorb.cons = FALSE, scale.penalty = FALSE)[[1]]
  u <- fitted(lm(raw$X[, 1] ~ x))
  N <- raw$X %*% sm$P[, (K - 1):K]
  cs <- function(p, q) abs(sum(p * q)) / sqrt(sum(p^2) * sum(q^2))
  c1 <- cs(N[, 1], u); c2 <- cs(N[, 2], u)
  if (abs(c1 - 1) < 1e-8 && c2 < 1e-6) return(TRUE)
  if (abs(c2 - 1) < 1e-8 && c1 < 1e-6) return(FALSE)
  stop("fs null space in an unexpected rotation")
}
phon_sp <- function(m, dd) {
  out <- c(); k <- 1
  for (i in seq_along(m$smooth)) {
    ns <- length(m$smooth[[i]]$S); sp <- log10(m$sp[k:(k + ns - 1)])
    if (inherits(m$smooth[[i]], "fs.interaction") && !fs_same_order(m, i, dd)) sp <- sp[c(1, 3, 2)]
    out <- c(out, sp); k <- k + ns
  }
  out
}
newdata_for <- function(dd) {
  x <- nd
  for (v in c("c", "spk", "w")) x[[v]] <- factor(x[[v]], levels = c(levels(dd[[v]]), if (v == "spk") "s99"))
  x$c.ord <- factor(as.character(x$c), levels = c("A", "B"), ordered = TRUE)
  x
}
ref_model <- function(m, formula, family, method, dd = d, opts = NULL, score_shift = 0) {
  s <- summary(m)
  has_F <- "F" %in% colnames(s$s.table)
  fit <- list(nobs = nrow(dd), loglik = round(as.numeric(logLik(m)), 5), score = round(m$gcv.ubre + score_shift, 5))
  if (family == "gaussian") fit$scale <- round(sqrt(m$sig2), 6)
  if (family == "student") {
    th <- m$family$getTheta(TRUE); fit$nu <- round(th[1], 5); fit$sigma <- round(th[2], 5)
  }
  x <- newdata_for(dd)
  fs <- unlist(lapply(m$smooth, function(sm) if (inherits(sm, "fs.interaction")) sm$label))
  fs_spk <- unlist(lapply(m$smooth, function(sm) if (inherits(sm, "fs.interaction") && sm$fterm == "spk") sm$label))
  pa <- predict(m, x, type = "link", se.fit = TRUE)
  pe <- predict(m, x, type = "link", se.fit = TRUE, exclude = fs)
  # The new speaker: its random curves left out (those of its word kept).
  ps <- predict(m, x, type = "link", se.fit = TRUE, exclude = fs_spk)
  new <- x$spk == "s99"
  pa$fit[new] <- ps$fit[new]; pa$se.fit[new] <- ps$se.fit[new]
  list(formula = formula, family = family, method = method, options = opts, fit = fit,
       fixef = list(names = I(rownames(s$p.table)), estimate = I(round(as.numeric(s$p.table[, "Estimate"]), 6)),
                    se = I(round(as.numeric(s$p.table[, "Std. Error"]), 6))),
       smooths = list(names = I(rownames(s$s.table)), edf = I(round(as.numeric(s$edf), 5)),
                      ref_df = I(round(as.numeric(s$s.table[, "Ref.df"]), 5)),
                      F = I(round(as.numeric(s$s.table[, if (has_F) "F" else "Chi.sq"]), 5)),
                      p = I(signif(as.numeric(s$s.table[, "p-value"]), 6)),
                      log10_sp = I(round(phon_sp(m, dd), 4))),
       predict = list(fit = I(round(as.numeric(pa$fit), 6)), se = I(round(as.numeric(pa$se.fit), 6)),
                      fit_none = I(round(as.numeric(pe$fit), 6)), se_none = I(round(as.numeric(pe$se.fit), 6))))
}
G <- function(f, method = "REML", family = gaussian()) suppressWarnings(gam(f, data = d, method = method, family = family))

# ── Models ───────────────────────────────────────────────────────────
out <- list(models = list())
f1 <- y ~ s(t, bs = "cr") + s(t, spk, bs = "fs", xt = "cr", k = 5)
out$models$F1 <- ref_model(G(f1), "y ~ s(t) + s(t, spk, bs=fs, xt=cr, k=5)", "gaussian", "REML")
out$models$F1_gcv <- ref_model(G(f1, "GCV.Cp"), "y ~ s(t) + s(t, spk, bs=fs, xt=cr, k=5)", "gaussian", "GCV")
out$models$F1_k10 <- ref_model(G(y ~ s(t, bs = "cr") + s(t, spk, bs = "fs", xt = "cr", k = 10)),
                               "y ~ s(t) + s(t, spk, bs=fs, xt=cr)", "gaussian", "REML")
out$models$F2 <- ref_model(G(y ~ c + s(t, bs = "cr") + s(t, by = c.ord, bs = "cr") + s(t, spk, bs = "fs", xt = "cr", k = 10)),
                           "y ~ c + s(t) + s(t, by=c) + s(t, spk, bs=fs, xt=cr)", "gaussian", "REML")
out$models$F3 <- ref_model(G(y ~ c + s(t, by = c, bs = "cr") + s(t, spk, by = c, bs = "fs", xt = "cr", k = 5)),
                           "y ~ c + s(t, by=c) + s(t, spk, by=c, bs=fs, xt=cr, k=5)", "gaussian", "REML")
out$models$F4 <- ref_model(G(y ~ c + s(t, bs = "cr") + s(t, by = c.ord, bs = "cr") + s(t, spk, bs = "fs", xt = "cr", k = 5) +
                               s(t, spk, by = c.ord, bs = "fs", xt = "cr", k = 5)),
                           "y ~ c + s(t) + s(t, by=c) + s(t, spk, bs=fs, xt=cr, k=5) + s(t, spk, by=c, bs=fs, xt=cr, k=5)", "gaussian", "REML")
out$models$F5 <- ref_model(G(y ~ c + s(t, bs = "cr") + s(t, by = c.ord, bs = "cr") + s(t, spk, bs = "fs", xt = "cr", k = 5) +
                               s(t, w, bs = "fs", xt = "cr", k = 5)),
                           "y ~ c + s(t) + s(t, by=c) + s(t, spk, bs=fs, xt=cr, k=5) + s(t, w, bs=fs, xt=cr, k=5)", "gaussian", "REML")
fa <- y_ar ~ c + s(t, bs = "cr") + s(t, by = c.ord, bs = "cr") + s(t, spk, bs = "fs", xt = "cr", k = 5)
shift <- gam(fa, data = d, method = "REML")$gcv.ubre - bam(fa, data = d, method = "REML", discrete = FALSE)$gcv.ubre
out$models$F6 <- ref_model(bam(fa, data = d, rho = 0.6, AR.start = d$start, method = "REML", discrete = FALSE),
                           "y_ar ~ c + s(t) + s(t, by=c) + s(t, spk, bs=fs, xt=cr, k=5)", "gaussian", "REML",
                           opts = list(rho = 0.6, ar_start = "start"), score_shift = shift)
fp <- function(resp) as.formula(paste(resp, "~ c + s(t, bs = 'cr') + s(t, by = c.ord, bs = 'cr') + s(t, spk, bs = 'fs', xt = 'cr', k = 5)"))
out$models$F7 <- ref_model(G(fp("cnt"), family = poisson()), "cnt ~ c + s(t) + s(t, by=c) + s(t, spk, bs=fs, xt=cr, k=5)", "poisson", "REML")
out$models$F7_ubre <- ref_model(G(fp("cnt"), "GCV.Cp", poisson()), "cnt ~ c + s(t) + s(t, by=c) + s(t, spk, bs=fs, xt=cr, k=5)",
                                "poisson", "GCV")
out$models$F8 <- ref_model(G(fp("bin"), family = binomial()), "bin ~ c + s(t) + s(t, by=c) + s(t, spk, bs=fs, xt=cr, k=5)", "binomial", "REML")
fst <- function(resp) as.formula(paste(resp, "~ c + s(t, bs = 'cr') + s(t, spk, bs = 'fs', xt = 'cr', k = 5)"))
out$models$F9 <- ref_model(G(fst("hz"), family = scat(min.df = 2)), "hz ~ c + s(t) + s(t, spk, bs=fs, xt=cr, k=5)", "student", "REML")
out$models$F9_10 <- ref_model(G(fst("hz10"), family = scat(min.df = 2)), "hz10 ~ c + s(t) + s(t, spk, bs=fs, xt=cr, k=5)", "student", "REML")

out$meta <- list(engine = "mgcv::gam, bam", version = as.character(packageVersion("mgcv")),
                 R_version = R.version$version.string, data = "traj.tsv, pred_traj.tsv",
                 generated = format(Sys.time(), "%Y-%m-%d %H:%M:%S %Z"))
write(toJSON(out, pretty = TRUE, auto_unbox = TRUE, digits = NA, null = "null"), "reference_gam_fs.json")
cat("Written: reference_gam_fs.json\n")
for (nm in names(out$models)) {
  mo <- out$models[[nm]]
  cat(sprintf("  %-8s %-6s loglik=%.4f EDF=%s log10(sp)=%s\n", nm, mo$method, mo$fit$loglik,
              paste(mo$smooths$edf, collapse = " "), paste(mo$smooths$log10_sp, collapse = " ")))
}
