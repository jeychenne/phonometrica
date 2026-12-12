# =====================================================================
# gen_reference_beta_near_bound.R — beta regression with responses very
# close to 0 or 1.
# =====================================================================
# Run:    Rscript --vanilla gen_reference_beta_near_bound.R
#
# Regression test for audit finding A1-F5 (methods-paper audit,
# 2026-12-10; fix batch 5). The beta log-likelihood clamped y to
# [1e-10, 1 − 1e-10], so that responses closer to a bound were replaced by
# 1e-10 or 1 − 1e-10 without a message: five responses at 1e-14 or 1e-30
# gave the fit of the data with 1e-10 in their place (0.44 and 1.8 SE away
# from the maximum-likelihood estimates, 23 and 134 log-likelihood units).
#
# Now the likelihood uses log y and log(1 − y) of the data as given (as
# betareg and glmmTMB do), every y strictly between 0 and 1 is accepted,
# and a warning says how many responses are within 1e-8 of a bound and
# that such values dominate the fit. Reference: direct maximum likelihood
# (nlminb on dbeta, φ on the log scale, several starts). Responses that
# are all farther than 1e-8 from the bounds give no warning, and their fit
# did not change (the case far_1e-6).
#
# Data: the audit's F5_beta_y_clamp reproducer (set.seed(55), n = 300,
# y ~ x), five responses replaced.
# Writes test/data/beta_near_bound/*.csv and reference_beta_near_bound.json.
# =====================================================================

suppressPackageStartupMessages({ library(jsonlite); library(numDeriv) })

self_dir <- (function() {
    args <- commandArgs(trailingOnly = FALSE)
    file_arg <- grep("^--file=", args, value = TRUE)
    if (length(file_arg) > 0L) return(normalizePath(dirname(gsub("~+~", " ", sub("^--file=", "", file_arg[1]), fixed = TRUE))))
    getwd()
})()
data_dir <- file.path(self_dir, "..", "..", "data", "beta_near_bound")
dir.create(data_dir, showWarnings = FALSE, recursive = TRUE)

write_csv17 <- function(d, name) {
    d[] <- lapply(d, function(v) if (is.numeric(v)) trimws(formatC(v, digits = 17, format = "g")) else v)
    write.table(d, file.path(data_dir, name), sep = "\t", quote = FALSE, row.names = FALSE)
    read.delim(file.path(data_dir, name), stringsAsFactors = FALSE)
}

set.seed(55); n <- 300; x <- round(rnorm(n), 4); mu <- plogis(-1 + 0.5 * x); y0 <- rbeta(n, mu * 3, (1 - mu) * 3)
cases <- list(`tiny_1e-14` = list(rows = 1:5, value = 1e-14, warn = TRUE),
              `tiny_1e-30` = list(rows = 1:5, value = 1e-30, warn = TRUE),
              `near_one_1e-12` = list(rows = 6:10, value = 1 - 1e-12, warn = TRUE),
              `far_1e-6` = list(rows = 1:5, value = 1e-6, warn = FALSE))
ref <- list()
for (nm in names(cases)) {
    k <- cases[[nm]]
    y <- y0; y[k$rows] <- k$value
    d <- write_csv17(data.frame(y = y, x = x), paste0(nm, ".csv"))
    nll <- function(q) { m <- plogis(q[1] + q[2] * d$x); -sum(dbeta(d$y, m * exp(q[3]), (1 - m) * exp(q[3]), log = TRUE)) }
    best <- NULL
    for (st in list(c(-1, 0.5, 1), c(0, 0, 0), c(-2, 1, 2))) {
        o <- nlminb(st, nll, control = list(rel.tol = 1e-15, iter.max = 1000, eval.max = 2000))
        if (is.null(best) || o$objective < best$objective) best <- o
    }
    se <- sqrt(diag(solve(hessian(nll, best$par))))
    ref[[nm]] <- list(data = paste0("beta_near_bound/", nm, ".csv"), formula = "y ~ x",
                      n_near = sum(d$y < 1e-8 | d$y > 1 - 1e-8), warn = k$warn,
                      coef = I(best$par[1:2]), se = I(se[1:2]), phi = exp(best$par[3]), loglik = -best$objective)
}
out <- file.path(self_dir, "reference_beta_near_bound.json")
writeLines(toJSON(ref, auto_unbox = TRUE, digits = NA, pretty = TRUE), out)
cat("wrote", out, "\n")
