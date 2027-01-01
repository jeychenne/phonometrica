# =====================================================================
# gen_reference_highdim.R — Bayesian reference (brms HMC) for mixed
# models with MORE THAN SIX hyperparameters.
#
# Why a dedicated suite:
#   Phonometrica integrates over the d hyperparameters of a mixed model
#   on a central composite design (CCD). Up to d = 6 the design is a
#   full factorial (2^d corners); beyond that it switches to a
#   fractional factorial (see build_ccd_points in
#   phon/statistics/mixed_model.cpp). None of the per-family suites
#   reaches d = 7, so that branch was untested — and was wrong until
#   December 2026: the corners were simply dropped while the weights
#   still assumed them, which made every hyperparameter posterior SD
#   about 0.71 (= sqrt(1/2)) of its correct value.
#
# Dataset: highdim_synthetic.csv, generated below (fixed seed) if it
#   does not exist. 40 speakers x 20 words x 3 vowels = 2400 rows, with
#   two responses that share the design but have independent effects:
#     f1     Gaussian, Hz scale
#     count  Poisson, log link
#   Both have correlated by-speaker random intercepts and vowel slopes
#   and a by-word random intercept. The grouping factors are large
#   enough for every variance component to be well identified, so the
#   comparison with HMC is not blurred by boundary effects.
#
# Three models:
#   G7 — f1 ~ vowel + (1 + vowel | speaker)                  Gaussian, d = 7
#   G8 — f1 ~ vowel + (1 + vowel | speaker) + (1 | word)     Gaussian, d = 8
#   P7 — count ~ vowel + (1 + vowel | speaker) + (1 | word)  Poisson,  d = 7
#
#   d counts 6 Cholesky parameters for the 3x3 speaker covariance, 1 per
#   random intercept, and 1 for the Gaussian residual SD. G7 and P7 use
#   a fractional factorial of 16 corners, G8 one of 32 corners and a
#   design radius above 3. G7/G8 exercise the Gaussian integrator, P7
#   the PIRLS one.
#
# Runtime: about 10 minutes on a 4-core machine.
# =====================================================================

source("_helpers.R")

data_path <- resolve_data_path("highdim_synthetic.csv")

if (!file.exists(data_path)) {
    suppressPackageStartupMessages(library(MASS))
    set.seed(20261206)
    n_spk <- 40
    n_word <- 20
    vowels <- c("a", "i", "u")
    # Correlation of (intercept, vowel i, vowel u) by-speaker effects.
    R <- matrix(c( 1.0, 0.3, -0.4,
                   0.3, 1.0,  0.5,
                  -0.4, 0.5,  1.0), 3, 3)

    # Gaussian response (Hz).
    sds <- c(45, 25, 30)
    b <- mvrnorm(n_spk, c(0, 0, 0), diag(sds) %*% R %*% diag(sds))
    w <- rnorm(n_word, 0, 20)
    dat <- expand.grid(speaker = sprintf("spk%02d", 1:n_spk),
                       word    = sprintf("w%02d", 1:n_word),
                       vowel   = vowels, stringsAsFactors = FALSE)
    si <- as.integer(factor(dat$speaker))
    wi <- as.integer(factor(dat$word))
    beta <- c(720, -410, -360)
    dat$f1 <- beta[1] + b[si, 1] + w[wi] +
        (dat$vowel == "i") * (beta[2] + b[si, 2]) +
        (dat$vowel == "u") * (beta[3] + b[si, 3]) +
        rnorm(nrow(dat), 0, 35)
    dat$f1 <- round(dat$f1, 1)
    dat <- dat[sample(nrow(dat)), ]

    # Poisson response (log link), independent random effects.
    si <- as.integer(factor(dat$speaker))
    wi <- as.integer(factor(dat$word))
    sds_c <- c(0.50, 0.30, 0.35)
    bc <- mvrnorm(n_spk, c(0, 0, 0), diag(sds_c) %*% R %*% diag(sds_c))
    wc <- rnorm(n_word, 0, 0.25)
    beta_c <- c(1.2, 0.4, -0.3)
    eta <- beta_c[1] + bc[si, 1] + wc[wi] +
        (dat$vowel == "i") * (beta_c[2] + bc[si, 2]) +
        (dat$vowel == "u") * (beta_c[3] + bc[si, 3])
    dat$count <- rpois(nrow(dat), exp(eta))

    write.table(dat, data_path, sep = "\t", quote = FALSE, row.names = FALSE)
    cat(sprintf("Wrote %s (%d rows)\n", data_path, nrow(dat)))
}

d <- read.delim(data_path)   # tab-separated, matching suite convention
d$vowel   <- factor(d$vowel, levels = c("a", "i", "u"))
d$speaker <- factor(d$speaker)
d$word    <- factor(d$word)

f_g7 <- "f1 ~ vowel + (1 + vowel | speaker)"
f_g8 <- "f1 ~ vowel + (1 + vowel | speaker) + (1 | word)"
f_p7 <- "count ~ vowel + (1 + vowel | speaker) + (1 | word)"

# ── Fit and serialise ─────────────────────────────────────────────────
cat("Fitting G7 (Gaussian, d = 7)...\n")
g7 <- fit_brms(f_g7, d, "gaussian", "highdim_G7")

cat("Fitting G8 (Gaussian, d = 8)...\n")
g8 <- fit_brms(f_g8, d, "gaussian", "highdim_G8")

cat("Fitting P7 (Poisson, d = 7)...\n")
p7 <- fit_brms(f_p7, d, "poisson", "highdim_P7")

models <- list(
    G7 = build_model_entry_brms(g7, f_g7, "gaussian"),
    G8 = build_model_entry_brms(g8, f_g8, "gaussian"),
    P7 = build_model_entry_brms(p7, f_p7, "poisson")
)

# The `family` header is informational; each model entry carries its own.
write_reference_brms(
    "gaussian+poisson", models, "highdim_synthetic.csv",
    resolve_output_path("reference_highdim.json")
)
cat("Done.\n")
