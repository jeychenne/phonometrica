# =====================================================================
# statistics/bayesian/gen_reference_gam_predictions.R
# =====================================================================
# Reference for test_gam_predictions.phon: the 95% bounds of the curves and
# of the predictions of model M_K of test_gam.phon,
#
#     Kyphosis ~ s(Age) + s(StartVert) + s(NumVert)      (binomial)
#
# on 83 binary observations, whose posterior is skewed.
#
# The model is that of gen_reference_gam.R, written out in Stan: mgcv's "cr"
# basis and penalties, each smooth sampled non-centered (U_r D^{-1/2} (tau / c)
# z + U_0 a, with S = U D U' and c the reference standard deviation of the
# penalty), intercept ~ N(link(mean(y)), scale^2), SDs of the smooths ~
# PC(2.5, 0.05), a = coefficients of the straight lines, flat prior. That file
# keeps summaries of the coefficients only; this one needs their draws.
# Nothing comes from Phonometrica.
#
# For each smooth, 8 values of its covariate from its minimum to its maximum,
# the other covariates at their medians (newdata.tsv, 24 rows):
#   curves:       the smooth alone; `l` is the row of the design matrix whose
#                 other entries are 0 (mgcv's columns, in Phonometrica's order);
#   predictions:  the linear predictor (logit scale) at the 24 rows.
# For each: posterior mean, SD, bounds, and the Monte Carlo errors of the
# bounds (posterior::mcse_quantile).
#
# Output: reference_gam_predictions.json and
# test/data/gam_predictions/newdata.tsv.
#
# Usage:  Rscript gen_reference_gam_predictions.R
#         (one minute to compile, one to sample 4 x 25,000 draws; about 3 GB)
# =====================================================================

.script_dir <- local({
    args <- commandArgs(trailingOnly = FALSE)
    f <- sub("^--file=", "", args[grep("^--file=", args)])
    if (length(f) == 1) dirname(normalizePath(f)) else getwd()
})
source(file.path(.script_dir, "_helpers.R"))
suppressPackageStartupMessages({
    library(jsonlite)
    library(mgcv)
    library(rstan)
})
DATA_DIR <- normalizePath(file.path(.script_dir, "..", "..", "data"))
ITER <- 25000L
WARMUP <- 2000L

stan_code <- "
data {
  int<lower=1> n;
  int<lower=0, upper=1> y[n];
  real pm;
  real<lower=0> ps;
  int<lower=1> K;                     // smooths
  int<lower=1> R;
  matrix[n, R] Zr;                    // X_s U_r D^{-1/2} / c
  int<lower=1> pen[R];
  int<lower=1> N0;
  matrix[n, N0] Z0;                   // X_s U_0
  real<lower=0> rate;
}
parameters {
  real b0;
  vector[R] z;
  vector[N0] a;
  vector<lower=0>[K] tau;
}
model {
  b0 ~ normal(pm, ps);
  z ~ std_normal();
  tau ~ exponential(rate);
  y ~ bernoulli_logit(b0 + Zr * (tau[pen] .* z) + Z0 * a);
}
"

d <- read.delim(file.path(DATA_DIR, "kyphosis_brinla.csv"))
vars <- c("Age", "StartVert", "NumVert")
G <- gam(Kyphosis ~ s(Age, bs = "cr") + s(StartVert, bs = "cr") + s(NumVert, bs = "cr"), data = d, family = binomial, fit = FALSE)
X <- G$X

Zr <- matrix(0, nrow(X), 0); Z0 <- matrix(0, nrow(X), 0); pen <- integer(0); blocks <- list()
for (k in seq_along(G$smooth)) {
    sm <- G$smooth[[k]]
    idx <- sm$first.para:sm$last.para
    S <- sm$S[[1]]
    e <- eigen((S + t(S)) / 2, symmetric = TRUE)
    pos <- e$values > max(e$values) * 1e-10
    Ur <- e$vectors[, pos] %*% diag(1 / sqrt(e$values[pos]))
    U0 <- e$vectors[, !pos, drop = FALSE]
    c_k <- exp(0.5 * mean(log(rowSums((X[, idx] %*% Ur)^2))))
    blocks[[k]] <- list(idx = idx, Ur = Ur / c_k, U0 = U0, zr = ncol(Zr) + seq_len(ncol(Ur)), z0 = ncol(Z0) + seq_len(ncol(U0)))
    Zr <- cbind(Zr, X[, idx] %*% Ur / c_k)
    Z0 <- cbind(Z0, X[, idx] %*% U0)
    pen <- c(pen, rep(k, ncol(Ur)))
}
link <- compute_link_stats(d$Kyphosis, "binomial")
dat <- list(n = nrow(X), y = as.integer(d$Kyphosis), pm = link$mean, ps = phon_default_scale(d$Kyphosis, "binomial"),
            K = length(blocks), R = ncol(Zr), Zr = Zr, pen = pen, N0 = ncol(Z0), Z0 = Z0, rate = -log(0.05) / 2.5)
fit <- sampling(stan_model(model_code = stan_code), data = dat, chains = 4, cores = .PHON_BAYES_CORES, warmup = WARMUP,
                iter = WARMUP + ITER, seed = .PHON_BAYES_SEED, refresh = 0, control = list(adapt_delta = 0.99, max_treedepth = 12))
divergent <- get_num_divergent(fit)
rhat <- max(summary(fit)$summary[, "Rhat"], na.rm = TRUE)
cat(sprintf("divergent = %d, max Rhat = %.4f\n", divergent, rhat))
stopifnot(rhat < 1.01, divergent <= 0.001 * 4 * ITER)

# The coefficients: iterations x chains x p.
dr <- as.array(fit)
beta <- array(0, c(ITER, 4, ncol(X)))
for (ch in 1:4) {
    v <- dr[, ch, ]
    g <- function(par, i) v[, sprintf("%s[%d]", par, i), drop = FALSE]
    beta[, ch, 1] <- v[, "b0"]
    for (k in seq_along(blocks)) {
        b <- blocks[[k]]
        beta[, ch, b$idx] <- (g("z", b$zr) * as.vector(g("tau", k))) %*% t(b$Ur) + g("a", b$z0) %*% t(b$U0)
    }
}

# The points, written with the digits that both programs read.
nd <- do.call(rbind, lapply(vars, function(v) {
    out <- as.data.frame(lapply(d[vars], function(x) rep(as.numeric(median(x)), 8)))
    out[[v]] <- round(seq(min(d[[v]]), max(d[[v]]), length.out = 8), 3)
    out
}))
dir.create(file.path(DATA_DIR, "gam_predictions"), showWarnings = FALSE)
write.table(nd, file.path(DATA_DIR, "gam_predictions", "newdata.tsv"), sep = "\t", quote = FALSE, row.names = FALSE)
P <- cbind(1, do.call(cbind, lapply(G$smooth, function(sm) PredictMat(sm, nd))))
stopifnot(ncol(P) == ncol(X))
curves <- matrix(0, nrow(P), ncol(P))
for (k in 1:3) {
    r <- (k - 1) * 8 + 1:8
    curves[r, blocks[[k]]$idx] <- P[r, blocks[[k]]$idx]
}

summaries <- function(L) {
    s <- t(apply(L, 1, function(l) {
        x <- matrix(0, ITER, 4)
        for (ch in 1:4) x[, ch] <- beta[, ch, ] %*% l
        c(mean(x), sd(as.vector(x)), quantile(x, c(0.025, 0.975), names = FALSE),
          posterior::mcse_quantile(x, probs = c(0.025, 0.975)))
    }))
    list(mean = s[, 1], sd = s[, 2], lower = s[, 3], upper = s[, 4], mcse_lower = s[, 5], mcse_upper = s[, 6])
}
out <- list(engine = "stan", generated_at = format(Sys.time(), "%Y-%m-%d %H:%M:%S"),
            R_version = R.version.string, rstan_version = as.character(packageVersion("rstan")),
            mgcv_version = as.character(packageVersion("mgcv")),
            sampling = list(chains = 4, iter = ITER, warmup = WARMUP, seed = .PHON_BAYES_SEED, divergent = divergent, max_rhat = rhat),
            covariates = rep(vars, each = 8),
            curves = c(list(l = curves), summaries(curves)),
            predictions = summaries(P))
writeLines(toJSON(out, auto_unbox = TRUE, digits = NA, pretty = FALSE), file.path(.script_dir, "reference_gam_predictions.json"))
cat("Wrote reference_gam_predictions.json\n")
