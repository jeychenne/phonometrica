# =====================================================================
# statistics/bayesian/gen_reference_gam_tails.R
# =====================================================================
# Reference for test_gam_tails.phon: the posterior of the hyperparameters of
# three Bayesian GAMs whose smooth standard deviations have long right tails,
# from long runs of Stan, so that the upper bounds and the posterior SDs of
# these standard deviations are known to a few hundredths of a posterior SD
# (the 8,000 draws of the other references leave 0.05 to 0.15):
#
#   TE_BY       y_count ~ vowel + te(duration, age, by=vowel, k=4)    poisson
#   STRUCTURES  y_gauss ~ s(duration, k=8) + s(age, k=8)
#                         + ti(duration, age, k=4)                    gaussian
#   M_K         Kyphosis ~ s(Age) + s(StartVert) + s(NumVert)         binomial
#
# The Stan programs are those that Phonometrica exports (Export to R), which
# test/statistics/export_r checks against mgcv: same design, penalties and
# priors as the fit. Export the three models first, with a script such as
#
#     var d = load("test/data/gam_test.csv")
#     var k = load("test/data/kyphosis_brinla.csv")
#     export_r(fit("y_count ~ vowel + te(duration, age, by=vowel, k=4)", d, "poisson", Prior()), d, "EXPORTS/TE_BY")
#     export_r(fit("y_gauss ~ s(duration, k=8) + s(age, k=8) + ti(duration, age, k=4)", d, "gaussian", Prior()), d,
#              "EXPORTS/STRUCTURES")
#     export_r(fit("Kyphosis ~ s(Age) + s(StartVert) + s(NumVert)", k, "binomial", Prior()), k, "EXPORTS/M_K")
#
# then run this script on the folder. In each export it runs fit_bayes.R with
# 4 chains of 20,000 iterations after the warmup (25,000 for M_K), keeps the
# draws of the hyperparameters (hyper_draws.rds; a folder that has the file
# is not sampled again), and writes their means, SDs, 2.5% and 97.5%
# quantiles and the Monte Carlo errors of the four (package posterior) to
# reference_gam_tails.json.
#
# Usage:  Rscript gen_reference_gam_tails.R EXPORTS
#         (about 1 minute per model once its program is compiled; 3 GB to
#         compile. PHON_STAN_CACHE keeps the compiled programs.)
# =====================================================================

.script_dir <- local({
    args <- commandArgs(trailingOnly = FALSE)
    f <- sub("^--file=", "", args[grep("^--file=", args)])
    if (length(f) == 1) dirname(normalizePath(f)) else getwd()
})
suppressPackageStartupMessages({
    library(posterior)
    library(jsonlite)
})
args <- commandArgs(trailingOnly = TRUE)
if (length(args) != 1) stop("usage: Rscript gen_reference_gam_tails.R EXPORTS")
exports <- normalizePath(args[[1]])
ITER <- c(TE_BY = 20000, STRUCTURES = 20000, M_K = 25000)

# fit_bayes.R of the export, stopped after the first model with the draws of
# its hyperparameters saved. Run in the folder of the export.
sample_export <- function(iter) {
    s <- readLines("fit_bayes.R")
    i <- grep("^    ndiv <- rstan::get_num_divergent", s)
    stopifnot(length(i) == 1)
    s <- append(s, c('    hp <- .ref$stan[.ref$model == m$id & grepl("^(tau|sigma)", .ref$stan)]',
                     '    saveRDS(list(draws = as.array(fit, pars = hp), div = rstan::get_num_divergent(fit)), "hyper_draws.rds")',
                     '    quit(save = "no")'), i - 1)
    writeLines(s, "fit_long.R")
    Sys.setenv(PHON_STAN_ITER = iter)
    status <- system2("Rscript", "fit_long.R")
    if (status != 0 || !file.exists("hyper_draws.rds")) stop("sampling failed in ", getwd())
}

models <- list()
for (tag in names(ITER)) {
    dir <- file.path(exports, tag)
    if (!file.exists(file.path(dir, "hyper_draws.rds"))) {
        old <- setwd(dir)
        sample_export(ITER[[tag]])
        setwd(old)
    }
    o <- readRDS(file.path(dir, "hyper_draws.rds"))
    est <- read.csv(file.path(dir, "bayesian_estimates.csv"), check.names = FALSE)
    names(est)[1:3] <- c("model", "parameter", "stan")
    est <- est[est$model == "m1", ]
    a <- o$draws
    h <- list(names = character(0), post_mean = numeric(0), post_sd = numeric(0), ci_lower = numeric(0),
              ci_upper = numeric(0), mcse_mean = numeric(0), mcse_sd = numeric(0), mcse_lower = numeric(0),
              mcse_upper = numeric(0))
    rhat <- 0
    for (p in dimnames(a)[[3]]) {
        x <- a[, , p]
        h$names <- c(h$names, est$parameter[match(p, est$stan)])
        h$post_mean <- c(h$post_mean, mean(x))
        h$post_sd <- c(h$post_sd, sd(c(x)))
        h$ci_lower <- c(h$ci_lower, quantile(x, 0.025, names = FALSE))
        h$ci_upper <- c(h$ci_upper, quantile(x, 0.975, names = FALSE))
        h$mcse_mean <- c(h$mcse_mean, mcse_mean(x))
        h$mcse_sd <- c(h$mcse_sd, mcse_sd(x))
        h$mcse_lower <- c(h$mcse_lower, mcse_quantile(x, 0.025, names = FALSE))
        h$mcse_upper <- c(h$mcse_upper, mcse_quantile(x, 0.975, names = FALSE))
        rhat <- max(rhat, rhat(x))
    }
    stopifnot(!anyNA(h$names))
    models[[tag]] <- list(hyper = h, draws = length(a[, , 1]), divergent = o$div, max_rhat = rhat)
    cat(sprintf("%-11s %d draws, %d divergent, largest R-hat %.4f\n", tag, length(a[, , 1]), o$div, rhat))
}
out <- list(engine = "stan", generated_at = format(Sys.time(), "%Y-%m-%d %H:%M:%S"), R_version = R.version.string,
            rstan_version = as.character(packageVersion("rstan")), models = models)
writeLines(toJSON(out, auto_unbox = TRUE, digits = NA, pretty = FALSE), file.path(.script_dir, "reference_gam_tails.json"))
cat("wrote reference_gam_tails.json\n")
