# =====================================================================
# gen_reference_glm_numerics.R — numerics of fixed-effects models:
# IRLS convergence and solver, Gaussian covariance, small p-values.
# =====================================================================
# Run:    Rscript --vanilla gen_reference_glm_numerics.R
#
# Regression test for audit findings A2-F3, A2-F6 and A2-F13 item 1
# (methods-paper audit, 2026-12-11).
#   A2-F3: the IRLS loop of glm() stopped on an absolute change of the
#     coefficients (|Δβ| < 1e-8) and solved the normal equations by LDLᵀ
#     of XᵀWX. An uncentred year-of-birth model was reported as "did not
#     converge after 200 iterations" (right to 1e-6), a no-intercept
#     Poisson model on a predictor of order 1e9 as converged after one
#     iteration, 11 SE from the maximum; accuracy fell as κ(X)².
#   A2-F6: the Gaussian standard errors came from an explicit inverse of
#     XᵀX (error 6e-4 at κ = 2e6), and the SVD was taken on unscaled
#     columns (two predictors on scales 1e-12 and 1e12: wrong by 100 %).
#   A2-F13: p-values were 1 − cdf, hence 0 below about 1e-16.
#
# None of the references comes from an ill-conditioned solve:
#   * year models: R on the centred and scaled u = (yr − 1980)/30 and u²,
#     mapped back to the raw powers (b = T c, V_b = T V_c Tᵀ);
#   * collinearity sweep x2 = x1 + δ z: R on the pair (x1, zz), zz the z
#     actually encoded in the written column, mapped back
#     (b2 = c/δ, b1 = b − c/δ);
#   * scaled no-intercept Poisson model: R on the unscaled predictor;
#   * two-scale Gaussian model: R on the columns brought back to unit
#     scale;
#   * p-values: R's own, on the log scale (pt / pnorm with log.p).
# glm() is run with epsilon = 1e-14 so that its estimates are converged
# to rounding.
#
# Writes test/data/glm_numerics/*.csv and reference_glm_numerics.json.
# =====================================================================

suppressPackageStartupMessages(library(jsonlite))

self_dir <- (function() {
    args <- commandArgs(trailingOnly = FALSE)
    file_arg <- grep("^--file=", args, value = TRUE)
    if (length(file_arg) > 0L) return(normalizePath(dirname(gsub("~+~", " ", sub("^--file=", "", file_arg[1]), fixed = TRUE))))
    getwd()
})()
data_dir <- file.path(self_dir, "..", "..", "data", "glm_numerics")
dir.create(data_dir, showWarnings = FALSE, recursive = TRUE)

# Numbers with 17 significant digits; read back so that R sees what Phonometrica reads.
write_csv17 <- function(d, name) {
    d[] <- lapply(d, function(v) if (is.numeric(v)) trimws(formatC(v, digits = 17, format = "g")) else v)
    path <- file.path(data_dir, name)
    write.table(d, path, sep = "\t", quote = FALSE, row.names = FALSE)
    read.delim(path, stringsAsFactors = FALSE)
}
rglm <- function(f, fam, d) glm(f, family = fam, data = d, control = glm.control(epsilon = 1e-14, maxit = 100))
fit_of <- function(fr) {
    s <- coef(summary(fr))
    list(coef = unname(s[, 1]), se = unname(s[, 2]))
}
mapped <- function(Tm, fr) {
    b <- coef(fr); V <- vcov(fr)
    list(coef = unname(drop(Tm %*% b)), se = unname(sqrt(diag(Tm %*% V %*% t(Tm)))))
}

ref <- list()

# ── 1. Year of birth and its square, not centred (A2-F3) ─────────────
set.seed(2010)
n <- 300
yr <- sample(1950:2010, n, TRUE); uy <- (yr - 1980) / 30
year <- data.frame(yr = yr, yr2 = yr^2,
                   gyr = round(100 + 5 * uy - 4 * uy^2 + rnorm(n, 0, 3), 3),
                   byr = rbinom(n, 1, plogis(-0.3 + 1.0 * uy + 0.8 * uy^2)),
                   pyr = rpois(n, exp(1 + 0.5 * uy - 0.4 * uy^2)))
year <- write_csv17(year, "year.csv")
Ty <- rbind(c(1, -66, 66^2), c(0, 1 / 30, -2 * 66 / 30), c(0, 0, 1 / 900))   # u = (yr - 1980) / 30 = yr / 30 - 66
year$u <- (year$yr - 1980) / 30
ref$year <- list()
for (f in c("gaussian", "binomial", "poisson")) {
    resp <- c(gaussian = "gyr", binomial = "byr", poisson = "pyr")[[f]]
    fr <- if (f == "gaussian") lm(as.formula(paste(resp, "~ u + I(u^2)")), year)
          else rglm(as.formula(paste(resp, "~ u + I(u^2)")), f, year)
    r <- mapped(Ty, fr)
    r$formula <- paste(resp, "~ yr + yr2"); r$family <- f
    ref$year[[f]] <- r
}

# ── 2. Collinearity sweep x2 = x1 + δ z (A2-F3, A2-F6) ───────────────
set.seed(2011)
x1 <- round(rnorm(n), 4); z <- round(rnorm(n), 4); eta <- 0.3 + 0.8 * x1 + 0.5 * z
near <- data.frame(x1 = x1, z = z, yg = round(100 + 20 * eta + rnorm(n, 0, 10), 3),
                   yb = rbinom(n, 1, plogis(eta)), yp = rpois(n, exp(1 + 0.5 * eta)))
deltas <- c(d2 = 1e-2, d3 = 1e-3, d4 = 1e-4, d5 = 1e-5, d6 = 1e-6, d7 = 2e-7, d8 = 1e-8)
for (nm in names(deltas)) near[[paste0("x2_", nm)]] <- x1 + deltas[[nm]] * z
near <- write_csv17(near, "near.csv")
kappa2 <- function(X) { s <- svd(scale(X, center = FALSE, scale = sqrt(colSums(X^2))))$d; s[1] / s[length(s)] }
ref$near <- list()
for (f in c("gaussian", "binomial", "poisson")) {
    resp <- c(gaussian = "yg", binomial = "yb", poisson = "yp")[[f]]
    for (nm in names(deltas)) {
        dl <- deltas[[nm]]; v <- paste0("x2_", nm)
        d <- data.frame(y = near[[resp]], x1 = near$x1, zz = (near[[v]] - near$x1) / dl)
        fr <- if (f == "gaussian") lm(y ~ x1 + zz, d) else rglm(y ~ x1 + zz, f, d)
        r <- mapped(rbind(c(1, 0, 0), c(0, 1, -1 / dl), c(0, 0, 1 / dl)), fr)
        r$formula <- paste0(resp, " ~ x1 + ", v); r$family <- f
        r$kappa <- kappa2(cbind(1, near$x1, near[[v]]))
        # Beyond R's tolerance (lm's QR, 1e-7) the design is rank deficient for
        # Phonometrica too (batch 2's rank check): an error is expected.
        r$refused <- nm == "d8"
        ref$near[[paste0(f, "_", nm)]] <- r
    }
}

# ── 3. Poisson model without intercept, predictor in other units (A2-F3) ──
set.seed(2006)
m <- 400
x <- round(rnorm(m), 3); expo <- round(runif(m, 0.5, 20), 2)
noint <- data.frame(x = x, yp = rpois(m, expo * exp(-1 + 0.4 * x)))
for (s in c("s9", "s12")) noint[[paste0("x_", s)]] <- x * c(s9 = 1e9, s12 = 1e12)[[s]]
noint <- write_csv17(noint, "noint.csv")
fr <- rglm(yp ~ 0 + x, "poisson", noint)
ref$noint <- c(fit_of(fr), list(formula = "yp ~ 0 + x", family = "poisson",
                                scaled = list(x_s9 = 1e9, x_s12 = 1e12)))

# ── 4. Two predictors on scales 1e-12 and 1e12 (A2-F6) ───────────────
scales <- data.frame(x1 = near$x1, z = near$z, yg = near$yg)
scales$tiny <- scales$x1 * 1e-12; scales$huge <- scales$z * 1e12
scales <- write_csv17(scales, "scales.csv")
fr <- lm(yg ~ a + b, data.frame(yg = scales$yg, a = scales$tiny * 1e12, b = scales$huge * 1e-12))
r <- mapped(diag(c(1, 1e12, 1e-12)), fr)
r$formula <- "yg ~ tiny + huge"; r$family <- "gaussian"
ref$scales <- r

# ── 5. p-values below 1e-100 (A2-F13) ────────────────────────────────
set.seed(2013)
k <- 100
xp <- round(seq(-1, 1, length.out = k), 4)
pv <- data.frame(x = xp, y = round(1 + 2 * xp + rnorm(k, 0, 0.1), 5))
mu <- exp(3 + 1.2 * xp)
pv$count <- rpois(k, mu)
pv <- write_csv17(pv, "pvalues.csv")
fr <- lm(y ~ x, pv); s <- coef(summary(fr))
tval <- s["x", 3]
ref$pvalue_t <- list(formula = "y ~ x", family = "gaussian", index = 2, stat = tval,
                     log_p = log(2) + pt(-abs(tval), df.residual(fr), log.p = TRUE))
fr <- rglm(count ~ x, "poisson", pv); s <- coef(summary(fr))
zval <- s["x", 3]
ref$pvalue_z <- list(formula = "count ~ x", family = "poisson", index = 2, stat = zval,
                     log_p = log(2) + pnorm(-abs(zval), log.p = TRUE))
stopifnot(ref$pvalue_t$log_p < log(1e-100), ref$pvalue_z$log_p < log(1e-100),
          ref$pvalue_t$log_p > log(1e-300), ref$pvalue_z$log_p > log(1e-300))

out <- file.path(self_dir, "reference_glm_numerics.json")
writeLines(toJSON(ref, auto_unbox = TRUE, digits = NA, pretty = TRUE), out)
cat("wrote", out, "\n")
cat("kappa(X) of the sweep:", sapply(ref$near[paste0("gaussian_", names(deltas))], `[[`, "kappa"), "\n")
cat("log p:", ref$pvalue_t$log_p / log(10), ref$pvalue_z$log_p / log(10), "(log10)\n")
