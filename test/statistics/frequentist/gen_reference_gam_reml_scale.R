# =====================================================================
# gen_reference_gam_reml_scale.R — REML scale of Gaussian GAMs whose
# smooth is in its penalty null space.
# =====================================================================
# Run:    Rscript gen_reference_gam_reml_scale.R
#         (data: test/data/student_nu_bound/, written by
#          gen_reference_student_nu_bound.R)
#
# Regression test. The REML scale of a Gaussian GAM is
#   sigma^2 = (RSS + beta' S_lambda beta) / (n - M_p),
# and beta' S_lambda beta was computed as a quadratic form. With the
# smooth in its penalty null space (lambda near the cap 1e12) that is
# rounding error times 1e12: -31 and +5.5 where it should be ~1e-5, on
# an RSS of 9.4e5 and 4.4e5, so the residual SE was off by 1.6e-5 (d07)
# and 6e-6 (d22) relative. It is now a sum of squares of the penalty
# square roots (PenaltySet::quad in phon/statistics/regression.cpp).
#
# Reference: these data have a linear mean (y = 1500 + 100 x + t
# errors), so REML takes lambda to its cap, where s(x) is the straight
# line of its null space. In that limit beta' S_lambda beta -> 0, RSS is
# the RSS of lm(y ~ x), and M_p = 2 (intercept and the null space of the
# "cr" penalty), so sigma = summary(lm(y ~ x))$sigma exactly. The smooth
# is centred, so the intercept is the mean of the fitted values, with SE
# sigma / sqrt(n). Nothing comes from Phonometrica.
# =====================================================================

suppressPackageStartupMessages(library(jsonlite))

self_dir <- (function() {
    args <- commandArgs(trailingOnly = FALSE)
    file_arg <- grep("^--file=", args, value = TRUE)
    if (length(file_arg) > 0L) return(normalizePath(dirname(gsub("~+~", " ", sub("^--file=", "", file_arg[1]), fixed = TRUE))))
    getwd()
})()
data_dir <- file.path(self_dir, "..", "..", "data", "student_nu_bound")

models <- list()
# REML puts lambda at its cap on these two (not on d01 or d04, where the t errors
# look like curvature to a Gaussian fit and lambda stays finite).
for (nm in c("d07", "d22")) {
    d <- read.delim(file.path(data_dir, paste0(nm, ".csv")))
    s <- summary(lm(y ~ x, data = d))$sigma
    cat(sprintf("%-4s sigma %.12g  intercept SE %.12g\n", nm, s, s / sqrt(nrow(d))))
    models[[nm]] <- list(file = paste0("student_nu_bound/", nm, ".csv"), formula = "y ~ s(x)",
                         nobs = nrow(d), sigma = s, se_intercept = s / sqrt(nrow(d)))
}

out <- list(description = paste("Gaussian GAM y ~ s(x), REML, linear truth: lambda at its cap, where the REML",
                                "scale equals the residual SE of lm(y ~ x)"),
            r_version = R.version.string, models = models)
writeLines(toJSON(out, auto_unbox = TRUE, digits = NA, pretty = TRUE, null = "null"),
           file.path(self_dir, "reference_gam_reml_scale.json"))
cat("wrote reference_gam_reml_scale.json\n")
