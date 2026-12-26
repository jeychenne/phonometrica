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

# ── N8 ────────────────────────────────────────────────────────────────
# Marginal and conditional R2 of mixed models: formulas of Nakagawa & Schielzeth
# (2013), Johnson (2014: mean variance of the random part) and Nakagawa, Johnson
# & Schielzeth (2017: residual variance on the scale of the link; expected count
# of a lognormal), from the estimates of lme4 and glmmTMB. Variances with n.
suppressMessages(library(glmmTMB))
set.seed(5)
r <- data.frame(g = rep(sprintf("s%02d", 1:20), each = 15), x = round(rnorm(300), 3), logdur = round(rnorm(300), 3))
r$cnt <- rpois(300, exp(1 + 0.15 * r$x + rep(rnorm(20, 0, 0.4), each = 15) + r$logdur))
r$bin <- rbinom(300, 1, plogis(0.6 * r$x + rep(rnorm(20, 0, 0.7), each = 15)))
r$diff <- round(1 + 0.2 * r$x + rep(rnorm(20, 0, 0.3), each = 15) + rep(rnorm(20, 0, 0.2), each = 15) * r$x + rnorm(300, 0, 0.5), 4)
r$off <- 3 * r$logdur
r$y <- r$diff + r$off
write_tsv(r, "r2.tsv")
varn <- function(v) mean((v - mean(v))^2)
r2 <- function(m, random, residual) {   # residual: a number, or a function of the variance of the random part
    X <- if (inherits(m, "glmmTMB")) model.matrix(m) else getME(m, "X")
    f <- varn(drop(X %*% if (inherits(m, "glmmTMB")) fixef(m)$cond else fixef(m)))
    e <- if (is.function(residual)) residual(drop(X %*% fixef(m)$cond), random) else residual
    list(marginal = f / (f + random + e), conditional = (f + random) / (f + random + e))
}
log_link <- function(offset) function(eta, random) log1p(1 / exp(mean(eta + offset) + (varn(eta + offset) + random) / 2))
m1 <- lmer(diff ~ x + (1 | g), data = r)
m2 <- lmer(diff ~ x + (1 + x | g), data = r)
m3 <- glmmTMB(bin ~ x + (1 | g), data = r, family = binomial)
m4 <- glmmTMB(cnt ~ x + (1 | g), data = r, family = poisson)
m5 <- glmmTMB(cnt ~ x + offset(logdur) + (1 | g), data = r, family = poisson)
Z <- cbind(1, r$x)
out$r2 <- list(
    intercept = r2(m1, VarCorr(m1)$g[1], sigma(m1)^2),
    slope = r2(m2, sum(diag(Z %*% VarCorr(m2)$g[1:2, 1:2] %*% t(Z))) / 300, sigma(m2)^2),
    binomial = r2(m3, VarCorr(m3)$cond$g[1], pi^2 / 3),
    poisson = r2(m4, VarCorr(m4)$cond$g[1], log_link(0)),
    offset = r2(m5, VarCorr(m5)$cond$g[1], log_link(r$logdur)))

# ── N10b ──────────────────────────────────────────────────────────────
# R2 of a GAM with an offset: that of the same model of the difference (the
# r.sq of gam() with the offset includes the variance of the offset).
g1 <- gam(diff ~ s(x, bs = "cr", k = 8), data = r, method = "REML")
g2 <- gam(y ~ s(x, bs = "cr", k = 8) + offset(off), data = r, method = "REML")
stopifnot(abs(sum(g1$edf) - sum(g2$edf)) < 1e-4, summary(g2)$r.sq > 0.9)
out$r2_gam <- list(r2 = 1 - sum(residuals(g1)^2) / sum((r$diff - mean(r$diff))^2), adj_r2 = summary(g1)$r.sq)

# ── N10a ─────────────────────────────────────────────────────────────
# AIC and BIC with the EDF corrected for the uncertainty of the smoothing
# parameters. The strict tolerance matters where a smoothing parameter is nearly
# unidentified: with the default one, gam() stops where the correction can still
# change by 0.06.
set.seed(3)
a <- data.frame(x = round(runif(240), 4), z = round(runif(240), 4), g = rep(sprintf("g%02d", 1:12), each = 20), f = sample(c("a", "b"), 240, TRUE))
eta <- sin(5 * a$x) + 0.5 * (a$f == "b") * a$x + rep(rnorm(12, 0, .4), each = 20)
a$y <- round(2 + eta + rnorm(240, 0, .6), 4); a$cnt <- rpois(240, exp(.7 + .6 * eta)); a$bin <- rbinom(240, 1, plogis(1.5 * eta))
a$nb <- rnbinom(240, mu = exp(1 + .6 * eta), size = 2); a$be <- round(pmin(pmax(rbeta(240, plogis(eta) * 8, (1 - plogis(eta)) * 8), 1e-4), 1 - 1e-4), 5)
a$st <- round(2 + eta + .4 * rt(240, 4), 4)
write_tsv(a, "gam_aic.tsv")
a$f <- factor(a$f); a$g <- factor(a$g)
rhs <- c(by = "f + s(x, by = f, bs = 'cr') + s(z, bs = 'cr')", random = "s(x, bs = 'cr') + s(g, bs = 're')", tensor = "te(x, z, bs = 'cr', k = 5)")
fams <- list(y = gaussian(), cnt = poisson(), bin = binomial(), nb = nb(), be = betar(), st = scat())
out$gam_aic <- lapply(setNames(nm = names(fams)), function(v) lapply(as.list(rhs), function(k) {
    m <- gam(as.formula(paste(v, "~", k)), data = a, family = fams[[v]], method = "REML", control = gam.control(epsilon = 1e-10, newton = list(conv.tol = 1e-9)))
    list(aic = AIC(m), bic = BIC(m), correction = attr(logLik(m), "df") - sum(m$edf) - if (is.null(m$family$n.theta)) as.numeric(m$scale.estimated) else m$family$n.theta) }))
m <- gam(y ~ s(x, bs = "cr") + s(g, bs = "re"), data = a, method = "ML")
out$gam_aic_ml <- list(aic = AIC(m), bic = BIC(m))

# ── 11 ────────────────────────────────────────────────────────────────
# Autocorrelation of residuals within series of 3 to 12 rows, from the list of
# the pairs of each lag (tools/test_effects_tab.cpp). `joined` is acf() on all rows.
set.seed(11)
a <- do.call(rbind, lapply(1:30, function(s) { L <- 3 + s %% 10
    data.frame(id = sprintf("t%02d", s), r = round(0.3 + as.numeric(arima.sim(list(ar = 0.6), L)), 4)) }))
a$pos <- seq_len(nrow(a))
dev <- a$r - mean(a$r)
within <- t(sapply(0:8, function(k) { i <- which(a$pos + k <= nrow(a)); i <- i[a$id[i] == a$id[i + k]]
    c(pairs = length(i), within = mean(dev[i] * dev[i + k]) / mean(dev^2)) }))
write_tsv(a[c("id", "r")], "acf.tsv")
write_tsv(data.frame(lag = 0:8, within, joined = acf(a$r, plot = FALSE, lag.max = 8)$acf[, 1, 1]), "acf_expected.tsv")

write_json(out, file.path(self_dir, "reference_external_audit.json"), auto_unbox = TRUE, digits = NA, pretty = TRUE)
