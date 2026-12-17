# =====================================================================
# gen_reference_psis.R — references of tools/test_psis.cpp (ctest psis):
# Pareto k, pointwise elpd_loo and p_waic of the R package loo.
#
# Usage (from this folder):
#   LC_ALL=C Rscript --vanilla gen_reference_psis.R ../../data/psis [draws.tsv]
#
# Two kinds of matrices of pointwise log-likelihoods (one row per
# observation, one column per draw):
#   1. Matrices both programs compute: the importance ratios 1/p are
#      u^-k, with a Pareto tail of shape k, for the points u of a golden
#      ratio sequence (no random numbers, hence no file); and the special
#      cases listed below.
#   2. engine_draws.tsv: rows of the matrices of four Bayesian fits of
#      Phonometrica (a linear model with an outlier, Poisson and binary
#      models with few observations per group, separated binary data),
#      with 9 significant digits; given as the second argument when the
#      file is made, read from the folder otherwise.
#
# Writes reference.tsv: matrix, row, k, elpd_loo, p_waic.
# =====================================================================
suppressPackageStartupMessages(library(loo))
args <- commandArgs(trailingOnly = TRUE)
dir <- args[1]
stopifnot(as.character(packageVersion("loo")) == "2.8.0")

PHI <- (sqrt(5) - 1) / 2
uniform <- function(row, S) { v <- (seq_len(S) - 0.5) * PHI + row * 0.37; v - floor(v) }

mats <- list()
for (S in c(25, 100, 1000, 4000))
  for (k in c(0.2, 0.5, 0.7, 0.9, 1.2))
    mats[[sprintf("pareto_%d_%.1f", S, k)]] <- t(sapply(1:8, function(i) k * log(uniform(i, S))))
# One row each: a tail of 4 values (too short), every draw the same, ties,
# a narrow range, ratios that span more than the range of a double, and a
# bounded ratio.
mats[["short_15"]] <- matrix(log(uniform(1, 15)), 1)
mats[["constant"]] <- matrix(-1.25, 1, 1000)
mats[["ties"]] <- matrix(round(-8 * uniform(2, 1000)) / 4, 1)
mats[["two_values"]] <- matrix(ifelse(uniform(3, 1000) < 0.5, -1, -2), 1)
mats[["narrow"]] <- matrix(-1 - 1e-6 * uniform(4, 1000), 1)
mats[["huge"]] <- matrix(-5000 * uniform(5, 1000)^8, 1)
mats[["bounded"]] <- matrix(log1p(uniform(6, 1000)), 1)

f <- file.path(dir, "engine_draws.tsv")
if (length(args) > 1) file.copy(args[2], f, overwrite = TRUE)
d <- read.delim(f, header = FALSE)
mats[["engine_draws"]] <- unname(as.matrix(d[, -1]))

out <- NULL
for (nm in names(mats)) {
  L <- mats[[nm]]
  r <- suppressWarnings(loo(t(L), r_eff = rep(1, nrow(L)), cores = 1))
  w <- suppressWarnings(waic(t(L)))
  out <- rbind(out, data.frame(matrix = nm, row = seq_len(nrow(L)),
                               k = sprintf("%.17g", pareto_k_values(r)),
                               elpd_loo = sprintf("%.17g", r$pointwise[, "elpd_loo"]),
                               p_waic = sprintf("%.17g", w$pointwise[, "p_waic"])))
}
write.table(out, file.path(dir, "reference.tsv"), sep = "\t", quote = FALSE, row.names = FALSE)
