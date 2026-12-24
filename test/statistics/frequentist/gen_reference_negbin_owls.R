# =====================================================================
# gen_reference_negbin_owls.R — Negative-binomial reference on the Owls
# data set (Roulin & Bersier 2007; glmmTMB::Owls), fitted with glmmTMB.
#
# The data are empirical: this script reads test/data/owls.csv and does
# not write it, unlike the generators of the synthetic data sets.
#
# Owls complements the synthetic data of gen_reference_negbin.R with a
# harder case: the standard deviation of the food slope (about 1.06) is
# almost seven times that of the intercept (about 0.16), and the two
# effects are strongly correlated (0.8 to 0.9).
#
# Reference engine. glmmTMB uses the observed information in the Laplace
# approximation, as Phonometrica does (audit A3b-F3). lme4::glmer.nb
# uses the expected information, which is a different objective for the
# negative binomial family with a log link: its log-likelihoods are 0.05
# to 0.17 lower on these models, and its food slope is 5% larger in M3
# and M5. It is therefore not a reference for this family.
#
# Models:
#   M1 — calls ~ food * sex
#   M2 — calls ~ food + sex + (1|nest)
#   M3 — calls ~ food + sex + (1+food|nest)
#   M4 — calls ~ food + sex + arrival + (1|nest)
#   M5 — calls ~ food + sex + arrival + (1+food|nest)
# =====================================================================

source("_helpers.R")
suppressPackageStartupMessages({library(glmmTMB)})

# ── Load data ──────────────────────────────────────────────────────
# The levels are in alphabetical order, so that R's reference level is
# the one Phonometrica chooses by default.
d <- read.delim(resolve_data_path("owls.csv"))
d$food <- factor(d$food, levels = c("Deprived", "Satiated"))
d$sex  <- factor(d$sex,  levels = c("Female",   "Male"))
d$nest <- factor(d$nest)

# ── Fit and serialise ──────────────────────────────────────────────
m1 <- glmmTMB(calls ~ food * sex,
              family = nbinom2, data = d)
m2 <- glmmTMB(calls ~ food + sex + (1|nest),
              family = nbinom2, data = d)
m3 <- glmmTMB(calls ~ food + sex + (1+food|nest),
              family = nbinom2, data = d)
m4 <- glmmTMB(calls ~ food + sex + arrival + (1|nest),
              family = nbinom2, data = d)
m5 <- glmmTMB(calls ~ food + sex + arrival + (1+food|nest),
              family = nbinom2, data = d)

models <- list(
    M1 = build_model_entry(m1, "calls ~ food * sex",
                           "glmmTMB", "negbin"),
    M2 = build_model_entry(m2, "calls ~ food + sex + (1|nest)",
                           "glmmTMB", "negbin"),
    M3 = build_model_entry(m3, "calls ~ food + sex + (1+food|nest)",
                           "glmmTMB", "negbin"),
    M4 = build_model_entry(m4, "calls ~ food + sex + arrival + (1|nest)",
                           "glmmTMB", "negbin"),
    M5 = build_model_entry(m5, "calls ~ food + sex + arrival + (1+food|nest)",
                           "glmmTMB", "negbin")
)

write_reference("negbin", models, "owls.csv",
                resolve_output_path("reference_negbin_owls.json"))
cat("Done.\n")
