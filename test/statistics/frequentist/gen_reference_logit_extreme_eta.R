# =====================================================================
# gen_reference_logit_extreme_eta.R — logistic regression with fitted
# linear predictors beyond ±25, on both codings of the response.
# =====================================================================
# Run:    Rscript --vanilla gen_reference_logit_extreme_eta.R
#
# Regression test for audit finding A1-F7 (methods-paper audit,
# 2026-12-10; fix batch 5). The Bernoulli log-likelihood clamped μ to
# [1e-10, 1 − 1e-10] (|η| ≤ 23.03), while the IRLS score and weight did
# not; dμ/dη = μ(1 − μ) lost precision for positive η from η ≈ 20 and was
# 0 from 36.8 (for positive η only: the two codings of the response were
# not treated alike); the mixed-model engine clamped η to ±30 in one of its
# solvers only. Now every quantity is computed from η, accurately for
# every η, with no clamp, in every fitting path.
#
# Data: n = 6000, x uniform on [−20, 20], 20 groups g with effects
# u_g ~ N(0, 1), y ~ Bernoulli(plogis(0.3 + 2.5x + u_g)), and two misclassified points at x = 19 (y = 0) and x = −19.5
# (y = 1), whose fitted η is about +34.8 and −35.2 at the maximum. The
# response is given three ways: y (0/1), 1 − y (the other coding), and a
# text variable "outcome" ("no"/"yes"). A random-intercept model y ~ x +
# (1|g) is fitted as well.
#
# Reference, fixed effects: Newton–Raphson in double precision with every
# quantity computed from η (log μ = −log(1 + e^{−η}), μ(1 − μ) =
# plogis(η) plogis(−η)), to convergence (step < 1e-13); log-likelihood
# Σ y log μ + (1 − y) log(1 − μ) in η; standard errors from (X'WX)⁻¹ with
# these weights. (R's glm cannot be the reference here: its deviance and
# logLik are computed from μ, which is inaccurate at these η, and it does
# not converge to its tolerance.) Random intercept: glmmTMB (binomial,
# Laplace), whose Bernoulli density is computed on the logit scale.
# Writes test/data/logit_extreme_eta/*.csv and reference_logit_extreme_eta.json.
# =====================================================================

suppressPackageStartupMessages({ library(jsonlite); library(glmmTMB) })

self_dir <- (function() {
    args <- commandArgs(trailingOnly = FALSE)
    file_arg <- grep("^--file=", args, value = TRUE)
    if (length(file_arg) > 0L) return(normalizePath(dirname(gsub("~+~", " ", sub("^--file=", "", file_arg[1]), fixed = TRUE))))
    getwd()
})()
data_dir <- file.path(self_dir, "..", "..", "data", "logit_extreme_eta")
dir.create(data_dir, showWarnings = FALSE, recursive = TRUE)

write_csv17 <- function(d, name) {
    d[] <- lapply(d, function(v) if (is.numeric(v)) trimws(formatC(v, digits = 17, format = "g")) else v)
    write.table(d, file.path(data_dir, name), sep = "\t", quote = FALSE, row.names = FALSE)
    read.delim(file.path(data_dir, name), stringsAsFactors = FALSE)
}

newton <- function(X, y) {
    b <- rep(0, ncol(X))
    for (it in 1:200) {
        e <- drop(X %*% b); mu <- plogis(e); mu1 <- plogis(-e)
        s <- crossprod(X, y * mu1 - (1 - y) * mu)
        d <- solve(crossprod(X * sqrt(mu * mu1)), s)
        b <- b + drop(d)
        if (max(abs(d)) < 1e-13 * max(1, max(abs(b)))) break
    }
    e <- drop(X %*% b)
    list(coef = b, se = sqrt(diag(solve(crossprod(X * sqrt(plogis(e) * plogis(-e)))))),
         loglik = sum(y * plogis(e, log.p = TRUE) + (1 - y) * plogis(-e, log.p = TRUE)), eta = e)
}

set.seed(1)
n <- 6000; x <- runif(n, -20, 20); gi <- rep(1:20, length.out = n + 2); u <- rnorm(20, 0, 1)
y <- rbinom(n, 1, plogis(0.3 + 2.5 * x + u[gi[1:n]]))
x <- c(x, 19, -19.5); y <- c(y, 0, 1)
g <- sprintf("g%02d", gi)
d <- write_csv17(data.frame(y = y, y1 = 1 - y, outcome = ifelse(y == 1, "yes", "no"), x = x, g = g,
                            stringsAsFactors = FALSE), "logit_extreme_eta.csv")
X <- cbind(1, d$x)
f0 <- newton(X, d$y)
f1 <- newton(X, d$y1)
stopifnot(max(abs(f0$eta)) > 25, sum((d$y == 0 & f0$eta > 25) | (d$y == 1 & f0$eta < -25)) == 2)
ref <- list(data = "logit_extreme_eta/logit_extreme_eta.csv",
            fixed = list(y = list(formula = "y ~ x", coef = I(f0$coef), se = I(f0$se), loglik = f0$loglik),
                         y1 = list(formula = "y1 ~ x", coef = I(f1$coef), se = I(f1$se), loglik = f1$loglik),
                         outcome = list(formula = "outcome ~ x", coef = I(f0$coef), se = I(f0$se), loglik = f0$loglik)),
            max_abs_eta = max(abs(f0$eta)), eta_misclassified = I(tail(f0$eta, 2)))
ctl <- glmmTMBControl(optCtrl = list(iter.max = 1e4, eval.max = 1e4))
for (resp in c("y", "y1")) {
    m <- glmmTMB(as.formula(paste(resp, "~ x + (1 | g)")), d, family = binomial, control = ctl)
    ref$mixed[[resp]] <- list(formula = paste(resp, "~ x + (1|g)"), coef = I(unname(fixef(m)$cond)),
                              se = I(unname(sqrt(diag(vcov(m)$cond)))),
                              sd = attr(VarCorr(m)$cond$g, "stddev")[[1]], loglik = as.numeric(logLik(m)))
}
ref$meta <- list(R_version = R.version$version.string, glmmTMB = as.character(packageVersion("glmmTMB")),
                 generated = format(Sys.time(), "%Y-%m-%d %H:%M:%S %Z"))
out <- file.path(self_dir, "reference_logit_extreme_eta.json")
writeLines(toJSON(ref, auto_unbox = TRUE, digits = NA, pretty = TRUE), out)
cat("wrote", out, "\n")
