# =====================================================================
# gen_reference_mixed_units.R — mixed models with random slopes whose
# predictor is measured in different units, against lme4 and glmmTMB.
# =====================================================================
# Run:    Rscript --vanilla gen_reference_mixed_units.R
#
# Regression test for audit findings A3a-F1 and A3b-F1 (methods-paper
# audit, 2026-12-11). A random slope for x enters the model as x_i b_j,
# b_j ~ N(0, sd^2); measuring x in other units (x' = c + s x) gives the
# same model, with the slope, its SE and its SD divided by s. The engine
# started every slope SD at a tenth of the intercept variance in units of
# y per unit of x, whatever the scale of x, so that:
#   * sleepstudy with Days/100 as the slope predictor ended 4.43
#     log-likelihood units below lme4 under ML, and with an error (non-
#     finite state, a message about priors) under REML and with Days/1000;
#   * a logistic model y ~ x + (1 + x | speaker) with x = 120 + 30 z
#     (duration in ms) stopped with the slope SD at 1e-12 and reported
#     convergence, up to 9 log-likelihood units below the maximum.
#
# Cases (data in test/data/mixed_units/):
#   sleep      lme4's sleepstudy, Reaction ~ X + (1 + X | Subject), X =
#              Days, Days/100, Days/1000, ML and REML. Reference: lme4
#              with tight tolerances (bobyqa rhoend 1e-10 and nloptwrap
#              1e-12, best of the two), each unit fitted by lme4 itself.
#   crossed    simulated speakers x items, two slope predictors in two
#              random terms: y ~ x1 + x2 + (1 + x1 + x2 | speaker) +
#              (1 + x1 | item), fitted with (x1, x2) on unit scale and as
#              (0.08 + 0.02 x1, 1500 + 300 x2) (seconds and Hz, not
#              centred), ML and REML. Reference: lme4 (tight) on the unit
#              scale, carried over to the other units exactly (ML log-
#              likelihood unchanged; REML shifted by -log|det A| for
#              X_raw = X_unit A; coefficients and SDs transformed).
#   bin, pois, beta, student, negbin
#              y ~ x + (1 + x | speaker), 25 speakers x 20, the design of
#              the audit's check_scale_rep.R (seeds 7201...), fitted with
#              x on unit scale and as 120 + 30 x. Reference: glmmTMB on
#              the unit scale, carried over to x = 120 + 30 z. Three
#              logistic datasets (the family where the fits collapsed),
#              one of each other family. For the negative binomial the
#              reference is lme4::glmer.nb: Phonometrica's Laplace log-
#              determinant uses the expected weights, as glmer.nb does
#              and glmmTMB does not (audit A3b-F3).
# `singular` records whether lme4 says the fit is on the boundary
# (isSingular): the ML fit of the crossed design is (a correlation
# matrix of rank 2), and the test expects the boundary warning there.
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
data_dir <- file.path(self_dir, "..", "..", "data", "mixed_units")
dir.create(data_dir, showWarnings = FALSE, recursive = TRUE)
invisible(Sys.setlocale("LC_COLLATE", "C"))   # byte-order levels, as Phonometrica sorts them

write_tsv <- function(d, file) {
    d[] <- lapply(d, function(v) if (is.numeric(v)) formatC(v, digits = 17, format = "g") else as.character(v))
    write.table(d, file.path(data_dir, file), sep = "\t", quote = FALSE, row.names = FALSE)
}

lmer_tight <- function(form, data, REML) {
    quiet <- function(e) suppressMessages(suppressWarnings(e))
    ctl <- function(opt, oc) lmerControl(optimizer = opt, optCtrl = oc, calc.derivs = FALSE,
                                         check.conv.singular = "ignore")
    fits <- list(
        quiet(lmer(form, data, REML = REML, control = ctl("bobyqa", list(rhoend = 1e-10, maxfun = 1e6)))),
        quiet(lmer(form, data, REML = REML, control = ctl("nloptwrap", list(xtol_abs = 1e-12, ftol_abs = 1e-12,
                                                                           xtol_rel = 0, ftol_rel = 0, maxeval = 1e6)))))
    crit <- sapply(fits, function(f) lme4:::devCrit(f, REML = REML))
    fits[[which.min(crit)]]
}

# SDs of the random effects, term by term in formula order, as Phonometrica
# lists them in ranef_sd (residual SD last for Gaussian models).
cov_list_lmer <- function(f) {
    vc <- VarCorr(f)
    lapply(vc, function(m) { m <- as.matrix(m); attr(m, "stddev") <- NULL; attr(m, "correlation") <- NULL; m })
}

models <- list()

# ── sleepstudy ────────────────────────────────────────────────────────
d <- lme4::sleepstudy
d$Subject <- paste0("S", d$Subject)
d$Days100 <- d$Days / 100
d$Days1000 <- d$Days / 1000
write_tsv(d[, c("Reaction", "Days", "Days100", "Days1000", "Subject")], "sleepstudy_units.tsv")
for (x in c("Days", "Days100", "Days1000")) {
    for (method in c("ML", "REML")) {
        form <- as.formula(sprintf("Reaction ~ %s + (1 + %s | Subject)", x, x))
        f <- lmer_tight(form, d, method == "REML")
        D <- cov_list_lmer(f)$Subject
        models[[sprintf("sleep_%s_%s", x, method)]] <- list(
            file = "mixed_units/sleepstudy_units.tsv", family = "gaussian", method = method,
            formula = sprintf("Reaction ~ %s + (1 + %s | Subject)", x, x),
            loglik = as.numeric(logLik(f)), coef = unname(fixef(f)), se = unname(sqrt(diag(as.matrix(vcov(f))))),
            ranef_sd = c(sqrt(diag(D)), sigma(f)), singular = isSingular(f))
    }
}

# ── crossed, two slope predictors ─────────────────────────────────────
set.seed(7401)
S <- 20; I <- 16
cr <- expand.grid(item = seq_len(I), speaker = seq_len(S))
cr$z1 <- rnorm(nrow(cr)); cr$z2 <- rnorm(nrow(cr))
Ls <- t(chol(matrix(c(400, 60, -40, 60, 100, 10, -40, 10, 64), 3)))
us <- t(Ls %*% matrix(rnorm(3 * S), 3))
Li <- t(chol(matrix(c(225, 30, 30, 36), 2)))
ui <- t(Li %*% matrix(rnorm(2 * I), 2))
cr$y <- 500 + 30 * cr$z1 - 15 * cr$z2 + us[cr$speaker, 1] + us[cr$speaker, 2] * cr$z1 + us[cr$speaker, 3] * cr$z2 +
        ui[cr$item, 1] + ui[cr$item, 2] * cr$z1 + rnorm(nrow(cr), 0, 25)
cr$speaker <- sprintf("s%02d", cr$speaker); cr$item <- sprintf("w%02d", cr$item)
c1 <- 0.08; s1 <- 0.02; c2 <- 1500; s2 <- 300
cr$x1 <- c1 + s1 * cr$z1; cr$x2 <- c2 + s2 * cr$z2
write_tsv(data.frame(y = cr$y, x1 = cr$z1, x2 = cr$z2, speaker = cr$speaker, item = cr$item), "crossed_unit.tsv")
write_tsv(data.frame(y = cr$y, x1 = cr$x1, x2 = cr$x2, speaker = cr$speaker, item = cr$item), "crossed_raw.tsv")
form_cr <- "y ~ x1 + x2 + (1 + x1 + x2 | speaker) + (1 + x1 | item)"
cu <- data.frame(y = cr$y, x1 = cr$z1, x2 = cr$z2, speaker = cr$speaker, item = cr$item)
# u_raw = T u_unit for the coefficients on (1, x1, x2), and beta_raw = T beta_unit.
T3 <- matrix(c(1, -c1 / s1, -c2 / s2, 0, 1 / s1, 0, 0, 0, 1 / s2), 3, byrow = TRUE)
T2 <- matrix(c(1, -c1 / s1, 0, 1 / s1), 2, byrow = TRUE)
for (method in c("ML", "REML")) {
    f <- lmer_tight(as.formula(form_cr), cu, method == "REML")
    D <- cov_list_lmer(f)
    b <- unname(fixef(f)); V <- as.matrix(vcov(f))
    models[[sprintf("crossed_unit_%s", method)]] <- list(
        file = "mixed_units/crossed_unit.tsv", family = "gaussian", method = method, formula = form_cr,
        loglik = as.numeric(logLik(f)), coef = b, se = unname(sqrt(diag(V))),
        ranef_sd = c(sqrt(diag(D$speaker)), sqrt(diag(D$item)), sigma(f)), singular = isSingular(f))
    Ds <- T3 %*% D$speaker %*% t(T3); Di <- T2 %*% D$item %*% t(T2); Vr <- T3 %*% V %*% t(T3)
    shift <- if (method == "REML") -log(abs(det(solve(T3)))) else 0
    models[[sprintf("crossed_raw_%s", method)]] <- list(
        file = "mixed_units/crossed_raw.tsv", family = "gaussian", method = method, formula = form_cr,
        loglik = as.numeric(logLik(f)) + shift, coef = drop(T3 %*% b), se = sqrt(diag(Vr)),
        ranef_sd = c(sqrt(diag(Ds)), sqrt(diag(Di)), sigma(f)), singular = isSingular(f))
}

# ── non-Gaussian families, one random slope ───────────────────────────
# The design of the audit's check_scale_rep.R.
sim <- function(fam, seed) {
    set.seed(seed); n <- 20; S <- 25
    d <- expand.grid(k = 1:n, speaker = 1:S); z <- rnorm(nrow(d)); u <- rnorm(S, 0, 0.7)
    sl <- 0.4 * (0.3 * u / 0.7 + sqrt(0.91) * rnorm(S)); eta <- (0.5 + sl[d$speaker]) * z + u[d$speaker]
    y <- switch(fam, binomial = rbinom(nrow(d), 1, plogis(-0.3 + eta)), poisson = rpois(nrow(d), exp(1 + eta)),
                negbin = rnbinom(nrow(d), size = 2, mu = exp(1 + eta)),
                beta = { m <- plogis(-0.5 + eta); rbeta(nrow(d), m * 8, (1 - m) * 8) },
                student = 1 + eta + 0.8 * rt(nrow(d), 4))
    data.frame(y = y, z = z, speaker = sprintf("s%03d", d$speaker))
}
tmb_family <- list(binomial = binomial(), poisson = poisson(), negbin = nbinom2(), beta = beta_family(), student = t_family())
# Seeds 7202-7204 of the logistic cell (7201 is a boundary fit, with a
# correlation of +1 in lme4 and glmmTMB: it is in test_mixed_singular),
# and the first seed from 7202 on whose glmmTMB fit is interior for the
# other families.
cases <- list(bin_2 = list("binomial", 7202), bin_3 = list("binomial", 7203), bin_4 = list("binomial", 7204),
              pois = list("poisson", 7202), beta = list("beta", 7202), student = list("student", 7202),
              negbin = list("negbin", 7202))
c0 <- 120; s0 <- 30
T2 <- matrix(c(1, -c0 / s0, 0, 1 / s0), 2, byrow = TRUE)
for (nm in names(cases)) {
    fam <- cases[[nm]][[1]]
    seed <- cases[[nm]][[2]]
    repeat {
        dd <- sim(fam, seed)
        f <- suppressWarnings(glmmTMB(y ~ z + (1 + z | speaker), dd, family = tmb_family[[fam]]))
        if (f$fit$convergence == 0 && isTRUE(f$sdr$pdHess)) break
        stopifnot(!startsWith(nm, "bin_"))
        seed <- seed + 1
    }
    write_tsv(data.frame(y = dd$y, x = dd$z, speaker = dd$speaker), sprintf("%s_unit.tsv", nm))
    write_tsv(data.frame(y = dd$y, x = c0 + s0 * dd$z, speaker = dd$speaker), sprintf("%s_raw.tsv", nm))
    b <- unname(fixef(f)$cond); V <- as.matrix(vcov(f)$cond); D <- VarCorr(f)$cond$speaker
    attr(D, "stddev") <- NULL; attr(D, "correlation") <- NULL; D <- as.matrix(D)
    if (fam == "negbin") {
        # Like-for-like reference: glmer.nb (expected weights in the
        # Laplace log-determinant, as Phonometrica; audit A3b-F3).
        f <- suppressMessages(glmer.nb(y ~ z + (1 + z | speaker), dd,
                                        control = glmerControl(optimizer = "bobyqa", optCtrl = list(rhoend = 1e-10, maxfun = 1e5))))
        b <- unname(fixef(f)); V <- as.matrix(vcov(f)); D <- cov_list_lmer(f)$speaker
    }
    Dr <- T2 %*% D %*% t(T2); Vr <- T2 %*% V %*% t(T2)
    base <- list(family = fam, method = "ML", formula = "y ~ x + (1 + x | speaker)", seed = seed, singular = FALSE)
    models[[paste0(nm, "_unit")]] <- c(base, list(file = sprintf("mixed_units/%s_unit.tsv", nm),
        loglik = as.numeric(logLik(f)), coef = b, se = unname(sqrt(diag(V))), ranef_sd = unname(sqrt(diag(D)))))
    models[[paste0(nm, "_raw")]] <- c(base, list(file = sprintf("mixed_units/%s_raw.tsv", nm),
        loglik = as.numeric(logLik(f)), coef = drop(T2 %*% b), se = sqrt(diag(Vr)), ranef_sd = sqrt(diag(Dr))))
}

out <- list(
    generated = format(Sys.time(), "%Y-%m-%d"),
    r_version = R.version.string,
    lme4 = as.character(packageVersion("lme4")),
    glmmTMB = as.character(packageVersion("glmmTMB")),
    models = models)
writeLines(toJSON(out, auto_unbox = TRUE, digits = NA, pretty = TRUE),
           file.path(self_dir, "reference_mixed_units.json"))
cat("wrote", length(models), "models to reference_mixed_units.json\n")
