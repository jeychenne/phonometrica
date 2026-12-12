# =====================================================================
# gen_reference_posthoc_smooth.R — marginal means, contrasts and trends
# of models with smooth terms.
# =====================================================================
# Run:    Rscript --vanilla gen_reference_posthoc_smooth.R
#
# Regression tests for audit finding A7-F7 (methods-paper audit,
# 2026-12-12): emmeans, contrasts and emtrends used the parametric
# coefficients only, so that the "means" of y ~ a + s(x) were not at the
# mean of x, and the contrasts of y ~ a + s(x, by = a) were wrong. Each
# grid row now carries the basis of every smooth at the grid point (the
# covariates at their means; a by-factor slice weighted by its level in
# the row; random-effect smooths left out), as emmeans does on a gam.
#   G1  y ~ a + s(x)                 means, contrasts, slopes of x (the smooth's derivative at the mean)
#   G2  y ~ a + s(x, by = a)         means, contrasts, slopes of x by level, their contrasts
#   G3  y ~ a + s(x) + s(speaker, bs = "re")   means = predict.gam(exclude = "s(speaker)") at the grid
#   G4  yb ~ a + s(x), binomial      means and contrasts on the link scale (z, emmeans with df = Inf)
#   G5  y ~ a + te(x, z)             means (both covariates at their means), slopes of x and of z
#   G6  y ~ a + b + s(x, by = a)     means of b: the slices of s(x, by = a) averaged over a
# All fitted by REML in both programs. Slopes: mgcv's basis differentiated
# at the grid (see trend_rows), not emtrends, whose forward difference is
# off by its step times the second derivative.
# The test also checks that the mean of each level is predict() at that
# level and the means of the covariates, with re_smooths = "none":
# newdata_<case>.csv holds those rows (covariates written to 17 digits).
#
# Writes test/data/posthoc_smooth/*.csv and reference_posthoc_smooth.json.
# =====================================================================

suppressPackageStartupMessages({ library(jsonlite); library(mgcv); library(emmeans) })
emm_options(msg.interaction = FALSE, msg.nesting = FALSE)

self_dir <- (function() {
    args <- commandArgs(trailingOnly = FALSE)
    file_arg <- grep("^--file=", args, value = TRUE)
    if (length(file_arg) > 0L) return(normalizePath(dirname(gsub("~+~", " ", sub("^--file=", "", file_arg[1]), fixed = TRUE))))
    getwd()
})()
data_dir <- file.path(self_dir, "..", "..", "data", "posthoc_smooth")
dir.create(data_dir, showWarnings = FALSE, recursive = TRUE)
write_tsv <- function(d, name) {
    d[] <- lapply(d, function(v) if (is.numeric(v)) trimws(formatC(v, digits = 17, format = "g")) else v)
    write.table(d, file.path(data_dir, name), sep = "\t", quote = FALSE, row.names = FALSE)
    read.delim(file.path(data_dir, name), stringsAsFactors = FALSE)
}
byte_levels <- function(v) sort(unique(v), method = "radix")

set.seed(707)
ns <- 12; n <- 360
D <- data.frame(speaker = sample(sprintf("s%02d", 1:ns), n, TRUE), a = sample(c("k", "p", "t"), n, TRUE, c(.5, .3, .2)),
                b = sample(c("f", "m"), n, TRUE), stringsAsFactors = FALSE)
D$x <- round(rbeta(n, 2, 5), 4)
D$z <- round(runif(n, 0, 10), 3)
u <- setNames(rnorm(ns, 0, .6), sprintf("s%02d", 1:ns))
f <- function(x) sin(2 * pi * x) + 2 * x
D$y <- round(3 + 1.0 * (D$a == "p") - .7 * (D$a == "t") + 0.3 * (D$b == "m") + f(D$x) * ifelse(D$a == "t", 1.8, 1) +
             0.1 * D$z * D$x + u[D$speaker] + rnorm(n, 0, .5), 4)
D$yb <- rbinom(n, 1, plogis(-1 + 1.0 * (D$a == "p") + 1.5 * f(D$x)))
# A count, for the Bayesian post hoc test (test/statistics/bayesian/test_posthoc_mixture.phon).
D$yc <- rpois(n, exp(0.5 + 0.4 * (D$a == "p") + 0.6 * D$x + 0.5 * u[D$speaker]))
D <- write_tsv(D, "d.csv")
# The reference level of a, the other variables at 0 (the Bayesian test:
# predict() there is the intercept).
invisible(write_tsv(data.frame(a = "k", b = "f", x = 0, z = 0, speaker = "s01"), "ref0.csv"))
Dd <- D
for (v in c("a", "b", "speaker")) Dd[[v]] <- factor(Dd[[v]], levels = byte_levels(Dd[[v]]))

lcl <- function(s) if ("lower.CL" %in% names(s)) s$lower.CL else s$asymp.LCL
ucl <- function(s) if ("upper.CL" %in% names(s)) s$upper.CL else s$asymp.UCL
emm_ref <- function(e) {
    s <- as.data.frame(summary(e, infer = TRUE))
    list(levels = I(as.character(s[[1]])), estimate = I(s[[2]]), se = I(s$SE), lower = I(lcl(s)), upper = I(ucl(s)),
         df = I(ifelse(is.finite(s$df), s$df, -1)))
}
pairs_ref <- function(e, adjust = "none") {
    s <- as.data.frame(summary(pairs(e, reverse = FALSE), adjust = adjust, infer = c(FALSE, TRUE)))
    list(estimate = I(s$estimate), se = I(s$SE), stat = I(if ("t.ratio" %in% names(s)) s$t.ratio else s$z.ratio), p = I(s$p.value))
}
# Slopes: the rows of mgcv's lpmatrix at the grid, differentiated in `var`
# by central differences combined by Richardson's extrapolation (exact for
# the cubic pieces of the basis, up to rounding), the covariance Vp (as
# emmeans), t on the residual df. emtrends' forward difference is off by
# about its step times the second derivative (2e-5 to 3e-4 relative here).
trend_rows <- function(fit, var) {
    nd <- data.frame(a = factor(levels(Dd$a), levels = levels(Dd$a)), b = factor("f", levels = levels(Dd$b)), x = mean(Dd$x),
                     z = mean(Dd$z), speaker = factor("s01", levels = levels(Dd$speaker)))
    dd <- function(h) { p <- nd; m <- nd; p[[var]] <- p[[var]] + h; m[[var]] <- m[[var]] - h
        (predict(fit, p, type = "lpmatrix") - predict(fit, m, type = "lpmatrix")) / (2 * h) }
    h <- 1e-4 * diff(range(Dd[[var]]))
    (4 * dd(h / 2) - dd(h)) / 3
}
trend_ref <- function(fit, spec, var) {
    Xd <- trend_rows(fit, var)
    est <- drop(Xd %*% coef(fit)); se <- sqrt(diag(Xd %*% fit$Vp %*% t(Xd))); df <- df.residual(fit)
    list(levels = I(levels(Dd$a)), estimate = I(est), se = I(se), lower = I(est - qt(.975, df) * se), upper = I(est + qt(.975, df) * se),
         df = I(rep(df, length(est))))
}
trend_pairs_ref <- function(fit, var) {
    Xd <- trend_rows(fit, var); K <- nrow(Xd); L <- NULL
    for (i in 1:(K - 1)) for (j in (i + 1):K) L <- rbind(L, Xd[i, ] - Xd[j, ])
    est <- drop(L %*% coef(fit)); se <- sqrt(diag(L %*% fit$Vp %*% t(L))); df <- df.residual(fit)
    list(estimate = I(est), se = I(se), stat = I(est / se), p = I(2 * pt(-abs(est / se), df)))
}

ref <- list(data = "posthoc_smooth/d.csv")
mean_x <- mean(Dd$x); mean_z <- mean(Dd$z)
grid_rows <- function(name, extra = list()) {
    g <- data.frame(a = levels(Dd$a), b = "f", x = mean_x, z = mean_z, speaker = "s01", stringsAsFactors = FALSE)
    write_tsv(g, name)
    paste0("posthoc_smooth/", name)
}

fit1 <- gam(y ~ a + s(x, bs = "cr", k = 8), data = Dd, method = "REML")
ref$G1 <- list(formula = "y ~ a + s(x, bs=cr, k=8)", emm_a = emm_ref(emmeans(fit1, ~ a)), pairs_a = pairs_ref(emmeans(fit1, ~ a)),
               trend_x = trend_ref(fit1, ~ a, "x"), newdata = grid_rows("grid_G1.csv"))
fit2 <- gam(y ~ a + s(x, by = a, bs = "cr", k = 8), data = Dd, method = "REML")
e2 <- emmeans(fit2, ~ a)
ref$G2 <- list(formula = "y ~ a + s(x, by=a, bs=cr, k=8)", emm_a = emm_ref(e2), pairs_a = pairs_ref(e2, "holm"),
               trend_x = trend_ref(fit2, ~ a, "x"), pairs_trend = trend_pairs_ref(fit2, "x"), newdata = grid_rows("grid_G2.csv"))
fit3 <- gam(y ~ a + s(x, bs = "cr", k = 8) + s(speaker, bs = "re"), data = Dd, method = "REML")
g3 <- data.frame(a = factor(levels(Dd$a), levels = levels(Dd$a)), x = mean_x, speaker = factor("s01", levels = levels(Dd$speaker)))
p3 <- predict(fit3, g3, exclude = "s(speaker)", se.fit = TRUE)
df3 <- df.residual(fit3)
ref$G3 <- list(formula = "y ~ a + s(x, bs=cr, k=8) + s(speaker, bs=re)",
               emm_a = list(levels = I(levels(Dd$a)), estimate = I(as.numeric(p3$fit)), se = I(as.numeric(p3$se.fit)),
                            lower = I(as.numeric(p3$fit - qt(.975, df3) * p3$se.fit)), upper = I(as.numeric(p3$fit + qt(.975, df3) * p3$se.fit)),
                            df = I(rep(df3, 3))), newdata = grid_rows("grid_G3.csv"))
fit4 <- gam(yb ~ a + s(x, bs = "cr", k = 8), data = Dd, family = binomial, method = "REML")
e4 <- emmeans(fit4, ~ a, df = Inf)
ref$G4 <- list(formula = "yb ~ a + s(x, bs=cr, k=8)", emm_a = emm_ref(e4), pairs_a = pairs_ref(e4), newdata = grid_rows("grid_G4.csv"))
fit5 <- gam(y ~ a + te(x, z, bs = "cr", k = c(5, 5)), data = Dd, method = "REML")
ref$G5 <- list(formula = "y ~ a + te(x, z, k=c(5, 5))", emm_a = emm_ref(emmeans(fit5, ~ a)), pairs_a = pairs_ref(emmeans(fit5, ~ a)),
               trend_x = trend_ref(fit5, ~ a, "x"), trend_z = trend_ref(fit5, ~ a, "z"), newdata = grid_rows("grid_G5.csv"))
fit6 <- gam(y ~ a + b + s(x, by = a, bs = "cr", k = 8), data = Dd, method = "REML")
ref$G6 <- list(formula = "y ~ a + b + s(x, by=a, bs=cr, k=8)", emm_b = emm_ref(emmeans(fit6, ~ b)), pairs_b = pairs_ref(emmeans(fit6, ~ b)),
               emm_a = emm_ref(emmeans(fit6, ~ a)))
ref$mean_x <- mean_x
ref$mean_z <- mean_z
# Smoothing parameters of mgcv (log10), to separate the grid from the fit
# in a check by hand (not used by the test).
ref$log10_sp <- list(G1 = I(log10(fit1$sp)), G2 = I(log10(fit2$sp)), G4 = I(log10(fit4$sp)), G5 = I(log10(fit5$sp)))

out <- file.path(self_dir, "reference_posthoc_smooth.json")
writeLines(toJSON(ref, auto_unbox = TRUE, digits = NA, pretty = TRUE), out)
cat("wrote", out, "\n")
