# =====================================================================
# gen_reference_scaled_residuals.R — simulation-based scaled residuals
# (phon/statistics/scaled_residuals.cpp) against DHARMa 0.4.7 on the
# engine's own simulations.
# =====================================================================
# Run:    Rscript --vanilla gen_reference_scaled_residuals.R <path to phon_stats>
#
# Regression tests for audit findings A8-F1 to F13 (methods-paper audit,
# 2026-12-12). The residuals are DHARMa's (simulateResiduals, method =
# "PIT"); random effects are kept at their estimates (conditional simulation,
# the default since 2026-12-26, as in DHARMa 0.5) or redrawn in every data set
# (unconditional simulation, tags *_uncond); their tests are
# Monte Carlo tests among the simulated data sets (see the header of
# scaled_residuals.hpp). The simulated responses come from the samplers of
# phon/engine/base/random_stream.hpp (fix batch 12), which give the same draws
# with every C++ standard library.
#
# What this script does:
#   1. writes the data sets to test/data/scaled_residuals/;
#   2. runs phon_stats on a dump script: for every model, the residuals at
#      seed 42 and 1000 simulations, in an exact encoding (seven 16-bit
#      chunks of x/16: scripts print 15 digits), the simulated responses
#      (15 digits), the fixed-effects predictions and the tests;
#   3. with DHARMa 0.4.7, on those simulations: the bounds of each residual
#      (getQuantile, method = "PIT": the proportion of simulations below
#      and at most y_i), the K-S statistic of ks.test, testDispersion
#      (createDHARMa with the engine's reference as
#      fittedPredictedResponse: the fitted values, or the fixed-effects
#      predictions when the random effects are redrawn), the outlier count and binom.test of
#      testOutliers(type = "binomial") on the engine's residuals;
#   4. for models whose residuals are not randomised (continuous
#      responses), the Monte Carlo p-values recomputed from the same
#      simulations: every simulated vector ranked among the other
#      simulations and the observed one, its K-S statistic and outlier
#      count, p = (1 + #{T_s >= T_obs}) / (m + 1); the outlier test
#      two-sided as binom.test: the data sets whose count is no more
#      frequent among the m + 1 than the observed count;
#   5. writes reference_scaled_residuals.json: the residuals of the
#      models at 17 digits (they changed once, in fix batch 12, when the
#      samplers of the C++ standard library were replaced; the test of
#      their mean over seeds is in the hand-over note of that batch), and
#      the values of 3 and 4.
#
#   6. with lme4: the effective degrees of freedom of the mixed models
#      (sum of the hat values of the joint fit of the fixed and random
#      effects) and the correction of the Poisson dispersion ratio,
#      sum(mu) / sum(mu (1 - h)), from dense matrices.
#
# The residuals stored are the engine's (they define the regression
# test); everything compared with them comes from DHARMa or from the
# formulas above.
# =====================================================================

suppressMessages({ library(DHARMa); library(jsonlite); library(lme4) })
stopifnot(as.character(packageVersion("DHARMa")) == "0.4.7")
args <- commandArgs(TRUE)
phon_stats <- if (length(args)) args[1] else Sys.getenv("PHON_STATS")
stopifnot(nzchar(phon_stats), file.exists(phon_stats))
here <- dirname(normalizePath(sub("^--file=", "", grep("^--file=", commandArgs(FALSE), value = TRUE)[1])))
data_dir <- normalizePath(file.path(here, "..", "..", "data"), mustWork = TRUE)
out_dir <- file.path(data_dir, "scaled_residuals"); dir.create(out_dir, showWarnings = FALSE)
w <- function(d, f) { num <- sapply(d, is.numeric); d[num] <- lapply(d[num], signif, 10)
  write.table(d, file.path(out_dir, f), sep = "\t", quote = FALSE, row.names = FALSE) }

# ── 1. Data ─────────────────────────────────────────────────────────
set.seed(20261212)
n <- 200; x <- round(rnorm(n), 4); f <- sample(c("a", "b", "c"), n, TRUE)
w(data.frame(y = 2 + x + (f == "b") + rnorm(n), x, f), "lm.tsv")
w(data.frame(y = 1 + x + rt(n, 4), x), "student.tsv")
mu <- plogis(0.3 + 0.5 * x); w(data.frame(y = rbeta(n, mu * 10, (1 - mu) * 10), x), "beta.tsv")
e <- runif(n, 0.5, 3)
w(data.frame(y = rpois(n, e * exp(0.3 + 0.5 * x)), x, log_e = log(e)), "pois_offset.tsv")
w(data.frame(y = rnbinom(n, mu = exp(1 + 0.4 * x), size = 2), x), "negbin.tsv")
w(data.frame(y = rbinom(n, 1, plogis(0.2 + x)), x), "logit.tsv")
J <- 20; nj <- 10; g <- rep(sprintf("s%02d", 1:J), each = nj); b <- rnorm(J)[rep(1:J, each = nj)]
it <- sample(sprintf("i%02d", 1:12), J * nj, TRUE); bi <- rnorm(12, 0, 0.5)[as.integer(factor(it))]
sl <- rnorm(J, 0, 0.4)[rep(1:J, each = nj)]
w(data.frame(y = 5 + x + 2 * b + rnorm(J * nj), x, g), "lmm.tsv")
w(data.frame(y = 5 + (1 + sl) * x + b + bi + rnorm(J * nj), x, g, item = it), "lmm_slope_crossed.tsv")
w(data.frame(y = rpois(J * nj, exp(0.5 + 0.4 * x + 0.5 * b)), x, g), "pois_mixed.tsv")
w(data.frame(y = rbinom(J * nj, 1, plogis(0.2 + x + b)), x, g), "logit_mixed.tsv")
xs <- round(runif(n), 4); w(data.frame(y = sin(2 * pi * xs) + rnorm(n, 0, 0.3), x = xs), "gam.tsv")
# F2: a correct random-intercept model with a strong speaker effect (ICC 0.8), 20 speakers x 30 tokens.
J2 <- 20; n2 <- 30; g2 <- rep(sprintf("s%02d", 1:J2), each = n2); x2 <- round(rnorm(J2 * n2), 4)
w(data.frame(y = 200 + 10 * x2 + rnorm(J2, 0, 20)[rep(1:J2, each = n2)] + rnorm(J2 * n2, 0, 10), x = x2, g = g2),
  "lmm_icc80.tsv")
# F5: the same random intercept, Poisson.
w(data.frame(y = rpois(J2 * n2, exp(1 + 0.3 * x2 + rnorm(J2, 0, 0.5)[rep(1:J2, each = n2)])), x = x2, g = g2),
  "pois_icc.tsv")
# F3: uniform errors fitted as Gaussian (fewer outliers than a correct model gives), and gross errors.
n3 <- 3000; x3 <- round(rnorm(n3), 4); w(data.frame(y = 1 + x3 + runif(n3, -1, 1), x = x3), "uniform_errors.tsv")
n4 <- 500; x4 <- round(rnorm(n4), 4); y4 <- 1 + x4 + rnorm(n4); y4[c(50, 150, 250, 350, 450, 60, 160, 260)] <- y4[c(50, 150, 250, 350, 450, 60, 160, 260)] + 8
w(data.frame(y = y4, x = x4), "gross_errors.tsv")
# F9 (written after the others, so that the data above do not change): a separated logistic fit (x > 0 gives 1),
# a response that is an exact linear function of x (residual variance zero), and the linear model's data in another
# unit (kHz: the residuals do not change).
n5 <- 60; x5 <- round(rnorm(n5), 4); w(data.frame(y = as.integer(x5 > 0), x = x5), "separated.tsv")
w(data.frame(y = 3 + 2 * x5, x = x5), "perfect.tsv")
lm_d <- read.delim(file.path(out_dir, "lm.tsv")); lm_d$y <- lm_d$y / 1000; w(lm_d, "lm_khz.tsv")
# F14 (guard of the tests with few observations per coefficient): a correct Poisson model with a factor of 40 levels
# and 5 observations per level (41 coefficients, n/p = 4.9).
g6 <- factor(sprintf("g%02d", rep(1:40, each = 5))); x6 <- round(rnorm(200), 4)
w(data.frame(y = rpois(200, exp(0.5 + 0.3 * x6 + rnorm(40, 0, 0.5)[as.integer(g6)])), x = x6, g = g6), "pois_many.tsv")
# ... and one with 45 levels and 4 observations per level (46 coefficients, n = 180: p / sqrt(n) = 3.43).
g7 <- factor(sprintf("g%02d", rep(1:45, each = 4))); x7 <- round(rnorm(180), 4)
w(data.frame(y = rpois(180, exp(0.5 + 0.3 * x7 + rnorm(45, 0, 0.5)[as.integer(g7)])), x = x7, g = g7), "pois_dense.tsv")

# Conditional simulation (2026-12-26): a correct Poisson model with crossed factors and a random slope, 30 speakers x 60
# tokens, 60 items; and overdispersed counts (negative binomial, theta = 3) fitted as Poisson, 20 speakers x 20 tokens.
n8 <- 1800; g8 <- rep(1:30, each = 60); i8 <- sample(1:60, n8, TRUE); x8 <- round(rnorm(n8), 4)
b8 <- rnorm(30, 0, 0.5); s8 <- rnorm(30, 0, 0.2); w8 <- rnorm(60, 0, 0.4)
w(data.frame(y = rpois(n8, exp(0.6 + (0.3 + s8[g8]) * x8 + b8[g8] + w8[i8])), x = x8, g = sprintf("s%02d", g8),
             item = sprintf("i%02d", i8)), "pois_crossed.tsv")
g9 <- rep(1:20, each = 20); x9 <- round(rnorm(400), 4)
w(data.frame(y = rnbinom(400, mu = exp(0.7 + 0.3 * x9 + rnorm(20, 0, 0.7)[g9]), size = 3), x = x9,
             g = sprintf("s%02d", g9)), "pois_overdispersed.tsv")

models <- list(
  lm = list(data = "lm.tsv", formula = "y ~ x + f", family = "gaussian", method = "-"),
  student = list(data = "student.tsv", formula = "y ~ x", family = "student", method = "-"),
  beta = list(data = "beta.tsv", formula = "y ~ x", family = "beta", method = "-"),
  pois_offset = list(data = "pois_offset.tsv", formula = "y ~ x + offset(log_e)", family = "poisson", method = "-"),
  negbin = list(data = "negbin.tsv", formula = "y ~ x", family = "negbin", method = "-"),
  logit = list(data = "logit.tsv", formula = "y ~ x", family = "binomial", method = "-"),
  lmm = list(data = "lmm.tsv", formula = "y ~ x + (1 | g)", family = "gaussian", method = "REML"),
  lmm_slope_crossed = list(data = "lmm_slope_crossed.tsv", formula = "y ~ x + (1 + x | g) + (1 | item)",
                           family = "gaussian", method = "REML"),
  pois_mixed = list(data = "pois_mixed.tsv", formula = "y ~ x + (1 | g)", family = "poisson", method = "-"),
  logit_mixed = list(data = "logit_mixed.tsv", formula = "y ~ x + (1 | g)", family = "binomial", method = "-"),
  # The smoothing parameter by GCV, the default when this reference was first made (REML since fix batch 14): the
  # method is stated, so that the simulations of this script and the fit of the test are those of the same model.
  gam = list(data = "gam.tsv", formula = "y ~ s(x)", family = "gaussian", method = "GCV"),
  # Equal K-S statistics among the simulated vectors (12 equal to the observed one at seed 42): the p-value counts
  # them all (they are compared as integers). ks_ties.tsv is not written by this script: it is the data set of the
  # main session's check of fix batch 12 (a Gaussian linear model, n = 300), kept as it is.
  ks_ties = list(data = "ks_ties.tsv", formula = "y ~ x", family = "gaussian", method = "-"),
  pois_crossed = list(data = "pois_crossed.tsv", formula = "y ~ x + (1 + x | g) + (1 | item)", family = "poisson",
                      method = "-"),
  pois_overdispersed = list(data = "pois_overdispersed.tsv", formula = "y ~ x + (1 | g)", family = "poisson",
                            method = "-")
)
for (tag in names(models)) models[[tag]]$random_effects <- "conditional"
# The mixed models again, with the random effects redrawn.
for (tag in c("lmm", "lmm_slope_crossed", "pois_mixed", "logit_mixed")) {
  models[[paste0(tag, "_uncond")]] <- models[[tag]]
  models[[paste0(tag, "_uncond")]]$random_effects <- "unconditional"
}

# ── 2. The engine's residuals and simulations ───────────────────────
tmp <- tempfile("scaled_residuals_"); dir.create(tmp)
dump <- file.path(tmp, "dump.phon")
lines <- c(
  "function enc(x as Number)", "    var v = x / 16", "    var s = \"\"", "    for k = 1 to 7 do",
  "        v = v * 65536", "        var d = floor(v)", "        v = v - d", "        s = s & \" \" & d", "    end",
  "    return s", "end")
for (tag in names(models)) {
  mdl <- models[[tag]]
  fit_call <- if (mdl$method == "-") sprintf("fit(\"%s\", d, \"%s\")", mdl$formula, mdl$family)
              else sprintf("fit(\"%s\", d, \"%s\", {\"fit_method\": \"%s\"})", mdl$formula, mdl$family, mdl$method)
  lines <- c(lines,
    sprintf("var d = load(\"%s\")", file.path(out_dir, mdl$data)),
    sprintf("var m = %s", fit_call),
    sprintf("var t = scaled_residuals(m, {\"simulations\": true, \"random_effects\": \"%s\"})", mdl$random_effects),
    "var r = t[\"residuals\"]",
    sprintf("var fp = t[\"%s\"]", if (mdl$random_effects == "conditional") "fitted" else "fixed_predictions"),
    "var S = t[\"simulations\"]",
    sprintf("print(\"MODEL %s \" & len(r))", tag),
    "for i = 1 to len(r) do",
    "    var parts = []",
    "    for s = 1 to 1000 do",
    "        append(parts, \"\" & S[i, s])",
    "    end",
    "    print(\"R\" & enc(r[i]) & \" F \" & fp[i] & \" S \" & join(parts, \" \"))",
    "end",
    "print(\"T \" & t[\"ks_statistic\"] & \" \" & t[\"ks_p\"] & \" \" & t[\"outliers\"] & \" \" & t[\"outliers_p\"])")
}
writeLines(lines, dump)
out <- system2(phon_stats, dump, stdout = TRUE)
stopifnot(is.null(attr(out, "status")))

dec <- function(chunks) { v <- 0; for (k in seq_along(chunks)) v <- v + chunks[k] * 65536^-k; v * 16 }
parse_model <- function(tag) {
  i0 <- which(startsWith(out, paste0("MODEL ", tag, " ")))
  nn <- as.integer(sub(".* ", "", out[i0]))
  L <- out[(i0 + 1):(i0 + nn)]
  res <- fp <- numeric(nn); S <- matrix(0, nn, 1000)
  for (i in seq_len(nn)) {
    p <- strsplit(L[i], " ", fixed = TRUE)[[1]]
    res[i] <- dec(as.numeric(p[2:8])); fp[i] <- as.numeric(p[10]); S[i, ] <- as.numeric(p[12:1011])
  }
  list(res = res, fp = fp, S = S, T = as.numeric(strsplit(out[i0 + nn + 1], " ")[[1]][-1]))
}

# ── 3, 4. DHARMa and the Monte Carlo reference on the same simulations ─
m_sim <- 1000
grid_D <- function(u) { u <- sort(u); n <- length(u); max(c((1:n) / n - u, u - (0:(n - 1)) / n)) }
# The same statistic times n m, exactly, from the ranks j (residual j/m, end points 0 and 1): the engine compares
# these integers, so that equal statistics are ties whatever the rounding of the doubles.
int_D <- function(j, m) { j <- sort(j); n <- length(j); i <- seq_len(n); max(c(i * m - j * n, j * n - (i - 1) * m)) }
ref <- list(nsim = m_sim, seed = 42, data_dir = "scaled_residuals", models = list())
for (tag in names(models)) {
  mdl <- models[[tag]]; e <- parse_model(tag)
  d <- read.delim(file.path(out_dir, mdl$data)); y <- d$y
  lower <- rowMeans(e$S < y); upper <- rowMeans(e$S <= y)
  tied <- upper > lower
  integer_resp <- mdl$family %in% c("poisson", "negbin", "binomial")
  dh <- createDHARMa(simulatedResponse = e$S, observedResponse = y, fittedPredictedResponse = e$fp,
                     integerResponse = integer_resp)
  dh$scaledResiduals <- e$res     # DHARMa's tests on the engine's residuals (its own jitter differs)
  ks <- suppressWarnings(testUniformity(dh, plot = FALSE))
  disp <- testDispersion(dh, plot = FALSE, alternative = "two.sided")
  outl <- testOutliers(dh, type = "binomial", plot = FALSE)
  r <- list(data = mdl$data, formula = mdl$formula, family = mdl$family, method = mdl$method,
            random_effects = mdl$random_effects, residuals = sprintf("%.17g", e$res), lower = lower, upper = upper, tied = which(tied),
            ks_D = unname(ks$statistic), dispersion_ratio = unname(disp$statistic), dispersion_p = disp$p.value,
            outliers = unname(outl$statistic[1]), outliers_p_binomial = outl$p.value)
  if (!any(tied)) {
    # Every simulated vector ranked among the other simulations and the observed one (no ties: continuous).
    A <- cbind(y, e$S); D <- O <- numeric(m_sim + 1)
    R <- t(apply(A, 1, rank, ties.method = "first")) - 1           # rank among the m others
    U <- pmin(pmax(R / m_sim, 1e-10), 1 - 1e-10)
    stopifnot(all(abs(U[, 1] - pmin(pmax(e$res, 1e-10), 1 - 1e-10)) == 0))
    Dn <- numeric(m_sim + 1)
    for (k in 1:(m_sim + 1)) { D[k] <- grid_D(U[, k]); Dn[k] <- int_D(R[, k], m_sim)
                               O[k] <- sum(U[, k] < 1 / (m_sim + 1) | U[, k] > 1 - 1 / (m_sim + 1)) }
    r$mc_ks_p <- (1 + sum(Dn[-1] >= Dn[1])) / (m_sim + 1)
    r$mc_ks_ties <- sum(Dn[-1] == Dn[1])
    freq <- table(O); f <- as.vector(freq[as.character(O)])          # frequency of each count among the m + 1
    r$mc_outliers_p <- (1 + sum(f[-1] <= f[1])) / (m_sim + 1)        # binom.test's two-sided rule
    r$mc_outliers_expected <- mean(O[-1])
    r$mc_ks_D <- D[1]
  }
  ref$models[[tag]] <- r
}
# The correction of the observed spread of a Poisson GLM (A8-F6): sum(mu) / (sum(mu) - sum(mu * h)), h the hat
# values of the same model fitted by glm().
lev <- function(f, file) { d <- read.delim(file.path(out_dir, file)); fit <- glm(f, poisson, d)
  mu <- fitted(fit); h <- hatvalues(fit); sum(mu) / (sum(mu) - sum(mu * h)) }
ref$leverage_correction <- list(pois_offset = lev(y ~ x + offset(log_e), "pois_offset.tsv"),
                                pois_many = lev(y ~ x + g, "pois_many.tsv"))
# Mixed models: the hat values of the joint fit (lme4, dense matrices; the random effects in units of their SD).
joint <- function(f, file, family) {
  d <- read.delim(file.path(out_dir, file))
  fit <- if (family == "gaussian") lmer(f, d) else glmer(f, d, family = family)
  mu <- fitted(fit); X <- getME(fit, "X"); Z <- as.matrix(t(getME(fit, "Zt")) %*% t(getME(fit, "Lambdat")))
  W <- switch(family, gaussian = rep(1, nrow(X)), poisson = mu, binomial = mu * (1 - mu))
  A <- cbind(Z, X); H <- crossprod(A * sqrt(W)) + diag(c(rep(1, ncol(Z)), rep(0, ncol(X))))
  h <- W * rowSums((A %*% solve(H)) * A)
  list(edf = sum(h), correction = if (family == "poisson") sum(mu) / sum(mu * (1 - h)) else 1)
}
ref$joint_leverage <- list(
  lmm = joint(y ~ x + (1 | g), "lmm.tsv", "gaussian"),
  lmm_slope_crossed = joint(y ~ x + (1 + x | g) + (1 | item), "lmm_slope_crossed.tsv", "gaussian"),
  pois_mixed = joint(y ~ x + (1 | g), "pois_mixed.tsv", "poisson"),
  logit_mixed = joint(y ~ x + (1 | g), "logit_mixed.tsv", "binomial"),
  pois_crossed = joint(y ~ x + (1 + x | g) + (1 | item), "pois_crossed.tsv", "poisson"),
  pois_overdispersed = joint(y ~ x + (1 | g), "pois_overdispersed.tsv", "poisson"))
ref$generated <- sprintf("R %s, DHARMa %s, lme4 %s, %s", getRversion(), packageVersion("DHARMa"), packageVersion("lme4"),
                         Sys.Date())
writeLines(toJSON(ref, auto_unbox = TRUE, digits = NA, pretty = TRUE),
           file.path(here, "reference_scaled_residuals.json"))
unlink(tmp, recursive = TRUE)
cat("wrote", file.path(here, "reference_scaled_residuals.json"), "\n")
