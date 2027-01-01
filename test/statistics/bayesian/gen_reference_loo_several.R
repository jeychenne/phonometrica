# =====================================================================
# gen_reference_loo_several.R — data and references of test_loo_several.phon:
# LOO-IC, WAIC and the SDs of the random effects of binomial, Poisson and
# negative binomial models with several random terms.
#
#   Rscript gen_reference_loo_several.R [set...]     (about 5 minutes for all)
#
# 1. Simulates each data set, with a seed of its own, into
#    ../../data/loo_several/<set>.tsv.
# 2. Samples its posterior with Stan (rstan), with the priors of the test.
# 3. Calls gen_reference_loo_several.py, which calculates the criteria from
#    the draws and writes reference_loo_several.json.
#
# No part of Phonometrica is used.
# =====================================================================

suppressMessages(library(rstan))
here <- dirname(normalizePath(sub("--file=", "", grep("--file=", commandArgs(), value = TRUE)[1])))
data_dir <- file.path(here, "..", "..", "data", "loo_several")
dir.create(data_dir, showWarnings = FALSE)
work <- Sys.getenv("LOO_SEVERAL_WORK", file.path(tempdir(), "loo_several"))
dir.create(work, showWarnings = FALSE, recursive = TRUE)

stan_code <- "
data {
  int<lower=1> N; int<lower=1> P; matrix[N, P] X;
  int<lower=1,upper=3> fam;                               // binomial, Poisson, negative binomial
  array[N] int y;
  int<lower=1> K; array[K] int<lower=1> J;                // blocks of effects
  array[K, N] int idx; matrix[N, K] Z;
  int<lower=0,upper=1> corr;                              // blocks 1 and 2 correlated
}
transformed data {
  int S = sum(J); array[K] int s0;
  s0[1] = 0;
  for (k in 2:K) s0[k] = s0[k-1] + J[k-1];
}
parameters {
  vector[P] b; vector<lower=0>[K] sd; vector[S] z;
  array[corr] real<lower=-1,upper=1> rho; array[fam == 3] real<lower=0> disp;
}
transformed parameters {
  vector[S] u; vector[N] eta = X * b;
  for (k in 1:K) u[(s0[k]+1):(s0[k]+J[k])] = sd[k] * z[(s0[k]+1):(s0[k]+J[k])];
  if (corr) u[(s0[2]+1):(s0[2]+J[2])] = sd[2] * (rho[1] * z[1:J[1]] + sqrt(1 - square(rho[1])) * z[(s0[2]+1):(s0[2]+J[2])]);
  for (k in 1:K) for (i in 1:N) eta[i] += Z[i, k] * u[s0[k] + idx[k, i]];
}
model {
  b[1] ~ normal(0, 5); b[2:P] ~ normal(0, 3);
  sd ~ exponential(-log(0.05)); z ~ std_normal();
  if (fam == 1) y ~ bernoulli_logit(eta);
  else if (fam == 2) y ~ poisson_log(eta);
  else { disp[1] ~ gamma(2, 0.1); y ~ neg_binomial_2_log(eta, disp[1]); }
}"

# The designs: `s` speakers and `w` words (and `v`, a third factor).
crossed <- function(J, I) expand.grid(s = 1:J, w = 1:I)
corpus <- function(n, J, W) { p <- (1:W)^-0.8; data.frame(s = sample(rep_len(1:J, n)), w = sample(W, n, TRUE, p)) }
sparse <- function(n, J, W) data.frame(s = sample(rep_len(1:J, n)), w = sample(rep_len(1:W, n)))
sets <- list(
  bin_crossed_p8 = list(seed = 1, family = "binomial", q = 8, sd = c(1, 1), design = function() crossed(12, 12)),
  bin_corpus     = list(seed = 2, family = "binomial", q = 3, sd = c(0.8, 1.5), design = function() corpus(600, 10, 250)),
  bin_nested     = list(seed = 3, family = "binomial", q = 3, sd = c(0.7, 1.2), design = function() { w <- rep(1:60, each = 4); data.frame(s = (w - 1) %/% 5 + 1, w = w) }),
  bin_slope      = list(seed = 4, family = "binomial", q = 3, sd = c(1, 1), slope = 0.8, design = function() crossed(20, 30)),
  bin_three      = list(seed = 5, family = "binomial", q = 3, sd = c(1, 1, 0.6), design = function() { e <- crossed(12, 40); e$v <- sample(8, nrow(e), TRUE); e }),
  bin_sparse     = list(seed = 6, family = "binomial", q = 3, sd = c(1.2, 1.2), design = function() sparse(600, 120, 119)),
  pois_corpus    = list(seed = 7, family = "poisson", q = 3, sd = c(0.4, 0.7), design = function() corpus(500, 10, 200)),
  negbin_corpus  = list(seed = 8, family = "negbin", q = 3, sd = c(0.4, 0.7), design = function() corpus(500, 10, 200))
)

simulate <- function(name) {
  s <- sets[[name]]; set.seed(20270110 + s$seed)
  e <- s$design(); n <- nrow(e); count <- s$family != "binomial"
  X <- matrix(round(rnorm(n * s$q), 3), n, dimnames = list(NULL, paste0("X", 1:s$q)))
  eta <- (if (count) 0.8 else -0.5) + drop(X %*% (rep(c(1, -1), length.out = s$q) * min(1, 1.6 / sqrt(s$q)) * (if (count) 0.3 else 1)))
  f <- lapply(e, function(v) as.integer(factor(v)))
  for (k in seq_along(f)) eta <- eta + rnorm(max(f[[k]]), 0, s$sd[k])[f[[k]]]
  if (!is.null(s$slope)) eta <- eta + rnorm(max(f[[1]]), 0, s$slope)[f[[1]]] * X[, 1]
  y <- switch(s$family, binomial = rbinom(n, 1, plogis(eta)), poisson = rpois(n, exp(eta)), negbin = rnbinom(n, mu = exp(eta), size = 2))
  d <- data.frame(y = y, X)
  for (k in seq_along(f)) d[[names(e)[k]]] <- sprintf("%s%03d", names(e)[k], f[[k]])
  write.table(d, file.path(data_dir, paste0(name, ".tsv")), sep = "\t", quote = FALSE, row.names = FALSE)
  d
}

run <- function(name, model) {
  s <- sets[[name]]; d <- simulate(name); n <- nrow(d); terms <- intersect(c("s", "w", "v"), names(d))
  f <- lapply(d[terms], function(v) as.integer(factor(v))); Z <- lapply(f, function(.) rep(1, n))
  slope <- !is.null(s$slope)
  if (slope) { f <- c(f[1], f[1], f[-1]); Z <- c(Z[1], list(d$X1), Z[-1]) }
  X <- cbind(1, as.matrix(d[paste0("X", 1:s$q)]))
  data <- list(N = n, P = ncol(X), X = X, fam = match(s$family, c("binomial", "poisson", "negbin")), y = d$y, K = length(f),
               J = array(sapply(f, max)), idx = do.call(rbind, f), Z = do.call(cbind, Z), corr = as.integer(slope))
  fit <- sampling(model, data, chains = 4, cores = 4, warmup = 1000, iter = 9000, thin = 1, seed = 100 + s$seed, refresh = 0,
                  pars = c("b", "sd", "u", "rho", "disp"), control = list(adapt_delta = 0.95))
  su <- summary(fit)$summary
  stopifnot(get_num_divergent(fit) == 0, max(su[, "Rhat"], na.rm = TRUE) < 1.01)
  a <- as.matrix(fit); a <- a[, colnames(a) != "lp__"]
  con <- file(file.path(work, paste0(name, ".bin")), "wb")
  writeBin(c(dim(a), data$P, data$K, data$fam, data$corr), con); writeBin(as.vector(a), con); close(con)
  re <- paste0("(1 | ", terms, ")"); if (slope) re[1] <- "(1 + X1 | s)"
  cat(name, "smallest ESS", round(min(su[, "n_eff"], na.rm = TRUE)), "\n")
  list(family = s$family, formula = paste("y ~", paste(c(paste0("X", 1:s$q), re), collapse = " + ")), terms = terms)
}

args <- commandArgs(TRUE)
names_ <- if (length(args)) args else names(sets)
model <- stan_model(model_code = stan_code)
info <- lapply(setNames(names_, names_), run, model = model)
cat(jsonlite::toJSON(info, auto_unbox = TRUE), file = file.path(work, paste0("info_", names_[1], ".json")))
if (Sys.getenv("LOO_SEVERAL_WORK") == "")
  quit(status = system2("python3", c(shQuote(file.path(here, "gen_reference_loo_several.py")), shQuote(work))))
