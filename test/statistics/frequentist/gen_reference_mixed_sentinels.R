# =====================================================================
# gen_reference_mixed_sentinels.R — mixed-model fits that used to end on
# an invalid point and be reported as converged.
# =====================================================================
# Run:    Rscript --vanilla gen_reference_mixed_sentinels.R
#
# Regression test for audit finding A3b-F4 (methods-paper audit,
# 2026-12-11). The value the inner solvers return to reject a point
# (1e10, 1e30) could be the value at which the optimiser stopped; it was
# then reported as the log-likelihood, with NaN covariance parameters,
# standard errors of 0 and p-values of 1, and converged = true. Or a
# variance component collapsed to zero during the search and the fit was
# returned as converged far below a nested model. One case per outcome:
#
#   bin_f2_20    logistic, y ~ x + (1 + x | speaker), x = 1500 + 300 z
#                (F2 in Hz), dataset 20 of the audit's check_scale_rep.R:
#                log-likelihood -1e30, SE 0 and 0, p 1 and 1, SDs NaN.
#                Reference: glmer (tight) on the unit scale, carried over
#                to x; the maximum is a boundary fit (correlation +1).
#   beta_nan     beta, y ~ cond + (1 | speaker) + (1 | item), dataset 25
#                of the cell beta_crossed of the audit's sim_cells.R:
#                log-likelihood NaN, item SD 0, SE 0, p 1. Reference:
#                glmmTMB.
#   nb_pois_2,   negative binomial, y ~ x + (1 | speaker), counts that are
#   nb_under_1   Poisson (pois_2) or underdispersed (under_1), cases of the
#                audit's check_negbin.R: log-likelihood -1e30, theta = Inf.
#   nb_under_5   the same design (under_5): random-intercept SD 2e-55,
#                log-likelihood -1300.77, 112 below the Poisson mixed fit
#                of the same data, which the negative binomial nests.
#                For these three the supremum of the NB likelihood is the
#                Poisson maximum (theta -> Inf); its reference is the
#                Poisson mixed fit (glmmTMB). Whether theta can reach that
#                limit is audit A1-F3, not fixed here: the test accepts a
#                fit that does not, provided it says so (converged =
#                false and a warning) instead of returning a sentinel or
#                a collapsed fit as converged.
#
# Nothing comes from Phonometrica.
# =====================================================================

suppressPackageStartupMessages({
    library(jsonlite)
    library(lme4)
    library(glmmTMB)
})

self_dir <- (function() {
    args <- commandArgs(trailingOnly = FALSE)
    file_arg <- grep("^--file=", args, value = TRUE)
    if (length(file_arg) > 0L) return(normalizePath(dirname(gsub("~+~", " ", sub("^--file=", "", file_arg[1]), fixed = TRUE))))
    getwd()
})()
data_dir <- file.path(self_dir, "..", "..", "data", "mixed_sentinels")
dir.create(data_dir, showWarnings = FALSE, recursive = TRUE)
invisible(Sys.setlocale("LC_COLLATE", "C"))

# The audit wrote these datasets with 15 significant digits; the same
# formatting is kept so that the files are the audit's, byte for byte
# (the failures they reproduce depend on the last digits).
write_tsv15 <- function(d, file, fmt = TRUE) {
    if (fmt) d <- format(d, digits = 15)
    write.table(d, file.path(data_dir, file), sep = "\t", quote = FALSE, row.names = FALSE)
}
lab <- function(prefix, i, width = 3) paste0(prefix, formatC(i, width = width, flag = "0"))
models <- list()

# ── bin_f2_20 (check_scale_rep.R, cell bin_f2, r = 20) ────────────────
set.seed(7200 + 20)
d <- expand.grid(k = 1:20, speaker = 1:25); z <- rnorm(nrow(d)); u <- rnorm(25, 0, 0.7)
sl <- 0.4 * (0.3 * u / 0.7 + sqrt(0.91) * rnorm(25)); eta <- (0.5 + sl[d$speaker]) * z + u[d$speaker]
y <- rbinom(nrow(d), 1, plogis(-0.3 + eta))
c0 <- 1500; s0 <- 300
write_tsv15(data.frame(y = y, x = c0 + s0 * z, speaker = lab("s", d$speaker)), "bin_f2_20.tsv")
# The maximum is on the boundary (correlation +1; glmmTMB stops with
# "singular convergence"), so the reference is glmer with tight
# tolerances, on the unit scale, carried over to x. The SE of a boundary
# fit depends on how the covariance parameters are treated (glmer: Var(β)
# at the estimates; Phonometrica falls back to the same conditional form
# when the joint Hessian is singular), hence the looser tolerance.
f <- suppressMessages(glmer(y ~ z + (1 + z | speaker), data.frame(y = y, z = z, speaker = lab("s", d$speaker)),
                            family = binomial,
                            control = glmerControl(optimizer = "bobyqa", optCtrl = list(rhoend = 1e-10, maxfun = 1e5))))
stopifnot(isSingular(f))
T2 <- matrix(c(1, -c0 / s0, 0, 1 / s0), 2, byrow = TRUE)
b <- unname(fixef(f)); V <- as.matrix(vcov(f)); D <- as.matrix(VarCorr(f)$speaker)
attr(D, "stddev") <- NULL; attr(D, "correlation") <- NULL
Dr <- T2 %*% D %*% t(T2); Vr <- T2 %*% V %*% t(T2)
models$bin_f2_20 <- list(file = "mixed_sentinels/bin_f2_20.tsv", family = "binomial",
    formula = "y ~ x + (1 + x | speaker)", kind = "reference", singular = TRUE,
    loglik = as.numeric(logLik(f)), coef = drop(T2 %*% b), se = sqrt(diag(Vr)), ranef_sd = sqrt(diag(Dr)),
    tol_loglik = 1e-4, tol_se = 0.05, tol_sd = 0.01)

# ── beta_nan (sim_cells.R, cell beta_crossed, r = 25) ─────────────────
rbeta_open <- function(n, a, b, eps = 1e-12) {
    y <- rbeta(n, a, b)
    repeat { bad <- y < eps | y > 1 - eps; if (!any(bad)) break; y[bad] <- rbeta(sum(bad), a[bad], b[bad]) }
    y
}
set.seed(360000 + 25)
I <- 15; S <- 20
d <- expand.grid(item = 1:I, speaker = 1:S); d$cond <- ifelse((d$item + d$speaker) %% 2 == 0, 0.5, -0.5)
eta <- -1.5 + 0.4 * d$cond + rnorm(S, 0, 0.5)[d$speaker] + rnorm(I, 0, 0.4)[d$item]
m <- plogis(eta)
bd <- data.frame(y = rbeta_open(length(eta), m * 5, (1 - m) * 5), cond = d$cond,
                 speaker = lab("s", d$speaker), item = lab("w", d$item))
write_tsv15(bd, "beta_crossed_25.tsv", fmt = FALSE)
f <- glmmTMB(y ~ cond + (1 | speaker) + (1 | item), bd, family = beta_family())
stopifnot(f$fit$convergence == 0, isTRUE(f$sdr$pdHess))
vc <- VarCorr(f)$cond
models$beta_nan <- list(file = "mixed_sentinels/beta_crossed_25.tsv", family = "beta",
    formula = "y ~ cond + (1 | speaker) + (1 | item)", kind = "reference",
    loglik = as.numeric(logLik(f)), coef = unname(fixef(f)$cond), se = unname(sqrt(diag(as.matrix(vcov(f)$cond)))),
    ranef_sd = unname(c(attr(vc$speaker, "stddev"), attr(vc$item, "stddev"))),
    # Beta SEs are from the expected information (audit A1-F10, A3b-F2),
    # a few per cent from glmmTMB's observed-information SEs.
    singular = FALSE, tol_loglik = 1e-3, tol_se = 0.05, tol_sd = 0.02)

# ── negative binomial on counts that are not overdispersed ────────────
simnb <- function(seed, kind) {
    set.seed(seed)
    S <- 30; I <- 1; reps <- 20
    d <- expand.grid(rep = seq_len(reps), item = seq_len(I), speaker = seq_len(S))
    d$x <- rnorm(nrow(d)); us <- rnorm(S, 0, 0.7); ui <- 0
    sl <- 0 * (0 * us / 0.7 + sqrt(1 - 0^2) * rnorm(S))
    eta <- 1 + (0.5 + sl[d$speaker]) * d$x + us[d$speaker] + ui
    y <- switch(kind, pois = rpois(nrow(d), exp(eta)), under = rbinom(nrow(d), 12, plogis(eta - 1.5)))
    data.frame(y = y, x = d$x, speaker = lab("s", d$speaker), item = lab("w", d$item),
               g = c("a", "b", "c")[1 + (d$item + d$rep) %% 3])
}
for (cs in list(list("nb_pois_2", 5312, "pois"), list("nb_under_1", 5321, "under"), list("nb_under_5", 5325, "under"))) {
    nd <- simnb(cs[[2]], cs[[3]])
    file <- paste0(cs[[1]], ".tsv"); write_tsv15(nd, file)
    fp <- glmmTMB(y ~ x + (1 | speaker), nd, family = poisson())
    stopifnot(fp$fit$convergence == 0, isTRUE(fp$sdr$pdHess))
    models[[cs[[1]]]] <- list(file = paste0("mixed_sentinels/", file), family = "negbin",
        formula = "y ~ x + (1 | speaker)", kind = "poisson_limit",
        loglik_poisson = as.numeric(logLik(fp)), coef_poisson = unname(fixef(fp)$cond),
        sd_poisson = unname(attr(VarCorr(fp)$cond$speaker, "stddev")))
}

out <- list(
    generated = format(Sys.time(), "%Y-%m-%d"),
    r_version = R.version.string,
    lme4 = as.character(packageVersion("lme4")),
    glmmTMB = as.character(packageVersion("glmmTMB")),
    models = models)
writeLines(toJSON(out, auto_unbox = TRUE, digits = NA, pretty = TRUE),
           file.path(self_dir, "reference_mixed_sentinels.json"))
cat("wrote", length(models), "models to reference_mixed_sentinels.json\n")
