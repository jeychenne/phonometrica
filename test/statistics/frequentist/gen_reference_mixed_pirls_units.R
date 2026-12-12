# =====================================================================
# gen_reference_mixed_pirls_units.R — Poisson and logistic mixed models
# whose predictor is given in two units a factor 1e6 apart, against
# lme4 1.1-38 (glmer, Laplace).
# =====================================================================
# Run:    Rscript --vanilla gen_reference_mixed_pirls_units.R
#
# Regression test for the inner iteration of the non-Gaussian mixed
# engine (PIRLS, solve_pirls and solve_u_given_beta in mixed_model.cpp),
# which stopped on an absolute change of the coefficients, 1e-8 and
# 1e-10: the weakness of audit finding A2-F3, cured in glm() by fix batch
# 4. In units 1e6 times larger the coefficient of the predictor is 1e6
# times smaller, and an absolute tolerance on its change is met at once;
# in units 1e6 times smaller it is 1e6 times larger, and rounding can keep
# the change above it. The rule is now the Newton decrement in units of
# the standard errors, which does not depend on the units.
#
# Data (test/data/mixed_pirls_units/): the predictor in seconds (x_s,
# 0.05 to 0.3) and in microseconds (x_us = 1e6 x_s).
#   pois   30 speakers x 20, y ~ x + (1 | speaker), Poisson.
#   bin    40 speakers x 25, y ~ x + (1 | speaker), logistic.
# References: glmer on x_s (tight tolerances; the SEs from the Hessian of
# the Laplace likelihood, use.hessian, as Phonometrica's since fix batch 3);
# the fit in microseconds
# has the same log-likelihood, and its coefficient and SE of x are 1e-6
# times those in seconds.
# =====================================================================

suppressPackageStartupMessages({
    library(jsonlite)
    library(lme4)
})

self_dir <- (function() {
    args <- commandArgs(trailingOnly = FALSE)
    file_arg <- grep("^--file=", args, value = TRUE)
    if (length(file_arg) > 0L) return(normalizePath(dirname(gsub("~+~", " ", sub("^--file=", "", file_arg[1]), fixed = TRUE))))
    getwd()
})()
data_dir <- file.path(self_dir, "..", "..", "data", "mixed_pirls_units")
dir.create(data_dir, showWarnings = FALSE, recursive = TRUE)
invisible(Sys.setlocale("LC_COLLATE", "C"))

write_tsv <- function(d, file) {
    d[] <- lapply(d, function(v) if (is.numeric(v)) sprintf("%.15g", v) else as.character(v))
    write.table(d, file.path(data_dir, file), sep = "\t", quote = FALSE, row.names = FALSE)
}

glmer_tight <- function(form, data, family) {
    quiet <- function(e) suppressMessages(suppressWarnings(e))
    ctl <- glmerControl(optimizer = "bobyqa", optCtrl = list(rhoend = 1e-10, maxfun = 1e6), calc.derivs = TRUE,
                        check.conv.singular = "ignore", tolPwrss = 1e-12)
    quiet(glmer(form, data, family = family, nAGQ = 1, control = ctl))
}

models <- list()
add <- function(tag, file, formula, family, d) {
    f <- glmer_tight(as.formula(formula), d, family)
    vc <- VarCorr(f)$speaker
    models[[tag]] <<- list(file = paste0("mixed_pirls_units/", file), formula = formula,
                           family = family$family, loglik = as.numeric(logLik(f)),
                           coef = unname(fixef(f)), se = unname(sqrt(diag(as.matrix(vcov(f))))),
                           ranef_sd = I(unname(attr(vc, "stddev"))))
}

set.seed(9201)
S <- 30; m <- 20
d <- expand.grid(k = seq_len(m), speaker = seq_len(S))
x <- round(runif(nrow(d), 0.05, 0.30), 4)
u <- rnorm(S, 0, 0.4)
y <- rpois(nrow(d), exp(1 + 4 * x + u[d$speaker]))
d <- data.frame(y = y, x_s = x, x_us = round(x * 1e6), speaker = sprintf("s%02d", d$speaker))
write_tsv(d, "pois.tsv")
add("pois", "pois.tsv", "y ~ x_s + (1 | speaker)", poisson(), d)

set.seed(9202)
S <- 40; m <- 25
d <- expand.grid(k = seq_len(m), speaker = seq_len(S))
x <- round(runif(nrow(d), 0.05, 0.30), 4)
u <- rnorm(S, 0, 0.8)
y <- rbinom(nrow(d), 1, plogis(-1 + 6 * x + u[d$speaker]))
d <- data.frame(y = y, x_s = x, x_us = round(x * 1e6), speaker = sprintf("s%02d", d$speaker))
write_tsv(d, "bin.tsv")
add("bin", "bin.tsv", "y ~ x_s + (1 | speaker)", binomial(), d)

ref <- list(generator = "gen_reference_mixed_pirls_units.R", r_version = R.version.string,
            lme4_version = as.character(packageVersion("lme4")), models = models)
out <- file.path(self_dir, "reference_mixed_pirls_units.json")
writeLines(toJSON(ref, auto_unbox = TRUE, digits = NA, pretty = TRUE), out)
cat("wrote", out, "\n")
str(models)
