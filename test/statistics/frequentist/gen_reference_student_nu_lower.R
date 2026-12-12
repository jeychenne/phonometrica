# =====================================================================
# gen_reference_student_nu_lower.R — Student-t fits whose maximum over
# nu in [2, 1000] lies on the lower bound, without and with random
# effects, against direct maximum likelihood and glmmTMB 1.1 with nu
# fixed at 2.
# =====================================================================
# Run:    Rscript --vanilla gen_reference_student_nu_lower.R
#
# Regression test for audit finding A1-F6 (methods-paper audit,
# 2026-12-10). nu is restricted to [2, 1000] so that the residual
# variance is finite (a modelling choice: the likelihood is defined for
# every nu > 0). When the data have heavier tails than t_2 the fit is the
# constrained maximum, on nu = 2, with the scale inflated to compensate:
# it must say so (a warning distinct from that of the upper bound, and
# well_identified = false).
#
# Data (test/data/student_nu_lower/):
#   student_nu_1.2.tsv  the audit's reproducer case (audit/repro/A1,
#                       check_edge.R, case student_nu_1.2): n = 300,
#                       y = 1500 + 100 x + 30 t_1.2. Unconstrained ML:
#                       nu = 1.01, sigma = 29.3, log-likelihood -1769.27;
#                       on [2, 1000]: nu = 2, sigma = 40.97,
#                       log-likelihood -1790.0604.
#   mixed_nu_lower.tsv  20 speakers x 15, y = 15 + x + u (SD 0.5)
#                       + 0.3 t_1.2, y ~ x + (1 | speaker) (the same
#                       model in units 100 times larger: glmmTMB's
#                       t_family does not converge on a response in Hz).
# References: fixed effects, direct ML with dt() at nu = 2 (nlminb over
# beta and log sigma) and unconstrained; mixed, glmmTMB with t_family and
# nu fixed at 2 (map psi), and unconstrained (nu below 2). Nothing comes
# from Phonometrica.
# =====================================================================

suppressPackageStartupMessages({
    library(jsonlite)
    library(glmmTMB)
})

self_dir <- (function() {
    args <- commandArgs(trailingOnly = FALSE)
    file_arg <- grep("^--file=", args, value = TRUE)
    if (length(file_arg) > 0L) return(normalizePath(dirname(gsub("~+~", " ", sub("^--file=", "", file_arg[1]), fixed = TRUE))))
    getwd()
})()
data_dir <- file.path(self_dir, "..", "..", "data", "student_nu_lower")
dir.create(data_dir, showWarnings = FALSE, recursive = TRUE)
invisible(Sys.setlocale("LC_COLLATE", "C"))

write_tsv <- function(d, file) {
    d[] <- lapply(d, function(v) if (is.numeric(v)) sprintf("%.15g", v) else as.character(v))
    write.table(d, file.path(data_dir, file), sep = "\t", quote = FALSE, row.names = FALSE)
}

# The reproducer's dataset (values with 3 and 4 decimals), rewritten
# with 15 significant digits.
d <- read.delim(file.path(data_dir, "student_nu_1.2.tsv"))
write_tsv(d, "student_nu_1.2.tsv")

t_nll <- function(par, nu, d) {
    mu <- par[1] + par[2] * d$x
    -sum(dt((d$y - mu) / exp(par[3]), nu, log = TRUE) - par[3])
}
fit_nu <- function(nu, d) {
    start <- c(coef(lm(y ~ x, d)), log(mad(residuals(lm(y ~ x, d)))))
    o <- nlminb(start, t_nll, nu = nu, d = d, control = list(rel.tol = 1e-14, x.tol = 1e-12, eval.max = 1e4, iter.max = 1e4))
    list(par = o$par, loglik = -o$objective)
}
f2 <- fit_nu(2, d)
prof <- optimize(function(lnu) -fit_nu(exp(lnu), d)$loglik, c(log(0.3), log(1000)), tol = 1e-10)
models <- list(
    fixed = list(file = "student_nu_lower/student_nu_1.2.tsv", formula = "y ~ x", nu = 2,
                 coef = unname(f2$par[1:2]), sigma = unname(exp(f2$par[3])), loglik = f2$loglik,
                 nu_unconstrained = exp(prof$minimum), loglik_unconstrained = -prof$objective))

set.seed(9401)
S <- 20; m <- 15
dm <- expand.grid(k = seq_len(m), speaker = seq_len(S))
dm$x <- round(rnorm(nrow(dm)), 3)
u <- rnorm(S, 0, 0.5)
dm$y <- round(15 + dm$x + u[dm$speaker] + 0.3 * rt(nrow(dm), 1.2), 5)
dm <- data.frame(y = dm$y, x = dm$x, speaker = sprintf("s%02d", dm$speaker))
write_tsv(dm, "mixed_nu_lower.tsv")
g2 <- glmmTMB(y ~ x + (1 | speaker), dm, family = t_family(), map = list(psi = factor(NA)),
              start = list(psi = log(2)))
gu <- glmmTMB(y ~ x + (1 | speaker), dm, family = t_family())
stopifnot(family_params(gu) < 2, logLik(gu) > logLik(g2))
models$mixed <- list(file = "student_nu_lower/mixed_nu_lower.tsv", formula = "y ~ x + (1 | speaker)", nu = 2,
                     coef = unname(fixef(g2)$cond), sigma = sigma(g2), loglik = as.numeric(logLik(g2)),
                     ranef_sd = I(unname(attr(VarCorr(g2)$cond$speaker, "stddev"))),
                     nu_unconstrained = unname(family_params(gu)), loglik_unconstrained = as.numeric(logLik(gu)))

ref <- list(generator = "gen_reference_student_nu_lower.R", r_version = R.version.string,
            glmmTMB_version = as.character(packageVersion("glmmTMB")), models = models)
out <- file.path(self_dir, "reference_student_nu_lower.json")
writeLines(toJSON(ref, auto_unbox = TRUE, digits = NA, pretty = TRUE), out)
cat("wrote", out, "\n")
str(models)
