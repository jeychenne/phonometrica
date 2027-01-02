# =====================================================================
# statistics/bayesian/gen_reference_gam.R
# =====================================================================
# References for Phonometrica's Bayesian GAMs (integration over the
# smoothing parameters; see "Bayesian GAMs" in phon/statistics/regression.cpp).
#
# Reference engine: Stan (NUTS) on the model exactly as Phonometrica
# defines it, written out by hand rather than through brms. brms cannot
# state it: its s() terms use mgcv's smooth2random() parameterisation,
# whose standard deviations are not on Phonometrica's scale, and it has
# no te() (only t2()).
#
# The model. mgcv builds the design (gam(..., fit = FALSE)): the
# parametric columns, and for each smooth its basis columns X_s and its
# penalties S_m, both identical to Phonometrica's (the frequentist suite
# checks that parity). Then, with eta = X beta:
#
#   parametric: (C beta)_j ~ N(mu_j, s_j^2)   Phonometrica's default priors
#                                             (_helpers.R, phon_prior_matrix:
#                                             the intercept at the means of the
#                                             columns, det C = 1)
#   smooth block     ~ N(0, (sum_m (c_m / tau_m)^2 S_m)^-)   improper on
#                                             the penalty null space
#   tau_m            ~ Exponential(rate)      PC(scale, 0.05), the default
#                                             variance-component prior;
#                                             PC(2.5, 0.05) for binomial
#   sigma (gaussian, student) ~ Exponential(rate);  theta ~ Gamma(1, 0.01);
#   nu ~ Gamma(2, 0.1) on [2, 1000]
#
# c_m is the reference standard deviation of penalty m (Sorbye & Rue
# 2014): c_m^2 is the geometric mean, over the observations the smooth
# touches, of the marginal variances x_i' S_m^- x_i. It puts tau_m on the
# scale of the linear predictor. c_m = 1 for a random-effect smooth, so
# that tau is the standard deviation of the random effect. In terms of
# mgcv's smoothing parameter, tau_m = c_m sigma / sqrt(lambda_m) for the
# Gaussian family and c_m / sqrt(lambda_m) otherwise.
#
# Sampling. A smooth with one penalty is sampled non-centred,
#   beta_s = U_r D^{-1/2} (tau / c) z + U_0 a,   z ~ N(0, I),  a flat,
# (S = U D U'), which removes the funnel between tau and the coefficients:
# the centred version leaves a thousand divergent transitions on M_A. A
# tensor product smooth has several penalties on the same coefficients and
# no such transformation, so it is sampled centred.
#
# Output: reference_gam.json, read by test_gam.phon. Besides the usual
# blocks (fit, fixef, hyper), each model carries `beta`: the posterior mean
# and SD of every coefficient, smooth ones included, in mgcv's
# parameterisation, which is also Phonometrica's.
#
# Usage:  Rscript gen_reference_gam.R        (about 15 minutes)
#         PHON_GAM_MODELS=M_K,M_TE Rscript gen_reference_gam.R
#                                            (these models only; the others
#                                            are kept from reference_gam.json)
# =====================================================================

.script_dir <- local({
    args <- commandArgs(trailingOnly = FALSE)
    f <- sub("^--file=", "", args[grep("^--file=", args)])
    if (length(f) == 1) dirname(normalizePath(f)) else getwd()
})
source(file.path(.script_dir, "_helpers.R"))
suppressPackageStartupMessages({
    library(mgcv)
    library(rstan)
})
options(mc.cores = .PHON_BAYES_CORES)

.ITER   <- as.integer(Sys.getenv("PHON_BAYES_ITER", "8000"))
.WARMUP <- as.integer(Sys.getenv("PHON_BAYES_WARMUP", "2000"))
# Models sampled longer: M_K's coefficients are heavy-tailed (83 binary
# observations, three smooths), and with 4 x 6000 draws the Monte Carlo
# error of a posterior SD reached 3.9% (beta[28]: 4.69, MCSE 0.18), close to
# the 5% tolerance of the test.
.ITER_FACTOR <- c(M_K = 4L)

DATA_DIR <- normalizePath(file.path(.script_dir, "..", "..", "data"))

stan_code <- "
data {
  int<lower=1> n;
  int<lower=1, upper=5> fam;          // 1 gaussian, 2 binomial, 3 poisson, 4 negbin, 5 student
  vector[n] y;
  int yi[n];
  int<lower=1> P;                     // parametric coefficients
  matrix[n, P] Xp;
  vector[P] pm;
  vector<lower=0>[P] ps;
  matrix[P, P] Cp;
  int<lower=0> K;                     // penalties: one standard deviation each
  int<lower=0> R;                     // penalized columns of the one-penalty smooths
  matrix[n, R] Zr;                    // X_s U_r D^{-1/2} / c
  int<lower=1> pen[R];
  int<lower=0> N0;                    // their null-space columns
  matrix[n, N0] Z0;
  int<lower=0> Q;                     // coefficients of the tensor product smooth (0: none)
  matrix[n, Q] Xt;
  int<lower=0> nS;
  matrix[Q, Q] St[nS];                // c_m^2 S_m
  int<lower=1> pen_t[nS];
  int<lower=0> rt;
  matrix[Q, rt] Ut;                   // range space of sum_m S_m
  real<lower=0> rate;
}
parameters {
  vector[P] bp;
  vector[R] z;
  vector[N0] a;
  vector[Q] bt;
  vector<lower=0>[K] tau;
  real<lower=0> sigma;
  real<lower=0> theta;
  real<lower=2, upper=1000> nu;
}
transformed parameters {
  vector[n] eta = Xp * bp;
  if (R > 0) eta += Zr * (tau[pen] .* z);
  if (N0 > 0) eta += Z0 * a;
  if (Q > 0) eta += Xt * bt;
}
model {
  target += normal_lpdf(Cp * bp | pm, ps);   // det Cp = 1
  z ~ std_normal();
  tau ~ exponential(rate);
  if (Q > 0) {
    matrix[Q, Q] Sl = rep_matrix(0, Q, Q);
    for (m in 1:nS) Sl += St[m] / square(tau[pen_t[m]]);
    target += 0.5 * log_determinant_spd(quad_form_sym(Sl, Ut)) - 0.5 * quad_form(Sl, bt);
  }
  // Parameters a family does not use still need a proper prior.
  if (fam == 1 || fam == 5) sigma ~ exponential(rate); else sigma ~ exponential(1);
  if (fam == 4) theta ~ gamma(1, 0.01); else theta ~ exponential(1);
  if (fam == 5) nu ~ gamma(2, 0.1);
  if (fam == 1) y ~ normal(eta, sigma);
  if (fam == 2) yi ~ bernoulli_logit(eta);
  if (fam == 3) yi ~ poisson_log(eta);
  if (fam == 4) yi ~ neg_binomial_2_log(eta, theta);
  if (fam == 5) y ~ student_t(nu, eta, sigma);
}
generated quantities {
  vector[n] log_lik;
  for (i in 1:n) {
    if (fam == 1) log_lik[i] = normal_lpdf(y[i] | eta[i], sigma);
    if (fam == 2) log_lik[i] = bernoulli_logit_lpmf(yi[i] | eta[i]);
    if (fam == 3) log_lik[i] = poisson_log_lpmf(yi[i] | eta[i]);
    if (fam == 4) log_lik[i] = neg_binomial_2_log_lpmf(yi[i] | eta[i], theta);
    if (fam == 5) log_lik[i] = student_t_lpdf(y[i] | nu, eta[i], sigma);
  }
}
"
stan_model_gam <- stan_model(model_code = stan_code)

# Range and null space of a penalty, and its reference standard deviation
# over the rows of X (the smooth's own columns).
penalty_parts <- function(S, X, is_re) {
    e <- eigen((S + t(S)) / 2, symmetric = TRUE)
    pos <- e$values > max(e$values) * 1e-10
    Ur <- e$vectors[, pos, drop = FALSE] %*% diag(1 / sqrt(e$values[pos]), sum(pos))
    cm <- 1
    if (!is_re) {
        v <- rowSums((X %*% Ur)^2)
        cm <- exp(0.5 * mean(log(v[v > 1e-12 * max(v)])))
    }
    list(Ur = Ur, U0 = e$vectors[, !pos, drop = FALSE], c = cm)
}

# Phonometrica's name for the standard deviation of penalty j of a smooth.
hyper_name <- function(sm, j) {
    if (inherits(sm, "random.effect")) {
        if (length(sm$term) == 2) return(sprintf("sd(%s|%s)", sm$term[2], sm$term[1]))
        return(sprintf("sd(Intercept|%s)", sm$term[1]))
    }
    if (inherits(sm, "tensor.smooth")) {
        head <- if (isTRUE(sm$inter)) "ti" else "te"
        return(sprintf("sd(%s(%s))[%s]", head, paste(sm$term, collapse = "*"), sm$term[j]))
    }
    if (sm$by != "NA" && !is.null(sm$by.level)) return(sprintf("sd(s(%s:%s))", sm$term, sm$by.level))
    sprintf("sd(s(%s))", sm$term)
}

gam_reference <- function(id, formula_str, mgcv_formula, data, family) {
    cat(sprintf("\n=== %s: %s (%s) ===\n", id, formula_str, family))
    resp <- all.vars(mgcv_formula)[1]
    y <- data[[resp]]
    G <- gam(mgcv_formula, data = data, fit = FALSE)
    X <- G$X
    n <- nrow(X); p <- ncol(X); P <- G$nsdf
    link <- compute_link_stats(y, family)
    scale <- phon_default_scale(y, family)
    # The parametric priors: independent normals on Cp bp (phon_prior_matrix).
    prior_design <- phon_prior_matrix(delete.response(G$pterms), data)
    stopifnot(identical(prior_design$names, colnames(X)[1:P]))
    # Smooth SDs: PC(scale, 0.05), except PC(2.5, 0.05) for a binomial GAM
    # (resolve_default_priors in fitting.cpp explains why).
    rate <- -log(0.05) / (if (family == "binomial") 2.5 else scale)

    Zr <- matrix(0, n, 0); Z0 <- matrix(0, n, 0); pen <- integer(0)
    Xt <- matrix(0, n, 0); St <- list(); pen_t <- integer(0); Ut <- matrix(0, 0, 0); Q <- 0
    hyper_names <- character(0)
    blocks <- list()   # how to rebuild each smooth's coefficients from the draws
    for (sm in G$smooth) {
        idx <- sm$first.para:sm$last.para
        Xs <- X[, idx, drop = FALSE]
        is_re <- inherits(sm, "random.effect")
        if (length(sm$S) == 1) {
            pp <- penalty_parts(sm$S[[1]], Xs, is_re)
            k <- length(hyper_names) + 1
            hyper_names[k] <- hyper_name(sm, 1)
            blocks[[length(blocks) + 1]] <- list(type = "one", idx = idx, pen = k, Ur = pp$Ur / pp$c, U0 = pp$U0,
                                                 zr = ncol(Zr) + seq_len(ncol(pp$Ur)), z0 = ncol(Z0) + seq_len(ncol(pp$U0)))
            Zr <- cbind(Zr, Xs %*% pp$Ur / pp$c); pen <- c(pen, rep(k, ncol(pp$Ur)))
            Z0 <- cbind(Z0, Xs %*% pp$U0)
        } else {
            stopifnot(Q == 0)   # one tensor product smooth per model
            Q <- length(idx); Xt <- Xs
            Ssum <- Reduce(`+`, sm$S)
            e <- eigen((Ssum + t(Ssum)) / 2, symmetric = TRUE)
            Ut <- e$vectors[, e$values > max(e$values) * 1e-10, drop = FALSE]
            for (j in seq_along(sm$S)) {
                pp <- penalty_parts(sm$S[[j]], Xs, FALSE)
                k <- length(hyper_names) + 1
                hyper_names[k] <- hyper_name(sm, j)
                St[[j]] <- pp$c^2 * (sm$S[[j]] + t(sm$S[[j]])) / 2
                pen_t <- c(pen_t, k)
            }
            blocks[[length(blocks) + 1]] <- list(type = "tensor", idx = idx)
        }
    }
    K <- length(hyper_names)

    fam_id <- match(family, c("gaussian", "binomial", "poisson", "negbin", "student"))
    integer_response <- family %in% c("binomial", "poisson", "negbin")
    dat <- list(n = n, fam = fam_id, y = as.numeric(y), yi = if (integer_response) as.integer(y) else rep(0L, n),
                P = P, Xp = X[, 1:P, drop = FALSE], pm = as.array(c(link$mean, rep(0, P - 1))), ps = as.array(scale / prior_design$d),
                Cp = prior_design$C,
                K = K, R = ncol(Zr), Zr = Zr, pen = as.array(pen), N0 = ncol(Z0), Z0 = Z0,
                Q = Q, Xt = Xt, nS = length(St), St = if (length(St)) St else array(0, c(0, Q, Q)),
                pen_t = as.array(pen_t), rt = ncol(Ut), Ut = if (Q > 0) Ut else matrix(0, Q, 0), rate = rate)
    k_iter <- if (id %in% names(.ITER_FACTOR)) .ITER_FACTOR[[id]] else 1L
    iter_m <- .WARMUP + k_iter * (.ITER - .WARMUP)
    fit <- sampling(stan_model_gam, data = dat, chains = .PHON_BAYES_CHAINS, iter = iter_m, warmup = .WARMUP,
                    seed = .PHON_BAYES_SEED, refresh = 0, control = list(adapt_delta = 0.99, max_treedepth = 12))

    dr <- rstan::extract(fit)
    ndraw <- length(dr$sigma)
    beta <- matrix(0, ndraw, p)
    beta[, 1:P] <- dr$bp
    for (b in blocks) {
        if (b$type == "tensor") {
            beta[, b$idx] <- dr$bt
        } else {
            beta[, b$idx] <- (dr$z[, b$zr, drop = FALSE] * dr$tau[, b$pen]) %*% t(b$Ur)
            if (length(b$z0)) beta[, b$idx] <- beta[, b$idx] + dr$a[, b$z0, drop = FALSE] %*% t(b$U0)
        }
    }

    q <- function(x, pr) unname(quantile(x, pr))
    fx_names <- sub("^\\(Intercept\\)$", "Intercept", colnames(X)[1:P])
    # I(): a one-element vector stays a JSON array (auto_unbox would make it a scalar).
    fixef <- list(names = I(fx_names),
                  post_mean = I(colMeans(dr$bp)), post_sd = I(apply(dr$bp, 2, sd)),
                  ci_lower = I(apply(dr$bp, 2, q, 0.025)), ci_upper = I(apply(dr$bp, 2, q, 0.975)),
                  pd = I(apply(dr$bp, 2, function(x) max(mean(x > 0), mean(x < 0)))))

    hyp <- dr$tau
    hnames <- hyper_names
    if (family == "gaussian") { hyp <- cbind(hyp, dr$sigma); hnames <- c(hnames, "sd(residual)") }
    if (family == "negbin")   { hyp <- cbind(hyp, dr$theta); hnames <- c(hnames, "theta(NB)") }
    if (family == "student")  { hyp <- cbind(hyp, dr$sigma, dr$nu); hnames <- c(hnames, "sigma(student)", "nu(student)") }
    hyper <- list(names = I(hnames), post_mean = I(colMeans(hyp)), post_sd = I(apply(hyp, 2, sd)),
                  ci_lower = I(apply(hyp, 2, q, 0.025)), ci_upper = I(apply(hyp, 2, q, 0.975)))

    ll <- extract_log_lik(fit, merge_chains = FALSE)
    w <- suppressWarnings(waic(ll))
    l <- suppressWarnings(loo(ll, r_eff = relative_eff(exp(ll))))
    sp <- get_sampler_params(fit, inc_warmup = FALSE)
    divergent <- sum(sapply(sp, function(m) sum(m[, "divergent__"])))
    rhat <- max(summary(fit, pars = c("bp", "tau", "sigma", "theta"))$summary[, "Rhat"], na.rm = TRUE)
    cat(sprintf("  divergent = %d, max Rhat = %.4f\n", divergent, rhat))
    print(round(cbind(mean = colMeans(hyp), sd = apply(hyp, 2, sd)), 4))

    list(formula = formula_str, mgcv_formula = paste(deparse(mgcv_formula), collapse = " "),
         engine = "stan", family = family, iter = iter_m,
         # A handful of divergent transitions (under 0.1% of the draws) is tolerated: the
         # centred tensor product block leaves a few.
         converged = (rhat < 1.05) && (divergent <= 0.001 * ndraw), divergent = divergent, max_rhat = rhat,
         fit = list(nobs = n, waic = w$estimates["waic", "Estimate"], p_waic = w$estimates["p_waic", "Estimate"],
                    se_waic = w$estimates["waic", "SE"], loo_ic = l$estimates["looic", "Estimate"],
                    p_loo = l$estimates["p_loo", "Estimate"], se_loo = l$estimates["looic", "SE"],
                    loo_ic_mcse = 2 * sqrt(sum(l$pointwise[, "mcse_elpd_loo"]^2, na.rm = TRUE))),
         fixef = fixef, hyper = hyper,
         beta = list(post_mean = I(colMeans(beta)), post_sd = I(apply(beta, 2, sd))))
}

d_sim <- read.delim(file.path(DATA_DIR, "gam_sim_brinla.csv"))
d_gt <- read.delim(file.path(DATA_DIR, "gam_test.csv"), stringsAsFactors = TRUE)
d_k <- read.delim(file.path(DATA_DIR, "kyphosis_brinla.csv"))

specs <- list(
    M_A = list("y ~ s(x0) + s(x1) + s(x2) + s(x3)",
               y ~ s(x0, bs = "cr") + s(x1, bs = "cr") + s(x2, bs = "cr") + s(x3, bs = "cr"), d_sim, "gaussian"),
    M_RE = list("y_gauss ~ vowel + s(duration, k=8) + s(speaker, bs=re)",
                y_gauss ~ vowel + s(duration, bs = "cr", k = 8) + s(speaker, bs = "re"), d_gt, "gaussian"),
    M_BY = list("y_gauss ~ vowel + s(duration, by=vowel, k=6)",
                y_gauss ~ vowel + s(duration, by = vowel, bs = "cr", k = 6), d_gt, "gaussian"),
    M_TE = list("y_gauss ~ vowel + te(duration, age)",
                y_gauss ~ vowel + te(duration, age, bs = "cr", k = c(5, 5)), d_gt, "gaussian"),
    M_BIN = list("y_bin ~ vowel + s(duration, k=8)",
                 y_bin ~ vowel + s(duration, bs = "cr", k = 8), d_gt, "binomial"),
    M_POIS = list("y_count ~ vowel + s(duration, k=8) + s(speaker, bs=re)",
                  y_count ~ vowel + s(duration, bs = "cr", k = 8) + s(speaker, bs = "re"), d_gt, "poisson"),
    M_NB = list("y_nb ~ vowel + s(duration, k=8)",
                y_nb ~ vowel + s(duration, bs = "cr", k = 8), d_gt, "negbin"),
    M_T = list("y_gauss ~ vowel + s(duration, k=8)",
               y_gauss ~ vowel + s(duration, bs = "cr", k = 8), d_gt, "student"),
    # 83 binary observations for three smooths: the hard case.
    M_K = list("Kyphosis ~ s(Age) + s(StartVert) + s(NumVert)",
               Kyphosis ~ s(Age, bs = "cr") + s(StartVert, bs = "cr") + s(NumVert, bs = "cr"), d_k, "binomial")
)

json_path <- file.path(.script_dir, "reference_gam.json")
only <- strsplit(Sys.getenv("PHON_GAM_MODELS", ""), ",")[[1]]
models <- list()
if (length(only) > 0) {
    stopifnot(all(only %in% names(specs)), file.exists(json_path))
    models <- fromJSON(json_path, simplifyVector = FALSE)$models
    # Read back, every array is a list: keep them arrays on the way out.
    models <- rapply(models, function(x) x, how = "list")
    for (id in names(models)) for (blk in c("fixef", "hyper", "beta"))
        models[[id]][[blk]] <- lapply(models[[id]][[blk]], function(v) I(unlist(v)))
}
for (id in names(specs)) {
    if (length(only) > 0 && !(id %in% only)) next
    sp <- specs[[id]]
    models[[id]] <- gam_reference(id, sp[[1]], sp[[2]], sp[[3]], sp[[4]])
    invisible(gc())   # one model's draws in memory at a time
}
models <- models[intersect(names(specs), names(models))]

out <- list(engine = "stan", generated_at = format(Sys.time(), "%Y-%m-%d %H:%M:%S"),
            R_version = R.version.string, rstan_version = as.character(packageVersion("rstan")),
            mgcv_version = as.character(packageVersion("mgcv")),
            sampling = list(chains = .PHON_BAYES_CHAINS, iter = .ITER, warmup = .WARMUP, seed = .PHON_BAYES_SEED),
            prior_spec = "Phonometrica default priors (fix batch 16): parametric N on C beta (phon_prior_matrix), intercept at the means of the columns; PC(scale, 0.05) on every smooth SD, PC(2.5, 0.05) for binomial",
            models = models)
writeLines(toJSON(out, auto_unbox = TRUE, digits = NA, pretty = TRUE), json_path)
cat("\nWrote reference_gam.json\n")
