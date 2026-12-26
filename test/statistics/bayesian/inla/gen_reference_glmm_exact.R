# =====================================================================
# gen_reference_glmm_exact.R: exact references of the two Gaussian models
# of test_glmm.phon,
#
#   R1: nitrogen ~ 1 + (1|site)   (reeds,   n=15,  3 sites)
#   R2: piat ~ agegrp + (1|id)    (reading, n=267, 89 children)
#
# They replace the values of R-INLA for these models. On 26/12/2026 the
# upper bound of sd(residual) in R1 was 0.58 posterior SD too low in
# R-INLA (default settings), and up to 0.16 SD off in R2; the engine was
# within 0.04 SD of the exact values.
#
# Priors: the defaults of Phonometrica, as in README.md (s = 2.5 sd(y)):
# intercept at the means of the predictors ~ N(mean(y), s), slope
# ~ N(0, s / sd(x)), sd(residual) and the SD of the groups ~ PC(s, 0.05).
#
# Method: given the two SDs, the coefficients and the group effects are
# normal, so that the density of the SDs is known up to a constant. It is
# evaluated on a grid of their logarithms (with the Jacobian), and every
# summary is a sum over the grid: SDs directly, coefficients as a mixture
# of normals, WAIC from the normal distribution of each fitted value given
# the SDs. The calculation is repeated on a grid with half as many points
# in each direction, and stops if a summary differs by 0.001 SD or more.
#
# Run from this folder:  LC_ALL=C Rscript --vanilla gen_reference_glmm_exact.R
# (base R and jsonlite, without INLA; a few seconds)
# =====================================================================

suppressPackageStartupMessages(library(jsonlite))

exact_lmm <- function(y, x, g, na, nb) {
    n <- length(y); g <- as.integer(factor(g)); ng <- tabulate(g)
    s <- 2.5 * sd(y); lam <- -log(0.05) / s
    # The design with the predictor at its mean: the priors are independent.
    X <- cbind(rep(1, n), if (!is.null(x)) x - mean(x))
    p <- ncol(X)
    P <- diag(1 / c(s, if (!is.null(x)) s / sd(x))^2, p)
    r <- y - mean(y)
    Tr <- diag(p)    # from the centred coefficients to those of the user
    if (p > 1) Tr[1, 2] <- -mean(x)

    # Log density of (log sd(residual), log sd(group)), coefficients and
    # group effects integrated out; `full` adds the conditional moments.
    point <- function(a, b, full = FALSE) {
        s2 <- exp(2 * a); t2 <- exp(2 * b)
        sh <- t2 / (s2 + ng * t2)
        Vi <- function(M) (M - (sh * rowsum(M, g))[g, , drop = FALSE]) / s2
        ViX <- Vi(X); Vir <- Vi(cbind(r))
        U <- chol(P + crossprod(X, ViX))
        h <- backsolve(U, crossprod(X, Vir), transpose = TRUE)
        logdet <- sum((ng - 1) * log(s2) + log(s2 + ng * t2))
        lp <- -0.5 * logdet - sum(log(diag(U))) - 0.5 * (sum(r * Vir) - sum(h^2)) -
            lam * (exp(a) + exp(b)) + a + b
        if (!full) return(lp)
        beta <- backsolve(U, h)
        Lb <- Tr %*% backsolve(U, diag(p))
        # Fitted values: y - s2 W r and s2 I - s2^2 W, W the inverse of the
        # marginal covariance matrix of y.
        W_r <- Vir - ViX %*% beta
        W_d <- (1 - sh[g]) / s2 - rowSums(t(backsolve(U, t(ViX), transpose = TRUE))^2)
        d <- s2 * drop(W_r); v <- pmax(s2 - s2^2 * W_d, 0)
        c(drop(Tr %*% beta) + c(mean(y), rep(0, p - 1)), sqrt(rowSums(Lb^2)), d, v)
    }

    # Limits of the grid: a coarse grid first, then the region that holds
    # the mass (the lower tail of the SD of the groups is long on the log scale).
    a0 <- log(sd(y)) + seq(-5, 3, length.out = 81)
    b0 <- log(sd(y)) + seq(-14, 4, length.out = 91)
    l0 <- outer(a0, b0, Vectorize(point)); w0 <- exp(l0 - max(l0))
    keep <- function(v, m) range(v[pmax(m, c(m[-1], 0), c(0, m[-length(m)])) > 1e-7 * max(m)])
    ra <- keep(a0, rowSums(w0)); rb <- keep(b0, colSums(w0))
    a <- seq(ra[1], ra[2], length.out = na); b <- seq(rb[1], rb[2], length.out = nb)
    l <- outer(a, b, Vectorize(point)); w <- exp(l - max(l)); w <- w / sum(w)

    sd_summary <- function(u, m) {
        # Bounds: the log density is interpolated on a fine grid, then summed.
        t <- seq(u[1], u[length(u)], length.out = 20001)
        f <- exp(splinefun(u, log(m))(t)); F <- cumsum(f) - f / 2 - f[1] / 2
        q <- function(pr) exp(approx(F / sum(f), t, pr, ties = "ordered")$y)
        mu <- sum(m * exp(u))
        c(mu, sqrt(sum(m * (exp(u) - mu)^2)), q(0.025), q(0.975))
    }
    hyper <- rbind(sd_summary(a, rowSums(w)), sd_summary(b, colSums(w)))

    idx <- which(w > 1e-9 * max(w), arr.ind = TRUE)
    wi <- w[idx]; wi <- wi / sum(wi)
    M <- vapply(seq_len(nrow(idx)), function(k) point(a[idx[k, 1]], b[idx[k, 2]], TRUE), numeric(2 * p + 2 * n))
    fixef <- t(vapply(seq_len(p), function(j) {
        m <- M[j, ]; sdv <- M[p + j, ]; mu <- sum(wi * m)
        sdt <- sqrt(sum(wi * (sdv^2 + (m - mu)^2)))
        F <- function(t) sum(wi * pnorm(t, m, sdv))
        q <- function(pr) uniroot(function(t) F(t) - pr, mu + c(-40, 40) * sdt, tol = 1e-12 * sdt)$root
        c(mu, sdt, q(0.025), q(0.975), max(F(0), 1 - F(0)))
    }, numeric(5)))

    s2 <- rep(exp(2 * a[idx[, 1]]), each = n)
    d <- M[2 * p + seq_len(n), ]; v <- M[2 * p + n + seq_len(n), ]
    W <- rep(wi, each = n)
    lppd <- log(rowSums(W * dnorm(d, 0, sqrt(s2 + v))))
    m1 <- -0.5 * log(2 * pi * s2) - (d^2 + v) / (2 * s2)
    m2 <- m1^2 + (2 * v^2 + 4 * d^2 * v) / (4 * s2^2)
    pw <- rowSums(W * m2) - rowSums(W * m1)^2
    list(fixef = fixef, hyper = hyper, waic = -2 * (sum(lppd) - sum(pw)), p_waic = sum(pw))
}

entry <- function(tag, formula, y, x, g, coef_names, group_name) {
    r <- exact_lmm(y, x, g, 140, 200)
    h <- exact_lmm(y, x, g, 70, 100)
    err <- max(abs(r$fixef[, 1:4] - h$fixef[, 1:4]) / r$fixef[, 2],
               abs(r$hyper - h$hyper) / r$hyper[, 2], abs(r$waic - h$waic))
    cat(sprintf("%s: largest change from half the grid: %.5f\n", tag, err))
    stopifnot(err < 0.001)
    list(
        formula = formula, engine = "exact", family = "gaussian", converged = TRUE,
        fit = list(nobs = length(y), waic = r$waic, p_waic = r$p_waic),
        fixef = list(names = I(coef_names), post_mean = I(r$fixef[, 1]), post_sd = I(r$fixef[, 2]),
                     ci_lower = I(r$fixef[, 3]), ci_upper = I(r$fixef[, 4]), pd = I(r$fixef[, 5])),
        hyper = list(names = I(c("sd(residual)", group_name)), post_mean = I(r$hyper[, 1]),
                     post_sd = I(r$hyper[, 2]), ci_lower = I(r$hyper[, 3]), ci_upper = I(r$hyper[, 4]))
    )
}

read_data <- function(f) read.delim(file.path("..", "..", "..", "data", f))
reeds <- read_data("reeds_brinla.csv")
reading <- read_data("reading_brinla.csv")

ref <- list(
    engine = "exact",
    generated_at = format(Sys.time(), "%Y-%m-%d %H:%M:%S %Z"),
    R_version = R.version.string,
    note = "Grid over the two SDs, default priors of Phonometrica: see gen_reference_glmm_exact.R",
    models = list(
        R1 = entry("R1", "nitrogen ~ 1 + (1|site)", reeds$nitrogen, NULL, reeds$site,
                   "Intercept", "sd(Intercept|site)"),
        R2 = entry("R2", "piat ~ agegrp + (1|id)", reading$piat, reading$agegrp, reading$id,
                   c("Intercept", "agegrp"), "sd(Intercept|id)")
    )
)
writeLines(toJSON(ref, auto_unbox = TRUE, pretty = TRUE, digits = 12), "reference_glmm_exact.json")
cat("Wrote reference_glmm_exact.json (2 models)\n")
