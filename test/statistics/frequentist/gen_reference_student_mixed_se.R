# =====================================================================
# gen_reference_student_mixed_se.R — standard errors of the fixed
# effects of Student-t mixed models against glmmTMB 1.1.13.
# =====================================================================
# Run:    Rscript --vanilla gen_reference_student_mixed_se.R
#
# Regression test for audit finding A7-F8 (methods-paper audit,
# 2026-12-12): the standard errors of Student-t mixed models were up to
# 41 % above the inverse Hessian of the Laplace log-likelihood at the
# same maximum (audit dataset: SE of a[p]:x 3.265 against glmmTMB's
# 2.311, of x 1.854 against 1.471). The finite-difference Hessian was
# taken of an objective whose inner solve for the random effects stopped
# at a Newton decrement of 1e-6, leaving noise of a few 1e-7 in the
# objective, which a second difference with a step of 1e-3 turns into
# errors as large as the curvature itself.
#
# Data (test/data/student_mixed_se/):
#   audit.tsv   the audit's dataset (audit/repro/A7, check_glmm, case
#               stud_ri): 30 speakers x 6, response yt renamed y;
#               nu-hat = 2.45.
#   audit_khz.tsv, audit_mhz.tsv  the same with y / 1000 and y * 1000
#               (no fit here: the test compares them with the fit of
#               audit.tsv, its log-likelihood minus n log c and its
#               coefficients and SEs divided by c).
#   nu22.tsv, nu5.tsv, nu30.tsv  simulated (sim() below), 40 speakers
#               x 10, y = 150 + a + (slope of a) x + 15 young + u
#               (SD 10) + 8 t_nu, nu = 2.2, 5, 30; seeds chosen among
#               1-15 for nu-hat near the target (2.23, 5.01, 27.9).
#   slope.tsv   the same with nu = 4 and a random slope of x (SD 3),
#               model (1 + x | speaker); nu-hat = 4.02.
#   slope_scaled.tsv  slope.tsv with y * 1e6 and x * 100 (no fit here,
#               as for audit_khz.tsv).
# Model: y ~ a + x + grp + a:x + random part (the order of R's
# coefficients, which is also Phonometrica's for this formula).
#
# The reference is glmmTMB: vcov(m)$cond, the beta block of the inverse
# Hessian of the Laplace objective in all the parameters, and logLik.
# Each fit is checked here against numDeriv's Richardson Hessian of
# glmmTMB's own objective (column se_numderiv, agreement recorded in
# max_rel_numderiv). Starts from the Gaussian fit (glmmTMB's t_family
# does not always converge from its default start on a response in Hz).
# Nothing comes from Phonometrica.
# =====================================================================

suppressPackageStartupMessages({
    library(jsonlite)
    library(glmmTMB)
    library(numDeriv)
})

self_dir <- (function() {
    args <- commandArgs(trailingOnly = FALSE)
    file_arg <- grep("^--file=", args, value = TRUE)
    if (length(file_arg) > 0L) return(normalizePath(dirname(gsub("~+~", " ", sub("^--file=", "", file_arg[1]), fixed = TRUE))))
    getwd()
})()
data_dir <- file.path(self_dir, "..", "..", "data", "student_mixed_se")
dir.create(data_dir, showWarnings = FALSE, recursive = TRUE)
invisible(Sys.setlocale("LC_COLLATE", "C"))

write_tsv <- function(d, file) {
    d[] <- lapply(d, function(v) if (is.numeric(v)) sprintf("%.15g", v) else as.character(v))
    write.table(d, file.path(data_dir, file), sep = "\t", quote = FALSE, row.names = FALSE)
}

sim <- function(seed, nu, J = 40, m = 10, slope = FALSE) {
    set.seed(seed)
    sp <- sprintf("s%02d", 1:J)
    grp <- rep(c("old", "young"), length.out = J)
    d <- data.frame(speaker = rep(sp, each = m), grp = rep(grp, each = m))
    d$a <- sample(c("k", "p", "t"), nrow(d), replace = TRUE)
    d$x <- round(rnorm(nrow(d)), 3)
    u0 <- rnorm(J, 0, 10)[match(d$speaker, sp)]
    u1 <- if (slope) rnorm(J, 0, 3)[match(d$speaker, sp)] else 0
    eff <- c(k = 0, p = 12, t = -10)[d$a]
    sl <- c(k = 6, p = 4, t = 12)[d$a]
    d$y <- round(150 + eff + (sl + u1) * d$x + 15 * (d$grp == "young") + u0 + 8 * rt(nrow(d), nu), 3)
    d
}

# The audit's dataset, if this file is run where the audit's reproducer
# has written it; otherwise the copy already in data_dir is used.
audit_src <- Sys.getenv("A7_CHECK_GLMM", "")
if (nzchar(audit_src) && file.exists(audit_src)) {
    a <- read.delim(audit_src)
    write_tsv(data.frame(speaker = a$speaker, grp = a$grp, a = a$a, x = a$x, y = a$yt), "audit.tsv")
}
audit <- read.delim(file.path(data_dir, "audit.tsv"))
khz <- audit
khz$y <- khz$y / 1000
write_tsv(khz, "audit_khz.tsv")
mhz <- audit
mhz$y <- mhz$y * 1000
write_tsv(mhz, "audit_mhz.tsv")
write_tsv(sim(9, 2.2), "nu22.tsv")
write_tsv(sim(9, 5), "nu5.tsv")
write_tsv(sim(1, 30), "nu30.tsv")
slope_d <- sim(13, 4, slope = TRUE)
write_tsv(slope_d, "slope.tsv")
slope_scaled <- slope_d
slope_scaled$y <- slope_scaled$y * 1e6
slope_scaled$x <- slope_scaled$x * 100
write_tsv(slope_scaled, "slope_scaled.tsv")

ri <- "y ~ a + x + grp + a:x + (1 | speaker)"
cases <- list(
    audit = list(file = "audit.tsv", formula = ri),
    nu22 = list(file = "nu22.tsv", formula = ri),
    nu5 = list(file = "nu5.tsv", formula = ri),
    nu30 = list(file = "nu30.tsv", formula = ri),
    slope = list(file = "slope.tsv", formula = "y ~ a + x + grp + a:x + (1 + x | speaker)")
)

fit_t <- function(d, f) {
    g0 <- glmmTMB(f, d, family = gaussian())
    th <- g0$fit$par[names(g0$fit$par) == "theta"]
    glmmTMB(f, d, family = t_family(),
            start = list(beta = unname(fixef(g0)$cond), betadisp = log(sigma(g0)), theta = th, psi = log(4)))
}

out <- list(generator = "gen_reference_student_mixed_se.R",
            reference = paste("glmmTMB", as.character(packageVersion("glmmTMB"))),
            models = list())
for (tag in names(cases)) {
    cs <- cases[[tag]]
    d <- read.delim(file.path(data_dir, cs$file))
    d$a <- factor(d$a)
    d$grp <- factor(d$grp)
    f <- as.formula(cs$formula)
    m <- fit_t(d, f)
    stopifnot(m$fit$convergence == 0, isTRUE(m$sdr$pdHess))
    nm <- names(m$fit$par)
    H <- hessian(m$obj$fn, m$fit$par, method.args = list(r = 6))
    se_num <- sqrt(diag(solve(H)))[nm == "beta"]
    se <- unname(sqrt(diag(vcov(m)$cond)))
    rec <- list(file = cs$file, formula = cs$formula,
                coef_names_r = names(fixef(m)$cond),
                coef = unname(fixef(m)$cond), se = se, se_numderiv = unname(se_num),
                max_rel_numderiv = max(abs(se_num / se - 1)),
                max_abs_gradient = max(abs(m$obj$gr(m$fit$par))),
                loglik = as.numeric(logLik(m)), sigma = sigma(m),
                nu = unname(exp(m$fit$par[nm == "psi"])))
    out$models[[tag]] <- rec
    cat(sprintf("%-6s nu %.3f loglik %.6f  max |SE numDeriv / SE - 1| %.1e  max |grad| %.1e\n",
                tag, rec$nu, rec$loglik, rec$max_rel_numderiv, rec$max_abs_gradient))
}

# Conditional prediction (re_form = "all") on the audit's dataset: the
# prediction-error variance of x'b + z'u, PEV = z'H^-1 z + m'Vm with
# m = x - X'WZ H^-1 z, H = Z'WZ + D^-1 and V = vcov(m)$cond, at glmmTMB's
# estimates, with W the observed information of the t log-likelihood,
# (nu+1)(nu s^2 - r^2)/(nu s^2 + r^2)^2 (34 of the 180 weights are
# negative), the matrix of the Laplace approximation. Batch 8 used the
# working weights (nu+1)/(nu s^2 + r^2) whenever one weight was negative:
# SEs 4.4062 4.3305 5.0661 instead of 4.7175 5.2409 5.3417 (with the
# corrected V). glmmTMB's se.fit, which adds the uncertainty of the
# variance parameters, is stored for information (0.5-1 % larger).
d <- read.delim(file.path(data_dir, "audit.tsv"))
d$a <- factor(d$a)
d$grp <- factor(d$grp)
f <- y ~ a + x + grp + a:x + (1 | speaker)
m <- fit_t(d, f)
nd <- data.frame(speaker = c("s01", "s12", "s30"), a = factor(c("k", "p", "t"), levels(d$a)),
                 grp = factor(c("old", "old", "young"), levels(d$grp)), x = c(-1.5, 0, 2))
X <- model.matrix(~ a + x + grp + a:x, d)
sp <- factor(d$speaker)
Z <- model.matrix(~ 0 + sp)
b <- fixef(m)$cond
u <- ranef(m)$cond$speaker[levels(sp), 1]
s2nu <- exp(m$fit$par["psi"]) * sigma(m)^2
nu <- exp(m$fit$par["psi"])
r <- as.vector(d$y - X %*% b - Z %*% u)
w <- (nu + 1) * (s2nu - r^2) / (s2nu + r^2)^2
H <- t(Z) %*% (w * Z) + diag(1 / VarCorr(m)$cond$speaker[1], ncol(Z))
B <- t(X) %*% (w * Z)
Hi <- solve(H)
Xn <- model.matrix(~ a + x + grp + a:x, nd)
pev <- sapply(seq_len(nrow(nd)), function(i) {
    z <- as.numeric(levels(sp) == nd$speaker[i])
    mm <- Xn[i, ] - B %*% Hi %*% z
    as.numeric(t(z) %*% Hi %*% z + t(mm) %*% vcov(m)$cond %*% mm)
})
pr <- predict(m, nd, type = "link", re.form = NULL, se.fit = TRUE)
write_tsv(nd, "audit_new.tsv")
out$conditional <- list(file = "audit_new.tsv", formula = "y ~ a * x + grp + (1 | speaker)",
                        fit = unname(as.numeric(pr$fit)), se = sqrt(pev),
                        se_glmmtmb = unname(as.numeric(pr$se.fit)),
                        negative_weights = sum(w < 0))
cat("conditional SE (observed information):", sprintf("%.5f", sqrt(pev)), " glmmTMB se.fit:", sprintf("%.5f", pr$se.fit), "\n")

writeLines(toJSON(out, auto_unbox = TRUE, digits = NA, pretty = TRUE), file.path(self_dir, "reference_student_mixed_se.json"))
cat("wrote reference_student_mixed_se.json:", length(out$models), "models\n")
