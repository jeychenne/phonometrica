# =====================================================================
# gen_reference_mixed_singular.R — boundary (singular) mixed-model fits:
# a variance estimated as zero or a correlation of +-1.
# =====================================================================
# Run:    Rscript --vanilla gen_reference_mixed_singular.R
#
# Regression test for audit findings A3a-F2, A3a-F3 and A3b-F5
# (methods-paper audit, 2026-12-11). On the boundary of the parameter
# space the engine either
#   * stopped with an error that blamed priors (A3a-F2: zero_slope_013,
#     ML, 12 groups of 10 simulated without slope variance);
#   * stopped on the plateau that leads to the boundary and reported
#     convergence (A3a-F3 e: fac_cross_054, REML, 0.0248 below the
#     maximum, SEs 4 % off); or
#   * reached the boundary and said nothing: SD 2e-5, correlation
#     "+1.0000", well_identified = true, no warning (A3a-F3 a, b; A3b-F5:
#     bin_sd0, bin_slope_sd0, and the logistic dataset 7201 of the
#     audit's check_scale_rep.R).
# lme4 reaches these maxima and calls them "boundary (singular) fit".
#
# Cases (data in test/data/mixed_singular/):
#   zero_slope_013  y ~ x + (1 + x | g), ML and REML (check_singular.R,
#                   design zero_slope, r = 13)
#   fac_cross_054   y ~ f + (1 + f | s) + (1 | i), ML and REML
#                   (check_singular.R, design fac_cross, r = 54)
#   edge_slope      y ~ x + (1 + x | g), ML (the 12 x 8 dataset of the
#                   audit's check_edge.R; A3a-F3 a)
#   edge_two        y ~ x + (1 | two), ML (same data, a two-level factor
#                   without variance; A3a-F3 b)
#   bin_sd0         binomial, y ~ x + (1 | speaker), no speaker effect
#                   (A3b check_edge.R)
#   bin_slope_sd0   binomial, y ~ x + (1 + x | speaker), no slope
#                   variance (A3b check_edge.R)
#   bin_7201        binomial, y ~ x + (1 + x | speaker), x on unit scale
#                   and as 120 + 30 z (check_scale_rep.R, seed 7201)
#
# Reference: lme4 with tight tolerances (lmer: bobyqa rhoend 1e-10 and
# nloptwrap 1e-12, the better of the two, then bobyqa restarted from it
# three times; glmer: bobyqa rhoend 1e-10). For every case lme4 reports
# isSingular; `singular_groups` lists the grouping factors whose relative
# covariance factor has a diagonal entry below 1e-4 (a zero SD, or a
# correlation of +-1), which the warning must name.
#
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
data_dir <- file.path(self_dir, "..", "..", "data", "mixed_singular")
dir.create(data_dir, showWarnings = FALSE, recursive = TRUE)
invisible(Sys.setlocale("LC_COLLATE", "C"))

write_tsv <- function(d, file) {
    d[] <- lapply(d, function(v) if (is.numeric(v)) formatC(v, digits = 17, format = "g") else as.character(v))
    write.table(d, file.path(data_dir, file), sep = "\t", quote = FALSE, row.names = FALSE)
}

quiet <- function(e) suppressMessages(suppressWarnings(e))
lmer_tight <- function(form, data, REML) {
    ctl <- function(opt, oc) lmerControl(optimizer = opt, optCtrl = oc, calc.derivs = FALSE, check.conv.singular = "ignore")
    cb <- ctl("bobyqa", list(rhoend = 1e-10, maxfun = 1e6))
    fits <- list(quiet(lmer(form, data, REML = REML, control = cb)),
                 quiet(lmer(form, data, REML = REML,
                            control = ctl("nloptwrap", list(xtol_abs = 1e-12, ftol_abs = 1e-12, xtol_rel = 0,
                                                            ftol_rel = 0, maxeval = 1e6)))))
    crit <- sapply(fits, function(f) lme4:::devCrit(f, REML = REML))
    best <- fits[[which.min(crit)]]
    for (k in 1:3) {
        f <- quiet(lmer(form, data, REML = REML, control = cb, start = list(theta = getME(best, "theta"))))
        if (lme4:::devCrit(f, REML = REML) < lme4:::devCrit(best, REML = REML)) best <- f
    }
    best
}
glmer_tight <- function(form, data)
    quiet(glmer(form, data, family = binomial,
                control = glmerControl(optimizer = "bobyqa", optCtrl = list(rhoend = 1e-10, maxfun = 1e5),
                                       check.conv.singular = "ignore")))

# Grouping factors whose relative covariance factor (theta) has a
# diagonal entry below 1e-4 (lme4's isSingular rule, per term).
singular_groups <- function(f) {
    th <- getME(f, "theta"); lw <- getME(f, "lower"); cnms <- getME(f, "cnms")
    out <- character(0); pos <- 0
    for (k in seq_along(cnms)) {
        q <- length(cnms[[k]]); np <- q * (q + 1) / 2
        idx <- pos + seq_len(np); diag_idx <- idx[lw[idx] == 0]
        if (any(th[diag_idx] < 1e-4)) out <- c(out, names(cnms)[k])
        pos <- pos + np
    }
    unique(out)
}

models <- list()
add <- function(tag, file, formula, family, method, f) {
    stopifnot(isSingular(f))
    models[[tag]] <<- list(file = paste0("mixed_singular/", file), formula = formula, family = family,
                           method = method, loglik = as.numeric(logLik(f)), coef = unname(fixef(f)),
                           singular_groups = I(singular_groups(f)))
}

# ── check_singular.R designs (audit A3a) ──────────────────────────────
DES <- c("zero_ri", "zero_slope", "over_3x3", "fac_cross")
lab2 <- function(prefix, i) sprintf("%s%02d", prefix, i)
gen <- function(design, r) {
    set.seed(40000 + 1000 * match(design, DES) + r)
    switch(design,
        zero_slope = { d <- data.frame(g = rep(lab2("g", 1:12), each = 10)); d$x <- round(rnorm(120), 3)
            d$y <- round(1 + 0.5 * d$x + rep(rnorm(12, 0, 0.7), each = 10) + rnorm(120), 4); d },
        fac_cross = { d <- expand.grid(s = lab2("s", 1:10), i = lab2("i", 1:12), stringsAsFactors = FALSE)
            d$f <- c("a", "b", "c")[(match(d$i, lab2("i", 1:12)) - 1) %% 3 + 1]; si <- match(d$s, lab2("s", 1:10))
            d$y <- round(10 + (d$f == "b") * 0.5 + rnorm(10, 0, 0.8)[si] + (d$f == "b") * rnorm(10, 0, 0.4)[si] +
                         (d$f == "c") * rnorm(10, 0, 0.4)[si] + rnorm(12, 0, 0.15)[match(d$i, lab2("i", 1:12))] + rnorm(120), 4); d })
}
zs <- gen("zero_slope", 13); write_tsv(zs, "zero_slope_013.tsv")
fc <- gen("fac_cross", 54); write_tsv(fc, "fac_cross_054.tsv")
for (method in c("ML", "REML")) {
    add(paste0("zero_slope_013_", method), "zero_slope_013.tsv", "y ~ x + (1 + x | g)", "gaussian", method,
        lmer_tight(y ~ x + (1 + x | g), zs, method == "REML"))
    add(paste0("fac_cross_054_", method), "fac_cross_054.tsv", "y ~ f + (1 + f | s) + (1 | i)", "gaussian", method,
        lmer_tight(y ~ f + (1 + f | s) + (1 | i), fc, method == "REML"))
}

# ── check_edge.R base dataset (audit A3a), with a two-level factor ────
set.seed(7001)
g12 <- rep(lab2("g", 1:12), each = 8); b <- setNames(rnorm(12), lab2("g", 1:12)); x <- round(rnorm(96), 3)
base <- data.frame(g = g12, x = x, z = rep(round(rnorm(12), 3), each = 8), sex = rep(c("f", "m"), each = 48),
                   y = round(5 + 0.5 * x + b[g12] + rnorm(96), 4), stringsAsFactors = FALSE)
base$two <- rep(c("a", "b"), 48)
write_tsv(base, "edge_base.tsv")
add("edge_slope_ML", "edge_base.tsv", "y ~ x + (1 + x | g)", "gaussian", "ML", lmer_tight(y ~ x + (1 + x | g), base, FALSE))
add("edge_two_ML", "edge_base.tsv", "y ~ x + (1 | two)", "gaussian", "ML", lmer_tight(y ~ x + (1 | two), base, FALSE))

# ── binomial (audit A3b check_edge.R and check_scale_rep.R) ───────────
mk <- function(S, n, seed) { set.seed(seed); d <- expand.grid(k = 1:n, speaker = 1:S); d$x <- rnorm(nrow(d)); d }
bs <- mk(30, 10, 8105); bs$y <- rbinom(nrow(bs), 1, plogis(0.3 + 0.7 * bs$x)); bs$speaker <- sprintf("s%03d", bs$speaker)
write_tsv(bs[, c("y", "x", "speaker")], "bin_sd0.tsv")
add("bin_sd0", "bin_sd0.tsv", "y ~ x + (1 | speaker)", "binomial", "ML", glmer_tight(y ~ x + (1 | speaker), bs))
bl <- mk(30, 20, 8107); u <- rnorm(30, 0, 1); bl$y <- rbinom(nrow(bl), 1, plogis(0.3 + 0.7 * bl$x + u[bl$speaker]))
bl$speaker <- sprintf("s%03d", bl$speaker)
write_tsv(bl[, c("y", "x", "speaker")], "bin_slope_sd0.tsv")
add("bin_slope_sd0", "bin_slope_sd0.tsv", "y ~ x + (1 + x | speaker)", "binomial", "ML",
    glmer_tight(y ~ x + (1 + x | speaker), bl))
set.seed(7201)
d <- expand.grid(k = 1:20, speaker = 1:25); z <- rnorm(nrow(d)); u <- rnorm(25, 0, 0.7)
sl <- 0.4 * (0.3 * u / 0.7 + sqrt(0.91) * rnorm(25)); eta <- (0.5 + sl[d$speaker]) * z + u[d$speaker]
b7 <- data.frame(y = rbinom(nrow(d), 1, plogis(-0.3 + eta)), x = z, speaker = sprintf("s%03d", d$speaker))
write_tsv(b7, "bin_7201_unit.tsv")
f7 <- glmer_tight(y ~ x + (1 + x | speaker), b7)
add("bin_7201_unit", "bin_7201_unit.tsv", "y ~ x + (1 + x | speaker)", "binomial", "ML", f7)
b7r <- b7; b7r$x <- 120 + 30 * b7$x
write_tsv(b7r, "bin_7201_raw.tsv")
# Same model in other units: the reference is the unit-scale fit, carried over.
models$bin_7201_raw <- models$bin_7201_unit
models$bin_7201_raw$file <- "mixed_singular/bin_7201_raw.tsv"
models$bin_7201_raw$coef <- c(models$bin_7201_unit$coef[1] - 4 * models$bin_7201_unit$coef[2],
                              models$bin_7201_unit$coef[2] / 30)

out <- list(
    generated = format(Sys.time(), "%Y-%m-%d"),
    r_version = R.version.string,
    lme4 = as.character(packageVersion("lme4")),
    models = models)
writeLines(toJSON(out, auto_unbox = TRUE, digits = NA, pretty = TRUE),
           file.path(self_dir, "reference_mixed_singular.json"))
cat("wrote", length(models), "models to reference_mixed_singular.json\n")
