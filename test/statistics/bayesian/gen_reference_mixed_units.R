# =====================================================================
# gen_reference_mixed_units.R — Bayesian Gaussian mixed model with
# random slopes for predictors in seconds and in Hz (brms HMC).
#
# Regression test for audit finding A3a-F1 in its Bayesian form
# (methods-paper audit, 2026-12-11). The mode-finder of Bayesian mixed
# models shares the optimiser of the frequentist fits: the starting value
# of a random-slope SD ignored the scale of its column, and with
# predictors measured in small (seconds) or large (Hz) numbers the
# mode-finder stopped with "L-BFGS optimizer produced non-finite state"
# instead of returning a posterior.
#
# Data: test/data/mixed_units/crossed_seconds_hz.tsv, written here from
# crossed_unit.tsv (itself written by
# ../frequentist/gen_reference_mixed_units.R: 20 speakers x 16 items):
# x1 = 0.02 z1, a centred duration in seconds; x2 = 300 z2, a centred
# frequency in Hz. Run that script first. (The uncentred version,
# crossed_raw.tsv, fails in the same way, but HMC does not converge on it
# in brms, R-hat > 1.05, so it cannot serve as a reference.)
#
# Model: y ~ x1 + x2 + (1 + x1 + x2 | speaker) + (1 + x1 | item), with
# Phonometrica's default priors replicated on the brms side (see
# _helpers.R::phon_default_priors). Since fix batch 16 the default
# priors of the slopes and of the random-slope SDs are scaled by the SD
# of the predictor, so the posterior no longer depends on the units; the
# reference is still the posterior of this model in these units.
#
# Sampling: longer chains than the suite's default (iter 12000, warmup
# 3000, set below unless PHON_BAYES_ITER / PHON_BAYES_WARMUP are given):
# with the default 4000 / 1000 the SD of the item slope (in units of y
# per second) ends with R-hat 1.06 and the reference would be skipped.
#
# Runtime: about ten minutes (Stan models are cached under stan_cache/).
# =====================================================================

if (Sys.getenv("PHON_BAYES_ITER") == "") Sys.setenv(PHON_BAYES_ITER = "12000")
if (Sys.getenv("PHON_BAYES_WARMUP") == "") Sys.setenv(PHON_BAYES_WARMUP = "3000")

source("_helpers.R")

unit_path <- resolve_data_path("mixed_units/crossed_unit.tsv")
if (!file.exists(unit_path)) {
    stop(sprintf("%s not found. Run frequentist/gen_reference_mixed_units.R first.", unit_path))
}
d <- read.delim(unit_path)
d$x1 <- 0.02 * d$x1
d$x2 <- 300 * d$x2
out <- d
out[] <- lapply(out, function(v) if (is.numeric(v)) formatC(v, digits = 17, format = "g") else as.character(v))
write.table(out, resolve_data_path("mixed_units/crossed_seconds_hz.tsv"), sep = "\t", quote = FALSE, row.names = FALSE)
d$speaker <- factor(d$speaker)
d$item <- factor(d$item)

form <- "y ~ x1 + x2 + (1 + x1 + x2 | speaker) + (1 + x1 | item)"
cat("Fitting crossed_seconds_hz...\n")
m <- fit_brms(form, d, "gaussian", "mixed_units_crossed_seconds_hz")

models <- list(crossed_seconds_hz = build_model_entry_brms(m, form, "gaussian"))
write_reference_brms("gaussian", models, "mixed_units/crossed_seconds_hz.tsv",
                     resolve_output_path("reference_mixed_units.json"))
cat("Done.\n")
