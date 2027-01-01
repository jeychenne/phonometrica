# =====================================================================
# gen_reference_large_covariance.R — data and references of
# test_large_covariance.phon: mixed models with 4 to 9 correlated effects
# per subject, that is 11 to 47 hyperparameters.
#
#   Rscript gen_reference_large_covariance.R [set...]     (about 5 minutes for all)
#
# 1. Simulates each data set, with a seed of its own, into
#    ../../data/large_covariance/<set>.tsv.
# 2. Samples its posterior with Stan (rstan), with the priors of the test.
# 3. Calculates LOO-IC and WAIC of the binary and count models (package loo).
# 4. Calls gen_reference_large_covariance.py, which calculates LOO-IC, WAIC
#    and the log marginal likelihood of the Gaussian models, and writes
#    reference_large_covariance.json.
#
# No part of Phonometrica is used.
# =====================================================================

suppressMessages({ library(rstan); library(loo) })
here <- dirname(normalizePath(sub("--file=", "", grep("--file=", commandArgs(), value = TRUE)[1])))
data_dir <- Sys.getenv("LARGE_COVARIANCE_DATA", file.path(here, "..", "..", "data", "large_covariance"))
dir.create(data_dir, showWarnings = FALSE)
work <- Sys.getenv("LARGE_COVARIANCE_WORK", file.path(tempdir(), "large_covariance"))
dir.create(work, showWarnings = FALSE, recursive = TRUE)

# The first Q1 columns of X for the subjects (s), the first Q2 for the items (w), all of them correlated; no items if two = 0.
stan_code <- "
data {
  int<lower=1> N; int<lower=1> P; matrix[N, P] X;
  int<lower=1,upper=3> fam;                               // Gaussian, binomial, Poisson
  vector[N] yr; array[N] int yi;
  int<lower=1> Q1; int<lower=1> J1; array[N] int s;
  int<lower=1> Q2; int<lower=1> J2; array[N] int w; int<lower=0,upper=1> two;
}
parameters {
  vector[P] b;
  vector<lower=0>[Q1] sd1; cholesky_factor_corr[Q1] L1; matrix[Q1, J1] z1;
  vector<lower=0>[Q2] sd2; cholesky_factor_corr[Q2] L2; matrix[Q2, J2] z2;
  array[fam == 1] real<lower=0> sigma;
}
model {
  vector[N] eta = X * b;
  matrix[J1, Q1] u1 = (diag_pre_multiply(sd1, L1) * z1)';
  matrix[J2, Q2] u2 = (diag_pre_multiply(sd2, L2) * z2)';
  eta += rows_dot_product(X[, 1:Q1], u1[s]) + two * rows_dot_product(X[, 1:Q2], u2[w]);
  b[1] ~ normal(0, 5); b[2:P] ~ normal(0, 3);
  sd1 ~ exponential(-log(0.05)); sd2 ~ exponential(-log(0.05));
  L1 ~ lkj_corr_cholesky(2); L2 ~ lkj_corr_cholesky(2);
  to_vector(z1) ~ std_normal(); to_vector(z2) ~ std_normal();
  if (fam == 1) { sigma[1] ~ exponential(-log(0.05)); yr ~ normal(eta, sigma[1]); }
  else if (fam == 2) yi ~ bernoulli_logit(eta);
  else yi ~ poisson_log(eta);
}
generated quantities {
  matrix[Q1, Q1] R1 = multiply_lower_tri_self_transpose(L1);
  matrix[Q2, Q2] R2 = multiply_lower_tri_self_transpose(L2);
}"

# n rows, J subjects, I items; q1 and q2 effects (intercept included; q2 = 0: no term for the items); sd: those of the
# subjects, some of them 0.
sets <- list(
  gauss_4   = list(seed = 1, family = "gaussian", n = 600, J = 20, I = 30, q1 = 4, q2 = 1, sd = c(1, 0.5, 0.3, 0)),
  gauss_6   = list(seed = 2, family = "gaussian", n = 600, J = 20, I = 30, q1 = 6, q2 = 2, sd = c(1, 0.5, 0.3, 0.3, 0.1, 0)),
  gauss_9   = list(seed = 3, family = "gaussian", n = 576, J = 16, I = 36, q1 = 9, q2 = 1, sd = c(1, 0.6, 0.5, 0.4, 0.3, 0.2, 0.1, 0, 0)),
  bin_4     = list(seed = 4, family = "binomial", n = 900, J = 30, I = 30, q1 = 4, q2 = 1, sd = c(1, 0.8, 0.5, 0)),
  pois_5    = list(seed = 5, family = "poisson", n = 750, J = 25, I = 30, q1 = 5, q2 = 1, sd = c(0.6, 0.3, 0.2, 0.1, 0)),
  bin_one   = list(seed = 6, family = "binomial", n = 900, J = 30, I = 30, q1 = 4, q2 = 0, sd = c(1, 0.8, 0.5, 0)),
  bin_6     = list(seed = 7, family = "binomial", n = 1000, J = 25, I = 40, q1 = 6, q2 = 1, sd = c(1, 0.6, 0.5, 0.3, 0.2, 0))
)

simulate <- function(name) {
  s <- sets[[name]]; set.seed(20270120 + s$seed); n <- s$n
  d <- data.frame(s = sample(rep_len(1:s$J, n)), w = sample(rep_len(1:s$I, n)))
  X <- cbind(1, matrix(round(rnorm(n * (s$q1 - 1)), 3), n)); q <- s$q1
  R <- 0.4^abs(outer(1:q, 1:q, "-")); u <- matrix(rnorm(s$J * q), s$J) %*% chol(R) %*% diag(s$sd)
  eta <- drop(X %*% c(0.5, rep_len(c(0.4, -0.3, 0.2), q - 1) * (if (s$family == "poisson") 0.5 else 1)))
  eta <- eta + rowSums(X * u[d$s, ]) + rnorm(s$I, 0, if (s$q2 > 0) 0.5 else 0)[d$w]
  d$y <- switch(s$family, gaussian = round(eta + rnorm(n), 4), binomial = rbinom(n, 1, plogis(eta)), poisson = rpois(n, exp(eta)))
  d <- data.frame(y = d$y, setNames(data.frame(X[, -1]), paste0("X", 1:(q - 1))), s = sprintf("s%02d", d$s), w = sprintf("w%02d", d$w))
  write.table(d, file.path(data_dir, paste0(name, ".tsv")), sep = "\t", quote = FALSE, row.names = FALSE)
  d
}

run <- function(name, model) {
  s <- sets[[name]]; d <- simulate(name); x <- paste0("X", 1:(s$q1 - 1)); X <- cbind(1, as.matrix(d[x])); gauss <- s$family == "gaussian"
  data <- list(N = nrow(d), P = ncol(X), X = X, fam = match(s$family, c("gaussian", "binomial", "poisson")),
               yr = if (gauss) d$y else rep(0, nrow(d)), yi = if (gauss) rep(0L, nrow(d)) else d$y,
               Q1 = s$q1, J1 = s$J, s = as.integer(factor(d$s)), Q2 = max(s$q2, 1), J2 = s$I, w = as.integer(factor(d$w)), two = as.integer(s$q2 > 0))
  fit <- sampling(model, data, chains = 4, cores = 4, warmup = 1000, iter = 5000, seed = 100 + s$seed, refresh = 0,
                  pars = c("b", "sd1", "sd2", "R1", "R2", "sigma", if (!gauss) c("L1", "z1", "z2")), control = list(adapt_delta = 0.95))
  a <- as.data.frame(fit); names1 <- c("Intercept", x)[1:s$q1]; names2 <- c("Intercept", x)[seq_len(s$q2)]
  out <- setNames(a[paste0("b[", 1:(s$q1), "]")], paste0("b ", names1))
  for (k in seq_along(names1)) out[[sprintf("sd(%s|s)", names1[k])]] <- a[[sprintf("sd1[%d]", k)]]
  for (k in seq_along(names1)[-1]) for (j in 1:(k - 1)) out[[sprintf("cor(%s,%s|s)", names1[j], names1[k])]] <- a[[sprintf("R1[%d,%d]", j, k)]]
  for (k in seq_along(names2)) out[[sprintf("sd(%s|w)", names2[k])]] <- a[[sprintf("sd2[%d]", k)]]
  for (k in seq_along(names2)[-1]) for (j in 1:(k - 1)) out[[sprintf("cor(%s,%s|w)", names2[j], names2[k])]] <- a[[sprintf("R2[%d,%d]", j, k)]]
  if (gauss) out[["sd(residual)"]] <- a[["sigma[1]"]]
  su <- summary(fit)$summary; su <- su[is.finite(su[, "Rhat"]), ]
  cat(name, "smallest ESS", round(min(su[, "n_eff"])), "largest Rhat", round(max(su[, "Rhat"]), 4), "divergent", get_num_divergent(fit), "seconds", round(max(rowSums(get_elapsed_time(fit)))), "\n")
  stopifnot(max(su[, "Rhat"]) < 1.01)
  write.table(out, file.path(work, paste0(name, ".tsv")), sep = "\t", quote = FALSE, row.names = FALSE)
  re <- function(v, g) paste0("(1", if (length(v) > 1) paste(c("", v[-1]), collapse = " + "), " | ", g, ")")
  info <- list(family = s$family, formula = paste("y ~", paste(c(x, re(names1, "s"), if (s$q2 > 0) re(names2, "w")), collapse = " + ")), q1 = s$q1, q2 = s$q2)
  if (!gauss) info <- c(info, criteria(fit, data, d$y))
  info
}

# LOO-IC (Pareto smoothed importance sampling) and WAIC of a binary or a count model, from log p(y_i | draw).
criteria <- function(fit, data, y) {
  e <- rstan::extract(fit, permuted = FALSE); e <- matrix(e, ncol = dim(e)[3], dimnames = list(NULL, dimnames(e)[[3]])); S <- nrow(e)
  eta <- e[, sprintf("b[%d]", 1:data$P)] %*% t(data$X)
  for (k in 1:data$Q1) {   # u1[k, ] = sd1[k] (L1 z1)[k, ]
    u <- 0
    for (c in 1:k) u <- u + e[, sprintf("L1[%d,%d]", k, c)] * e[, sprintf("z1[%d,%d]", c, 1:data$J1)]
    eta <- eta + (u * e[, sprintf("sd1[%d]", k)])[, data$s] * rep(data$X[, k], each = S)
  }
  stopifnot(data$Q2 == 1)
  if (data$two == 1) eta <- eta + (e[, sprintf("z2[1,%d]", 1:data$J2)] * e[, "sd2[1]"])[, data$w]
  ll <- matrix(if (data$fam == 2) dbinom(rep(y, each = S), 1, plogis(eta), log = TRUE) else dpois(rep(y, each = S), exp(eta), log = TRUE), S)
  l <- suppressWarnings(loo(ll, r_eff = relative_eff(exp(ll), rep(1:4, each = S / 4)))); w <- suppressWarnings(waic(ll))
  mcse <- 2 * sqrt(sum(l$pointwise[, "mcse_elpd_loo"]^2, na.rm = TRUE)); k <- max(l$pointwise[, "influence_pareto_k"])
  cat("  LOO-IC", l$estimates["looic", 1], "MCSE", mcse, "largest k", k, "WAIC", w$estimates["waic", 1], "\n")
  list(loo_ic = round(l$estimates["looic", 1], 3), loo_ic_mcse = round(mcse, 3), waic = round(w$estimates["waic", 1], 3))
}

args <- commandArgs(TRUE)
names_ <- if (length(args)) args else names(sets)
file_ <- file.path(work, "model.rds")
# "compile" compiles the model for runs of one set each, at the same time, that share LARGE_COVARIANCE_WORK.
model <- if (file.exists(file_)) readRDS(file_) else stan_model(model_code = stan_code)
if (identical(names_, "compile")) { saveRDS(model, file_); quit() }
info <- lapply(setNames(names_, names_), run, model = model)
cat(jsonlite::toJSON(info, auto_unbox = TRUE), file = file.path(work, paste0("info_", names_[1], ".json")))
if (Sys.getenv("LARGE_COVARIANCE_WORK") == "")
  quit(status = system2("python3", c(shQuote(file.path(here, "gen_reference_large_covariance.py")), shQuote(work))))
