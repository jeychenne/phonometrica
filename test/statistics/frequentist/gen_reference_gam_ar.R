# =====================================================================
# gen_reference_gam_ar.R — generates test/data/gam_ar.csv and
# reference_gam_ar.json for test_gam_ar.phon (GAMs with AR(1) residuals).
# Run from: test/statistics/frequentist/
#
# Data: formant-like trajectories. 6 speakers × 2 vowels × 5 repetitions
# = 60 series of 21 points each (n = 1260), sampled at normalized times
# 0, 0.05, …, 1. Each series is a vowel-specific curve, plus a speaker
# offset, plus AR(1) noise (ρ = 0.6) that restarts at every series.
# Columns: series (id), speaker, vowel, time, y, start (TRUE at the first
# point of each series, mgcv's AR.start). Rows are in series/time order,
# as mgcv requires.
#
# The reference is mgcv::bam(..., rho, AR.start, discrete = FALSE), the
# usual way of fitting AR(1) GAMs in R (Wieling 2018; Sóskuthy 2021).
# Phonometrica applies the same transform (each later row of y and X
# becomes (z_t − ρ z_{t−1}) / √(1 − ρ²) within a series) and the same
# log-determinant correction of the log-likelihood and REML score.
# =====================================================================

library(mgcv)
library(jsonlite)

set.seed(20261201)
rho_true <- 0.6
speakers <- sprintf("S%02d", 1:6)
vowels <- c("a", "i")
times <- seq(0, 1, by = 0.05)
spk_off <- setNames(rnorm(length(speakers), 0, 25), speakers)

rows <- list()
for (s in speakers) for (v in vowels) for (r in 1:5) {
  nt <- length(times)
  e <- numeric(nt)
  e[1] <- rnorm(1, 0, 20)
  for (t in 2:nt) e[t] <- rho_true * e[t - 1] + rnorm(1, 0, 20 * sqrt(1 - rho_true^2))
  f <- if (v == "a") 700 + 120 * sin(pi * times) else 350 - 60 * sin(1.5 * pi * times) + 40 * times
  rows[[length(rows) + 1]] <- data.frame(
    series = sprintf("%s_%s_%d", s, v, r), speaker = s, vowel = v,
    time = times, y = round(f + spk_off[[s]] + e, 3),
    start = c(TRUE, rep(FALSE, nt - 1)))
}
d <- do.call(rbind, rows)
write.table(d, file.path("..", "..", "data", "gam_ar.csv"), sep = "\t",
            quote = FALSE, row.names = FALSE)
# Fit on the file as Phonometrica reads it: mgcv's smooth test (F) for a
# smooth with EDF < 2 changes at the 3rd decimal when `time` moves by 1e-16,
# the difference between seq() and the printed values.
d <- read.delim(file.path("..", "..", "data", "gam_ar.csv"))
d$vowel <- factor(d$vowel)
d$speaker <- factor(d$speaker)
cat("Written gam_ar.csv: n =", nrow(d), "series =", sum(d$start), "\n")

# bam's REML score (m$gcv.ubre) is gam's minus a constant per penalty
# (0.6197 for each s(time, bs="cr", k=10) here): bam's reparameterization of
# the penalties drops a log-determinant that depends on neither y nor λ, nor
# therefore on ρ. Phonometrica's score is gam's, so REML scores are stored
# on gam's scale: bam's score plus the gam − bam difference at ρ = 0.
bam_reml_shift <- function(f)
  gam(f, data = d, method = "REML")$gcv.ubre - bam(f, data = d, method = "REML", discrete = FALSE)$gcv.ubre

smooth_block <- function(m, s) {
  list(
    names    = I(rownames(s$s.table)),
    edf      = I(round(as.numeric(s$edf), 5)),
    F        = I(round(as.numeric(s$s.table[, "F"]), 5)),
    p        = I(signif(as.numeric(s$s.table[, "p-value"]), 6)),
    log10_sp = I(round(as.numeric(log10(m$sp)), 4))
  )
}

# ar = TRUE: AR.start from the `start` column; FALSE: one series (data order).
ref_model <- function(r_formula, formula, rho, method, ar = TRUE) {
  m <- if (ar) bam(r_formula, data = d, rho = rho, AR.start = d$start,
                   method = method, discrete = FALSE)
       else bam(r_formula, data = d, rho = rho, method = method, discrete = FALSE)
  s <- summary(m)
  fit <- list(nobs = nrow(d), loglik = round(as.numeric(logLik(m)), 5),
              scale = round(sqrt(m$sig2), 6))
  if (method == "REML") fit$score <- round(as.numeric(m$gcv.ubre + bam_reml_shift(r_formula)), 5)
  else fit$aic <- round(AIC(m), 4)
  # Normalized residuals (mgcv's std.rsd, computed by AR.resid): first five
  # and the lag-1 autocorrelation, which should be near 0.
  fit$std_rsd_head <- I(round(m$std.rsd[1:5], 6))
  fit$std_rsd_acf1 <- round(acf(m$std.rsd, plot = FALSE)$acf[2], 6)
  list(formula = formula, method = method, rho = rho, ar_start = ar, fit = fit,
       fixef   = list(names    = I(rownames(s$p.table)),
                      estimate = I(round(as.numeric(s$p.table[, "Estimate"]), 6)),
                      se       = I(round(as.numeric(s$p.table[, "Std. Error"]), 6))),
       smooths = smooth_block(m, s))
}

out <- list(models = list())
# GCV (mgcv's "GCV.Cp", Phonometrica's default).
out$models$A1 <- ref_model(y ~ s(time, bs = "cr", k = 10),
                           "y ~ s(time, bs=cr, k=10)", 0.6, "GCV.Cp")
out$models$A2 <- ref_model(y ~ vowel + s(time, by = vowel, bs = "cr", k = 10),
                           "y ~ vowel + s(time, by=vowel, bs=cr, k=10)", 0.6, "GCV.Cp")
# REML.
out$models$A3 <- ref_model(y ~ s(time, bs = "cr", k = 10),
                           "y ~ s(time, bs=cr, k=10)", 0.6, "REML")
out$models$A4 <- ref_model(y ~ vowel + s(time, by = vowel, bs = "cr", k = 10) + s(speaker, bs = "re"),
                           "y ~ vowel + s(time, by=vowel, bs=cr, k=10) + s(speaker, bs=re)", 0.6, "REML")
# Negative ρ, REML.
out$models$A5 <- ref_model(y ~ vowel + s(time, by = vowel, bs = "cr", k = 10),
                           "y ~ vowel + s(time, by=vowel, bs=cr, k=10)", -0.2, "REML")
# No AR.start: the whole data set is one series, in data order.
out$models$A6 <- ref_model(y ~ vowel + s(time, by = vowel, bs = "cr", k = 10),
                           "y ~ vowel + s(time, by=vowel, bs=cr, k=10)", 0.4, "GCV.Cp", ar = FALSE)

# Profile estimate of ρ: the value minimising bam's REML score (which
# includes the log-determinant of the AR transform). mgcv does not estimate
# ρ itself; this is what Phonometrica's {"rho": "auto"} computes.
f4 <- y ~ vowel + s(time, by = vowel, bs = "cr", k = 10) + s(speaker, bs = "re")
prof <- optimize(function(r) bam(f4, data = d, rho = r, AR.start = d$start,
                                 method = "REML", discrete = FALSE)$gcv.ubre,
                 c(-0.5, 0.95), tol = 1e-6)
out$rho_profile <- list(formula = out$models$A4$formula, method = "REML",
                        rho_hat = round(prof$minimum, 5),
                        score = round(prof$objective + bam_reml_shift(f4), 5))

out$meta <- list(engine = "mgcv::bam", version = as.character(packageVersion("mgcv")),
                 R_version = R.version$version.string, dataset = "gam_ar.csv",
                 generated = format(Sys.time(), "%Y-%m-%d %H:%M:%S %Z"))
write(toJSON(out, pretty = TRUE, auto_unbox = TRUE, digits = NA), "reference_gam_ar.json")
cat("Written: reference_gam_ar.json\n\n")
for (nm in names(out$models)) {
  mo <- out$models[[nm]]
  cat(sprintf("  %-3s %-6s rho=%5.2f loglik=%.4f EDF[1]=%.3f log10(sp)[1]=%.3f\n",
              nm, mo$method, mo$rho, mo$fit$loglik, mo$smooths$edf[1], mo$smooths$log10_sp[1]))
}
cat(sprintf("  rho profile: rho_hat = %.5f, REML = %.5f\n", prof$minimum, prof$objective))
