# =====================================================================
# gen_reference_student_gam_nu.R — posterior of nu in Bayesian Student-t
# GAMs y ~ s(x) with the default priors (Stan, NUTS).
# =====================================================================
# Run:    Rscript gen_reference_student_gam_nu.R        (about 5 minutes)
#         (data: test/data/student_nu_bound/, written by
#          ../frequentist/gen_reference_student_nu_bound.R)
#
# Regression test for the posterior of nu in Bayesian Student-t GAMs
# (penalized_glm in phon/statistics/regression.cpp). Two faults made it a
# near point mass on these data, whose true mean is linear in x:
#   1. The penalty beta' S_lambda beta was computed as a quadratic form.
#      With the smooth in its penalty null space (lambda near 1e12) that
#      is rounding error times 1e12: tens of log-posterior units, of
#      either sign, from one hyperparameter value to the next. The
#      finite-difference Hessian then had curvatures near 5e4, and the
#      posterior of nu came out with SD 0.0015 (d07), 0.018 (d04).
#   2. nu was clamped to [2, 1000] where the posterior is evaluated, so
#      the posterior was flat in log nu below log 2; a mode found there
#      (heavy, t_1.2 errors) gave the interval [2, 2], SD 7e-7.
#
# The model is Phonometrica's, written out in Stan as in
# gen_reference_gam.R (see there for the parameterisation): mgcv's "cr"
# basis and penalty for s(x) (k = 10, Phonometrica's default), sampled
# non-centred; tau ~ PC(scale, 0.05) = Exponential(-log(0.05)/scale)
# with scale = max(2.5, 2.5 sd(y)); sigma the same; nu ~ Gamma(2, 0.1)
# on [2, 1000]; parametric coefficients N(mean(y), scale^2) and
# N(0, scale^2) (these models have the intercept only).
#
# Besides the posterior summaries of nu, each model carries nu_mode_lm:
# the posterior mode of nu in the linear model y ~ x on the same data
# (reference_student_nu_bound.json), computed directly. The truth is
# linear, so the GAM's posterior of nu should be centred on about the
# same value: the test checks that the interval contains it.
# Nothing comes from Phonometrica.
# =====================================================================

.script_dir <- local({
    args <- commandArgs(trailingOnly = FALSE)
    f <- sub("^--file=", "", args[grep("^--file=", args)])
    if (length(f) == 1) dirname(normalizePath(gsub("~+~", " ", f, fixed = TRUE))) else getwd()
})
suppressPackageStartupMessages({
    library(jsonlite)
    library(mgcv)
    library(rstan)
})
options(mc.cores = 4)

ITER <- as.integer(Sys.getenv("PHON_BAYES_ITER", "6000"))
WARMUP <- as.integer(Sys.getenv("PHON_BAYES_WARMUP", "1500"))
CHAINS <- 4L
SEED <- 42L
DATA_DIR <- normalizePath(file.path(.script_dir, "..", "..", "data", "student_nu_bound"))

stan_code <- "
data {
  int<lower=1> n;
  vector[n] y;
  real pm;
  real<lower=0> ps;
  int<lower=0> R;          // penalized columns: X_s U_r D^{-1/2} / c
  matrix[n, R] Zr;
  int<lower=0> N0;         // null-space columns of the smooth
  matrix[n, N0] Z0;
  real<lower=0> rate;
}
parameters {
  real b0;
  vector[R] z;
  vector[N0] a;
  real<lower=0> tau;
  real<lower=0> sigma;
  real<lower=2, upper=1000> nu;
}
model {
  vector[n] eta = b0 + Zr * (tau * z);
  if (N0 > 0) eta += Z0 * a;
  b0 ~ normal(pm, ps);
  z ~ std_normal();
  tau ~ exponential(rate);
  sigma ~ exponential(rate);
  nu ~ gamma(2, 0.1);
  y ~ student_t(nu, eta, sigma);
}
"
sm_model <- stan_model(model_code = stan_code)

lm_ref <- fromJSON(file.path(.script_dir, "reference_student_nu_bound.json"))$models

models <- list()
for (nm in c("d07", "d04", "d22", "heavy")) {
    d <- read.delim(file.path(DATA_DIR, paste0(nm, ".csv")))
    G <- gam(y ~ s(x, bs = "cr"), data = d, fit = FALSE)
    sm <- G$smooth[[1]]
    idx <- sm$first.para:sm$last.para
    Xs <- G$X[, idx, drop = FALSE]
    S <- sm$S[[1]]
    e <- eigen((S + t(S)) / 2, symmetric = TRUE)
    pos <- e$values > max(e$values) * 1e-10
    Ur <- e$vectors[, pos, drop = FALSE] %*% diag(1 / sqrt(e$values[pos]), sum(pos))
    v <- rowSums((Xs %*% Ur)^2)
    cm <- exp(0.5 * mean(log(v[v > 1e-12 * max(v)])))   # reference SD of the penalty
    scale <- max(2.5, 2.5 * sd(d$y))
    dat <- list(n = nrow(d), y = d$y, pm = mean(d$y), ps = scale,
                R = ncol(Ur), Zr = Xs %*% Ur / cm, N0 = sum(!pos), Z0 = Xs %*% e$vectors[, !pos, drop = FALSE],
                rate = -log(0.05) / scale)
    fit <- sampling(sm_model, data = dat, chains = CHAINS, iter = ITER, warmup = WARMUP, seed = SEED,
                    refresh = 0, control = list(adapt_delta = 0.99, max_treedepth = 12))
    dr <- rstan::extract(fit)
    sp <- get_sampler_params(fit, inc_warmup = FALSE)
    divergent <- sum(sapply(sp, function(m) sum(m[, "divergent__"])))
    s <- summary(fit, pars = c("b0", "tau", "sigma", "nu"))$summary
    q <- function(x, p) unname(quantile(x, p))
    cat(sprintf("%-6s nu: mean %.4f sd %.4f [%.4f, %.4f]  (lm mode %.4f)  sigma %.3f  divergent %d  max Rhat %.4f  min n_eff %.0f\n",
                nm, mean(dr$nu), sd(dr$nu), q(dr$nu, 0.025), q(dr$nu, 0.975), lm_ref[[nm]]$nu_mode,
                mean(dr$sigma), divergent, max(s[, "Rhat"]), min(s[, "n_eff"])))
    models[[nm]] <- list(file = paste0("student_nu_bound/", nm, ".csv"), formula = "y ~ s(x)",
                         nu_mean = mean(dr$nu), nu_sd = sd(dr$nu),
                         nu_lower = q(dr$nu, 0.025), nu_upper = q(dr$nu, 0.975),
                         sigma_mean = mean(dr$sigma), sigma_sd = sd(dr$sigma),
                         nu_mode_lm = lm_ref[[nm]]$nu_mode, bound = lm_ref[[nm]]$bound,
                         divergent = divergent, max_rhat = max(s[, "Rhat"]), min_n_eff = min(s[, "n_eff"]))
}

out <- list(description = paste("Student t, y ~ s(x), default priors: posterior of nu (Stan, NUTS) in the",
                                "model as Phonometrica defines it; nu_mode_lm = posterior mode of nu in y ~ x"),
            engine = "stan", generated_at = format(Sys.time(), "%Y-%m-%d %H:%M:%S"),
            R_version = R.version.string, rstan_version = as.character(packageVersion("rstan")),
            mgcv_version = as.character(packageVersion("mgcv")),
            sampling = list(chains = CHAINS, iter = ITER, warmup = WARMUP, seed = SEED),
            models = models)
writeLines(toJSON(out, auto_unbox = TRUE, digits = NA, pretty = TRUE),
           file.path(.script_dir, "reference_student_gam_nu.json"))
cat("wrote reference_student_gam_nu.json\n")
