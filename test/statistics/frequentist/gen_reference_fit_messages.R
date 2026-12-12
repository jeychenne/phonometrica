# =====================================================================
# gen_reference_fit_messages.R — data for the message tests of
# test_fit_messages.phon (audit findings A1-F11 item 4, A3b-F7 item 1).
# =====================================================================
# Run:    Rscript --vanilla gen_reference_fit_messages.R
#
# Data (test/data/fit_messages/):
#   perfect.tsv    y = 3 + 2 x exactly (x with 3 decimals): R's
#                  summary.lm warns "essentially perfect fit".
#   near.tsv       the same plus a residual SD of 1e-6: no warning in R.
# The reference values are R's lm() coefficients and whether
# summary.lm() warns.
# =====================================================================

suppressPackageStartupMessages(library(jsonlite))

self_dir <- (function() {
    args <- commandArgs(trailingOnly = FALSE)
    file_arg <- grep("^--file=", args, value = TRUE)
    if (length(file_arg) > 0L) return(normalizePath(dirname(gsub("~+~", " ", sub("^--file=", "", file_arg[1]), fixed = TRUE))))
    getwd()
})()
data_dir <- file.path(self_dir, "..", "..", "data", "fit_messages")
dir.create(data_dir, showWarnings = FALSE, recursive = TRUE)

set.seed(9501)
x <- round(runif(50, 0, 10), 3)
d1 <- data.frame(y = 3 + 2 * x, x = x)
d2 <- data.frame(y = 3 + 2 * x + rnorm(50, 0, 1e-6), x = x)
write.table(transform(d1, y = sprintf("%.17g", y)), file.path(data_dir, "perfect.tsv"), sep = "\t", quote = FALSE, row.names = FALSE)
write.table(transform(d2, y = sprintf("%.17g", y)), file.path(data_dir, "near.tsv"), sep = "\t", quote = FALSE, row.names = FALSE)

warns <- function(d) {
    w <- FALSE
    withCallingHandlers(summary(lm(y ~ x, d)), warning = function(e) { w <<- TRUE; invokeRestart("muffleWarning") })
    w
}
ref <- list(generator = "gen_reference_fit_messages.R", r_version = R.version.string,
            perfect = list(file = "fit_messages/perfect.tsv", coef = unname(coef(lm(y ~ x, d1))), r_warns = warns(d1)),
            near = list(file = "fit_messages/near.tsv", coef = unname(coef(lm(y ~ x, d2))), r_warns = warns(d2)))
stopifnot(ref$perfect$r_warns, !ref$near$r_warns)
out <- file.path(self_dir, "reference_fit_messages.json")
writeLines(toJSON(ref, auto_unbox = TRUE, digits = NA, pretty = TRUE), out)
cat("wrote", out, "\n")
