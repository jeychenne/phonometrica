# =====================================================================
# gen_reference_glmm_vcov.R — standard errors of the fixed effects of
# non-Gaussian mixed models (joint-Hessian covariance) and the Laplace
# criterion of negative binomial mixed models, against glmmTMB 1.1.13.
# =====================================================================
# Run:    Rscript --vanilla gen_reference_glmm_vcov.R
#
# Regression test for audit findings A3b-F2 and A3b-F3 (methods-paper
# audit, 2026-12-11):
#   A3b-F2  the covariance of the fixed effects of random-intercept GLMMs
#           was the conditional one given the variance parameters
#           (glmer's vcov(use.hessian = FALSE)): standard errors up to 15 %
#           too small (Bernoulli, 80 speakers x 3-5: SE of x 0.19376
#           against 0.22854). Random-slope models had the joint-Hessian
#           covariance but fell back to the conditional one silently when
#           the finite-difference Hessian was not positive definite.
#   A3b-F3  the Laplace log-determinant of negative binomial mixed models
#           used the expected (Fisher) weights: on nb_ri_theta05 the fit
#           maximised another criterion (intercept 0.87989 against 0.98157,
#           log-likelihood -536.6726 against -536.0586).
#
# Data (test/data/glmm_vcov/): the audit's datasets (audit/repro/A3b:
# check_laplace_ri: binomial_few, poisson_few, negbin_few, beta_few, y ~ x
# + (1 | s), 80 groups of 3-5; check_binpois: bin_crossed_small, 12
# speakers x 10 items, bin_slope, pois_slope; check_negbin: nb_ri_theta05,
# nb_crossed, nb_slope, nb_crossed_slope), the beta random-slope dataset
# of test_mixed_units (mixed_units/beta_unit.tsv), and, written here, the
# same data with x as 120 + 30 x (*_raw.tsv), whose reference is the
# unit-scale fit carried over exactly (beta_raw = T beta, V_raw = T V T').
# bin_7201 (test/data/mixed_singular) is a boundary fit (correlation +1):
# its references are glmmTMB's covariance and the constrained information
# (glmer's deviance Hessian with the zero Cholesky entry held at 0; glmer's
# own vcov() there is the conditional one), and the test checks that the
# two units give the same SEs.
#
# The reference is glmmTMB: vcov(m)$cond, the beta block of the inverse
# Hessian of the Laplace objective in all the parameters; logLik.
# Nothing comes from Phonometrica.
# =====================================================================

suppressPackageStartupMessages({
    library(jsonlite)
    library(lme4)
    library(glmmTMB)
})

self_dir <- (function() {
    args <- commandArgs(trailingOnly = FALSE)
    file_arg <- grep("^--file=", args, value = TRUE)
    if (length(file_arg) > 0L) return(normalizePath(dirname(gsub("~+~", " ", sub("^--file=", "", file_arg[1]), fixed = TRUE))))
    getwd()
})()
data_root <- file.path(self_dir, "..", "..", "data")
data_dir <- file.path(data_root, "glmm_vcov")
invisible(Sys.setlocale("LC_COLLATE", "C"))

write_tsv <- function(d, file) {
    d[] <- lapply(d, function(v) if (is.numeric(v)) formatC(v, digits = 17, format = "g") else as.character(v))
    write.table(d, file.path(data_dir, file), sep = "\t", quote = FALSE, row.names = FALSE)
}
read_tsv <- function(file) read.delim(file.path(data_root, file), stringsAsFactors = FALSE, strip.white = TRUE)

tmb_family <- list(binomial = binomial(), poisson = poisson(), negbin = nbinom2(), beta = beta_family())

models <- list()

# Unit-scale case, and optionally its copy with x = c0 + s0 x.
add_case <- function(tag, file, formula, family, raw = FALSE) {
    d <- read_tsv(file)
    f <- glmmTMB(as.formula(formula), d, family = tmb_family[[family]])
    stopifnot(f$fit$convergence == 0, isTRUE(f$sdr$pdHess))
    b <- unname(fixef(f)$cond); V <- as.matrix(vcov(f)$cond)
    models[[tag]] <<- list(file = file, formula = formula, family = family, loglik = as.numeric(logLik(f)),
                           coef = b, se = unname(sqrt(diag(V))), p = 2 * pnorm(-abs(b / sqrt(diag(V)))),
                           theta = if (family == "negbin") sigma(f) else NULL,
                           phi = if (family == "beta") sigma(f) else NULL)
    if (raw) {
        c0 <- 120; s0 <- 30
        dr <- d; dr$x <- c0 + s0 * d$x
        rfile <- sub("\\.tsv$", "_raw.tsv", basename(file))
        write_tsv(dr, rfile)
        T2 <- matrix(c(1, -c0 / s0, 0, 1 / s0), 2, byrow = TRUE)
        models[[paste0(tag, "_raw")]] <<- list(file = paste0("glmm_vcov/", rfile), formula = formula, family = family,
                                               loglik = as.numeric(logLik(f)), coef = drop(T2 %*% b),
                                               se = sqrt(diag(T2 %*% V %*% t(T2))),
                                               p = 2 * pnorm(-abs(drop(T2 %*% b) / sqrt(diag(T2 %*% V %*% t(T2))))),
                                               partner = tag)
    }
}

add_case("binomial_few", "glmm_vcov/binomial_few.tsv", "y ~ x + (1 | s)", "binomial", raw = TRUE)
add_case("poisson_few", "glmm_vcov/poisson_few.tsv", "y ~ x + (1 | s)", "poisson", raw = TRUE)
add_case("negbin_few", "glmm_vcov/negbin_few.tsv", "y ~ x + (1 | s)", "negbin", raw = TRUE)
add_case("beta_few", "glmm_vcov/beta_few.tsv", "y ~ x + (1 | s)", "beta", raw = TRUE)
add_case("bin_crossed_small", "glmm_vcov/bin_crossed_small.tsv", "y ~ x + (1 | speaker) + (1 | item)", "binomial", raw = TRUE)
add_case("bin_slope", "glmm_vcov/bin_slope.tsv", "y ~ x + (1 + x | speaker)", "binomial", raw = TRUE)
add_case("pois_slope", "glmm_vcov/pois_slope.tsv", "y ~ x + (1 + x | speaker)", "poisson", raw = TRUE)
add_case("nb_slope", "glmm_vcov/nb_slope.tsv", "y ~ x + (1 + x | speaker)", "negbin", raw = TRUE)
add_case("beta_slope", "mixed_units/beta_unit.tsv", "y ~ x + (1 + x | speaker)", "beta")
add_case("nb_ri_theta05", "glmm_vcov/nb_ri_theta05.tsv", "y ~ x + (1 | speaker)", "negbin", raw = TRUE)
add_case("nb_crossed", "glmm_vcov/nb_crossed.tsv", "y ~ x + (1 | speaker) + (1 | item)", "negbin")
add_case("nb_crossed_slope", "glmm_vcov/nb_crossed_slope.tsv", "y ~ x + (1 + x | speaker) + (1 | item)", "negbin")

# ── a boundary fit (correlation +1) ───────────────────────────────────
# glmer's vcov() at this fit is its conditional covariance (it equals
# vcov(use.hessian = FALSE): lme4 falls back to it at a boundary), so it is
# not the reference. Two references instead: glmmTMB's vcov (pdHess TRUE),
# and the constrained information computed here, the inverse numDeriv
# Hessian of glmer's deviance in (theta, beta) with the Cholesky entry
# that is zero held at 0 (lme4's coordinates; the deviance is even in it).
suppressPackageStartupMessages(library(numDeriv))
sing <- list()
T2 <- matrix(c(1, -4, 0, 1 / 30), 2, byrow = TRUE)
du <- read_tsv("mixed_singular/bin_7201_unit.tsv")
g <- suppressMessages(suppressWarnings(glmer(y ~ x + (1 + x | speaker), du, family = binomial,
    control = glmerControl(optimizer = "bobyqa", optCtrl = list(rhoend = 1e-10, maxfun = 1e5)))))
dev <- update(g, devFunOnly = TRUE)
th <- getME(g, "theta"); x0 <- c(th, fixef(g))
keep <- setdiff(seq_along(x0), which(abs(th) < 1e-8))
Vk <- 2 * solve(hessian(function(z) dev(z), x0)[keep, keep])
ib <- (length(keep) - 1):length(keep)   # beta: the last two coordinates
Vc <- Vk[ib, ib]
tm <- suppressWarnings(glmmTMB(y ~ x + (1 + x | speaker), du, family = binomial))
stopifnot(isTRUE(tm$sdr$pdHess))
Vt <- as.matrix(vcov(tm)$cond)
for (u in c("unit", "raw")) {
    tr <- if (u == "raw") function(V) T2 %*% V %*% t(T2) else identity
    sing[[paste0("bin_7201_", u)]] <- list(file = sprintf("mixed_singular/bin_7201_%s.tsv", u),
        formula = "y ~ x + (1 + x | speaker)", family = "binomial", singular = isSingular(g),
        se_glmmtmb = sqrt(diag(tr(Vt))), se_constrained = sqrt(diag(tr(Vc))),
        se_glmer = sqrt(diag(tr(as.matrix(vcov(g))))), loglik = as.numeric(logLik(g)))
}

out <- list(
    generated = format(Sys.time(), "%Y-%m-%d"),
    r_version = R.version.string,
    packages = list(glmmTMB = as.character(packageVersion("glmmTMB")), lme4 = as.character(packageVersion("lme4"))),
    models = models, singular = sing)
writeLines(toJSON(out, auto_unbox = TRUE, digits = NA, pretty = TRUE), file.path(self_dir, "reference_glmm_vcov.json"))
cat("wrote reference_glmm_vcov.json:", length(models), "models\n")
for (nm in names(models)) cat(sprintf("  %-22s loglik %.6f  se %s\n", nm, models[[nm]]$loglik,
                                      paste(sprintf("%.6f", models[[nm]]$se), collapse = " ")))
for (nm in names(sing)) cat(sprintf("  %-22s glmmTMB se %s  constrained %s  glmer %s\n", nm,
                                    paste(sprintf("%.6f", sing[[nm]]$se_glmmtmb), collapse = " "),
                                    paste(sprintf("%.6f", sing[[nm]]$se_constrained), collapse = " "),
                                    paste(sprintf("%.6f", sing[[nm]]$se_glmer), collapse = " ")))
