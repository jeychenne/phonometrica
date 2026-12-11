# =====================================================================
# gen_reference_student_gam_nu_bound.R — Student-t GAMs y ~ s(x) (REML)
# with nu inside and on the bounds of the model, against mgcv.
# =====================================================================
# Run:    Rscript gen_reference_student_gam_nu_bound.R
#         (data: test/data/student_nu_bound/, written by
#          gen_reference_student_nu_bound.R)
#
# Regression test. GAMs searched log nu without bounds and never said
# when nu ended on one: the fit reported nu = 2 or 1000 as an estimate,
# with well_identified = true and no warning, unlike the mixed-model
# engine since audit A1-F1. log nu is now kept in [log 2, log 1000], an
# estimate on a bound is checked one-sidedly (not converged if the
# criterion still falls inwards), and flagged (well_identified = false,
# warning naming the bound).
#
# Also (d08, d18): the REML search ended on the plateau of the criterion
# towards lambda -> infinity (log10 lambda = 12) although it is 0.4 lower
# at log10 lambda ~ 0.7, because the first sweep over lambda was made at
# the starting nu = 5 and the coordinate search moves lambda by at most
# 3.5 decades. The sweep is now repeated at the estimated nu. The test
# checks that the REML criterion is never above mgcv's (m$gcv.ubre, on
# the same scale: -log of the Laplace-approximate restricted likelihood).
#
# Reference: mgcv's scaled t family, gam(y ~ s(x, bs = "cr"),
# family = scat(min.df = 2), method = "REML"), the same model with
# nu = 2 + exp(theta) (no upper bound). Where mgcv's nu exceeds 1000 the
# estimate of the bounded model is nu = 1000 (upper); where it is 2 to
# 1e-3, nu = 2 (lower). Interior estimates (d07, d08, d18) are
# referenced too.
# Nothing comes from Phonometrica.
# =====================================================================

suppressPackageStartupMessages({
    library(jsonlite)
    library(mgcv)
})

self_dir <- (function() {
    args <- commandArgs(trailingOnly = FALSE)
    file_arg <- grep("^--file=", args, value = TRUE)
    if (length(file_arg) > 0L) return(normalizePath(dirname(gsub("~+~", " ", sub("^--file=", "", file_arg[1]), fixed = TRUE))))
    getwd()
})()
data_dir <- file.path(self_dir, "..", "..", "data", "student_nu_bound")

models <- list()
for (nm in c("d07", "d08", "d18", "d22", "heavy")) {
    d <- read.delim(file.path(data_dir, paste0(nm, ".csv")))
    m <- gam(y ~ s(x, bs = "cr"), data = d, family = scat(min.df = 2), method = "REML")
    th <- m$family$getTheta(TRUE)
    bound <- if (th[1] > 1000) "upper" else if (th[1] - 2 < 1e-3) "lower" else "interior"
    cat(sprintf("%-6s mgcv nu %.6g (%s), sigma %.6g, logLik %.6f, REML %.6f, log10 lambda %.3f\n",
                nm, th[1], bound, th[2], logLik(m), m$gcv.ubre, log10(m$sp)))
    models[[nm]] <- list(file = paste0("student_nu_bound/", nm, ".csv"), formula = "y ~ s(x)",
                         nu_mgcv = unname(th[1]), sigma_mgcv = unname(th[2]), reml_mgcv = unname(m$gcv.ubre),
                         bound = bound)
}

out <- list(description = paste("Student t GAM y ~ s(x), REML: nu inside or on the bounds [2, 1000],",
                                "from mgcv scat(min.df = 2)"),
            r_version = R.version.string, mgcv_version = as.character(packageVersion("mgcv")), models = models)
writeLines(toJSON(out, auto_unbox = TRUE, digits = NA, pretty = TRUE, null = "null"),
           file.path(self_dir, "reference_student_gam_nu_bound.json"))
cat("wrote reference_student_gam_nu_bound.json\n")
