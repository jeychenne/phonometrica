# =====================================================================
# statistics/bayesian/gen_data_bayesian_range.R
# =====================================================================
# Writes the simulated data of test_bayesian_range.phon (fix batch 30:
# the warning of Bayesian mixed models with four or more correlated
# effects in a random term) into test/data/bayesian_range/. The test
# needs no reference values: it checks the fit's warning.
#
# Run from this folder:  LC_ALL=C Rscript --vanilla gen_data_bayesian_range.R
# =====================================================================

out <- file.path("..", "..", "data", "bayesian_range")
dir.create(out, showWarnings = FALSE, recursive = TRUE)

# 20 speakers x 30 tokens, crossed with 10 words. x1 to x4 numeric, task a
# factor with four levels; the speakers have correlated intercepts and
# slopes on x1 to x4 (SD 0.4, correlation 0.3), the words an intercept and
# slopes on x1 to x4 too.
set.seed(30)
G <- 20; per <- 30; n <- G * per; W <- 10
sp <- rep(sprintf("s%02d", 1:G), each = per)
it <- rep(sprintf("w%02d", 1:W), times = n / W)
X <- matrix(round(rnorm(n * 4), 4), n, 4, dimnames = list(NULL, paste0("x", 1:4)))
task <- sample(c("a", "b", "c", "d"), n, replace = TRUE)
mk <- function(k, ng) {
  S <- matrix(0.3, k, k); diag(S) <- 1
  matrix(rnorm(ng * k), ng, k) %*% chol(0.16 * S)
}
bs <- mk(5, G); bw <- mk(5, W)
si <- match(sp, sprintf("s%02d", 1:G)); wi <- match(it, sprintf("w%02d", 1:W))
eta <- 1 + bs[si, 1] + bw[wi, 1] + 0.3 * (task == "b") - 0.2 * (task == "c") + 0.1 * (task == "d")
for (j in 1:4) eta <- eta + (c(0.5, -0.3, 0.2, 0.1)[j] + bs[si, j + 1] + bw[wi, j + 1]) * X[, j]
y <- round(eta + rnorm(n), 4)
write.table(data.frame(sp, it, X, task, y), file.path(out, "range.tsv"), sep = "\t", quote = FALSE,
            row.names = FALSE)
