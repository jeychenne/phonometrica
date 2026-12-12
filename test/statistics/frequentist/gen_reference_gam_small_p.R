# =====================================================================
# gen_reference_gam_small_p.R — p-values far below 1e-16 for the
# parametric terms of non-Gaussian GAMs, against mgcv 1.9.
# =====================================================================
# Run:    Rscript --vanilla gen_reference_gam_small_p.R
#
# Regression test for the p-values of the parametric coefficients of
# GAMs fitted by P-IRLS (penalized_glm in regression.cpp), which were
# 1 - cdf of a chi-squared variable with one degree of freedom, hence 0
# below about 1e-16 (the weakness of audit finding A2-F13, fixed for
# models without smooths by fix batch 4). They are now computed from the
# upper tail.
#
# Data (test/data/gam_small_p/poisson.tsv): n = 400, a covariate x and a
# smooth of t, y ~ Poisson(exp(2 + 0.4 x + sin(2 pi t))); mgcv::gam(y ~
# x + s(t, bs = "cr", k = 10), poisson, method = "REML"). The p-value of x is near 4e-139;
# mgcv computes it as 2 pnorm(-|z|), accurately.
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
data_dir <- file.path(self_dir, "..", "..", "data", "gam_small_p")
dir.create(data_dir, showWarnings = FALSE, recursive = TRUE)

set.seed(9301)
n <- 400
x <- round(rnorm(n), 3)
t <- round(runif(n), 3)
y <- rpois(n, exp(2 + 0.4 * x + sin(2 * pi * t)))
d <- data.frame(y = y, x = x, t = t)
write.table(d, file.path(data_dir, "poisson.tsv"), sep = "\t", quote = FALSE, row.names = FALSE)

g <- gam(y ~ x + s(t, bs = "cr", k = 10), family = poisson(), data = d, method = "REML")
pt <- summary(g)$p.table
ref <- list(generator = "gen_reference_gam_small_p.R", r_version = R.version.string,
            mgcv_version = as.character(packageVersion("mgcv")),
            file = "gam_small_p/poisson.tsv", formula = "y ~ x + s(t, bs=cr, k=10)", family = "poisson", method = "REML",
            coef = unname(pt[, 1]), se = unname(pt[, 2]), z = unname(pt[, 3]), p = unname(pt[, 4]),
            log10_p = unname(log10(2) + pnorm(-abs(pt[, 3]), log.p = TRUE) / log(10)))
out <- file.path(self_dir, "reference_gam_small_p.json")
writeLines(toJSON(ref, auto_unbox = TRUE, digits = NA, pretty = TRUE), out)
cat("wrote", out, "\n")
print(pt)
