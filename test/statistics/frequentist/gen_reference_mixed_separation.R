# =====================================================================
# gen_reference_mixed_separation.R — separated data in frequentist
# mixed models (binomial, Poisson, negative binomial).
# =====================================================================
# Run:    Rscript --vanilla gen_reference_mixed_separation.R
#
# Regression test for audit finding A9-a (fix batch 29). Separation by
# the fixed effects (a factor level, a cell of two factors, a level of a
# between-speaker factor or a continuous predictor beyond which every
# response is the same; counts all 0 in a level) leaves some
# coefficients without a finite maximum-likelihood estimate, with random
# effects as without: along the direction that separates the data the
# conditional likelihood of every observation increases for every value
# of the random effects. Frequentist mixed models used to return such
# fits as converged and well identified, with no warning (a coefficient
# of 32, SE 1459), or with a message on convergence or on the Hessian
# that did not name separation.
#
# Expected now: a warning that names separation and the coefficients
# that cannot be estimated, `well_identified` false; the other
# coefficients and the SDs of the random effects are those of the fit
# without the separated rows (in the limit those rows have a conditional
# likelihood of 1 whatever the random effects), which is the reference
# here: glmmTMB on the remaining rows (the separated term then absent).
# Data sets without separation (speakers whose responses are all the
# same, a large group SD, rare outcomes, sparse counts) must carry no
# separation warning.
#
# Writes test/data/mixed_separation/*.tsv and reference_mixed_separation.json.
# =====================================================================

suppressPackageStartupMessages({ library(jsonlite); library(glmmTMB) })

self_dir <- (function() {
    args <- commandArgs(trailingOnly = FALSE)
    file_arg <- grep("^--file=", args, value = TRUE)
    if (length(file_arg) > 0L) return(normalizePath(dirname(gsub("~+~", " ", sub("^--file=", "", file_arg[1]), fixed = TRUE))))
    getwd()
})()
data_dir <- file.path(self_dir, "..", "..", "data", "mixed_separation")
dir.create(data_dir, showWarnings = FALSE, recursive = TRUE)

write_tsv17 <- function(d, name) {
    d[] <- lapply(d, function(v) if (is.numeric(v)) trimws(formatC(v, digits = 17, format = "g")) else v)
    write.table(d, file.path(data_dir, name), sep = "\t", quote = FALSE, row.names = FALSE)
    read.delim(file.path(data_dir, name), stringsAsFactors = FALSE)
}

set.seed(20261229)
ns <- 20; ni <- 12
base <- expand.grid(item = sprintf("i%02d", 1:ni), g = sprintf("s%02d", 1:ns), stringsAsFactors = FALSE)[, c("g", "item")]
n <- nrow(base)
base$x <- round(rnorm(n), 3)
base$a <- sample(c("p", "q", "r"), n, TRUE)
base$h <- sample(c("f", "m"), n, TRUE)
gi <- match(base$g, unique(base$g)); ii <- match(base$item, unique(base$item))
u <- rnorm(ns, 0, 0.8); v <- rnorm(ns, 0, 0.4); w <- rnorm(ni, 0, 0.5)
eta <- -0.2 + 0.7 * base$x + u[gi] + v[gi] * base$x + w[ii]
yb <- rbinom(n, 1, plogis(eta))
# A between-speaker factor: four speakers in level c, whose responses are all 1.
base$grp <- c("a", "b", "c")[c(rep(1, 8), rep(2, 8), rep(3, 4))][gi]

K <- list()
add <- function(name, fam, d, f, ...) K[[name]] <<- c(list(family = fam, d = d, formula = f), list(...))

d <- base; d$y <- yb; d$y[d$a == "r"] <- 1
add("bin_level", "binomial", d, "y ~ x + a + (1|g)", sep = "a[r]",
    rows = function(d) d$a != "r", rf = y ~ x + a + (1|g))
d <- base; d$y <- yb; d$y[d$a == "p"] <- 0
add("bin_level_ref", "binomial", d, "y ~ x + a + (1|g)", sep = c("Intercept", "a[q]", "a[r]"),
    rows = function(d) d$a != "p", rf = y ~ x + a + (1|g), keep_names = "x")
d <- base; d$y <- as.numeric(d$x > 0.2)
add("bin_complete", "binomial", d, "y ~ x + (1|g)", sep = c("Intercept", "x"), all = TRUE)
# Complete separation with two observations close to the threshold: the fit of
# the fixed effects alone stops before their fitted probabilities are within
# 1e-8 of 0 or 1 (every coefficient must still be named).
d <- base; d$x[1:2] <- c(0.20001, 0.19999); d$a[1:2] <- "p"; d$y <- as.numeric(d$x > 0.2)
add("bin_complete_close", "binomial", d, "y ~ x + a + (1|g)", sep = c("Intercept", "x", "a[q]", "a[r]"), all = TRUE)
d <- base; d$y <- yb; d$y[d$a == "r" & d$h == "m"] <- 0
add("bin_cell_crossed", "binomial", d, "y ~ x + a * h + (1|g) + (1|item)", sep = "a[r]:h[m]",
    rows = function(d) !(d$a == "r" & d$h == "m"), rf = y ~ x + a + h + a:h + (1|g) + (1|item))
d <- base; d$y <- yb; d$y[d$a == "q"] <- 1
add("bin_slope", "binomial", d, "y ~ x + a + (1 + x|g)", sep = "a[q]",
    rows = function(d) d$a != "q", rf = y ~ x + a + (1 + x|g))
d <- base; d$y <- yb; d$y[d$grp == "c"] <- 1
add("bin_between", "binomial", d, "y ~ x + grp + (1|g)", sep = "grp[c]",
    rows = function(d) d$grp != "c", rf = y ~ x + grp + (1|g))
yp <- rpois(n, exp(0.4 + 0.4 * base$x + u[gi] * 0.6)); d <- base; d$y <- yp; d$y[d$a == "r"] <- 0
add("pois_zero_level", "poisson", d, "y ~ x + a + (1|g)", sep = "a[r]",
    rows = function(d) d$a != "r", rf = y ~ x + a + (1|g))
ynb <- rnbinom(n, size = 2, mu = exp(0.8 + 0.4 * base$x + u[gi] * 0.6)); d <- base; d$y <- ynb; d$y[d$a == "q"] <- 0
add("negbin_zero_level", "negbin", d, "y ~ x + a + (1|g)", sep = "a[q]",
    rows = function(d) d$a != "q", rf = y ~ x + a + (1|g))

# Without separation: no separation warning.
d <- base; d$y <- rbinom(n, 1, plogis(0.2 + 0.5 * base$x + rnorm(ns, 0, 2.5)[gi]))
d$y[d$g %in% c("s01", "s02", "s03")] <- 1; d$y[d$g %in% c("s04", "s05")] <- 0
add("bin_speakers_one_outcome", "binomial", d, "y ~ x + a + (1|g)", nosep = TRUE)
big <- expand.grid(item = sprintf("i%02d", 1:20), g = sprintf("s%02d", 1:40), stringsAsFactors = FALSE)[, c("g", "item")]
big$x <- round(rnorm(nrow(big)), 3); big$a <- sample(c("p", "q"), nrow(big), TRUE)
big$y <- rbinom(nrow(big), 1, plogis(qlogis(0.03) + 0.3 * big$x + rnorm(40, 0, 0.6)[match(big$g, unique(big$g))]))
stopifnot(all(tapply(big$y, big$a, sum) > 0))
add("bin_rare", "binomial", big, "y ~ x + a + (1|g) + (1|item)", nosep = TRUE)
d <- base; d$y <- rbinom(n, 1, plogis(0.3 * base$x + rnorm(ns, 0, 4)[gi] + rnorm(ns, 0, 1.5)[gi] * base$x))
add("bin_large_sd", "binomial", d, "y ~ x + a + (1 + x|g)", nosep = TRUE)
d <- base; d$y <- rpois(n, exp(log(0.2) + 0.4 * base$x + rnorm(ns, 0, 1)[gi]))
stopifnot(all(tapply(d$y, d$a, sum) > 0))
add("pois_sparse", "poisson", d, "y ~ x + a + (1|g)", nosep = TRUE)

phon_name <- function(nm) {
    nm <- sub("^\\(Intercept\\)$", "Intercept", nm)
    nm <- gsub("\\ba([pqr])\\b", "a[\\1]", nm, perl = TRUE)
    nm <- gsub("\\bh([fm])\\b", "h[\\1]", nm, perl = TRUE)
    gsub("\\bgrp([abc])\\b", "grp[\\1]", nm, perl = TRUE)
}

ref <- list()
for (nm in names(K)) {
    k <- K[[nm]]
    d <- write_tsv17(k$d, paste0(nm, ".tsv"))
    r <- list(family = k$family, formula = k$formula, data = paste0("mixed_separation/", nm, ".tsv"))
    if (!is.null(k$sep)) r$separated <- I(k$sep)
    r$all <- isTRUE(k$all)
    r$nosep <- isTRUE(k$nosep)
    if (!is.null(k$rf)) {
        dd <- d[k$rows(d), , drop = FALSE]
        fam <- switch(k$family, binomial = binomial(), poisson = poisson(), negbin = nbinom2())
        fr <- withCallingHandlers(glmmTMB(k$rf, dd, family = fam),
                                  warning = function(w) stop(nm, ": the reference fit warns: ", conditionMessage(w)))
        s <- coef(summary(fr))$cond
        s <- s[!is.na(s[, 1]), , drop = FALSE]   # a column dropped as aliased on the remaining rows
        names_r <- phon_name(rownames(s))
        keep <- if (is.null(k$keep_names)) names_r else k$keep_names
        r$keep <- I(keep)
        r$coef <- I(unname(s[match(keep, names_r), 1])); r$se <- I(unname(s[match(keep, names_r), 2]))
        vc <- VarCorr(fr)$cond
        r$sd <- I(unname(unlist(lapply(vc, function(m) attr(m, "stddev")))))
        r$loglik <- as.numeric(logLik(fr))
        if (k$family == "negbin") r$theta <- sigma(fr)
    }
    ref[[nm]] <- r
}

out <- file.path(self_dir, "reference_mixed_separation.json")
writeLines(toJSON(ref, auto_unbox = TRUE, digits = NA, pretty = TRUE), out)
cat("wrote", out, "\n")
