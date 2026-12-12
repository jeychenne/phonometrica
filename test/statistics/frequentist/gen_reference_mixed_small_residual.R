# =====================================================================
# gen_reference_mixed_small_residual.R — the balanced one-way model
# y ~ 1 + (1 | g) with a residual SD far below the group SD, against its
# closed form, and responses without residual variation.
# =====================================================================
# Run:    Rscript --vanilla gen_reference_mixed_small_residual.R
#
# Regression test for audit finding A3a-F7 (methods-paper audit,
# 2026-12-11). With 10 groups of 5 and a residual SD of 1e-5 of the
# group SD, the REML fit returned an intercept of 0 and a log-likelihood
# 298 units above the maximum, reported as converged; at 1e-6 the same;
# a response constant within groups gave a model of nonsense, also
# "converged". (Audit numbers at 5e74299; at 9633fcc the REML pivot
# clamp made it worse.)
#
# The ML and REML estimates of the balanced one-way model, and the
# maximised log-likelihoods, have a closed form (Searle, Casella &
# McCulloch 1992, sections 3.5-3.8; derivation D5 of the audit). No other
# program is involved: the expected values are computed from the sums of
# squares, as in audit/repro/A3a/check_closed.R.
#
# Data (test/data/mixed_small_residual/):
#   ladder_1e2 ... ladder_1e6   10 groups x 5, group SD 1, residual SD
#                               1e-2 ... 1e-6 (the audit's seed 5008).
#   zero_within                 the group means of ladder_1e5 repeated:
#                               constant within groups.
#   constant                    y = 7 everywhere.
#   slope_exact                 8 groups x 6, y = a_g + b_g x exactly:
#                               y ~ x + (1 + x | g) has no residual.
#   crossed_exact               6 speakers x 8 items, y = speaker effect +
#                               item effect exactly:
#                               y ~ 1 + (1 | speaker) + (1 | item).
# =====================================================================

suppressPackageStartupMessages(library(jsonlite))

self_dir <- (function() {
    args <- commandArgs(trailingOnly = FALSE)
    file_arg <- grep("^--file=", args, value = TRUE)
    if (length(file_arg) > 0L) return(normalizePath(dirname(gsub("~+~", " ", sub("^--file=", "", file_arg[1]), fixed = TRUE))))
    getwd()
})()
data_dir <- file.path(self_dir, "..", "..", "data", "mixed_small_residual")
dir.create(data_dir, showWarnings = FALSE, recursive = TRUE)
invisible(Sys.setlocale("LC_COLLATE", "C"))

write_tsv <- function(d, file) {
    d[] <- lapply(d, function(v) if (is.numeric(v)) sprintf("%.17g", v) else as.character(v))
    write.table(d, file.path(data_dir, file), sep = "\t", quote = FALSE, row.names = FALSE)
}

gen <- function(seed, J, m, sb, se, mu = 10) {
    set.seed(seed)
    g <- rep(sprintf("g%03d", 1:J), each = m)
    data.frame(g = g, y = mu + rep(rnorm(J, 0, sb), each = m) + rnorm(J * m, 0, se))
}

# The closed form (check_closed.R): intercept, its SE, group SD, residual
# SD and the maximised log-likelihood (REML criterion under REML).
closed <- function(d, reml) {
    J <- nlevels(factor(d$g)); n <- nrow(d); m <- n / J
    gm <- tapply(d$y, d$g, mean); mu <- mean(d$y)
    SSB <- m * sum((gm - mu)^2); SSW <- sum((d$y - gm[d$g])^2); dfb <- if (reml) J - 1 else J
    s2 <- SSW / (J * (m - 1)); lam <- SSB / dfb
    stopifnot(lam > s2)   # interior
    m2ll <- if (reml) (n - 1) * log(2 * pi) + (J - 1) * log(lam) + J * (m - 1) * log(s2) + log(n) + SSB / lam + SSW / s2
            else n * log(2 * pi) + J * log(lam) + J * (m - 1) * log(s2) + SSB / lam + SSW / s2
    list(coef = mu, se = sqrt(lam / n), sd_g = sqrt((lam - s2) / m), sigma = sqrt(s2), loglik = -m2ll / 2)
}

models <- list()
for (k in 2:6) {
    d <- gen(5008, 10, 5, 1, 10^-k)
    file <- sprintf("ladder_1e%d.tsv", k)
    write_tsv(d, file)
    for (method in c("ML", "REML")) {
        e <- closed(d, method == "REML")
        models[[sprintf("ladder_1e%d_%s", k, method)]] <- c(list(file = paste0("mixed_small_residual/", file),
                                                                ratio = 10^-k, method = method), e)
    }
}

d5 <- gen(5008, 10, 5, 1, 1e-5)
gm <- tapply(d5$y, d5$g, mean)
write_tsv(data.frame(g = d5$g, y = unname(gm[d5$g])), "zero_within.tsv")
write_tsv(data.frame(g = d5$g, y = 7), "constant.tsv")

set.seed(5011)
G <- 8; m <- 6
g <- rep(sprintf("g%02d", 1:G), each = m)
x <- round(runif(G * m, -1, 1), 3)
a <- round(rnorm(G, 10, 2), 3); b <- round(rnorm(G, 3, 1), 3)
write_tsv(data.frame(g = g, x = x, y = a[match(g, sprintf("g%02d", 1:G))] + b[match(g, sprintf("g%02d", 1:G))] * x),
          "slope_exact.tsv")

set.seed(5012)
S <- 6; I <- 8
d <- expand.grid(item = 1:I, speaker = 1:S)
sp <- round(rnorm(S, 0, 3), 2); it <- round(rnorm(I, 0, 2), 2)
write_tsv(data.frame(speaker = sprintf("s%d", d$speaker), item = sprintf("i%d", d$item),
                     y = 20 + sp[d$speaker] + it[d$item]), "crossed_exact.tsv")

ref <- list(generator = "gen_reference_mixed_small_residual.R", r_version = R.version.string, models = models)
out <- file.path(self_dir, "reference_mixed_small_residual.json")
writeLines(toJSON(ref, auto_unbox = TRUE, digits = NA, pretty = TRUE), out)
cat("wrote", out, "\n")
