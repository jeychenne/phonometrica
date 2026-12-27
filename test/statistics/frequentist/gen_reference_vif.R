# =====================================================================
# gen_reference_vif.R -- variance inflation factors of the terms of a
# model, against vif() of the R package car.
# =====================================================================
# Run:    Rscript --vanilla gen_reference_vif.R
#
# Writes test/data/collinearity.csv (20 speakers; `age` overlaps with
# `sex`, `rate` with `dur`; covariates far from zero; unbalanced factors)
# and reference_vif.json.
#
# For each model:
#   coded     vif() of car on the model as the user writes it (treatment
#             contrasts, covariates in their own units);
#   centered  vif() of car on the same model fitted with centered
#             covariates and sum contrasts: the values that Phonometrica
#             obtains from the first fit, without a second one;
#   source    linear models: for a VIF of 5 or more, the term whose removal
#             lowers it most, found by fitting the model without each term.
# car 3.1-5 takes the correlations from vcov(), for mixed models too.
# The models that car cannot refit in this way (not hierarchical, GAM) are
# compared with the formula of Fox & Monette (1992) written out below on
# the covariance matrix of R. Nothing comes from Phonometrica.
# =====================================================================

suppressPackageStartupMessages({
    library(jsonlite)
    library(lme4)
    library(car)
    library(mgcv)
})

self_dir <- (function() {
    args <- commandArgs(trailingOnly = FALSE)
    file_arg <- grep("^--file=", args, value = TRUE)
    if (length(file_arg) > 0L) return(normalizePath(dirname(gsub("~+~", " ", sub("^--file=", "", file_arg[1]), fixed = TRUE))))
    getwd()
})()
csv <- file.path(self_dir, "..", "..", "data", "collinearity.csv")

# ── Data ─────────────────────────────────────────────────────────────
set.seed(20261227)
ns <- 20
spk <- data.frame(speaker = sprintf("s%02d", 1:ns), sex = rep(c("f", "m"), each = ns / 2), u = rnorm(ns, 0, 8))
spk$age <- round(ifelse(spk$sex == "m", 60, 30) + rnorm(ns, 0, 5), 1)
n <- 480
d <- spk[sample(ns, n, TRUE), ]
d$vowel <- sample(c("a", "i", "u"), n, TRUE, c(.5, .3, .2))
d$context <- ifelse(runif(n) < ifelse(d$vowel == "u", .75, .35), "labial", "coronal")
d$dur <- round(rnorm(n, 120, 20), 1)
d$rate <- round(9 - .03 * d$dur + rnorm(n, 0, .18), 3)
d$f0 <- round(rnorm(n, 200, 30), 1)
d$y <- round(300 + .3 * d$dur + 5 * (d$vowel == "i") + d$u + rnorm(n, 0, 15), 3)
d$z <- rbinom(n, 1, plogis(-.6 + .01 * (d$dur - 120) + .5 * (d$vowel == "u") + d$u / 20))
d$k <- rpois(n, exp(1 + .004 * (d$f0 - 200)))
d <- d[c("speaker", "sex", "age", "vowel", "context", "dur", "rate", "f0", "y", "z", "k")]
write.table(d, csv, sep = "\t", quote = FALSE, row.names = FALSE)
d <- read.delim(csv, stringsAsFactors = TRUE)

covariates <- c("age", "dur", "rate", "f0")
factors <- c("sex", "vowel", "context")
centered <- d
for (v in covariates) centered[[v]] <- d[[v]] - mean(d[[v]])
for (v in factors) contrasts(centered[[v]]) <- contr.sum(nlevels(d[[v]]))

# ── vif() of car ─────────────────────────────────────────────────────
table_of <- function(m) {
    v <- suppressMessages(vif(m))
    if (is.matrix(v)) list(term = rownames(v), df = unname(v[, 2]), gvif = unname(v[, 1]))
    else list(term = names(v), df = rep(1, length(v)), gvif = unname(v))
}
source_of <- function(f, term, df) {
    labels <- attr(terms(f), "term.labels")
    X <- model.matrix(f, centered)
    a <- attr(X, "assign")
    j <- match(term, labels)
    g <- sapply(seq_along(labels), function(k) {
        if (k == j) return(Inf)
        keep <- a != 0 & a != k
        R <- cor(X[, keep, drop = FALSE]); i <- a[keep] == j
        if (all(i)) return(1)
        det(R[i, i, drop = FALSE]) * det(R[!i, !i, drop = FALSE]) / det(R)
    })
    labels[which.min(g)]
}
ref <- list()
add <- function(name, formula, fitter, family = "gaussian", sources = FALSE) {
    f <- as.formula(formula)
    m <- fitter(f, d)
    r <- list(formula = formula, family = family, loglik = as.numeric(logLik(m)), coded = table_of(m),
              centered = table_of(fitter(f, centered)))
    if (sources) {
        high <- r$centered$gvif^(1 / r$centered$df) >= 5
        r$source <- ifelse(high, mapply(function(t, df) source_of(f[-2], t, df), r$centered$term, r$centered$df), "")
    }
    ref[[name]] <<- r
}
g_lm <- function(f, d) lm(f, d)
g_glm <- function(family) function(f, d) glm(f, family, d, control = glm.control(epsilon = 1e-14))
g_lmer <- function(f, d) suppressMessages(lmer(f, d, REML = TRUE,
    control = lmerControl(optimizer = "bobyqa", optCtrl = list(rhoend = 1e-10, maxfun = 1e6))))

add("lm_additive", "y ~ dur + rate + vowel", g_lm, sources = TRUE)
add("lm_unrelated", "y ~ dur * f0", g_lm, sources = TRUE)
add("lm_related", "y ~ dur * rate", g_lm, sources = TRUE)
add("lm_factors", "y ~ vowel * context", g_lm, sources = TRUE)
add("lm_slopes", "y ~ vowel * dur + rate + context", g_lm, sources = TRUE)
add("lm_three", "y ~ vowel * context * f0", g_lm, sources = TRUE)
add("binomial", "z ~ vowel * dur + rate", g_glm(binomial), "binomial")
add("poisson", "k ~ context * f0 + rate + dur", g_glm(poisson), "poisson")
add("lmer", "y ~ sex * vowel + age + (1 | speaker)", g_lmer)
add("lmer_slopes", "y ~ sex * dur + rate + (1 | speaker)", g_lmer)

# ── Formula of Fox & Monette on a covariance matrix ──────────────────
gvif <- function(V, assign) {
    R <- cov2cor(V)
    unname(sapply(unique(assign), function(j) {
        i <- assign == j
        det(R[i, i, drop = FALSE]) * det(R[!i, !i, drop = FALSE]) / det(R)
    }))
}
# y ~ dur + dur:vowel: the slope averaged over the vowels, and the
# differences between the slopes.
m <- lm(y ~ dur + dur:vowel, d)
L <- rbind(c(0, 1, 1/3, 1/3), c(0, 0, 1, 0), c(0, 0, 0, 1))
ref$not_hierarchical <- list(formula = "y ~ dur + dur:vowel", term = c("dur", "dur:vowel"), df = c(1, 2),
                             gvif = gvif(L %*% vcov(m) %*% t(L), c(1, 2, 2)))
# The parametric part of a GAM.
m <- gam(y ~ vowel * context + s(f0, bs = "cr"), data = centered, method = "REML")
V <- vcov(m)[2:6, 2:6]
ref$gam <- list(formula = "y ~ vowel * context + s(f0)", term = c("vowel", "context", "vowel:context"), df = c(2, 1, 2),
                gvif = gvif(V, c(1, 1, 2, 3, 3)))

write_json(ref, file.path(self_dir, "reference_vif.json"), auto_unbox = TRUE, digits = NA, pretty = TRUE)
for (n in names(ref)) {
    r <- ref[[n]]
    cat("\n", n, ": ", r$formula, "\n", sep = "")
    if (is.null(r$coded)) print(data.frame(r$term, r$df, r$gvif))
    else print(data.frame(term = r$centered$term, df = r$centered$df, vif = r$centered$gvif^(1 / r$centered$df),
                          coded = r$coded$gvif^(1 / r$coded$df), source = if (is.null(r$source)) "" else r$source), digits = 5)
}
