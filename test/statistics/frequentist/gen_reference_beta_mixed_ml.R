# =====================================================================
# gen_reference_beta_mixed_ml.R — beta random-intercept models against
# the exact maximum-likelihood fit (adaptive Gauss–Hermite quadrature)
# and glmmTMB.
# =====================================================================
# Run:    Rscript gen_reference_beta_mixed_ml.R
#
# Regression test for audit finding A1-F2 (methods-paper audit,
# 2026-12-10). The inner solver of the mixed engine used to build its
# weights and working response for the beta family from V(μ) and dμ/dη,
# which for beta are those of a quasi-likelihood (score (1+φ)(y−μ),
# weight (1+φ)μ(1−μ)), not of the beta log-likelihood. The conditional
# modes and the log-determinant were therefore not those of the Laplace
# approximation of the beta model: on dataset b (φ ≈ 2, means near
# 0.12) the intercept was 0.64 SE off, the random-effect SD 16 % too
# small and the reported log-likelihood 1.0 too high.
#
# Data: the simulation of the audit (audit/repro/A1/check_leads_r.R,
# set.seed(4242)): 30 groups of 20, y ~ x + (1 | s),
#   a: φ = 15, SD(u) = 0.6, intercept 0.3 (means near 0.57);
#   b: φ = 2,  SD(u) = 1.0, intercept −2   (means near 0.12).
#
# References (nothing comes from Phonometrica):
#   * exact maximum likelihood: the marginal likelihood is a product of
#     one-dimensional integrals, computed by 61-node adaptive
#     Gauss–Hermite quadrature (identical with 101 nodes) and maximised
#     with nlminb; standard errors from its numerical Hessian (numDeriv);
#   * glmmTMB (beta_family), whose logLik is the Laplace approximation
#     of the beta marginal likelihood at its estimates — the quantity
#     Phonometrica reports — and whose estimates show what a Laplace fit
#     can attain (within 0.002 SE and 0.2 % of the exact ML here);
#   * laplace_at_ml: the Laplace approximation of the beta model (true
#     conditional mode, observed curvature) at the exact-ML estimates.
#
# Writes test/data/beta_mixed_ml/{a,b}.csv and reference_beta_mixed_ml.json.
# =====================================================================

suppressPackageStartupMessages({ library(glmmTMB); library(jsonlite) })

self_dir <- (function() {
    args <- commandArgs(trailingOnly = FALSE)
    file_arg <- grep("^--file=", args, value = TRUE)
    if (length(file_arg) > 0L) return(normalizePath(dirname(gsub("~+~", " ", sub("^--file=", "", file_arg[1]), fixed = TRUE))))
    getwd()
})()
data_dir <- file.path(self_dir, "..", "..", "data", "beta_mixed_ml")
dir.create(data_dir, showWarnings = FALSE, recursive = TRUE)

# ── Data (as in the audit's check_leads_r.R) ─────────────────────────
set.seed(4242)
mk <- function(J, nj, phi, sd_u, b0) {
    s <- rep(sprintf("s%02d", 1:J), each = nj); x <- round(rnorm(J * nj), 4)
    u <- rep(rnorm(J, 0, sd_u), each = nj); mu <- plogis(b0 + 0.6 * x + u)
    data.frame(y = pmin(pmax(round(rbeta(J * nj, mu * phi, (1 - mu) * phi), 6), 1e-6), 1 - 1e-6), x, s)
}
datasets <- list(a = mk(30, 20, 15, 0.6, 0.3), b = mk(30, 20, 2, 1.0, -2.0))

# ── Exact marginal likelihood by adaptive Gauss–Hermite quadrature ───
gh <- function(n) {
    j <- 1:(n - 1); A <- diag(0, n); A[cbind(j, j + 1)] <- sqrt(j / 2); A <- A + t(A)
    e <- eigen(A, symmetric = TRUE); list(x = e$values, w = sqrt(pi) * e$vectors[1, ]^2)
}
G61 <- gh(61); G101 <- gh(101)
marg <- function(par, d, G) {   # par = (b0, b1, log phi, log sd)
    phi <- exp(par[3]); sdu <- exp(par[4]); tot <- 0
    for (g in split(d, d$s)) {
        h <- function(u) sapply(u, function(ui) { mu <- plogis(par[1] + par[2] * g$x + ui)
            sum(dbeta(g$y, mu * phi, (1 - mu) * phi, log = TRUE)) + dnorm(ui, 0, sdu, log = TRUE) })
        o <- optimize(h, c(-10 * sdu - 5, 10 * sdu + 5), maximum = TRUE, tol = 1e-10); eps <- 1e-4
        cur <- -(h(o$maximum + eps) - 2 * h(o$maximum) + h(o$maximum - eps)) / eps^2; s <- 1 / sqrt(cur)
        z <- o$maximum + sqrt(2) * s * G$x
        tot <- tot + log(sum(G$w * exp(h(z) - o$objective + G$x^2))) + o$objective + log(sqrt(2) * s)
    }
    tot
}
# Laplace approximation of the beta model: true conditional mode, observed curvature.
laplace <- function(par, d) {
    phi <- exp(par[3]); sdu <- exp(par[4]); tot <- 0
    for (g in split(d, d$s)) {
        ll <- function(u) { mu <- plogis(par[1] + par[2] * g$x + u); sum(dbeta(g$y, mu * phi, (1 - mu) * phi, log = TRUE)) }
        u <- optimize(function(u) ll(u) + dnorm(u, 0, sdu, log = TRUE), c(-20, 20), maximum = TRUE, tol = 1e-12)$maximum
        mu <- plogis(par[1] + par[2] * g$x + u); m <- mu * (1 - mu); a <- mu * phi; b <- (1 - mu) * phi
        H <- sum(phi^2 * m^2 * (trigamma(a) + trigamma(b)) - phi * (qlogis(g$y) - digamma(a) + digamma(b)) * m * (1 - 2 * mu)) + 1 / sdu^2
        tot <- tot + ll(u) + dnorm(u, 0, sdu, log = TRUE) + 0.5 * log(2 * pi) - 0.5 * log(H)
    }
    tot
}

models <- list()
for (nm in names(datasets)) {
    d <- datasets[[nm]]
    write.table(d, file.path(data_dir, paste0(nm, ".csv")), sep = "\t", row.names = FALSE, quote = FALSE)
    m <- glmmTMB(y ~ x + (1 | s), d, family = beta_family())
    pt <- c(fixef(m)$cond, log(sigma(m)), log(attr(VarCorr(m)$cond$s, "stddev")))
    o <- nlminb(pt, function(q) -marg(q, d, G61), control = list(rel.tol = 1e-12))
    H <- numDeriv::hessian(function(q) -marg(q, d, G61), o$par); se <- sqrt(diag(solve(H)))
    cat(sprintf("%s: exact ML loglik %.6f (101 nodes: %.6f); coef %s (SE %s); phi %.6f; sd %.6f\n", nm, -o$objective,
                marg(o$par, d, G101), paste(signif(o$par[1:2], 7), collapse = " "), paste(signif(se[1:2], 5), collapse = " "),
                exp(o$par[3]), exp(o$par[4])))
    cat(sprintf("   glmmTMB: coef %s, phi %.6f, sd %.6f, logLik %.6f; Laplace at exact ML %.6f\n",
                paste(signif(pt[1:2], 7), collapse = " "), exp(pt[3]), exp(pt[4]), as.numeric(logLik(m)), laplace(o$par, d)))
    models[[nm]] <- list(
        file = paste0("beta_mixed_ml/", nm, ".csv"), formula = "y ~ x + (1|s)",
        coef_names = c("(Intercept)", "x"),
        ml = list(coef = unname(o$par[1:2]), se = unname(se[1:2]), phi = exp(o$par[3]), ranef_sd = exp(o$par[4]),
                  loglik_exact = -o$objective, laplace_at_ml = laplace(o$par, d)),
        glmmTMB = list(coef = unname(pt[1:2]), se = unname(sqrt(diag(vcov(m)$cond))), phi = sigma(m),
                       ranef_sd = exp(unname(pt[4])), loglik = as.numeric(logLik(m))))
}

out <- list(description = paste("Beta random-intercept models: exact maximum likelihood (adaptive Gauss-Hermite",
                                "quadrature, 61 nodes) and glmmTMB beta_family (audit A1-F2)"),
            r_version = R.version.string, glmmTMB_version = as.character(packageVersion("glmmTMB")),
            models = models)
writeLines(toJSON(out, auto_unbox = TRUE, digits = NA, pretty = TRUE, null = "null"),
           file.path(self_dir, "reference_beta_mixed_ml.json"))
cat("wrote reference_beta_mixed_ml.json\n")
