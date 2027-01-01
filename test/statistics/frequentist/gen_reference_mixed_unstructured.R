# =====================================================================
# gen_reference_mixed_unstructured.R — Gaussian mixed models with a large
# unstructured random-effects term, against lme4 1.1-38 and lmerTest.
# =====================================================================
# Run:    Rscript --vanilla gen_reference_mixed_unstructured.R
#
# A by-speaker random slope for a factor with six levels has a 6 x 6
# covariance matrix, 21 parameters, and the fit 23. The optimiser took a
# finite-difference gradient (46 evaluations) and kept ten secant pairs: a
# 7 x 7 term on 50,000 observations did not finish in half an hour, and a
# singular one on 9,000 stopped 5e-3 below the maximum. The gradient is now
# exact (GaussianSystem in phon/statistics/mixed_model.cpp).
#
# Data, simulated (test/data/mixed_unstructured/): speakers x words, one
# vowel per word, y ~ vowel + x + (1 + vowel | speaker) + (1 | word).
#   regular    24 speakers, a covariance matrix of full rank;
#   singular   8 speakers, a covariance matrix of rank 2: the maximum is
#              on the boundary.
#
# The fits are lme4's with tight tolerances (the best of bobyqa and
# nloptwrap); the df are lmerTest's (Satterthwaite) for that fit, for the
# regular data. Nothing comes from Phonometrica.
# =====================================================================

suppressPackageStartupMessages({
    library(jsonlite)
    library(lme4)
    library(lmerTest)
})

self_dir <- (function() {
    args <- commandArgs(trailingOnly = FALSE)
    file_arg <- grep("^--file=", args, value = TRUE)
    if (length(file_arg) > 0L) return(normalizePath(dirname(gsub("~+~", " ", sub("^--file=", "", file_arg[1]), fixed = TRUE))))
    getwd()
})()
data_dir <- file.path(self_dir, "..", "..", "data", "mixed_unstructured")
dir.create(data_dir, showWarnings = FALSE, recursive = TRUE)
invisible(Sys.setlocale("LC_COLLATE", "C"))   # byte-order levels, as Phonometrica sorts them

simulate_data <- function(S, W, share, L, seed) {
    set.seed(seed)
    v <- c("a", "e", "i", "o", "u", "y")
    q <- length(v)
    vw <- rep_len(seq_len(q), W)
    d <- expand.grid(word = seq_len(W), speaker = seq_len(S))
    d <- d[runif(nrow(d)) < share, ]
    d$x <- round(rnorm(nrow(d)), 3)
    u <- matrix(rnorm(S * ncol(L)), S) %*% t(L)          # one value per speaker and vowel
    bw <- rnorm(W, 0, 30)
    mu <- c(700, 450, 300, 460, 320, 290)
    y <- mu[vw[d$word]] - 10 * d$x + u[cbind(d$speaker, vw[d$word])] + bw[d$word] + rnorm(nrow(d), 0, 80)
    data.frame(y = round(y, 2), vowel = v[vw[d$word]], x = d$x, speaker = sprintf("s%02d", d$speaker),
               word = sprintf("w%03d", d$word))
}

lmer_tight <- function(form, data, REML, lmer) {
    quiet <- function(e) suppressMessages(suppressWarnings(e))
    ctl <- function(opt, oc) lmerControl(optimizer = opt, optCtrl = oc, calc.derivs = FALSE,
                                         check.conv.singular = "ignore")
    fits <- list(
        quiet(lmer(form, data, REML = REML, control = ctl("bobyqa", list(rhoend = 1e-9, maxfun = 1e6)))),
        quiet(lmer(form, data, REML = REML, control = ctl("nloptwrap", list(xtol_abs = 1e-11, ftol_abs = 1e-11,
                                                                              xtol_rel = 0, ftol_rel = 0, maxeval = 1e6)))))
    crit <- sapply(fits, function(f) lme4:::devCrit(f, REML = REML))
    fits[[which.min(crit)]]
}

models <- list()
add_model <- function(tag, file, data, method, with_df) {
    form <- "y ~ vowel + x + (1 + vowel | speaker) + (1 | word)"
    f <- lmer_tight(as.formula(form), data, method == "REML", if (with_df) lmerTest::lmer else lme4::lmer)
    ct <- summary(f)$coefficients
    vc <- VarCorr(f)
    m <- list(file = paste0("mixed_unstructured/", file), formula = form, method = method,
              loglik = as.numeric(logLik(f)), coef = unname(ct[, "Estimate"]), se = unname(ct[, "Std. Error"]),
              ranef_sd = c(unname(attr(vc$speaker, "stddev")), unname(attr(vc$word, "stddev")), sigma(f)),
              singular = isSingular(f))
    if (with_df)
        m$df <- unname(ct[, "df"])
    models[[tag]] <<- m
}

# Per vowel: a common component and one of its own.
L_full <- cbind(c(50, 35, 20, 30, 18, 22), diag(c(45, 50, 40, 45, 50, 40)))
d <- simulate_data(24, 180, 0.35, L_full, 9201)
write.table(d, file.path(data_dir, "regular.tsv"), sep = "\t", quote = FALSE, row.names = FALSE)
for (method in c("ML", "REML")) add_model(paste0("regular_", method), "regular.tsv", d, method, TRUE)

L_low <- cbind(c(45, 30, 15, 28, 12, 20), c(0, 20, 30, -15, 25, 10))
d <- simulate_data(8, 180, 0.6, L_low, 9202)
write.table(d, file.path(data_dir, "singular.tsv"), sep = "\t", quote = FALSE, row.names = FALSE)
for (method in c("ML", "REML")) add_model(paste0("singular_", method), "singular.tsv", d, method, FALSE)

ref <- list(
    generator = "gen_reference_mixed_unstructured.R",
    r_version = R.version.string,
    lme4_version = as.character(packageVersion("lme4")),
    lmerTest_version = as.character(packageVersion("lmerTest")),
    models = models)
out <- file.path(self_dir, "reference_mixed_unstructured.json")
writeLines(toJSON(ref, auto_unbox = TRUE, digits = NA, pretty = TRUE), out)
cat("wrote", out, "\n")
for (nm in names(models)) cat(sprintf("%-16s loglik %.6f  singular %s\n", nm, models[[nm]]$loglik, models[[nm]]$singular))
