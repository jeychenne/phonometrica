# =====================================================================
# gen_reference_design_coding.R — coding of factors in formulas without
# an intercept or without their lower-order terms, against R.
# =====================================================================
# Run:    Rscript --vanilla gen_reference_design_coding.R
#
# Regression test for audit finding A2-F1 (methods-paper audit,
# 2026-12-11). Phonometrica coded every factor by k - 1 treatment
# contrasts, whatever the other terms of the formula, so y ~ 0 + a,
# y ~ a + a:x, y ~ x:a, y ~ a + a:b ... were fitted as another model than
# the one written (the reference level of y ~ 0 + a was predicted to be
# 0). The fix implements R's margin rule (Chambers & Hastie 1992,
# sec. 2.4.1; TermCode in R's model.c): a factor in a term is coded by
# contrasts if the term without it is in the model (the intercept for a
# main effect), and by one indicator column per level otherwise. Where
# R's own matrix is rank deficient (y ~ a:b, y ~ a + b + a:b:g),
# Phonometrica stops with an error that names the aliased column and
# says how to write an estimable model (A2-F2); the reference then
# records the fragments the message must contain.
#
# Data: n = 120, factors a (k, p, t), b (f, m), g (n1..n4), covariates
# x and z, 12 speakers s; a Gaussian response y, a binary yb and a count
# yc (set.seed(4101)). Every cell of a x b x g is filled.
#
# References: lm() for the Gaussian models (coefficients, standard
# errors, residual sum of squares, residual df, log-likelihood); glm()
# with epsilon = 1e-13 for the binomial and Poisson ones; lme4::lmer
# with REML = FALSE for the two mixed models; predict(se.fit = TRUE) on
# a grid; emmeans::emmeans and emmeans::emtrends for estimated marginal
# means and trends. Coefficient names are converted to Phonometrica's
# (ak:bm -> a[k]:b[m]); the test looks them up by name, since the two
# programs order the columns of an interaction differently.
#
# Writes test/data/design_coding/{coding,grid}.csv and
# reference_design_coding.json.
# =====================================================================

suppressPackageStartupMessages({
    library(jsonlite)
    library(lme4)
    library(emmeans)
})

self_dir <- (function() {
    args <- commandArgs(trailingOnly = FALSE)
    file_arg <- grep("^--file=", args, value = TRUE)
    if (length(file_arg) > 0L) return(normalizePath(dirname(gsub("~+~", " ", sub("^--file=", "", file_arg[1]), fixed = TRUE))))
    getwd()
})()
data_dir <- file.path(self_dir, "..", "..", "data", "design_coding")
dir.create(data_dir, showWarnings = FALSE, recursive = TRUE)

# ── Data ─────────────────────────────────────────────────────────────
set.seed(4101)
n <- 120
a <- rep(c("k", "p", "t"), length.out = n)
b <- rep(rep(c("f", "m"), each = 3), length.out = n)
g <- rep(c("n1", "n2", "n3", "n4"), each = 6, length.out = n)
perm <- sample(n)
d <- data.frame(a = a[perm], b = b[perm], g = g[perm], stringsAsFactors = FALSE)
d$x <- round(rnorm(n), 3)
d$z <- round(runif(n, 1, 5), 3)
d$s <- sprintf("s%02d", rep(1:12, length.out = n))
u0 <- rnorm(12, 0, 1.2); u1 <- rnorm(12, 0, 1.0)
si <- match(d$s, sprintf("s%02d", 1:12))
d$y <- round(5 + (d$a == "p") - 2 * (d$a == "t") + (d$b == "m") * (1 + 0.8 * (d$a == "t")) +
             d$x * (1 + (d$a == "t")) + 0.5 * d$z + u0[si] + u1[si] * d$x + rnorm(n), 4)
d$yb <- rbinom(n, 1, plogis(-0.3 + 0.8 * (d$a == "p") + 0.6 * d$x * (1 + (d$a == "t"))))
d$yc <- rpois(n, exp(0.8 + 0.4 * (d$a == "t") + 0.3 * (d$b == "m") + 0.25 * d$x))
stopifnot(all(table(d$a, d$b, d$g) > 0))
write.table(d, file.path(data_dir, "coding.csv"), sep = "\t", quote = FALSE, row.names = FALSE)

grid <- expand.grid(a = c("k", "p", "t"), b = c("f", "m"), x = c(-1, 0, 1.5), stringsAsFactors = FALSE)
grid$g <- "n1"; grid$z <- 3; grid$s <- "s01"
write.table(grid, file.path(data_dir, "grid.csv"), sep = "\t", quote = FALSE, row.names = FALSE)

df <- d
for (v in c("a", "b", "g", "s")) df[[v]] <- factor(df[[v]])
gridf <- grid
for (v in c("a", "b", "g")) gridf[[v]] <- factor(gridf[[v]], levels = levels(df[[v]]))

# R coefficient name -> Phonometrica's: "(Intercept)" -> "Intercept",
# "ap:bm" -> "a[p]:b[m]", "x" stays "x".
factors <- c("a", "b", "g")
phon_name <- function(r) {
    if (r == "(Intercept)") return("Intercept")
    parts <- strsplit(r, ":", fixed = TRUE)[[1]]
    parts <- vapply(parts, function(p) {
        for (v in factors) {
            if (startsWith(p, v) && substring(p, nchar(v) + 1) %in% levels(df[[v]]))
                return(paste0(v, "[", substring(p, nchar(v) + 1), "]"))
        }
        p
    }, "")
    paste(parts, collapse = ":")
}
named <- function(v) { v <- as.list(unname(v)); names(v) <- NULL; v }
by_name <- function(values, rnames) setNames(as.list(unname(values)), vapply(rnames, phon_name, ""))

lm_entry <- function(phon, rform) {
    m <- lm(as.formula(rform), df)
    stopifnot(!anyNA(coef(m)))
    s <- summary(m)$coefficients
    list(formula = phon, family = "gaussian", engine = "lm",
         ncol = length(coef(m)), names = vapply(names(coef(m)), phon_name, "", USE.NAMES = FALSE),
         coef = by_name(coef(m), names(coef(m))), se = by_name(s[, 2], rownames(s)),
         rss = sum(residuals(m)^2), df = m$df.residual, loglik = as.numeric(logLik(m)))
}
glm_entry <- function(phon, rform, fam) {
    m <- glm(as.formula(rform), fam, df, control = glm.control(epsilon = 1e-13, maxit = 100))
    stopifnot(!anyNA(coef(m)), m$converged)
    s <- summary(m)$coefficients
    list(formula = phon, family = fam$family, engine = "glm",
         ncol = length(coef(m)), names = vapply(names(coef(m)), phon_name, "", USE.NAMES = FALSE),
         coef = by_name(coef(m), names(coef(m))), se = by_name(s[, 2], rownames(s)),
         loglik = as.numeric(logLik(m)))
}
lmer_entry <- function(phon, rform) {
    m <- lmer(as.formula(rform), df, REML = FALSE,
              control = lmerControl(optimizer = "bobyqa", optCtrl = list(maxfun = 1e5)))
    stopifnot(!isSingular(m))
    s <- summary(m)$coefficients
    list(formula = phon, family = "gaussian", engine = "lmer",
         ncol = length(fixef(m)), names = vapply(names(fixef(m)), phon_name, "", USE.NAMES = FALSE),
         coef = by_name(fixef(m), names(fixef(m))), se = by_name(s[, 2], rownames(s)),
         loglik = as.numeric(logLik(m)))
}
error_entry <- function(phon, rform, fragments) {
    m <- lm(as.formula(rform), df)
    na <- names(coef(m))[is.na(coef(m))]
    stopifnot(length(na) > 0)
    list(formula = phon, family = "gaussian", error = fragments,
         r_ncol = length(coef(m)), r_rank = m$rank, r_aliased = vapply(na, phon_name, "", USE.NAMES = FALSE))
}

models <- list(
    # The nine formulas of the A2-F1 table (y ~ a - 1 is y ~ 0 + a).
    L1  = lm_entry("y ~ 0 + a", "y ~ 0 + a"),
    L2  = lm_entry("y ~ a - 1", "y ~ a - 1"),
    L3  = lm_entry("y ~ 0 + a + b", "y ~ 0 + a + b"),
    L4  = lm_entry("y ~ 0 + a + x", "y ~ 0 + a + x"),
    L5  = lm_entry("y ~ 0 + a*b", "y ~ 0 + a*b"),
    L6  = error_entry("y ~ a:b", "y ~ a:b", c("cannot all be estimated", "a[t]:b[m]", "y ~ 0 + a:b", "y ~ a * b")),
    L7  = lm_entry("y ~ a + a:b", "y ~ a + a:b"),
    L8  = lm_entry("y ~ x:a", "y ~ x:a"),
    L9  = lm_entry("y ~ a + a:x", "y ~ a + a:x"),
    L10 = error_entry("y ~ a + b + a:b:g", "y ~ a + b + a:b:g", c("cannot all be estimated", "not hierarchical", "a:b:g")),
    # The estimable versions the errors suggest.
    L6b = lm_entry("y ~ 0 + a:b", "y ~ 0 + a:b"),
    L10b = lm_entry("y ~ a*b*g", "y ~ a*b*g"),
    # Finer points of R's rule: the first factor term in R's order (b, not
    # x:a) gets indicator columns without an intercept; a margin contained in
    # an earlier term ({x} in x:a) gives contrasts (b in x:b).
    L11 = lm_entry("y ~ 0 + x:a + b", "y ~ 0 + x:a + b"),
    L12 = lm_entry("y ~ x:a + x:b", "y ~ x:a + x:b"),
    L13 = lm_entry("y ~ a:x + a:z", "y ~ a:x + a:z"),
    # Binomial and Poisson.
    B1  = glm_entry("yb ~ 0 + a + x", "yb ~ 0 + a + x", binomial()),
    B2  = glm_entry("yb ~ a + a:x", "yb ~ a + a:x", binomial()),
    P1  = glm_entry("yc ~ 0 + a*b", "yc ~ 0 + a*b", poisson()),
    P2  = glm_entry("yc ~ x:a", "yc ~ x:a", poisson()),
    # Mixed models (ML).
    M1  = lmer_entry("y ~ 0 + a + (1 | s)", "y ~ 0 + a + (1 | s)"),
    M2  = lmer_entry("y ~ a + a:x + (1 + x | s)", "y ~ a + a:x + (1 + x | s)")
)

# ── Predictions on the grid ──────────────────────────────────────────
pred_entry <- function(rform) {
    m <- lm(as.formula(rform), df)
    p <- predict(m, gridf, se.fit = TRUE)
    list(fit = unname(p$fit), se = unname(p$se.fit))
}
predictions <- list(L1 = pred_entry("y ~ 0 + a"), L9 = pred_entry("y ~ a + a:x"), L6b = pred_entry("y ~ 0 + a:b"))

# ── Estimated marginal means and trends ──────────────────────────────
emm_entry <- function(model, rform, factor, family = NULL) {
    m <- if (is.null(family)) lm(as.formula(rform), df)
         else glm(as.formula(rform), family, df, control = glm.control(epsilon = 1e-13, maxit = 100))
    e <- summary(emmeans(m, factor))
    list(model = model, factor = factor, levels = as.character(e[[factor]]),
         emmean = e$emmean, se = e$SE, df = if (is.finite(e$df[1])) e$df[1] else NULL)
}
trend_entry <- function(model, rform, factor, var) {
    m <- lm(as.formula(rform), df)
    e <- summary(emtrends(m, factor, var = var))
    list(model = model, factor = factor, var = var, levels = as.character(e[[factor]]),
         trend = e[[paste0(var, ".trend")]], se = e$SE, df = e$df[1])
}
emms <- list(
    L1_a  = emm_entry("L1", "y ~ 0 + a", "a"),
    L9_a  = emm_entry("L9", "y ~ a + a:x", "a"),
    L6b_a = emm_entry("L6b", "y ~ 0 + a:b", "a"),
    L6b_b = emm_entry("L6b", "y ~ 0 + a:b", "b"),
    L5_b  = emm_entry("L5", "y ~ 0 + a*b", "b"),
    B2_a  = emm_entry("B2", "yb ~ a + a:x", "a", binomial())
)
trends <- list(L9_x = trend_entry("L9", "y ~ a + a:x", "a", "x"),
               L8_x = trend_entry("L8", "y ~ x:a", "a", "x"))

ref <- list(
    generated = format(Sys.time(), "%Y-%m-%d"),
    r_version = R.version.string,
    lme4_version = as.character(packageVersion("lme4")),
    emmeans_version = as.character(packageVersion("emmeans")),
    data = "design_coding/coding.csv",
    grid = "design_coding/grid.csv",
    models = models,
    predictions = predictions,
    emmeans = emms,
    emtrends = trends
)
out <- file.path(self_dir, "reference_design_coding.json")
writeLines(toJSON(ref, auto_unbox = TRUE, digits = NA, null = "null", pretty = TRUE), out)
cat("wrote", out, "\n")
