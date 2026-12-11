# =====================================================================
# gen_reference_student_nu_bound.R — Student-t fits near and on the
# bounds of nu, against direct maximum likelihood.
# =====================================================================
# Run:    Rscript gen_reference_student_nu_bound.R
#
# Regression test for audit finding A1-F1 (methods-paper audit,
# 2026-12-10). The engine optimises log nu and evaluates the family at
# clamp(nu, NU_MIN = 2, NU_MAX = 1000), so the objective is flat in
# log nu outside [log 2, log 1000]. Before the optimisers were given
# the bounds, an iterate that stepped below log 2 saw a zero gradient,
# and the fit was reported as converged at nu = 2 with the likelihood
# still rising inside the interval (datasets 4, 7, 8 below; in Bayesian
# fits also dataset 10, see ../bayesian/test_student_nu_bound.phon).
#
# Data: the simulation of the audit's reproducer
# (audit/repro/A1/F1_student_nu_stall_r.R): 30 datasets
# y = 1500 + 100 x + 30 t_nu, n = 400, nu = 3, 4, 6 (ten each),
# set.seed(1001). Eight of them are kept: the three frequentist
# failures (4, 7, 8), the Bayesian one (10), the dataset whose ML nu is
# closest to 2 (3, nu = 2.42), two healthy ones (1, 18) and the
# Gaussian-like one (22) whose likelihood increases up to nu = infinity.
# A ninth dataset ("heavy") has t_1.2 errors, so that the maximum of the
# likelihood over [2, 1000] lies on the lower bound.
#
# Reference: direct maximum likelihood with R's dt(). At fixed nu the
# log-likelihood is maximised over (beta, log sigma) with nlminb; the
# profile is then maximised over log nu, unconstrained in [0.3, 1e5],
# and the estimate is projected onto [2, 1000] (the profile is unimodal
# in every dataset here; the script checks that the projected point is
# the best of a grid over [2, 1000]). Nothing comes from Phonometrica.
#
# Writes test/data/student_nu_bound/<name>.csv and
# reference_student_nu_bound.json.
# =====================================================================

suppressPackageStartupMessages(library(jsonlite))

self_dir <- (function() {
    args <- commandArgs(trailingOnly = FALSE)
    file_arg <- grep("^--file=", args, value = TRUE)
    if (length(file_arg) > 0L) return(normalizePath(dirname(gsub("~+~", " ", sub("^--file=", "", file_arg[1]), fixed = TRUE))))
    getwd()
})()
data_dir <- file.path(self_dir, "..", "..", "data", "student_nu_bound")
dir.create(data_dir, showWarnings = FALSE, recursive = TRUE)

NU_MIN <- 2
NU_MAX <- 1000

# ── Data ─────────────────────────────────────────────────────────────
nus <- rep(c(3, 4, 6), each = 10)
set.seed(1001)
sims <- lapply(seq_along(nus), function(k) {
    x <- round(rnorm(400), 4)
    data.frame(y = round(1500 + 100 * x + 30 * rt(400, nus[k]), 3), x = x)
})
keep <- c(1, 3, 4, 7, 8, 10, 18, 22)
datasets <- setNames(sims[keep], sprintf("d%02d", keep))
set.seed(2027)
x <- round(rnorm(300), 4)
datasets$heavy <- data.frame(y = round(1500 + 100 * x + 30 * rt(300, 1.2), 3), x = x)

# ── Direct maximum likelihood ───────────────────────────────────────
fit_at <- function(d, nu) {
    X <- cbind(1, d$x); s <- mad(d$y)
    f <- function(p) -sum(dt((d$y - drop(X %*% p[1:2])) / (s * exp(p[3])), nu, log = TRUE) - p[3] - log(s))
    o <- nlminb(c(coef(MASS::rlm(X, d$y)), 0), f, control = list(rel.tol = 1e-14))
    list(loglik = -o$objective, coef = unname(o$par[1:2]), sigma = s * exp(o$par[3]))
}

models <- list()
for (nm in names(datasets)) {
    d <- datasets[[nm]]
    write.table(d, file.path(data_dir, paste0(nm, ".csv")), sep = "\t", row.names = FALSE, quote = FALSE)   # tab-separated, as the other test data
    o <- optimize(function(l) fit_at(d, exp(l))$loglik, c(log(0.3), log(1e5)), maximum = TRUE, tol = 1e-9)
    nu_unc <- exp(o$maximum)
    nu_hat <- min(max(nu_unc, NU_MIN), NU_MAX)
    bound <- if (nu_hat == NU_MIN) "lower" else if (nu_hat == NU_MAX) "upper" else "interior"
    m <- fit_at(d, nu_hat)
    grid <- exp(seq(log(NU_MIN), log(NU_MAX), length.out = 200))
    stopifnot(max(sapply(grid, function(v) fit_at(d, v)$loglik)) <= m$loglik + 1e-6)
    cat(sprintf("%-6s nu: unconstrained %.6g, on [2, 1000] %.6g (%s); loglik %.6f; sigma %.5f\n",
                nm, nu_unc, nu_hat, bound, m$loglik, m$sigma))
    models[[nm]] <- list(file = paste0("student_nu_bound/", nm, ".csv"), formula = "y ~ x",
                         nu = nu_hat, nu_unconstrained = nu_unc, bound = bound,
                         sigma = m$sigma, coef = m$coef, loglik = m$loglik)
}

out <- list(description = paste("Student t, y ~ x: maximum likelihood with nu restricted to [2, 1000],",
                                "by direct maximisation of sum(dt()) (audit A1-F1)"),
            r_version = R.version.string, models = models)
writeLines(toJSON(out, auto_unbox = TRUE, digits = NA, pretty = TRUE, null = "null"),
           file.path(self_dir, "reference_student_nu_bound.json"))
cat("wrote reference_student_nu_bound.json\n")
