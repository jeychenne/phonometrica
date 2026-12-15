# =====================================================================
# gen_reference_gam_fs_tp.R — generates reference_gam_fs_tp.json for
# test_gam_fs_tp.phon (thin plate random smooths s(x, g, bs=fs, m=1); fix
# batch 13d), and the data files of test/data/gam_fs_tp/.
#
# Phonometrica's s(x, g, bs=fs, m=1, k=K) is mgcv's factor-smooth
# interaction on its default basis, the thin plate regression spline, with
# a penalty on the first derivative: s(x, g, bs = "fs", m = 1, k = K). Its
# null space is the constant alone, so it has two smoothing parameters per
# term (the wiggliness and a ridge on the constant, a random intercept).
#
#   P1  y ~ s(t) + s(t, spk, bs=fs, m=1, k=5), REML and GCV; and the
#       default k (9, mgcv's for m = 1)
#   P2  y ~ c + s(t) + s(t, by=c) + s(t, spk, bs=fs, m=1, k=5) (a
#       difference smooth with a random smooth; mgcv with c ordered)
#   P3  y ~ c + s(t, by=c) + s(t, spk, by=c, bs=fs, m=1, k=5) (a random
#       smooth per level of c)
#   P4  the random reference/difference pair (Soskuthy 2021):
#       s(t, spk, bs=fs, m=1, k=5) + s(t, spk, by=c, bs=fs, m=1, k=5)
#   P5  grp + s(t) + s(t, spk, bs=fs, m=1, k=5), grp between speakers,
#       REML and GCV
#   P6  AR(1) residuals, against bam(rho, AR.start, discrete = FALSE), REML
#       and GCV (GCV: at Phonometrica's smoothing parameters, see below)
#   P7  Poisson (REML), P8 binomial (REML)
#   P9  more than 2,000 distinct values of t (dense.tsv): mgcv given
#       Phonometrica's 2,000 knots (the values of ranks
#       round(i (n_u - 1) / 1999) among the distinct values) through
#       knots = list(...), on a copy of t (s(t) keeps its own knots)
# Each model has predict.gam(type = "link", se.fit = TRUE) at rows of new
# data, with the random smooths (a speaker not seen in the fit gets the
# population curve in Phonometrica and NA in mgcv: the reference is then
# mgcv's prediction with the random smooths excluded), and without them
# (exclude =, Phonometrica's re_smooths = "none").
#
# Every data file is simulated here; none is real speech data.
#
# Run from: test/statistics/frequentist/  (LC_ALL=C Rscript --vanilla ...)
# =====================================================================

suppressPackageStartupMessages({ library(mgcv); library(jsonlite) })
options(contrasts = c("contr.treatment", "contr.treatment"))

data_dir <- file.path("..", "..", "data", "gam_fs_tp")
dir.create(data_dir, showWarnings = FALSE)
write_tsv <- function(d, name) write.table(d, file.path(data_dir, name), sep = "\t", quote = FALSE, row.names = FALSE)

# ── Data ─────────────────────────────────────────────────────────────
# 16 speakers in two groups (grp, between speakers, no effect) x 2
# conditions (c: A, B, within speakers) x 3 repetitions x 11 points;
# speaker curves with a random intercept, slope and wiggle; AR(1) errors
# within each trajectory (y_ar); counts and binary responses from the same
# linear predictor. t_rev = 1 - t and t_ms = 250 t + 40 (the same time
# axis reversed, and rescaled and shifted).
set.seed(31613)
nsp <- 16; nrep <- 3; nt <- 11
d <- expand.grid(t = seq(0, 1, length = nt), rep = 1:nrep, c = c("A", "B"), spk = 1:nsp)
d$grp <- ifelse(d$spk <= nsp / 2, "G1", "G2")
d$spk <- sprintf("s%02d", d$spk)
i <- as.integer(factor(d$spk))
a <- rnorm(nsp, 0, 1); b <- rnorm(nsp, 0, 1); ph <- runif(nsp, 0, 2 * pi); am <- rnorm(nsp, 0, 0.6)
eta <- sin(2 * pi * d$t) + 0.3 * (d$c == "B") * d$t^2 + a[i] + b[i] * d$t + am[i] * sin(2 * pi * d$t + ph[i])
d$y <- round(eta + rnorm(nrow(d), 0, 0.5), 6)
d$y1000 <- 1000 * d$y
d$start <- ifelse(d$t == 0, "TRUE", "FALSE")
e <- numeric(nrow(d))
for (r in seq_len(nrow(d))) e[r] <- if (d$t[r] == 0) rnorm(1) else 0.6 * e[r - 1] + rnorm(1, 0, sqrt(1 - 0.36))
d$y_ar <- round(eta + 0.5 * e, 6)
d$cnt <- rpois(nrow(d), exp(0.5 + 0.4 * eta))
d$bin <- rbinom(nrow(d), 1, plogis(eta))
d$t_rev <- 1 - d$t
d$t_ms <- 250 * d$t + 40
d$rep <- NULL
write_tsv(d, "traj.tsv")
write_tsv(d[sample(nrow(d)), ], "traj_shuffled.tsv")
d <- read.delim(file.path(data_dir, "traj.tsv"), stringsAsFactors = FALSE)
d$start <- as.logical(d$start)
for (v in c("c", "spk", "grp")) d[[v]] <- factor(d[[v]])
d$c.ord <- factor(d$c, levels = c("A", "B"), ordered = TRUE)

# More than 2,000 distinct values of t: 12 speakers x 250 observations at
# random times (rounded to 1e-6).
dn <- data.frame(spk = rep(sprintf("s%02d", 1:12), each = 250), t = round(runif(3000), 6))
j <- as.integer(factor(dn$spk))
a2 <- rnorm(12, 0, 1); b2 <- rnorm(12, 0, 1); ph2 <- runif(12, 0, 2 * pi)
dn$y <- round(sin(2 * pi * dn$t) + a2[j] + b2[j] * dn$t + 0.5 * sin(2 * pi * dn$t + ph2[j]) + rnorm(3000, 0, 0.5), 6)
write_tsv(dn, "dense.tsv")
dn <- read.delim(file.path(data_dir, "dense.tsv"), stringsAsFactors = FALSE)
dn$spk <- factor(dn$spk)
# Phonometrica's knots (thin_plate_knots in smooth.cpp).
u <- sort(unique(dn$t)); nu <- length(u)
knots_tp <- u[floor((0:1999) * (nu - 1) / 1999 + 0.5) + 1]
dn$t2 <- dn$t

# New data: rows of the data (every speaker and condition) and a speaker not in the fit ("s99").
nd <- d[seq(1, nrow(d), by = 41), c("t", "c", "spk", "grp")]
nd <- rbind(nd, data.frame(t = c(0.15, 0.5, 0.85), c = c("A", "B", "B"), spk = "s99", grp = "G1"))
for (v in c("spk", "c", "grp")) nd[[v]] <- as.character(nd[[v]])
write_tsv(nd, "pred_traj.tsv")
ndn <- data.frame(t = c(0.0123, 0.25, 0.5, 0.777, 0.99, 0.3, 0.6), spk = c("s01", "s02", "s05", "s08", "s12", "s99", "s99"))
write_tsv(ndn, "pred_dense.tsv")

# ── Helpers ──────────────────────────────────────────────────────────
newdata_for <- function(dd, nd) {
  x <- nd
  for (v in intersect(c("c", "spk", "grp"), names(x)))
    x[[v]] <- factor(x[[v]], levels = c(levels(dd[[v]]), if (v == "spk") "s99"))
  if ("c" %in% names(x)) x$c.ord <- factor(as.character(x$c), levels = c("A", "B"), ordered = TRUE)
  if (!is.null(dd$t2)) x$t2 <- x$t
  x
}
ref_model <- function(m, formula, family, method, dd = d, nd0 = nd, opts = NULL, score_shift = 0) {
  s <- summary(m)
  has_F <- "F" %in% colnames(s$s.table)
  fit <- list(nobs = nrow(dd), loglik = round(as.numeric(logLik(m)), 5), score = round(m$gcv.ubre + score_shift, 5),
              df_residual = round(m$df.residual, 5))
  if (family == "gaussian") fit$scale <- round(sqrt(m$sig2), 6)
  x <- newdata_for(dd, nd0)
  fs <- unlist(lapply(m$smooth, function(sm) if (inherits(sm, "fs.interaction")) sm$label))
  pa <- predict(m, x, type = "link", se.fit = TRUE)
  pe <- predict(m, x, type = "link", se.fit = TRUE, exclude = fs)
  new <- x$spk == "s99"
  pa$fit[new] <- pe$fit[new]; pa$se.fit[new] <- pe$se.fit[new]
  list(formula = formula, family = family, method = method, options = opts, fit = fit,
       fixef = list(names = I(rownames(s$p.table)), estimate = I(round(as.numeric(s$p.table[, "Estimate"]), 6)),
                    se = I(round(as.numeric(s$p.table[, "Std. Error"]), 6))),
       smooths = list(names = I(rownames(s$s.table)), edf = I(round(as.numeric(s$edf), 5)),
                      ref_df = I(round(as.numeric(s$s.table[, "Ref.df"]), 5)),
                      F = I(round(as.numeric(s$s.table[, if (has_F) "F" else "Chi.sq"]), 5)),
                      p = I(signif(as.numeric(s$s.table[, "p-value"]), 6)),
                      log10_sp = I(round(log10(m$sp), 4))),
       predict = list(fit = I(round(as.numeric(pa$fit), 6)), se = I(round(as.numeric(pa$se.fit), 6)),
                      fit_none = I(round(as.numeric(pe$fit), 6)), se_none = I(round(as.numeric(pe$se.fit), 6))))
}
G <- function(f, method = "REML", family = gaussian(), dd = d, ...)
  suppressWarnings(gam(f, data = dd, method = method, family = family, ...))

# ── Models ───────────────────────────────────────────────────────────
out <- list(models = list())
f1 <- y ~ s(t, bs = "cr") + s(t, spk, bs = "fs", m = 1, k = 5)
out$models$P1 <- ref_model(G(f1), "y ~ s(t) + s(t, spk, bs=fs, m=1, k=5)", "gaussian", "REML")
out$models$P1_gcv <- ref_model(G(f1, "GCV.Cp"), "y ~ s(t) + s(t, spk, bs=fs, m=1, k=5)", "gaussian", "GCV")
out$models$P1_k9 <- ref_model(G(y ~ s(t, bs = "cr") + s(t, spk, bs = "fs", m = 1)),
                              "y ~ s(t) + s(t, spk, bs=fs, m=1)", "gaussian", "REML")
out$models$P2 <- ref_model(G(y ~ c + s(t, bs = "cr") + s(t, by = c.ord, bs = "cr") + s(t, spk, bs = "fs", m = 1, k = 5)),
                           "y ~ c + s(t) + s(t, by=c) + s(t, spk, bs=fs, m=1, k=5)", "gaussian", "REML")
out$models$P3 <- ref_model(G(y ~ c + s(t, by = c, bs = "cr") + s(t, spk, by = c, bs = "fs", m = 1, k = 5)),
                           "y ~ c + s(t, by=c) + s(t, spk, by=c, bs=fs, m=1, k=5)", "gaussian", "REML")
out$models$P4 <- ref_model(G(y ~ c + s(t, bs = "cr") + s(t, by = c.ord, bs = "cr") + s(t, spk, bs = "fs", m = 1, k = 5) +
                               s(t, spk, by = c.ord, bs = "fs", m = 1, k = 5)),
                           "y ~ c + s(t) + s(t, by=c) + s(t, spk, bs=fs, m=1, k=5) + s(t, spk, by=c, bs=fs, m=1, k=5)",
                           "gaussian", "REML")
f5 <- y ~ grp + s(t, bs = "cr") + s(t, spk, bs = "fs", m = 1, k = 5)
out$models$P5 <- ref_model(G(f5), "y ~ grp + s(t) + s(t, spk, bs=fs, m=1, k=5)", "gaussian", "REML")
out$models$P5_gcv <- ref_model(G(f5, "GCV.Cp"), "y ~ grp + s(t) + s(t, spk, bs=fs, m=1, k=5)", "gaussian", "GCV")
fa <- y_ar ~ c + s(t, bs = "cr") + s(t, by = c.ord, bs = "cr") + s(t, spk, bs = "fs", m = 1, k = 5)
shift <- gam(fa, data = d, method = "REML")$gcv.ubre - bam(fa, data = d, method = "REML", discrete = FALSE)$gcv.ubre
out$models$P6 <- ref_model(bam(fa, data = d, rho = 0.6, AR.start = d$start, method = "REML", discrete = FALSE),
                           "y_ar ~ c + s(t) + s(t, by=c) + s(t, spk, bs=fs, m=1, k=5)", "gaussian", "REML",
                           opts = list(rho = 0.6, ar_start = "start"), score_shift = shift)
# P6_gcv: bam's GCV optimum (0.2711227) is above Phonometrica's (0.2710861; the
# same happens with the cubic version): the GCV criterion of this AR(1) model is
# flat in the variance of the random intercept, and bam stops early. The
# reference is therefore bam refitted at Phonometrica's own smoothing
# parameters (log10, below; if the fitter changes, update them and rerun
# this script), where both programs give the same criterion, EDF and SEs;
# `score` keeps bam's own optimum, which Phonometrica's must not exceed.
LOG10_SP_P6_GCV <- c(2.03965802855057, 1.26072470890942, -1.052984174307, -2.35067297459542)
own <- bam(fa, data = d, rho = 0.6, AR.start = d$start, method = "GCV.Cp", discrete = FALSE)$gcv.ubre
at <- bam(fa, data = d, rho = 0.6, AR.start = d$start, method = "GCV.Cp", discrete = FALSE, sp = 10^LOG10_SP_P6_GCV)
# A fit with sp given does not store them, and summary.gam's test of a random
# smooth (reTest) needs them: put them back.
at$sp <- at$full.sp <- setNames(10^LOG10_SP_P6_GCV, names(at$full.sp))
out$models$P6_gcv <- ref_model(at, "y_ar ~ c + s(t) + s(t, by=c) + s(t, spk, bs=fs, m=1, k=5)", "gaussian", "GCV",
                               opts = list(rho = 0.6, ar_start = "start"), score_shift = own - at$gcv.ubre)
fp <- function(resp) as.formula(paste(resp, "~ c + s(t, bs = 'cr') + s(t, spk, bs = 'fs', m = 1, k = 5)"))
out$models$P7 <- ref_model(G(fp("cnt"), family = poisson()), "cnt ~ c + s(t) + s(t, spk, bs=fs, m=1, k=5)", "poisson", "REML")
out$models$P8 <- ref_model(G(fp("bin"), family = binomial()), "bin ~ c + s(t) + s(t, spk, bs=fs, m=1, k=5)", "binomial", "REML")
m9 <- G(y ~ s(t, bs = "cr") + s(t2, spk, bs = "fs", m = 1, k = 5), dd = dn, knots = list(t2 = knots_tp))
stopifnot(nrow(m9$smooth[[2]]$Xu) == 2000)
out$models$P9 <- ref_model(m9, "y ~ s(t) + s(t, spk, bs=fs, m=1, k=5)", "gaussian", "REML", dd = dn, nd0 = ndn)
out$knots_P9 <- list(first = I(knots_tp[1:5]), last = knots_tp[2000], n = length(knots_tp), n_unique = nu)

# Invariance to the time axis (mgcv's REML criterion of P1 with t reversed,
# and rescaled and shifted).
inv <- sapply(c("t_rev", "t_ms"), function(v)
  G(as.formula(sprintf("y ~ s(%s, bs = 'cr') + s(%s, spk, bs = 'fs', m = 1, k = 5)", v, v)))$gcv.ubre)
out$invariance <- list(score_t = out$models$P1$fit$score, score_t_rev = round(inv[[1]], 5), score_t_ms = round(inv[[2]], 5))

out$meta <- list(engine = "mgcv::gam, bam", version = as.character(packageVersion("mgcv")),
                 R_version = R.version$version.string, data = "traj.tsv, pred_traj.tsv, dense.tsv, pred_dense.tsv",
                 generated = format(Sys.time(), "%Y-%m-%d %H:%M:%S %Z"))
write(toJSON(out, pretty = TRUE, auto_unbox = TRUE, digits = NA, null = "null"), "reference_gam_fs_tp.json")
cat("Written: reference_gam_fs_tp.json\n")
for (nm in names(out$models)) {
  mo <- out$models[[nm]]
  cat(sprintf("  %-8s %-6s score=%.5f EDF=%s log10(sp)=%s\n", nm, mo$method, mo$fit$score,
              paste(mo$smooths$edf, collapse = " "), paste(mo$smooths$log10_sp, collapse = " ")))
}
cat("Invariance (REML score): t", out$invariance$score_t, " 1 - t", out$invariance$score_t_rev,
    " 250 t + 40", out$invariance$score_t_ms, "\n")
