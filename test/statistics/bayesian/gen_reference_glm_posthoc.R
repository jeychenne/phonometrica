# =====================================================================
# statistics/bayesian/gen_reference_glm_posthoc.R
# =====================================================================
# Reference for test_glm_posthoc.phon: the 95% bounds of the coefficients, of
# the pairwise contrasts and of the predictions of y ~ g + x, with the default
# priors, on three small samples whose posterior is skewed:
#
#   binary     45 binary observations (2, 8 and 13 successes in the levels)
#   separated  36 binary observations; the third level has successes only
#   counts     21 counts (Poisson)
#
# The model is written out in Stan: y ~ bernoulli_logit or poisson_log of X b,
# with independent normal priors on the rows of C b (phon_prior_matrix in
# _helpers.R). Nothing comes from Phonometrica.
#
# For each data set, 12 linear functions of the coefficients (`l`, a row each):
# the 4 coefficients, the contrasts b - a, c - a and c - b, and the linear
# predictor at the 5 rows of newdata.tsv. For each: posterior mean, SD,
# bounds, probability of a positive value, and the Monte Carlo errors of the
# bounds (posterior::mcse_quantile).
#
# And on the scale of the response, for the 5 predictions and for the marginal
# means of the 3 levels of g (at the mean of x): `response_mean` and
# `response_sd`, the posterior mean and SD of the probability or of the count,
# with the Monte Carlo error of the mean (posterior::mcse_mean).
#
# Output: reference_glm_posthoc.json and test/data/glm_posthoc/*.tsv.
#
# Usage:  LC_ALL=C.UTF-8 Rscript gen_reference_glm_posthoc.R
#         (one minute to compile, one to sample 3 x 4 x 60,000 draws; about 3 GB.
#         PHON_STAN_CACHE keeps the compiled program.)
# =====================================================================

.script_dir <- local({
    args <- commandArgs(trailingOnly = FALSE)
    f <- sub("^--file=", "", args[grep("^--file=", args)])
    if (length(f) == 1) dirname(normalizePath(f)) else getwd()
})
source(file.path(.script_dir, "_helpers.R"))
suppressPackageStartupMessages(library(rstan))
DATA_DIR <- file.path(normalizePath(file.path(.script_dir, "..", "..", "data")), "glm_posthoc")
ITER <- 60000L
WARMUP <- 2000L

stan_code <- "
data {
  int<lower=1> n;
  int<lower=1> p;
  int<lower=0> y[n];
  int<lower=0, upper=1> counts;
  matrix[n, p] X;
  matrix[p, p] C;
  vector[p] pm;
  vector<lower=0>[p] ps;
}
parameters {
  vector[p] b;
}
model {
  C * b ~ normal(pm, ps);             // det C = 1
  if (counts) y ~ poisson_log(X * b);
  else y ~ bernoulli_logit(X * b);
}
"
compiled <- function() {
    cache <- Sys.getenv("PHON_STAN_CACHE", "")
    if (!nzchar(cache)) return(stan_model(model_code = stan_code))
    code <- tempfile()
    writeLines(stan_code, code)
    path <- file.path(path.expand(cache), paste0("glm_posthoc-", tools::md5sum(code), "-rstan", packageVersion("rstan"), "-R",
                                                 getRversion(), "-", R.version$platform, ".rds"))
    if (file.exists(path)) return(readRDS(path))
    m <- stan_model(model_code = stan_code)
    saveRDS(m, path)
    m
}

# The data, written with the digits that both programs read.
dir.create(DATA_DIR, showWarnings = FALSE)
tsv <- function(d, name) write.table(d, file.path(DATA_DIR, name), sep = "\t", quote = FALSE, row.names = FALSE)
set.seed(20261223)
g <- rep(c("a", "b", "c"), each = 15)
x <- round(rnorm(45), 3)
tsv(data.frame(y = rbinom(45, 1, plogis(c(a = -1.8, b = -0.4, c = 0.8)[g] + 0.8 * x)), g, x), "binary.tsv")
g <- rep(c("a", "b", "c"), each = 12)
x <- round(rnorm(36), 3)
tsv(data.frame(y = c(rep(0, 11), 1, rbinom(12, 1, 0.5), rep(1, 12)), g, x), "separated.tsv")
g <- rep(c("a", "b", "c"), each = 7)
x <- round(rnorm(21), 3)
tsv(data.frame(y = rpois(21, exp(c(a = -1.2, b = 0, c = 0.7)[g] + 0.3 * x)), g, x), "counts.tsv")
nd <- data.frame(g = c("a", "a", "b", "c", "c"), x = c(-1, 0, 1, 0, 1.5))
tsv(nd, "newdata.tsv")

L <- rbind(diag(4), c(0, 1, 0, 0), c(0, 0, 1, 0), c(0, -1, 1, 0), model.matrix(~ g + x, nd))
labels <- c("(Intercept)", "g[b]", "g[c]", "x", "b - a", "c - a", "c - b", paste("prediction", 1:5))
program <- compiled()
run <- function(name, family) {
    d <- read.delim(file.path(DATA_DIR, paste0(name, ".tsv")))
    pr <- phon_prior_matrix(~ g + x, d)
    s <- phon_default_scale(d$y, family)
    dat <- list(n = nrow(d), p = 4L, y = d$y, counts = as.integer(family == "poisson"), X = model.matrix(~ g + x, d), C = pr$C,
                pm = c(compute_link_stats(d$y, family)$mean, 0, 0, 0), ps = s / pr$d)
    fit <- sampling(program, data = dat, chains = 4, cores = .PHON_BAYES_CORES, warmup = WARMUP, iter = WARMUP + ITER,
                    seed = .PHON_BAYES_SEED, refresh = 0, control = list(adapt_delta = 0.95))
    divergent <- get_num_divergent(fit)
    rhat <- max(summary(fit)$summary[, "Rhat"], na.rm = TRUE)
    stopifnot(rhat < 1.01, divergent <= 0.001 * 4 * ITER)
    b <- as.array(fit)[, , 1:4]
    v <- t(apply(L, 1, function(l) {
        q <- apply(b, 2, function(m) m %*% l)
        c(mean(q), sd(as.vector(q)), quantile(q, c(0.025, 0.975), names = FALSE), mean(q > 0),
          posterior::mcse_quantile(q, probs = c(0.025, 0.975)))
    }))
    inverse <- if (family == "poisson") exp else plogis
    grid <- model.matrix(~ g + x, data.frame(g = c("a", "b", "c"), x = mean(d$x)))
    response <- t(apply(rbind(L[8:12, ], grid), 1, function(l) {
        mu <- inverse(apply(b, 2, function(m) m %*% l))
        c(mean(mu), sd(as.vector(mu)), posterior::mcse_mean(mu))
    }))
    stopifnot(max(response[, 3] / response[, 2]) < 0.01)
    mcse <- max(v[, 6:7] / v[, 2])
    cat(sprintf("%s: divergent = %d, max Rhat = %.4f, largest Monte Carlo error of a bound = %.4f SD\n", name, divergent, rhat, mcse))
    stopifnot(mcse < 0.02)
    list(divergent = divergent, max_rhat = rhat, mean = v[, 1], sd = v[, 2], lower = v[, 3], upper = v[, 4], p_positive = v[, 5],
         mcse_lower = v[, 6], mcse_upper = v[, 7], response_mean = response[, 1], response_sd = response[, 2],
         mcse_response_mean = response[, 3])
}
out <- list(engine = "stan", generated_at = format(Sys.time(), "%Y-%m-%d %H:%M:%S"), R_version = R.version.string,
            rstan_version = as.character(packageVersion("rstan")),
            sampling = list(chains = 4, iter = ITER, warmup = WARMUP, seed = .PHON_BAYES_SEED),
            labels = labels, l = unname(L),
            binary = run("binary", "binomial"), separated = run("separated", "binomial"), counts = run("counts", "poisson"))
writeLines(toJSON(out, auto_unbox = TRUE, digits = NA, pretty = FALSE), file.path(.script_dir, "reference_glm_posthoc.json"))
cat("Wrote reference_glm_posthoc.json\n")
