# =====================================================================
# statistics/bayesian/gen_reference_gam_correction.R
# =====================================================================
# References for test_gam_correction.phon: Poisson models whose offset is at
# odds with the counts, and a binary GAM on 60 observations with five smooths.
#
# The Poisson models have rows with a count above 0 and a mean far below
# 1e-10, where Phonometrica's log-likelihood used to put a floor on the mean:
# the importance weights of the correction of the Bayesian GAMs were then
# meaningless and halved the posterior SDs, and frequentist models converged
# to a point that is not the maximum. offset05 has no such row; offset_ms has
# a duration in ms as an offset, not on the log scale. binary_offset is the
# same with a binary response, whose probabilities reached the floor (1e-10).
#
# GAMs: the model written out in Stan as in gen_reference_gam.R (mgcv's "cr"
# basis and penalties, sampled non-centered), with an offset; intercept
# ~ N(link(mean(y)), scale^2), scale = max(2.5, 2.5 sd(y on the link scale));
# SDs of the smooths ~ PC(scale, 0.05), or half-normal(20) for binary60.
# Fixed-effects model: glm(). Its logLik() puts a floor on the means too
# (poisson()$linkinv), so the log-likelihood is computed from eta.
# Random intercept: glmmTMB. Nothing comes from Phonometrica.
#
# Usage:  Rscript gen_reference_gam_correction.R     (about 5 minutes)
# =====================================================================

.script_dir <- local({
    args <- commandArgs(trailingOnly = FALSE)
    f <- sub("^--file=", "", args[grep("^--file=", args)])
    if (length(f) == 1) dirname(normalizePath(f)) else getwd()
})
suppressPackageStartupMessages({
    library(jsonlite)
    library(mgcv)
    library(rstan)
})
DATA_DIR <- normalizePath(file.path(.script_dir, "..", "..", "data"))
CORES <- as.integer(Sys.getenv("PHON_BAYES_CORES", "1"))

stan_code <- "
data {
  int<lower=1> n;
  int<lower=0, upper=2> fam;        // 0 Poisson, 1 binomial, 2 negative binomial
  int<lower=0> y[n];
  vector[n] off;
  real pm;
  real<lower=0> ps;
  int<lower=1> K;                   // smooths
  int<lower=1> R;
  matrix[n, R] Zr;                  // penalized columns, X_s U_r D^{-1/2} / c
  int<lower=1> pen[R];
  int<lower=1> F;                   // intercept and null-space columns, orthogonalized
  matrix[n, F] Q;
  row_vector[F] to_b0;              // b0 = to_b0 * theta
  int<lower=0, upper=1> half_normal;
  real<lower=0> prior;              // rate of the exponential, or scale of the half-normal
}
parameters {
  vector[F] theta;
  vector[R] z;
  vector<lower=0>[K] tau;
  vector<lower=0>[fam == 2 ? 1 : 0] size;   // theta of the negative binomial
}
transformed parameters {
  real b0 = to_b0 * theta;
  vector[R] b = tau[pen] .* z;
}
model {
  b0 ~ normal(pm, ps);
  z ~ std_normal();
  if (half_normal) tau ~ normal(0, prior); else tau ~ exponential(prior);
  size ~ gamma(1, 0.01);
  if (fam == 1) y ~ bernoulli_logit_glm(append_col(Q, Zr), off, append_row(theta, b));
  else if (fam == 2) y ~ neg_binomial_2_log(off + Q * theta + Zr * b, size[1]);
  else y ~ poisson_log_glm(append_col(Q, Zr), off, append_row(theta, b));
}
"
sm_model <- stan_model(model_code = stan_code)

gam_reference <- function(name, formula, data, off, family, half_normal = NULL, iter = 7000) {
    binary <- family == "binomial"; negbin <- family == "negbin"
    G <- gam(formula, data = data, fit = FALSE)
    n <- nrow(G$X); p <- ncol(G$X); y <- G$y
    link <- if (binary) qlogis(pmin(pmax(y, 0.001), 0.999)) else log(y + 0.5)
    scale <- max(2.5, 2.5 * sd(link))
    centre <- if (binary) qlogis(mean(y)) else log(mean(y))
    Zr <- NULL; pen <- NULL; free <- matrix(0, p, 1); free[1, 1] <- 1; range <- NULL
    for (k in seq_along(G$smooth)) {
        sm <- G$smooth[[k]]; idx <- sm$first.para:sm$last.para
        e <- eigen((sm$S[[1]] + t(sm$S[[1]])) / 2, symmetric = TRUE)
        pos <- e$values > max(e$values) * 1e-10
        Ur <- e$vectors[, pos] %*% diag(1 / sqrt(e$values[pos]))
        v <- rowSums((G$X[, idx] %*% Ur)^2)
        B <- matrix(0, p, sum(pos)); B[idx, ] <- Ur / exp(0.5 * mean(log(v[v > 1e-12 * max(v)])))
        N <- matrix(0, p, sum(!pos)); N[idx, ] <- e$vectors[, !pos]
        range <- cbind(range, B); pen <- c(pen, rep(k, ncol(B))); free <- cbind(free, N)
    }
    qrd <- qr(G$X %*% free); R_inv <- solve(qr.R(qrd) / sqrt(n))
    dat <- list(n = n, fam = match(family, c("poisson", "binomial", "negbin")) - 1L, y = as.integer(y), off = off, pm = centre, ps = scale,
                K = length(G$smooth), R = ncol(range), Zr = G$X %*% range, pen = pen, F = ncol(free),
                Q = qr.Q(qrd) * sqrt(n), to_b0 = as.vector(free[1, ] %*% R_inv), half_normal = as.integer(!is.null(half_normal)),
                prior = if (is.null(half_normal)) -log(0.05) / (if (binary) 2.5 else scale) else half_normal)
    # Start near the mode of the unpenalized part: the linear predictor is far from 0.
    start <- as.vector(coef(suppressWarnings(glm.fit(dat$Q, y, offset = off, control = list(maxit = 200),
                                                     family = if (binary) binomial() else poisson()))))
    if (binary) start <- start * 0
    # Negative binomial: rows on both sides of the offset, so near its middle.
    if (negbin) start <- as.vector(qr.coef(qr(dat$Q), log(y + 0.5) - off))
    fit <- sampling(sm_model, data = dat, chains = 4, iter = iter, warmup = 2000, seed = 42, refresh = 0, cores = CORES,
                    init = function() list(theta = start, z = rnorm(dat$R, 0, 0.1), tau = as.array(rep(1, dat$K)),
                                            size = if (negbin) as.array(0.03) else numeric(0)),
                    control = list(adapt_delta = 0.99, max_treedepth = 12))
    dr <- rstan::extract(fit)
    beta <- dr$theta %*% t(free %*% R_inv) + dr$b %*% t(range)
    s <- summary(fit, pars = c("theta", "b", "tau", if (negbin) "size"))$summary
    cat(sprintf("%-10s b0 %.5f / %.5f, divergent %d, max Rhat %.4f, min n_eff %.0f\n", name, mean(beta[, 1]), sd(beta[, 1]),
                get_num_divergent(fit), max(s[, "Rhat"]), min(s[, "n_eff"])))
    hyper <- if (negbin) cbind(dr$tau, dr$size) else dr$tau
    list(beta_mean = I(colMeans(beta)), beta_sd = I(apply(beta, 2, sd)), hyper_mean = I(colMeans(hyper)),
         hyper_sd = I(apply(hyper, 2, sd)), divergent = get_num_divergent(fit), max_rhat = max(s[, "Rhat"]))
}

d <- read.delim(file.path(DATA_DIR, "gam_test.csv"), stringsAsFactors = TRUE)
b60 <- read.delim(file.path(DATA_DIR, "gam_correction", "binary60.tsv"))
out <- list(gam = list(), glm = list())
for (k in c(0.5, 0.6, 1)) {
    name <- sprintf("offset%02d", as.integer(round(10 * k)))
    d$o <- (d$age - 45) * k
    out$gam[[name]] <- gam_reference(name, y_count ~ s(duration, bs = "cr", k = 8), d, d$o, "poisson")
    m <- suppressWarnings(glm(y_count ~ duration + offset(o), data = d, family = poisson, control = list(maxit = 200)))
    eta <- m$linear.predictors
    out$glm[[name]] <- list(beta = I(unname(coef(m))), se = I(unname(sqrt(diag(vcov(m))))),
                            loglik = sum(d$y_count * eta - exp(eta) - lgamma(d$y_count + 1)))
}
out$gam$offset_ms <- gam_reference("offset_ms", y_count ~ s(age, bs = "cr", k = 8), d, d$duration, "poisson")
d$o <- d$age - 45
out$gam$binary_offset <- gam_reference("binary_offset", y_bin ~ s(duration, bs = "cr", k = 8), d, d$o, "binomial")
out$gam$binary60 <- gam_reference("binary60", y ~ s(x1, bs = "cr") + s(x2, bs = "cr") + s(x3, bs = "cr") + s(x4, bs = "cr") +
                                      s(x5, bs = "cr"), b60, rep(0, nrow(b60)), "binomial", half_normal = 20)
out$glmm <- list()
for (k in c(0.6, 1)) {
    d$o <- (d$age - 45) * k
    m <- glmmTMB::glmmTMB(y_count ~ duration + (1 | speaker) + offset(o), data = d, family = poisson)
    s <- summary(m)$coefficients$cond
    out$glmm[[sprintf("offset%02d", as.integer(round(10 * k)))]] <-
        list(beta = I(unname(s[, 1])), se = I(unname(s[, 2])), loglik = as.numeric(logLik(m)))
}
m <- glmmTMB::glmmTMB(y_bin ~ duration + (1 | speaker) + offset(o), data = d, family = binomial)
s <- summary(m)$coefficients$cond
out$glmm$binary_offset <- list(beta = I(unname(s[, 1])), se = I(unname(s[, 2])), loglik = as.numeric(logLik(m)))

# ── Negative binomial ────────────────────────────────────────────────
# durations.tsv: 600 simulated counts in proportion to a duration in ms, whose
# logarithm is the right offset (durations_log) and the duration itself a wrong
# one (durations_ms): the linear predictor then spans 80 units, on both sides
# of 0. The log-likelihood is written from eta. Models without smooths: direct
# maximization from twelve starting points (glm.nb() and glmmTMB fail on these
# data). Random intercept: the Laplace approximation, maximized directly too.
du <- read.delim(file.path(DATA_DIR, "gam_correction", "durations.tsv"), stringsAsFactors = TRUE)
out$gam$durations_ms <- gam_reference("dur_ms", n ~ s(age, bs = "cr", k = 8), du, du$dur, "negbin", iter = 32000)   # heavy tails
out$gam$durations_log <- gam_reference("dur_log", n ~ s(age, bs = "cr", k = 8), du, du$logdur, "negbin")
out$gam$negbin_offset <- gam_reference("nb_offset", y_nb ~ s(duration, bs = "cr", k = 8), d, d$age - 45, "negbin")
nb_nll <- function(y, eta, th)
    -(lgamma(y + th) - lgamma(th) - lgamma(y + 1) + y * eta + th * log(th) -
      (y + th) * (pmax(eta, log(th)) + log1p(exp(-abs(eta - log(th))))))
nb_reference <- function(y, X, off) {
    k <- ncol(X)
    nll <- function(q) sum(nb_nll(y, as.vector(X %*% q[1:k]) + off, exp(q[k + 1])))
    gr <- function(q) {
        th <- exp(q[k + 1]); eta <- as.vector(X %*% q[1:k]) + off
        pr <- plogis(eta - log(th)); a <- pmax(eta, log(th)) + log1p(exp(-abs(eta - log(th))))
        c(-as.vector(crossprod(X, y - (y + th) * pr)),
          -th * sum(digamma(y + th) - digamma(th) + log(th) + 1 - a - (y + th) / th * (1 - pr)))
    }
    fits <- lapply(1:12, function(s) {
        set.seed(s)
        q <- c(-mean(off) + rnorm(1, 0, 5), rnorm(k - 1, 0, 0.02), log(c(0.02, 0.5, 3)[s %% 3 + 1]))
        for (i in 1:2) q <- nlminb(q, nll, gr, lower = c(rep(-Inf, k), log(1e-3)), upper = c(rep(Inf, k), log(1e4)),
                                   control = list(iter.max = 9000, eval.max = 20000, rel.tol = 1e-15))$par
        q
    })
    v <- vapply(fits, nll, 0); q <- fits[[which.min(v)]]
    stopifnot(sum(v < min(v) + 1e-6) >= 6)
    pr <- plogis(as.vector(X %*% q[1:k]) + off - q[k + 1])
    list(beta = I(q[1:k]), se = I(unname(sqrt(diag(solve(crossprod(X, (y + exp(q[k + 1])) * pr * (1 - pr) * X)))))),
         theta = exp(q[k + 1]), loglik = -min(v))
}
out$negbin <- list(durations_ms = nb_reference(du$n, model.matrix(~ sex + age, du), du$dur),
                   durations_log = nb_reference(du$n, model.matrix(~ sex + age, du), du$logdur),
                   offset10 = nb_reference(d$y_nb, model.matrix(~ duration, d), d$age - 45))
nb_laplace <- function(y, X, off, g, start) {
    J <- max(g)
    nll <- function(q) {
        s <- exp(q[3]); th <- exp(q[4]); e0 <- as.vector(X %*% q[1:2]) + off; u <- rep(0, J)
        part <- function(u) as.vector(rowsum(nb_nll(y, e0 + u[g], th), g)) + u^2 / (2 * s^2)
        for (it in 1:300) {   # Newton for each group, with step halving
            pr <- plogis(e0 + u[g] - log(th))
            gr <- as.vector(rowsum((y + th) * pr - y, g)) + u / s^2
            H <- as.vector(rowsum((y + th) * pr * (1 - pr), g)) + 1 / s^2
            if (sum(gr^2 / H) < 1e-16) break
            a <- rep(1, J); f0 <- part(u)
            repeat {
                bad <- part(u - a * gr / H) > f0 + 1e-13 * abs(f0)
                if (!any(bad) || min(a) < 1e-15) break
                a[bad] <- a[bad] / 2
            }
            u <- u - a * gr / H
        }
        pr <- plogis(e0 + u[g] - log(th))
        sum(part(u)) + J * q[3] + 0.5 * sum(log(as.vector(rowsum((y + th) * pr * (1 - pr), g)) + 1 / s^2))
    }
    o <- list(par = start)
    for (i in 1:6) o <- optim(o$par, nll, control = list(maxit = 4000, reltol = 1e-14, parscale = c(0.3, 0.001, 0.2, 0.05)))
    list(beta = I(o$par[1:2]), sd = exp(o$par[3]), theta = exp(o$par[4]), loglik = -o$value)
}
b <- out$negbin$offset10
out$negbin$offset10_speaker <- nb_laplace(d$y_nb, model.matrix(~ duration, d), d$age - 45, as.integer(d$speaker),
                                          c(b$beta, 0, log(b$theta)))

out <- c(list(engine = "stan, glm, glmmTMB", generated_at = format(Sys.time(), "%Y-%m-%d %H:%M:%S"), R_version = R.version.string,
              rstan_version = as.character(packageVersion("rstan")), mgcv_version = as.character(packageVersion("mgcv")),
              glmmTMB_version = as.character(packageVersion("glmmTMB"))), out)
writeLines(toJSON(out, auto_unbox = TRUE, digits = NA, pretty = TRUE), file.path(.script_dir, "reference_gam_correction.json"))
cat("\nWrote reference_gam_correction.json\n")
