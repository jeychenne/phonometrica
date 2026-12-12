# =====================================================================
# gen_reference_glm_deviance.R — residual df, residual and null
# deviance, −2 log-likelihood and R² of fixed-effects models.
# =====================================================================
# Run:    Rscript --vanilla gen_reference_glm_deviance.R
#
# Regression test for audit findings A2-F9, A1-F9 and A2-F10
# (methods-paper audit, 2026-12-11).
#   A2-F9: `df` was 0 for binomial and Poisson fits (n − p for the other
#     families), and no residual or null deviance was available.
#   A1-F9: the manual called `deviance` the residual deviance; it is
#     −2 log-likelihood (kept, by the author's decision: scripts and model
#     comparison rely on it). Two fields were added: residual_deviance
#     (R's deviance()) and null_deviance (R's null.deviance, the null
#     model keeping the offset), with df_null (R's df.null).
#   A2-F10: R² and adjusted R² ignored the offset. They are now computed
#     on y − offset. By the author's decision R² keeps the centred total
#     sum of squares for models without an intercept (R uses the
#     uncentred one), so that y ~ 0 + a and y ~ a, the same model, have
#     the same R²; adjusted R² = 1 − [RSS/(n − p)] / [TSS/(n − 1)].
#
# References: glm() for Gaussian, binomial and Poisson models,
# MASS::glm.nb for the negative binomial (deviance at θ̂, null model at
# the same θ̂); summary.lm for R² of models with an intercept; the
# centred formula, computed here, for models without. Beta and Student t
# have no deviance: the fields are NaN, df is n − p.
#
# Writes test/data/glm_deviance/data.csv and reference_glm_deviance.json.
# =====================================================================

suppressPackageStartupMessages({ library(jsonlite); library(MASS) })

self_dir <- (function() {
    args <- commandArgs(trailingOnly = FALSE)
    file_arg <- grep("^--file=", args, value = TRUE)
    if (length(file_arg) > 0L) return(normalizePath(dirname(gsub("~+~", " ", sub("^--file=", "", file_arg[1]), fixed = TRUE))))
    getwd()
})()
data_dir <- file.path(self_dir, "..", "..", "data", "glm_deviance")
dir.create(data_dir, showWarnings = FALSE, recursive = TRUE)

set.seed(2014)
n <- 300
x <- round(rnorm(n), 3); z <- round(rnorm(n), 3); o <- round(runif(n, -1, 1), 3)
expo <- round(runif(n, 0.5, 20), 2); a <- sample(c("k", "p", "t"), n, TRUE)
eta <- -0.3 + 0.9 * x - 0.5 * z + 0.4 * (a == "p")
d <- data.frame(x, z, o, lexpo = log(expo), a, stringsAsFactors = FALSE)
d$yg <- round(10 + 3 * eta + o + rnorm(n, 0, 2), 4)
d$yb <- rbinom(n, 1, plogis(eta + o))
d$yp <- rpois(n, expo * exp(-1 + 0.4 * x))
d$ynb <- rnbinom(n, size = 1.5, mu = exp(1 + 0.4 * x + 0.3 * (a == "t")))
d$ynbo <- rnbinom(n, size = 2, mu = expo * exp(-1 + 0.4 * x))
d$ybeta <- round(rbeta(n, plogis(eta) * 8, (1 - plogis(eta)) * 8), 5)
d$yt <- round(10 + 3 * eta + rt(n, 4), 4)
d[] <- lapply(d, function(v) if (is.numeric(v)) trimws(formatC(v, digits = 17, format = "g")) else v)
write.table(d, file.path(data_dir, "data.csv"), sep = "\t", quote = FALSE, row.names = FALSE)
d <- read.delim(file.path(data_dir, "data.csv"), stringsAsFactors = FALSE)

ctl <- glm.control(epsilon = 1e-14, maxit = 100)
cases <- list(
    gauss         = list(family = "gaussian", formula = "yg ~ x + z"),
    gauss_offset  = list(family = "gaussian", formula = "yg ~ x + offset(o)"),
    gauss_off_only = list(family = "gaussian", formula = "yg ~ offset(o)"),
    gauss_noint   = list(family = "gaussian", formula = "yg ~ 0 + x + z"),
    gauss_factor  = list(family = "gaussian", formula = "yg ~ a"),
    gauss_factor0 = list(family = "gaussian", formula = "yg ~ 0 + a"),
    bin           = list(family = "binomial", formula = "yb ~ x * z"),
    bin_offset    = list(family = "binomial", formula = "yb ~ x + z + offset(o)"),
    bin_noint     = list(family = "binomial", formula = "yb ~ 0 + x + z"),
    pois_offset   = list(family = "poisson", formula = "yp ~ x + offset(lexpo)"),
    pois_noint    = list(family = "poisson", formula = "yp ~ 0 + x + lexpo"),
    pois_factor   = list(family = "poisson", formula = "yp ~ a + x"),
    negbin        = list(family = "negbin", formula = "ynb ~ x + a"),
    negbin_offset = list(family = "negbin", formula = "ynbo ~ x + offset(lexpo)"),
    beta          = list(family = "beta", formula = "ybeta ~ x + z"),
    student       = list(family = "student", formula = "yt ~ x + z"))

ref <- list()
for (nm in names(cases)) {
    k <- cases[[nm]]; f <- as.formula(k$formula)
    r <- k
    if (k$family %in% c("beta", "student")) {
        r$df <- n - length(all.vars(f)[-1]) - 1      # intercept + the predictors
        r$has_deviance <- FALSE
        ref[[nm]] <- r
        next
    }
    fr <- switch(k$family,
                 gaussian = glm(f, gaussian, d, control = ctl),
                 binomial = glm(f, binomial, d, control = ctl),
                 poisson = glm(f, poisson, d, control = ctl),
                 negbin = glm.nb(f, d, control = glm.control(epsilon = 1e-12, maxit = 100)))
    r$has_deviance <- TRUE
    r$df <- fr$df.residual
    r$df_null <- fr$df.null
    r$residual_deviance <- deviance(fr)
    r$null_deviance <- fr$null.deviance
    r$minus2loglik <- -2 * as.numeric(logLik(fr))
    if (k$family == "negbin") r$theta <- fr$theta
    if (k$family == "gaussian") {
        lf <- lm(f, d)
        y0 <- d$yg - (if (is.null(lf$offset)) 0 else lf$offset)
        rss <- sum(residuals(lf)^2); p <- length(coef(lf))
        has_int <- attr(terms(f), "intercept") == 1
        if (has_int) {
            s <- summary(lf)
            r$r2 <- s$r.squared; r$adj_r2 <- s$adj.r.squared
            if (is.na(r$adj_r2)) r$adj_r2 <- 0
        } else {
            # Phonometrica's convention: centred total sum of squares (R: uncentred).
            r$r2 <- 1 - rss / sum((y0 - mean(y0))^2)
            r$adj_r2 <- 1 - (1 - r$r2) * (n - 1) / (n - p)
            r$r2_R_uncentred <- summary(lf)$r.squared
        }
    }
    ref[[nm]] <- r
}
# y ~ 0 + a is the model y ~ a (batch 2: R's coding): same R².
stopifnot(abs(ref$gauss_factor0$r2 - ref$gauss_factor$r2) < 1e-12)

out <- file.path(self_dir, "reference_glm_deviance.json")
writeLines(toJSON(ref, auto_unbox = TRUE, digits = NA, pretty = TRUE), out)
cat("wrote", out, "\n")
