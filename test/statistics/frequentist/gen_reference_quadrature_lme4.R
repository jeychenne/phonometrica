# =====================================================================
# gen_reference_quadrature_lme4.R — lme4's estimates for
# test_quadrature.phon: glmer(nAGQ = 25) on the data written by
# gen_reference_quadrature.py (run that script first).
#
# Writes reference_quadrature_lme4.json: for each model the coefficients,
# their standard errors (lme4's default, from the Hessian of the deviance),
# the SD of the speakers and, for the binomial sets, the log-likelihood.
# The log-likelihood of the Poisson model is left out: with nAGQ > 1 lme4
# reports it without the terms that do not depend on the parameters (-221
# here). The negative binomial model has no lme4 reference: glmer.nb()
# does not estimate theta with nAGQ > 1 (0.24 for 1.46 on these counts).
#
# Run from this folder:  LC_ALL=C Rscript --vanilla gen_reference_quadrature_lme4.R
# Requires lme4 (1.1-38 when the file was written) and jsonlite.
# =====================================================================
suppressPackageStartupMessages({ library(lme4); library(jsonlite) })

data_dir <- file.path("..", "..", "data", "quadrature")
ctrl <- glmerControl(optimizer = "bobyqa", optCtrl = list(maxfun = 1e5))
nodes <- 25
out <- list(nodes = nodes, lme4 = as.character(packageVersion("lme4")), models = list())

entry <- function(f, loglik) {
  se <- sqrt(diag(as.matrix(vcov(f))))
  e <- list(coef = unname(fixef(f)), se = unname(se), names = names(fixef(f)), sd = unname(sqrt(unlist(VarCorr(f)))))
  if (loglik) e$loglik <- as.numeric(logLik(f))
  e
}

for (name in c("bin_clustered", "bin_rare", "bin_four", "bin_regular")) {
  d <- read.delim(file.path(data_dir, paste0(name, ".tsv")))
  f <- glmer(y ~ x + (1 | sp), d, binomial, nAGQ = nodes, control = ctrl)
  out$models[[name]] <- entry(f, TRUE)
}
d <- read.delim(file.path(data_dir, "counts.tsv"))
f <- glmer(cnt ~ x + w + offset(log_exposure) + (1 | sp), d, poisson, nAGQ = nodes, control = ctrl)
out$models[["counts_poisson"]] <- entry(f, FALSE)
# A single slope and no intercept in the random term.
f <- glmer(cnt ~ x + w + (0 + w | sp), d, poisson, nAGQ = nodes, control = ctrl)
out$models[["counts_slope"]] <- entry(f, FALSE)

writeLines(toJSON(out, auto_unbox = TRUE, digits = 12, pretty = TRUE), "reference_quadrature_lme4.json")
for (n in names(out$models)) cat(sprintf("%-16s coef %s | se %s | sd %.6f\n", n, paste(sprintf("%.6f", out$models[[n]]$coef), collapse = " "),
                                         paste(sprintf("%.6f", out$models[[n]]$se), collapse = " "), out$models[[n]]$sd))
