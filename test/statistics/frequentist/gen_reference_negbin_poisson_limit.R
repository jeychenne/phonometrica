# =====================================================================
# gen_reference_negbin_poisson_limit.R — negative binomial models of
# counts that are not overdispersed: fixed effects, random intercept, GAM.
# =====================================================================
# Run:    Rscript --vanilla gen_reference_negbin_poisson_limit.R
#
# Regression test for audit finding A1-F3 (methods-paper audit,
# 2026-12-10; fix batch 5). When the counts are Poisson or underdispersed,
# the NB2 likelihood increases with θ all the way to the Poisson limit,
# so θ̂ is infinite. Phonometrica's NB2 log-density lost accuracy for large
# θ (error 2.6e-5 at θ = 1e10, of order 1 at 1e14) and θ was unbounded:
# such fits ended at θ̂ from 5e10 to 6e16 with log-likelihoods far above or
# below the supremum, or with the rejection value −1e30 reported as the
# log-likelihood and converged = true; mixed models ended with a NaN
# log-likelihood and converged = false.
#
# Expected now: θ is bounded above by 1e6 in the frequentist fits; a fit on
# the bound is a converged fit of the Poisson limit, with a warning that
# says there is no evidence of overdispersion and that the model is
# equivalent to the Poisson model, and well_identified = false. Its
# log-likelihood is the NB2 log-likelihood at θ = 1e6, maximised over the
# other parameters, which the references below give:
#   * fixed effects: R's glm with MASS::negative.binomial(1e6) (θ fixed),
#     log-likelihood sum(dnbinom(y, size = 1e6, mu = μ̂, log = TRUE));
#     Poisson maximum from glm(poisson);
#   * random intercept: glmmTMB nbinom2 with θ fixed at 1e6 (map), Laplace
#     log-likelihood, and glmmTMB's Poisson mixed fit;
#   * GAM: mgcv gam(family = nb(theta = 1e6), method = "REML") (θ fixed),
#     and gam(family = poisson, method = "REML").
# A θ̂ below the bound is moved to it when the log-likelihood at the bound is
# not lower (the optimiser can stop anywhere on the flat end of the profile);
# the controls, whose maximum is interior even at θ̂ ≈ 1.6e4, keep their θ̂
# and have no warning. The references of the fixed-effects fits are computed
# by direct maximisation (nlminb on dnbinom; Newton at fixed θ), because
# glm.nb and glm cannot reach the last digits at these θ.
#
# Data: the audit's reproducer designs. Fixed effects: F3_negbin_large_theta
# (set.seed(303); 20 Poisson then 20 binomial(12, p) data sets, n = 300,
# y ~ x); the data sets used are those whose NB2 profile likelihood still
# increases at θ = 1e6 (data sets 1, 2, 10: Poisson; 21, 22, 23:
# underdispersed), and a Poisson data set with means up to 2400 (on the bound
# too). Controls with an interior maximum: data sets 3 (θ̂ = 32.8) and 9
# (θ̂ = 2594), and mildly overdispersed counts with large means (θ̂ ≈ 1.6e4).
# Random intercept: A3b check_negbin (30 speakers × 20, seeds 5311, 5312:
# Poisson; 5321, 5325: underdispersed). GAM: Poisson counts, n = 300.
# Writes test/data/negbin_poisson_limit/*.csv and
# reference_negbin_poisson_limit.json.
# =====================================================================

suppressPackageStartupMessages({ library(jsonlite); library(MASS); library(glmmTMB); library(mgcv) })

self_dir <- (function() {
    args <- commandArgs(trailingOnly = FALSE)
    file_arg <- grep("^--file=", args, value = TRUE)
    if (length(file_arg) > 0L) return(normalizePath(dirname(gsub("~+~", " ", sub("^--file=", "", file_arg[1]), fixed = TRUE))))
    getwd()
})()
data_dir <- file.path(self_dir, "..", "..", "data", "negbin_poisson_limit")
dir.create(data_dir, showWarnings = FALSE, recursive = TRUE)

write_csv17 <- function(d, name) {
    d[] <- lapply(d, function(v) if (is.numeric(v)) trimws(formatC(v, digits = 17, format = "g")) else v)
    write.table(d, file.path(data_dir, name), sep = "\t", quote = FALSE, row.names = FALSE)
    read.delim(file.path(data_dir, name), stringsAsFactors = FALSE)
}

THETA_MAX <- 1e6
ref <- list(theta_max = THETA_MAX, fixed = list(), mixed = list(), gam = list(), controls = list())

# NB2 fit with θ fixed, y ~ x: glm (Fisher scoring), polished by Newton steps on
# the exact score and observed information (glm's deviance rule cannot reach
# the last digits when the counts are large).
nb_fixed_theta <- function(d, th) {
    m <- suppressWarnings(glm(y ~ x, negative.binomial(th), d, control = glm.control(epsilon = 1e-13, maxit = 200)))
    X <- model.matrix(m); b <- coef(m)
    for (it in 1:20) {
        mu <- drop(exp(X %*% b))
        g <- crossprod(X, th * (d$y - mu) / (mu + th))
        H <- crossprod(X * (mu * (th / (mu + th)) * ((d$y + th) / (mu + th))), X)
        st <- drop(solve(H, g)); b <- b + st
        if (max(abs(st)) < 1e-14 * max(1, max(abs(b)))) break
    }
    mu <- drop(exp(X %*% b))
    list(coef = unname(b), mu = mu, loglik = sum(dnbinom(d$y, size = th, mu = mu, log = TRUE)))
}
# NB2 maximum likelihood: the profile log-likelihood in log θ (β by Newton at
# each θ), maximised by golden-section search over θ in [1, 1e6].
nb_ml <- function(d) {
    o <- optimize(function(lt) -nb_fixed_theta(d, exp(lt))$loglik, c(0, log(THETA_MAX)), tol = 1e-12)
    f <- nb_fixed_theta(d, exp(o$minimum))
    list(coef = f$coef, theta = exp(o$minimum), loglik = f$loglik)
}

# ── Fixed effects: the F3 reproducer's data sets ───────────────────
set.seed(303)
f3 <- list()
for (k in 1:40) {
    x <- round(rnorm(300), 4)
    y <- if (k <= 20) rpois(300, exp(1.5 + 0.4 * x)) else rbinom(300, 12, plogis(0.3 * x))
    f3[[k]] <- data.frame(y = y, x = x)
}
# A Poisson data set with large means (up to about 2400), on the bound as well:
# there the NB2 fit at θ = 1e6 is measurably different from the Poisson fit
# (log-likelihood 0.017 lower).
set.seed(7801)
x <- round(rnorm(300), 4)
large_mean <- data.frame(y = rpois(300, exp(7 + 0.3 * x)), x = x)
for (k in c(1, 2, 10, 21, 22, 23, 0)) {
    nm <- if (k == 0) "fixed_large_mean" else sprintf("fixed_%02d", k)
    d <- write_csv17(if (k == 0) large_mean else f3[[k]], paste0(nm, ".csv"))
    mp <- glm(y ~ x, poisson, d, control = glm.control(epsilon = 1e-14, maxit = 100))
    fb <- nb_fixed_theta(d, THETA_MAX)
    # On the bound: the profile log-likelihood still increases at θ = 1e6.
    stopifnot(fb$loglik > nb_fixed_theta(d, THETA_MAX * 0.999)$loglik)
    ll_p <- as.numeric(logLik(mp))
    ref$fixed[[nm]] <- list(data = paste0("negbin_poisson_limit/", nm, ".csv"), formula = "y ~ x",
                            kind = if (k == 0) "poisson, large means" else if (k <= 20) "poisson" else "underdispersed",
                            coef = I(fb$coef), loglik = fb$loglik, loglik_poisson = ll_p,
                            daic = 2 + 2 * (ll_p - fb$loglik), max_mu = max(fb$mu),
                            factor = sprintf("%.2g", max(fb$mu) / THETA_MAX))
}
# Controls: overdispersed counts whose maximum is at a finite θ, which must be
# estimated, not moved to the bound: F3's data sets 3 (θ̂ = 32.8, overdispersed
# by chance) and 9 (θ̂ = 2594, Poisson data whose likelihood nevertheless has an
# interior maximum), and mild overdispersion with large means (NB2, θ = 2e4,
# μ around 700, n = 500): θ̂ = 1.9e4 (seed 7711) and θ̂ = 8.3e4, where the
# log-likelihood is only 0.008 above its value at the bound (seed 7710).
mild <- function(seed) {
    set.seed(seed)
    x <- round(rnorm(500), 4)
    data.frame(y = rnbinom(500, size = 2e4, mu = exp(6.5 + 0.3 * x)), x = x)
}
for (case in list(list("control_03", f3[[3]]), list("control_09", f3[[9]]),
                  list("control_large_theta", mild(7711)), list("control_very_large_theta", mild(7710)))) {
    nm <- case[[1]]
    d <- write_csv17(case[[2]], paste0(nm, ".csv"))
    f <- nb_ml(d)
    at_bound <- nb_fixed_theta(d, THETA_MAX)$loglik
    stopifnot(f$theta < 2e5, f$loglik > at_bound + 1e-5)
    ref$controls[[nm]] <- list(data = paste0("negbin_poisson_limit/", nm, ".csv"), formula = "y ~ x",
                               coef = I(f$coef), theta = f$theta, loglik = f$loglik, loglik_at_bound = at_bound)
}

# ── Random intercept: the A3b check's data sets ────────────────────
lab <- function(prefix, i, width = 3) paste0(prefix, formatC(i, width = width, flag = "0"))
sim_ri <- function(seed, kind, S = 30, reps = 20, b = c(1, 0.5), sd_s = 0.7) {
    set.seed(seed)
    d <- expand.grid(rep = seq_len(reps), item = 1, speaker = seq_len(S))
    d$x <- rnorm(nrow(d)); us <- rnorm(S, 0, sd_s)
    invisible(rnorm(S))   # the slope draw of the A3b design (slope SD 0 here)
    eta <- b[1] + b[2] * d$x + us[d$speaker]
    y <- if (kind == "pois") rpois(nrow(d), exp(eta)) else rbinom(nrow(d), 12, plogis(eta - 1.5))
    data.frame(y = y, x = d$x, speaker = lab("s", d$speaker), stringsAsFactors = FALSE)
}
for (case in list(list("mixed_pois_1", 5311, "pois"), list("mixed_pois_2", 5312, "pois"),
                  list("mixed_under_1", 5321, "under"), list("mixed_under_5", 5325, "under"))) {
    nm <- case[[1]]
    d <- write_csv17(sim_ri(case[[2]], case[[3]]), paste0(nm, ".csv"))
    ctl <- glmmTMBControl(optCtrl = list(iter.max = 1e4, eval.max = 1e4, rel.tol = 1e-14))
    mb <- glmmTMB(y ~ x + (1 | speaker), d, family = nbinom2, start = list(betadisp = log(THETA_MAX)),
                  map = list(betadisp = factor(NA)), control = ctl)
    mp <- glmmTMB(y ~ x + (1 | speaker), d, family = poisson, control = ctl)
    stopifnot(isTRUE(all.equal(sigma(mb), THETA_MAX)))
    ref$mixed[[nm]] <- list(data = paste0("negbin_poisson_limit/", nm, ".csv"), formula = "y ~ x + (1|speaker)",
                            kind = case[[3]], coef = I(unname(fixef(mb)$cond)),
                            sd = attr(VarCorr(mb)$cond$speaker, "stddev")[[1]],
                            loglik = as.numeric(logLik(mb)), loglik_poisson = as.numeric(logLik(mp)),
                            sd_poisson = attr(VarCorr(mp)$cond$speaker, "stddev")[[1]])
}

# ── GAM: Poisson counts, y ~ s(x) ──────────────────────────────────
set.seed(5401)
x <- round(runif(300, 0, 1), 4)
d <- write_csv17(data.frame(y = rpois(300, exp(1 + sin(2 * pi * x))), x = x), "gam_pois.csv")
mg <- gam(y ~ s(x, bs = "cr", k = 10), family = nb(theta = THETA_MAX), data = d, method = "REML",
          control = gam.control(epsilon = 1e-12))
mgp <- gam(y ~ s(x, bs = "cr", k = 10), family = poisson, data = d, method = "REML",
           control = gam.control(epsilon = 1e-12))
# Unbounded θ: mgcv's own estimate runs to the Poisson limit as well.
mge <- gam(y ~ s(x, bs = "cr", k = 10), family = nb(), data = d, method = "REML")
ref$gam$gam_pois <- list(data = "negbin_poisson_limit/gam_pois.csv", formula = "y ~ s(x, bs=cr, k=10)",
                         coef = I(unname(coef(mg))), edf = sum(mg$edf) - 1,
                         loglik = as.numeric(logLik(mg)) , loglik_poisson = as.numeric(logLik(mgp)),
                         mgcv_theta_unbounded = mge$family$getTheta(TRUE))

ref$meta <- list(R_version = R.version$version.string, MASS = as.character(packageVersion("MASS")),
                 glmmTMB = as.character(packageVersion("glmmTMB")), mgcv = as.character(packageVersion("mgcv")),
                 generated = format(Sys.time(), "%Y-%m-%d %H:%M:%S %Z"))
out <- file.path(self_dir, "reference_negbin_poisson_limit.json")
writeLines(toJSON(ref, auto_unbox = TRUE, digits = NA, pretty = TRUE), out)
cat("wrote", out, "\n")
