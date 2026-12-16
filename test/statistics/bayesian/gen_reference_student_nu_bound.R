# =====================================================================
# gen_reference_student_nu_bound.R — posterior mode of nu, Student-t
# y ~ x with the default priors, near and on the bounds of nu.
# =====================================================================
# Run:    Rscript gen_reference_student_nu_bound.R
#         (after ../frequentist/gen_reference_student_nu_bound.R, which
#          writes the data to test/data/student_nu_bound/)
#
# Regression test for audit finding A1-F1 in its Bayesian form: the
# prior of nu and its Jacobian were evaluated at clamp(nu, 2, 1000), so
# the log-posterior was flat in log nu below log 2; when the mode-finder
# stepped there, the posterior of nu was reported as a point mass
# (mean 2, SD 0, interval [2, 2]) in datasets 4, 7, 8 and 10.
#
# Reference: the posterior mode of the documented default model, on the
# scale the engine works on (log sigma, log nu), computed directly:
#   log-likelihood sum(dt((y - X b)/sigma, nu)) - n log sigma
#   + PC(2.5 sd(y), 0.05) prior on sigma, + log sigma (Jacobian)
#   + Gamma(2, 0.1) prior on nu restricted to [2, 1000], + log nu
# with beta integrated out by the Laplace approximation (fix batch 18,
# audit A5a-F3: the posterior of (sigma, nu), not the joint density at the
# conditional mode of beta): the log posterior at the conditional mode of
# beta, including its default prior (s = 2.5 sd(y); the intercept
# N(mean(y), s) on the line at the mean of x, the slope N(0, s / sd(x))),
# minus 1/2 log|X'WX + L|, W the observed information of the t density at
# that mode, or the working weights (nu + 1) / (nu sigma^2 + r^2) where
# X'WX + L is not positive definite with it, L the prior precision. (The
# references before batch 18 profiled beta out, without its prior.) The
# mode over log nu in [log 2, log 1000] is found by a one-dimensional
# search of this profile. The posterior mean and interval of nu have no
# closed form and are not referenced; the test checks that the reported
# interval is not degenerate and contains the mode. Nothing comes from
# Phonometrica.
# =====================================================================

suppressPackageStartupMessages(library(jsonlite))

self_dir <- (function() {
    args <- commandArgs(trailingOnly = FALSE)
    file_arg <- grep("^--file=", args, value = TRUE)
    if (length(file_arg) > 0L) return(normalizePath(dirname(gsub("~+~", " ", sub("^--file=", "", file_arg[1]), fixed = TRUE))))
    getwd()
})()
data_dir <- file.path(self_dir, "..", "..", "data", "student_nu_bound")

NU_MIN <- 2
NU_MAX <- 1000

lpost <- function(d, nu) {
    X <- cbind(1, d$x); y <- d$y; s <- 2.5 * sd(y); lam <- -log(0.05) / s
    C <- rbind(c(1, mean(d$x)), c(0, 1)); sdv <- c(s, s / sd(d$x)); m <- c(mean(y), 0)
    L <- t(C) %*% diag(1 / sdv^2) %*% C
    lpb <- function(b) sum(dnorm(drop(C %*% b), m, sdv, log = TRUE))
    b0 <- coef(MASS::rlm(X, y))
    g <- function(ls) {   # log p(y, log sigma | nu) with beta integrated out (Laplace), plus the prior of sigma
        sg <- exp(ls)
        f <- function(b) -(sum(dt((y - drop(X %*% b)) / sg, nu, log = TRUE)) - length(y) * ls + lpb(b))
        o <- nlminb(b0, f, control = list(rel.tol = 1e-14))
        r <- y - drop(X %*% o$par); den <- nu * sg^2 + r^2
        H <- t(X) %*% ((nu + 1) * (nu * sg^2 - r^2) / den^2 * X) + L
        if (inherits(try(chol(H), silent = TRUE), "try-error")) H <- t(X) %*% ((nu + 1) / den * X) + L
        -o$objective - 0.5 * determinant(H)$modulus[1] + log(2 * pi) + log(lam) - lam * sg + ls
    }
    o <- optimize(g, log(mad(y)) + c(-3, 3), maximum = TRUE, tol = 1e-10)
    list(lp = o$objective + dgamma(nu, 2, 0.1, log = TRUE) + log(nu), sigma = exp(o$maximum))
}

names <- c("d01", "d03", "d04", "d07", "d08", "d10", "d18", "d22", "heavy")
models <- list()
for (nm in names) {
    d <- read.delim(file.path(data_dir, paste0(nm, ".csv")))
    o <- optimize(function(l) lpost(d, exp(l))$lp, c(log(NU_MIN), log(NU_MAX)), maximum = TRUE, tol = 1e-9)
    nu_map <- exp(o$maximum)
    # On the bound if the profile still rises towards it.
    lp_lo <- lpost(d, NU_MIN)$lp
    if (lp_lo >= o$objective) nu_map <- NU_MIN
    bound <- if (abs(nu_map - NU_MIN) < 1e-6) "lower" else if (abs(nu_map - NU_MAX) < 1e-3) "upper" else "interior"
    s <- lpost(d, nu_map)$sigma
    cat(sprintf("%-6s posterior mode: nu %.6g (%s), sigma %.5f; log-posterior gain over nu = 2: %.3f\n",
                nm, nu_map, bound, s, o$objective - lp_lo))
    models[[nm]] <- list(file = paste0("student_nu_bound/", nm, ".csv"), formula = "y ~ x",
                         nu_mode = nu_map, sigma_mode = s, bound = bound,
                         log_posterior_gain_over_nu_2 = o$objective - lp_lo)
}

out <- list(description = paste("Student t, y ~ x, default priors: posterior mode of (log sigma, log nu),",
                                "nu restricted to [2, 1000], by direct maximisation (audit A1-F1)"),
            r_version = R.version.string, models = models)
writeLines(toJSON(out, auto_unbox = TRUE, digits = NA, pretty = TRUE, null = "null"),
           file.path(self_dir, "reference_student_nu_bound.json"))
cat("wrote reference_student_nu_bound.json\n")
