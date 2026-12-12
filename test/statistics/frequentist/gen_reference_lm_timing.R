# =====================================================================
# gen_reference_lm_timing.R — a Gaussian linear model with 401
# coefficients and 20000 observations: estimates and time.
# =====================================================================
# Run:    Rscript --vanilla gen_reference_lm_timing.R
#
# Regression test for audit finding A2-F14 (and A2-F6): the covariance
# of the Gaussian fit was an Eigen expression, (XᵀX)⁻¹, evaluated again
# for every coefficient, about n·p³ operations: 113 s for this model
# (n = 20000, p = 401), where R's lm() takes 1.4 s. It is now taken from
# the QR factor that gives the coefficients (a few seconds).
#
# The design is the audit's check_large "p401_gaussian" (a factor of
# 400 levels and a covariate), drawn again here with its own seed. The
# reference is R's lm(): every coefficient and standard error.
#
# test_lm_timing.phon checks the estimates (in run_all.phon);
# timing_guard_lm.phon runs it alone under ctest with a time limit
# (test stats_lm_timing in CMakeLists.txt), since phon scripts have no
# clock.
#
# Writes test/data/lm_timing/wide.csv and reference_lm_timing.json.
# =====================================================================

suppressPackageStartupMessages(library(jsonlite))

self_dir <- (function() {
    args <- commandArgs(trailingOnly = FALSE)
    file_arg <- grep("^--file=", args, value = TRUE)
    if (length(file_arg) > 0L) return(normalizePath(dirname(gsub("~+~", " ", sub("^--file=", "", file_arg[1]), fixed = TRUE))))
    getwd()
})()
data_dir <- file.path(self_dir, "..", "..", "data", "lm_timing")
dir.create(data_dir, showWarnings = FALSE, recursive = TRUE)

set.seed(808)
n <- 20000
f <- sprintf("s%03d", sample(400, n, TRUE)); x <- round(rnorm(n), 4)
u <- rnorm(400, 0, 0.5)
eta <- 0.2 + 0.5 * x + u[as.integer(substr(f, 2, 4))]
d <- data.frame(y = round(50 + 10 * eta + rnorm(n, 0, 8), 3), x = x, f = f, stringsAsFactors = FALSE)
write.table(d, file.path(data_dir, "wide.csv"), sep = "\t", quote = FALSE, row.names = FALSE)
d <- read.delim(file.path(data_dir, "wide.csv"), stringsAsFactors = FALSE)

t_r <- system.time(fr <- lm(y ~ x + f, d))[["elapsed"]]
s <- coef(summary(fr))
nm <- rownames(s)
nm <- sub("^\\(Intercept\\)$", "Intercept", nm)
nm <- sub("^f(s[0-9]{3})$", "f[\\1]", nm)
ref <- list(formula = "y ~ x + f", family = "gaussian", nobs = n, names = nm,
            coef = unname(s[, 1]), se = unname(s[, 2]), sigma = summary(fr)$sigma,
            r2 = summary(fr)$r.squared, loglik = as.numeric(logLik(fr)), r_seconds = t_r)
out <- file.path(self_dir, "reference_lm_timing.json")
writeLines(toJSON(ref, auto_unbox = TRUE, digits = NA, pretty = FALSE), out)
cat("wrote", out, "(p =", length(nm), ", R:", t_r, "s)\n")
