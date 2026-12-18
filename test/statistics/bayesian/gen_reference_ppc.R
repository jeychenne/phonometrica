# =====================================================================
# statistics/bayesian/gen_reference_ppc.R
# =====================================================================
# Data and references of test_ppc.phon: the posterior predictive check of
# Bayesian models (fix batch 23, audit A6-F4).
#
# Writes the simulated data into test/data/ppc/ (but few_binary.tsv, read by
# test_posterior_density.phon only: 40 groups of 3 binary observations, data
# of the audit) and the references into reference_ppc.json. Reference engine: Stan (NUTS) on the model as
# Phonometrica defines it, with its default priors (_helpers.R), then, for
# every draw, a replicated response with new speakers and words:
#   eta = X beta + smooth (its coefficients from the draw)
#         + fresh random effects, N(0, tau^2) with tau from the draw,
#   y_rep from the family, with sigma, theta, phi or nu from the draw.
#   - six families, without random effects, with (1|g), and as GAMs with
#     s(x) (the engine's cubic regression spline, mgcv's s(x, bs = "cr");
#     mgcv's default basis before fix batch 25): one Stan program, written
#     out below (a random effect and the
#     penalised part of a smooth are both columns with normal coefficients
#     of SD tau; see gen_reference_gam.R for the smooths);
#   - (1 + durc | g), with its correlation, and crossed (1|g) + (1|w):
#     brms, posterior_predict() with new levels of every grouping factor,
#     sample_new_levels = "gaussian".
#
# For each model the reference holds the 5 %, 50 % and 95 % quantiles, over
# the replicates, of their mean, SD, minimum and maximum, and of their share
# of zeros for counts; with the standard deviation of the statistic and
#   se = sqrt(MCSE of the quantile over the draws of Stan ^ 2 +
#             standard error of the quantile of 4000 independent draws ^ 2),
# the Monte Carlo error of the comparison with 4000 replicates of the engine.
#
# Run from this folder:  LC_ALL=C Rscript --vanilla gen_reference_ppc.R
# (about 15 minutes; PHON_PPC_DATA_ONLY=1 writes the data only;
# PHON_PPC_MODELS=poisson_mixed,brms_slope runs these models only, the
# others being kept from reference_ppc.json)
# =====================================================================

Sys.setenv(PHON_BAYES_CORES = Sys.getenv("PHON_BAYES_CORES", "1"))
source("_helpers.R")
suppressPackageStartupMessages({ library(mgcv); library(rstan) })
out <- file.path("..", "..", "data", "ppc")
dir.create(out, showWarnings = FALSE, recursive = TRUE)

# ── Data ──────────────────────────────────────────────────────────────
# ppc.tsv: 24 speakers x 9, 12 words; a duration in ms, far from 0, the
# same in seconds (dursec) and centred (durc); a factor with 3 levels. The
# responses have a speaker effect. x and the *_s responses: one smooth.
set.seed(20261217)
J <- 24; m <- 9; n <- J * m
g <- rep(seq_len(J), each = m); w <- sample(rep(seq_len(12), length.out = n))
a <- rep(c("a1", "a2", "a3"), J * m / 3)
dur <- round(rnorm(n, 120, 20), 1)
u <- rnorm(J, 0, 0.5)[g]; v <- rnorm(12, 0, 0.3)[w]
x <- round(runif(n, 10, 30), 3)
fa <- c(a1 = 0, a2 = 0.3, a3 = -0.2)[a]
rbeta2 <- function(mu, phi) pmin(pmax(round(rbeta(length(mu), mu * phi, (1 - mu) * phi), 5), 1e-5), 1 - 1e-5)
eta <- 0.012 * (dur - 120) + fa + u
f <- 1.2 * sin((x - 10) / 20 * 6)
d <- data.frame(
  g = sprintf("s%02d", g), w = sprintf("w%02d", w), a, dur, durc = round(dur - 120, 1), dursec = dur / 1000, x,
  gaussian = round(5 + eta + rnorm(n, 0, 0.6), 4),
  student = round(5 + eta + 0.4 * rt(n, 3), 4),
  binomial = rbinom(n, 1, plogis(0.3 + eta)),
  poisson = rpois(n, exp(0.9 + eta + v)),
  negbin = rnbinom(n, mu = exp(1.2 + eta), size = 2.5),
  beta = rbeta2(plogis(-0.5 + eta), 9),
  gaussian_s = round(5 + f + 0.5 * u + rnorm(n, 0, 0.35), 4),
  student_s = round(5 + f + 0.3 * rt(n, 3), 4),
  binomial_s = rbinom(n, 1, plogis(0.3 + 1.5 * f)),
  poisson_s = rpois(n, exp(1 + f)),
  negbin_s = rnbinom(n, mu = exp(1.2 + f), size = 3),
  beta_s = rbeta2(plogis(f), 12))
write.table(d, file.path(out, "ppc.tsv"), sep = "\t", quote = FALSE, row.names = FALSE)
# calibration.tsv: 100 data sets (columns c1...: Poisson, b1...: binary)
# from a model with 20 speakers x 8. misfit.tsv: overdispersed counts (cnt),
# a response with outliers (y), and large counts with one extreme value (big).
set.seed(20261218)
g <- rep(1:20, each = 8); z <- round(rnorm(160), 3)
cal <- data.frame(g = sprintf("s%02d", g), z)
for (i in 1:100) cal[[paste0("c", i)]] <- rpois(160, exp(0.8 + 0.3 * z + rnorm(20, 0, 0.4)[g]))
for (i in 1:100) cal[[paste0("b", i)]] <- rbinom(160, 1, plogis(0.5 + 0.6 * z + rnorm(20, 0, 0.7)[g]))
write.table(cal, file.path(out, "calibration.tsv"), sep = "\t", quote = FALSE, row.names = FALSE)
z <- round(rnorm(200), 3)
write.table(data.frame(z, cnt = rnbinom(200, mu = exp(1 + 0.3 * z), size = 1),
                       y = round(10 + 2 * z + c(rnorm(188), rnorm(12, 0, 12)), 4),
                       big = c(rnbinom(199, mu = 60 * exp(0.2 * z[-200]), size = 6), 4000)),
            file.path(out, "misfit.tsv"), sep = "\t", quote = FALSE, row.names = FALSE)
if (nzchar(Sys.getenv("PHON_PPC_DATA_ONLY"))) quit(save = "no")
d$a <- factor(d$a)

# ── The Stan program ──────────────────────────────────────────────────
stan_code <- "
data {
  int<lower=1> n;
  int<lower=1, upper=6> fam;          // 1 gaussian, 2 binomial, 3 poisson, 4 negbin, 5 student, 6 beta
  vector[n] y;
  array[n] int yi;
  int<lower=1> P;                     // parametric coefficients
  matrix[n, P] Xp;
  vector[P] pm;
  vector<lower=0>[P] ps;
  matrix[P, P] Cp;                    // priors on Cp bp, det Cp = 1
  int<lower=0> K;                     // standard deviations
  int<lower=0> R;                     // columns with coefficients N(0, tau^2)
  matrix[n, R] Zr;
  array[R] int<lower=1> pen;
  int<lower=0> N0;                    // unpenalised columns of the smooth
  matrix[n, N0] Z0;
  real<lower=0> rate;                 // PC prior of sigma
  real<lower=0> rate_tau;             // PC prior of the SDs
}
parameters {
  vector[P] cbp;
  vector[R] z;
  vector[N0] a;
  vector<lower=0>[K] tau;
  real<lower=0> sigma;
  real<lower=0> theta;
  real<lower=2, upper=1000> nu;
}
transformed parameters {
  vector[P] bp = Cp \\ (pm + ps .* cbp);
  vector[n] eta_fix = Xp * bp;
  if (N0 > 0) eta_fix += Z0 * a;
}
model {
  vector[n] eta = eta_fix;
  if (R > 0) eta += Zr * (tau[pen] .* z);
  cbp ~ std_normal();
  z ~ std_normal();
  tau ~ exponential(rate_tau);
  // Parameters a family does not use still need a proper prior.
  if (fam == 1 || fam == 5) sigma ~ exponential(rate); else sigma ~ exponential(1);
  if (fam == 4 || fam == 6) theta ~ gamma(1, 0.01); else theta ~ exponential(1);
  nu ~ gamma(2, 0.1);
  if (fam == 1) y ~ normal(eta, sigma);
  if (fam == 2) yi ~ bernoulli_logit(eta);
  if (fam == 3) yi ~ poisson_log(eta);
  if (fam == 4) yi ~ neg_binomial_2_log(eta, theta);
  if (fam == 5) y ~ student_t(nu, eta, sigma);
  if (fam == 6) y ~ beta_proportion(inv_logit(eta), theta);
}
"
FAM <- c(gaussian = 1, binomial = 2, poisson = 3, negbin = 4, student = 5, beta = 6)
program <- NULL

# ── Statistics of the replicates (a draws x n matrix) ─────────────────
summarise_ppc <- function(yrep, chains, counts) {
    st <- list(mean = rowMeans(yrep), sd = apply(yrep, 1, sd), min = apply(yrep, 1, min), max = apply(yrep, 1, max))
    if (counts) st$zeros <- rowMeans(yrep == 0)
    lapply(st, function(s) {
        M <- matrix(s, ncol = chains)
        pr <- c(0.05, 0.50, 0.95)
        iid <- sapply(pr, function(p) { h <- sqrt(p * (1 - p) / 4000); diff(quantile(s, pmin(pmax(p + c(-h, h), 0), 1))) / 2 })
        mc <- sapply(pr, function(p) posterior::mcse_quantile(M, probs = p))
        mc[!is.finite(mc)] <- 0
        list(q = I(unname(quantile(s, pr))), se = I(unname(sqrt(iid^2 + mc^2))), sd = sd(s))
    })
}

simulate_family <- function(eta, fam, sigma, theta, nu) {   # eta: draws x n; the parameters recycle over the rows
    N <- length(eta); k <- dim(eta)
    r <- switch(fam,
        gaussian = rnorm(N, eta, sigma),
        student = eta + sigma * rt(N, rep(nu, k[2])),
        binomial = rbinom(N, 1, plogis(eta)),
        poisson = rpois(N, exp(eta)),
        negbin = rnbinom(N, mu = exp(eta), size = rep(theta, k[2])),
        beta = rbeta(N, plogis(eta) * theta, plogis(-eta) * theta))
    matrix(r, k[1], k[2])
}

CHAINS <- 4
run_stan <- function(formula, resp, fam, groups = character(), smooth = FALSE) {
    if (is.null(program)) program <<- stan_model(model_code = stan_code)
    y <- d[[resp]]
    rhs <- as.formula(paste("~", formula))
    pd <- phon_prior_matrix(rhs, d)
    Xp <- model.matrix(rhs, d); P <- ncol(Xp)
    scale <- phon_default_scale(y, fam)
    ps <- scale / pd$d; pm <- rep(0, P); pm[pd$intercept] <- compute_link_stats(y, fam)$mean
    Zr <- matrix(0, n, 0); Z0 <- matrix(0, n, 0); pen <- integer(0); K <- 0; fresh <- list()
    if (smooth) {
        sm <- gam(as.formula(paste(resp, "~ s(x, bs = \"cr\")")), data = d, fit = FALSE)   # the engine's s(x)
        s <- sm$smooth[[1]]; Xs <- sm$X[, s$first.para:s$last.para]; e <- eigen(s$S[[1]], symmetric = TRUE)
        pos <- e$values > max(e$values) * 1e-10
        Zr <- Xs %*% e$vectors[, pos] %*% diag(1 / sqrt(e$values[pos]))
        Zr <- Zr / exp(0.5 * mean(log(rowSums(Zr^2))))
        Z0 <- Xs %*% e$vectors[, !pos, drop = FALSE]
        pen <- rep(1L, ncol(Zr)); K <- 1
    }
    for (gr in groups) {
        Zr <- cbind(Zr, model.matrix(~ 0 + factor(d[[gr]]))); K <- K + 1
        pen <- c(pen, rep(K, nlevels(factor(d[[gr]])))); fresh[[gr]] <- K
    }
    rate <- -log(0.05) / scale
    sdata <- list(n = n, fam = FAM[[fam]], y = y, yi = if (fam %in% c("binomial", "poisson", "negbin")) as.integer(y) else rep(0L, n),
                  P = P, Xp = Xp, pm = as.array(pm), ps = as.array(ps), Cp = pd$C, K = K, R = ncol(Zr), Zr = Zr,
                  pen = as.array(as.integer(pen)), N0 = ncol(Z0), Z0 = Z0, rate = rate,
                  rate_tau = if (smooth && fam == "binomial") -log(0.05) / 2.5 else rate)
    fit <- sampling(program, data = sdata, chains = CHAINS, iter = 4000, warmup = 1000, seed = 42, cores = 1, refresh = 0,
                    control = list(adapt_delta = 0.95))
    s <- summary(fit, pars = c("bp", if (K > 0) "tau", "sigma", "theta"))$summary
    cat(sprintf("%s ~ %s%s: largest Rhat %.3f, smallest n_eff %.0f, divergences %d\n", resp, formula,
                if (smooth) " + s(x)" else "", max(s[, "Rhat"]), min(s[, "n_eff"]), get_num_divergent(fit)))
    e <- rstan::extract(fit, permuted = FALSE)                     # iterations x chains x parameters
    par <- function(nm) { i <- grep(sprintf("^%s(\\[|$)", nm), dimnames(e)$parameters); matrix(e[, , i], prod(dim(e)[1:2])) }
    eta <- par("eta_fix"); tau <- if (K > 0) par("tau") else NULL; D <- nrow(eta)
    if (smooth) { z <- par("z")[, pen == 1, drop = FALSE]; eta <- eta + (tau[, 1] * z) %*% t(Zr[, pen == 1]) }
    for (gr in names(fresh)) {
        lev <- as.integer(factor(d[[gr]]))
        eta <- eta + (tau[, fresh[[gr]]] * matrix(rnorm(D * max(lev)), D))[, lev]
    }
    yrep <- simulate_family(eta, fam, drop(par("sigma")), drop(par("theta")), drop(par("nu")))
    summarise_ppc(yrep, CHAINS, fam %in% c("poisson", "negbin"))
}

run_brms <- function(formula, fam, groups) {
    pp <- phon_default_priors(formula, d, fam)
    fit <- brm(as.formula(formula), data = d, family = brms_family(fam), prior = pp$prior, stanvars = pp$stanvars,
               iter = 4000, warmup = 1000, chains = CHAINS, cores = 1, seed = 42, control = list(adapt_delta = 0.95), refresh = 0)
    cat(sprintf("%s (brms): converged %s\n", formula, check_convergence_brms(fit)))
    nd <- d
    for (gr in groups) nd[[gr]] <- paste0("new_", nd[[gr]])
    yrep <- posterior_predict(fit, newdata = nd, allow_new_levels = TRUE, sample_new_levels = "gaussian")
    summarise_ppc(yrep, CHAINS, fam %in% c("poisson", "negbin"))
}

only <- Sys.getenv("PHON_PPC_MODELS"); only <- if (nzchar(only)) strsplit(only, ",")[[1]] else NULL
refs <- if (is.null(only)) list() else fromJSON("reference_ppc.json", simplifyVector = FALSE)$models
add <- function(id, formula, family, expr) {
    if (!is.null(only) && !(id %in% only)) return(invisible())
    set.seed(4242)
    refs[[id]] <<- list(formula = formula, family = family, stats = expr)
    write_json(list(models = refs), "reference_ppc.json", digits = 8, auto_unbox = TRUE, pretty = TRUE)
}
for (fam in names(FAM)) {
    add(paste0(fam, "_fixed"), paste(fam, "~ dur * a"), fam, run_stan("dur * a", fam, fam))
    add(paste0(fam, "_mixed"), paste(fam, "~ dur * a + (1 | g)"), fam, run_stan("dur * a", fam, fam, "g"))
    s <- paste0(fam, "_s")
    add(paste0(fam, "_gam"), paste(s, "~ s(x)"), fam, run_stan("1", s, fam, smooth = TRUE))
}
add("gaussian_gam_re", "gaussian_s ~ a + s(x) + s(g, bs=re)", "gaussian", run_stan("a", "gaussian_s", "gaussian", "g", smooth = TRUE))
add("brms_slope", "gaussian ~ durc + (1 + durc | g)", "gaussian", run_brms("gaussian ~ durc + (1 + durc | g)", "gaussian", "g"))
add("brms_crossed", "poisson ~ dur + (1 | g) + (1 | w)", "poisson", run_brms("poisson ~ dur + (1 | g) + (1 | w)", "poisson", c("g", "w")))
