# =====================================================================
# gen_reference_external_audit.R -- references for the findings of the
# external audit of the statistical code of 2026-12-26 (audit-ledger.md).
# =====================================================================
# Run:    Rscript --vanilla gen_reference_external_audit.R
#
# Reads test/data/model_comparison/nesting.tsv, writes nested_names.tsv,
# nested_new.tsv and beta_quantiles.tsv in test/data/external_audit, and
# reference_external_audit.json. Nothing comes from Phonometrica.
#
# 02  240 responses at the quantiles (i - 0.5)/240 of Beta(0.08, 2), in random
#     order: they follow the distribution as closely as a sample can.
# 04  Slopes of GAMs with a numeric by-variable: central differences of
#     predict(type = "lpmatrix") of mgcv, at the means of the covariates.
# 05  Conditional predictions of a nested group whose factors have levels that
#     contain ':', by lme4.
# 12  Joint tests of the terms: joint_tests() of emmeans, with the degrees of
#     freedom of Satterthwaite for the mixed model. They depend neither on the
#     unit nor on the origin of the covariate.
# =====================================================================

suppressPackageStartupMessages({
    library(jsonlite)
    library(mgcv)
    library(lme4)
    library(lmerTest)
    library(emmeans)
})

self_dir <- (function() {
    args <- commandArgs(trailingOnly = FALSE)
    file_arg <- grep("^--file=", args, value = TRUE)
    if (length(file_arg) > 0L) return(normalizePath(dirname(gsub("~+~", " ", sub("^--file=", "", file_arg[1]), fixed = TRUE))))
    getwd()
})()
d <- read.delim(file.path(self_dir, "..", "..", "data", "model_comparison", "nesting.tsv"), stringsAsFactors = TRUE)
out <- list(r_version = R.version.string, mgcv = as.character(packageVersion("mgcv")))
audit_dir <- file.path(self_dir, "..", "..", "data", "external_audit")
write_tsv <- function(d, name) write.table(d, file.path(audit_dir, name), sep = "\t", row.names = FALSE, quote = FALSE)

# ── 02 ────────────────────────────────────────────────────────────────
set.seed(2)
y <- sample(qbeta(((1:240) - 0.5) / 240, 0.08, 2))
stopifnot(all(y > 0), sum(y < 1e-10) > 30)
write_tsv(data.frame(y = sprintf("%.17g", y)), "beta_quantiles.tsv")

# ── 04 ────────────────────────────────────────────────────────────────
slope <- function(formula, var) {
    m <- gam(as.formula(formula), data = d, method = "REML")
    at <- data.frame(grp = levels(d$grp)[1], x = mean(d$x), z = mean(d$z), w = mean(d$w))
    h <- 1e-3 * diff(range(d[[var]]))
    up <- down <- at
    up[[var]] <- at[[var]] + h
    down[[var]] <- at[[var]] - h
    L <- (predict(m, up, type = "lpmatrix") - predict(m, down, type = "lpmatrix")) / (2 * h)
    list(estimate = drop(L %*% coef(m)), se = sqrt(drop(L %*% vcov(m) %*% t(L))))
}
out$slopes <- list(
    same = slope("y ~ grp + s(x, by = x, k = 6, bs = 'cr')", "x"),
    other_covariate = slope("y ~ grp + s(x, by = z, k = 10, bs = 'cr') + ti(z, w, k = 4, bs = 'cr')", "x"),
    other_by = slope("y ~ grp + s(x, by = z, k = 10, bs = 'cr') + ti(z, w, k = 4, bs = 'cr')", "z"))

# ── 05 ────────────────────────────────────────────────────────────────
set.seed(5)
groups <- data.frame(school = c("a:b", "a", "u", "u", "v", "v", "w", "w"),
                     class = c("c", "b:c", "f", "g", "f", "g", "f", "g"))
n <- 8
nested <- groups[rep(seq_len(nrow(groups)), each = n), ]
nested$x <- round(rnorm(nrow(nested)), 3)
nested$y <- round(5 + 0.5 * nested$x + rep(c(-2, 2, 1, -1, 0.5, -0.5, 1.5, -1.5), each = n) + rnorm(nrow(nested), 0, 0.5), 4)
write_tsv(nested, "nested_names.tsv")
nested$group <- interaction(nested$school, nested$class, sep = "|", drop = TRUE)   # no value contains '|'
m <- lmer(y ~ x + (1 | group), data = nested)
at <- data.frame(group = paste(groups$school, groups$class, sep = "|"), x = 0)
write_tsv(rbind(data.frame(groups, x = 0), data.frame(school = "a", class = "c", x = 0)), "nested_new.tsv")   # an unseen group last
out$lme4 <- as.character(packageVersion("lme4"))
out$nested <- data.frame(groups, fit = unname(predict(m, at)))

# ── 12 ────────────────────────────────────────────────────────────────
emm_options(lmer.df = "satterthwaite")
terms_of <- function(m) {
    j <- as.data.frame(joint_tests(m))
    names(j) <- sub("F.ratio", "F", names(j), fixed = TRUE)
    data.frame(term = j[["model term"]], df1 = j$df1, df2 = j$df2, F = j$F, p = j$p.value)
}
out$emmeans <- as.character(packageVersion("emmeans"))
out$joint <- list(lm = terms_of(lm(y ~ a * z, data = d)), lmer = terms_of(lmer(y ~ a * z + (1 | g), data = d)))

# ── N7 ────────────────────────────────────────────────────────────────
# Series whose first measurement is missing in one out of two. bam() drops the
# marks of these rows (AR.start) with them: the reference is the fit in which
# the first complete row of each series is marked.
set.seed(41)
ar <- do.call(rbind, lapply(1:40, function(s) data.frame(id = sprintf("s%02d", s), t = 1:12, start = c(1, rep(0, 11)),
    y = round(rnorm(1, 0, 3) + sin(1:12 / 3) + as.numeric(arima.sim(list(ar = 0.7), 12, sd = 0.5)), 4))))
ar$y[ar$t == 1 & as.integer(sub("s", "", ar$id)) %% 2 == 0] <- NA
write_tsv(ar, "ar_missing_starts.tsv")
ar <- ar[!is.na(ar$y), ]
ar$first <- c(TRUE, ar$id[-1] != ar$id[-nrow(ar)])
m <- bam(y ~ s(t, bs = "cr", k = 6), data = ar, rho = 0.6, AR.start = ar$first, method = "REML")
out$ar <- list(loglik = as.numeric(logLik(m)), sigma2 = m$sig2, edf = sum(m$edf), se_intercept = sqrt(vcov(m)[1, 1]))

write_json(out, file.path(self_dir, "reference_external_audit.json"), auto_unbox = TRUE, digits = NA, pretty = TRUE)
