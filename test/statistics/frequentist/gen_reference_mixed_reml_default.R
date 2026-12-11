# =====================================================================
# gen_reference_mixed_reml_default.R — REML as the default method of
# Gaussian mixed models, the number of parameters of a REML fit,
# evaluate() on a REML fit, and model comparison of REML fits, against
# lme4 1.1-38.
# =====================================================================
# Run:    Rscript --vanilla gen_reference_mixed_reml_default.R
#
# Regression test for audit findings A3a-F4 (REML default; the comparison
# of REML fits), A3a-F5 (the number of parameters of a REML fit) and
# A3a-F6 (evaluate() on a REML fit), on lme4's sleepstudy
# (test/data/mixed_satterthwaite/sleepstudy.tsv):
#   m1   Reaction ~ Days + (1 | Subject)
#   m2   Reaction ~ Days + (1 + Days | Subject)
#   m0   Reaction ~ 1 + (1 + Days | Subject)
# References:
#   * each model by REML and by ML: logLik, AIC, BIC, and lme4's number of
#     parameters (attr(logLik, "df"): fixed effects counted under REML);
#   * anova(m1, m2, refit = FALSE): the comparison of two REML fits with
#     the same fixed effects, by their REML criteria;
#   * anova(m0, m2): REML fits whose fixed effects differ, refitted by ML;
#   * anova(m2 by ML, m1 by REML): the REML fit refitted by ML.
# Nothing comes from Phonometrica.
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
d <- read.delim(file.path(self_dir, "..", "..", "data", "mixed_satterthwaite", "sleepstudy.tsv"), stringsAsFactors = FALSE)

ctl <- lmerControl(optimizer = "bobyqa", optCtrl = list(rhoend = 1e-10, maxfun = 1e6), calc.derivs = FALSE)
forms <- list(m0 = Reaction ~ 1 + (1 + Days | Subject), m1 = Reaction ~ Days + (1 | Subject),
              m2 = Reaction ~ Days + (1 + Days | Subject))
fits <- list()
models <- list()
for (nm in names(forms)) {
    for (method in c("REML", "ML")) {
        f <- lmer(forms[[nm]], d, REML = method == "REML", control = ctl)
        fits[[paste0(nm, "_", method)]] <- f
        ll <- logLik(f)
        models[[paste0(nm, "_", method)]] <- list(formula = deparse(forms[[nm]]), method = method,
            loglik = as.numeric(ll), npar = attr(ll, "df"), aic = AIC(f), bic = BIC(f))
    }
}
tab <- function(a) list(npar = unname(a$npar), loglik = unname(a$logLik), aic = unname(a$AIC), bic = unname(a$BIC),
                        chisq = unname(a$Chisq[2]), df = unname(a[["Df"]][2]), p = unname(a[["Pr(>Chisq)"]][2]))
comparisons <- list(
    same_fixed_reml = c(list(a = "m1_REML", b = "m2_REML", refit = FALSE),
                        tab(suppressMessages(anova(fits$m1_REML, fits$m2_REML, refit = FALSE)))),
    different_fixed_reml = c(list(a = "m0_REML", b = "m2_REML", refit = TRUE),
                             tab(suppressMessages(anova(fits$m0_REML, fits$m2_REML)))),
    ml_and_reml = c(list(a = "m1_REML", b = "m2_ML", refit = TRUE),
                    tab(suppressMessages(anova(fits$m1_REML, fits$m2_ML)))))

out <- list(
    generated = format(Sys.time(), "%Y-%m-%d"),
    r_version = R.version.string,
    packages = list(lme4 = as.character(packageVersion("lme4"))),
    file = "mixed_satterthwaite/sleepstudy.tsv",
    models = models, comparisons = comparisons)
writeLines(toJSON(out, auto_unbox = TRUE, digits = NA, pretty = TRUE),
           file.path(self_dir, "reference_mixed_reml_default.json"))
cat("wrote reference_mixed_reml_default.json\n")
str(comparisons)
