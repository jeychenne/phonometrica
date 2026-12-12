# =====================================================================
# gen_reference_scaled_residuals.R — simulation-based scaled residuals
# (phon/analysis/scaled_residuals.cpp) against DHARMa 0.4.7 on the
# engine's own simulations.
# =====================================================================
# Run:    Rscript --vanilla gen_reference_scaled_residuals.R <path to phon_stats>
#
# Regression tests for audit findings A8-F1, F2, F3, F5, F7 and F13
# (methods-paper audit, 2026-12-12). The residuals are DHARMa's
# (simulateResiduals, method = "PIT", unconditional simulation of the
# random effects); their tests are now Monte Carlo tests among the
# simulated data sets (see the header of scaled_residuals.hpp).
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
#      (createDHARMa with the engine's fixed-effects predictions as
#      fittedPredictedResponse), the outlier count and binom.test of
#      testOutliers(type = "binomial") on the engine's residuals;
#   4. for models whose residuals are not randomised (continuous
#      responses), the Monte Carlo p-values recomputed from the same
#      simulations: every simulated vector ranked among the other
#      simulations and the observed one, its K-S statistic and outlier
#      count, p = (1 + #{T_s >= T_obs}) / (m + 1); the outlier test
#      two-sided as binom.test: the data sets whose count is no more
#      frequent among the m + 1 than the observed count;
#   5. writes reference_scaled_residuals.json: the residuals of the
#      "unchanged" models at 17 digits (the engine before and after batch
#      11 of the audit fixes give the same residuals bit for bit: the test
#      passes on both), and the values of 3 and 4.
#
# The residuals stored are the engine's (they define the regression
# test); everything compared with them comes from DHARMa or from the
# formulas above.
# =====================================================================

suppressMessages({ library(DHARMa); library(jsonlite) })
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
  gam = list(data = "gam.tsv", formula = "y ~ s(x)", family = "gaussian", method = "-")
)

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
    "var t = scaled_residuals(m, {\"simulations\": true})",
    "var r = t[\"residuals\"]", "var fp = t[\"fixed_predictions\"]", "var S = t[\"simulations\"]",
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
            residuals = sprintf("%.17g", e$res), lower = lower, upper = upper, tied = which(tied),
            ks_D = unname(ks$statistic), dispersion_ratio = unname(disp$statistic), dispersion_p = disp$p.value,
            outliers = unname(outl$statistic[1]), outliers_p_binomial = outl$p.value)
  if (!any(tied)) {
    # Every simulated vector ranked among the other simulations and the observed one (no ties: continuous).
    A <- cbind(y, e$S); D <- O <- numeric(m_sim + 1)
    R <- t(apply(A, 1, rank, ties.method = "first")) - 1           # rank among the m others
    U <- pmin(pmax(R / m_sim, 1e-10), 1 - 1e-10)
    stopifnot(all(abs(U[, 1] - pmin(pmax(e$res, 1e-10), 1 - 1e-10)) == 0))
    for (k in 1:(m_sim + 1)) { D[k] <- grid_D(U[, k]); O[k] <- sum(U[, k] < 1 / (m_sim + 1) | U[, k] > 1 - 1 / (m_sim + 1)) }
    r$mc_ks_p <- (1 + sum(D[-1] >= D[1])) / (m_sim + 1)
    freq <- table(O); f <- as.vector(freq[as.character(O)])          # frequency of each count among the m + 1
    r$mc_outliers_p <- (1 + sum(f[-1] <= f[1])) / (m_sim + 1)        # binom.test's two-sided rule
    r$mc_outliers_expected <- mean(O[-1])
    r$mc_ks_D <- D[1]
  }
  ref$models[[tag]] <- r
}
ref$generated <- sprintf("R %s, DHARMa %s, %s", getRversion(), packageVersion("DHARMa"), Sys.Date())
writeLines(toJSON(ref, auto_unbox = TRUE, digits = NA, pretty = TRUE),
           file.path(here, "reference_scaled_residuals.json"))
unlink(tmp, recursive = TRUE)
cat("wrote", file.path(here, "reference_scaled_residuals.json"), "\n")
