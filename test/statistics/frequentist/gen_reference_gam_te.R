# =====================================================================
# gen_reference_gam_te.R — generates reference_gam_te.json for
# test_gam_te.phon: tensor product smooths te() of cubic regression
# spline margins, and tensor product interactions ti(), against mgcv's
# te(..., bs = "cr") and ti(..., bs = "cr").
#
# Datasets: test/data/gam_test.csv (in the repo), and
# test/data/gam_te3.csv, written here (a smooth function of three
# covariates, for a three-margin te()).
#
# Two parts:
#   * models: fit comparisons as in gen_reference_gam.R (same JSON
#     layout, checked by check_gam). A te() term has one smoothing
#     parameter per margin, so log10_sp has more entries than smooths.
#   * predict: predict.gam(type = "link", se.fit = TRUE) at
#     test/data/gam_te_newdata.csv (written here), with mgcv refitted at
#     Phonometrica's own λ (LOG10_SP below, copied from
#     model.smooth_log_lambda), as gen_reference_gam_predict.R does, so
#     the comparison isolates predict() from the λ search. If the fitter
#     changes, update LOG10_SP and rerun this script.
#
# Run from: test/statistics/frequentist/
# =====================================================================

library(mgcv)
library(jsonlite)

d <- read.csv(file.path("..", "..", "data", "gam_test.csv"), sep="\t",
              stringsAsFactors = FALSE)
d$vowel <- factor(d$vowel)
d$speaker <- factor(d$speaker)
cat("Loaded gam_test.csv: n =", nrow(d), "\n")

# Three-covariate data: y = f(x1, x2, x3) + noise, with an interaction.
set.seed(20261204)
n3 <- 500
t3 <- data.frame(x1 = round(runif(n3), 4), x2 = round(runif(n3), 4), x3 = round(runif(n3), 4))
t3$y <- round(sin(2 * pi * t3$x1) * t3$x2 + exp(-((t3$x3 - 0.5)^2) / 0.1) * t3$x1 + rnorm(n3, sd = 0.2), 5)
write.table(t3, file.path("..", "..", "data", "gam_te3.csv"), sep = "\t",
            quote = FALSE, row.names = FALSE)

# As in gen_reference_gam.R.
smooth_block <- function(m, s) {
  has_F <- "F" %in% colnames(s$s.table)
  list(
    names    = I(rownames(s$s.table)),
    edf      = I(round(as.numeric(s$edf), 4)),
    F        = I(if (has_F) round(as.numeric(s$s.table[,"F"]), 4)
               else       round(as.numeric(s$s.table[,"Chi.sq"]), 4)),
    p        = I(signif(as.numeric(s$s.table[,"p-value"]), 6)),
    log10_sp = I(round(as.numeric(log10(m$sp)), 4))
  )
}

# As in gen_reference_gam.R (AIC left out of REML references, see there).
ref_model <- function(r_formula, formula, family = gaussian(), data = d, method = "GCV.Cp") {
  m <- gam(r_formula, data = data, family = family, method = method)
  s <- summary(m)
  fit <- list(nobs = nrow(data), loglik = round(as.numeric(logLik(m)), 4))
  if (method != "REML" && is.null(family$getTheta)) fit$aic <- round(AIC(m), 4)
  if (family$family == "gaussian") {
    fit$r2_adj <- round(s$r.sq, 4)
    fit$scale  <- round(sqrt(m$sig2), 6)
  }
  fam <- m$family$family
  if (grepl("^Beta regression", fam)) fit$phi <- round(m$family$getTheta(TRUE), 5)
  list(formula = formula, method = method, fit = fit,
       fixef   = list(names    = I(rownames(s$p.table)),
                      estimate = I(round(as.numeric(s$p.table[, "Estimate"]), 5)),
                      se       = I(round(as.numeric(s$p.table[, "Std. Error"]), 5))),
       smooths = smooth_block(m, s))
}

out <- list(models = list())

# T1: Gaussian, te() with mgcv's default k = 5 per margin, GCV.
out$models$T1 <- ref_model(y_gauss ~ te(duration, age, bs="cr", k=5),
                           "y_gauss ~ te(duration, age)")
# T2: unequal margins, parametric term, REML.
out$models$T2 <- ref_model(y_gauss ~ vowel + te(duration, age, bs="cr", k=c(6, 4)),
                           "y_gauss ~ vowel + te(duration, age, k=c(6, 4))", method = "REML")
# T3: by-factor te(): one tensor smooth (two λ) per vowel.
out$models$T3 <- ref_model(y_gauss ~ vowel + te(duration, age, by=vowel, bs="cr", k=4),
                           "y_gauss ~ vowel + te(duration, age, by=vowel, k=4)")
# T4: te() alongside random intercepts, REML.
out$models$T4 <- ref_model(y_gauss ~ te(duration, age, bs="cr", k=5) + s(speaker, bs="re"),
                           "y_gauss ~ te(duration, age) + s(speaker, bs=re)", method = "REML")
# T5: Poisson, UBRE.
out$models$T5 <- ref_model(y_count ~ te(duration, age, bs="cr", k=5),
                           "y_count ~ te(duration, age)", poisson())
# T6: binomial, REML.
out$models$T6 <- ref_model(y_bin ~ te(duration, age, bs="cr", k=5),
                           "y_bin ~ te(duration, age)", binomial(), method = "REML")
# T7: beta (extended family: REML, φ estimated jointly with λ).
e <- read.csv(file.path("..", "..", "data", "gam_ext.csv"), sep="\t",
              stringsAsFactors = FALSE)
out$models$T7 <- ref_model(y_beta ~ te(duration, age, bs="cr", k=5),
                           "y_beta ~ te(duration, age)", betar(), data = e, method = "REML")
# T8: three margins, GCV.
out$models$T8 <- ref_model(y ~ te(x1, x2, x3, bs="cr", k=4),
                           "y ~ te(x1, x2, x3, k=4)", data = t3)

# ti(): main effects as s() terms, the interaction alone as ti().
# I1: GCV. I2: REML.
out$models$I1 <- ref_model(y_gauss ~ s(duration, bs="cr", k=8) + s(age, bs="cr", k=8) + ti(duration, age, bs="cr", k=5),
                           "y_gauss ~ s(duration, k=8) + s(age, k=8) + ti(duration, age)")
out$models$I2 <- ref_model(y_gauss ~ s(duration, bs="cr", k=8) + s(age, bs="cr", k=8) + ti(duration, age, bs="cr", k=5),
                           "y_gauss ~ s(duration, k=8) + s(age, k=8) + ti(duration, age)", method = "REML")
# I3: Poisson, unequal margins, UBRE.
out$models$I3 <- ref_model(y_count ~ s(duration, bs="cr", k=8) + s(age, bs="cr", k=8) + ti(duration, age, bs="cr", k=c(5, 4)),
                           "y_count ~ s(duration, k=8) + s(age, k=8) + ti(duration, age, k=c(5, 4))", poisson())
# I4: full functional ANOVA decomposition of a three-covariate surface:
# main effects, the three two-way interactions and the three-way one,
# twelve smoothing parameters, REML.
out$models$I4 <- ref_model(y ~ s(x1, bs="cr") + s(x2, bs="cr") + s(x3, bs="cr") + ti(x1, x2, bs="cr", k=5) +
                             ti(x1, x3, bs="cr", k=5) + ti(x2, x3, bs="cr", k=5) + ti(x1, x2, x3, bs="cr", k=4),
                           "y ~ s(x1) + s(x2) + s(x3) + ti(x1, x2) + ti(x1, x3) + ti(x2, x3) + ti(x1, x2, x3, k=4)",
                           data = t3, method = "REML")
# I5: by-factor ti() alongside by-factor main effects, REML.
out$models$I5 <- ref_model(y_gauss ~ vowel + s(duration, by=vowel, bs="cr", k=6) + s(age, bs="cr", k=6) +
                             ti(duration, age, by=vowel, bs="cr", k=4),
                           "y_gauss ~ vowel + s(duration, by=vowel, k=6) + s(age, k=6) + ti(duration, age, by=vowel, k=4)",
                           method = "REML")
# Its smoothing parameters are not compared: the REML criterion is nearly
# flat in several of them and mgcv's Newton search stops early (four of
# its λ at 3.3–6.3 where Phonometrica's reach 12, and one at 3.63 against
# 3.93 with the same EDF). Evaluated by both programs, which agree on the
# criterion to 1e-9, Phonometrica's point is lower by 1.2e-3. The fit,
# EDFs and tests are compared.
out$models$I5$smooths$log10_sp <- NULL

# ── predict() ────────────────────────────────────────────────────────
#
# New data: a duration × age grid crossing every vowel, including points
# outside the observed ranges (duration [40.71, 299.44], age outside
# [min, max]), where both programs extrapolate each cr margin linearly.
nd <- expand.grid(duration = c(20, 75, 170, 299.44, 330),
                  age = c(15, 30, 55, 80, 95),
                  vowel = c("a", "i", "u"),
                  speaker = c("S00", "S99"),
                  stringsAsFactors = FALSE)
nd <- nd[, c("speaker", "vowel", "duration", "age")]
write.table(nd, file.path("..", "..", "data", "gam_te_newdata.csv"), sep = "\t",
            quote = FALSE, row.names = FALSE)

# Phonometrica's log10(λ), in model.smooth_log_lambda order (per margin,
# per by-level).
LOG10_SP <- list(
  P1 = c(1.86197561379732, 0.423420111876698),
  P2 = c(0.927577470927908, 0.756381703229365, -0.114051271298949, 0.566792465066736,
         2.29353093388046, 0.574360050126005),
  P3 = c(1.52508363192643, 1.30931514977522, 0.960097569152287),
  P4 = c(4.07446054921113, 2.15135573788039, 1.18148996273465, 1.33116759237121)
)

ref_predict <- function(tag, r_formula, formula, family = gaussian()) {
  m <- gam(r_formula, data = d, family = family, sp = 10^LOG10_SP[[tag]])
  p <- suppressWarnings(predict(m, nd, type = "link", se.fit = TRUE))
  list(formula = formula, family = family$family,
       log10_sp = I(LOG10_SP[[tag]]),
       fit = I(as.numeric(p$fit)), se = I(as.numeric(p$se.fit)))
}

out$predict <- list()
out$predict$P1 <- ref_predict("P1", y_gauss ~ te(duration, age, bs="cr", k=5),
                              "y_gauss ~ te(duration, age)")
# A Poisson response: the Gaussian by-factor fits put level u's duration
# margin at λ ≈ 1e12, a straight line in duration, where predictions are
# very sensitive to λ itself.
out$predict$P2 <- ref_predict("P2", y_count ~ vowel + te(duration, age, by=vowel, bs="cr", k=4),
                              "y_count ~ vowel + te(duration, age, by=vowel, k=4)", poisson())
out$predict$P3 <- ref_predict("P3", y_count ~ te(duration, age, bs="cr", k=5) + s(speaker, bs="re"),
                              "y_count ~ te(duration, age) + s(speaker, bs=re)", poisson())
# ti(): each margin is centred with its own constraint before the product.
out$predict$P4 <- ref_predict("P4", y_gauss ~ s(duration, bs="cr", k=8) + s(age, bs="cr", k=8) + ti(duration, age, bs="cr", k=5),
                              "y_gauss ~ s(duration, k=8) + s(age, k=8) + ti(duration, age)")

out$meta <- list(engine="mgcv", version=as.character(packageVersion("mgcv")),
                 R_version=R.version$version.string, dataset="gam_test.csv, gam_te3.csv",
                 generated=format(Sys.time(),"%Y-%m-%d %H:%M:%S %Z"))
write(toJSON(out, pretty=TRUE, auto_unbox=TRUE, digits=NA), "reference_gam_te.json")
cat("Written: reference_gam_te.json\n\n")
for (nm in names(out$models)) {
  mo <- out$models[[nm]]
  cat(sprintf("  %-3s %-6s loglik=%.4f  EDF=%s  log10(sp)=%s\n", nm, mo$method, mo$fit$loglik,
              paste(sprintf("%.3f", mo$smooths$edf), collapse=","),
              paste(sprintf("%.3f", mo$smooths$log10_sp), collapse=",")))
}
