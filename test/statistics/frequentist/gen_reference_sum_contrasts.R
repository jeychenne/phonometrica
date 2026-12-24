# =====================================================================
# gen_reference_sum_contrasts.R -- sum contrasts (deviation coding) of the
# factors of a model, against lm, glm, lmer, glmer and emmeans.
# =====================================================================
# Run:    Rscript --vanilla gen_reference_sum_contrasts.R
#
# Writes test/data/sum_contrasts.csv (simulated, unbalanced: 24 speakers,
# a factor `vowel` with three levels, a factor `context` with two, a
# covariate x, a continuous response y and a binary response z) and
# reference_sum_contrasts.json.
#
# In Phonometrica the reference level of a factor (by default its first
# level) is the level coded -1 in every column, whereas contr.sum() gives
# -1 to the last one. The matrices are therefore written out, with the
# names that Phonometrica gives to the columns: vowel[i-mean] for sum
# contrasts, vowel[i] for treatment contrasts. Nothing comes from
# Phonometrica.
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
data_file <- file.path(self_dir, "..", "..", "data", "sum_contrasts.csv")

# ── Data ─────────────────────────────────────────────────────────────
set.seed(20261224)
d <- expand.grid(rep = 1:4, context = c("coronal", "labial"), vowel = c("a", "i", "u"),
                 speaker = sprintf("s%02d", 1:24), stringsAsFactors = FALSE)
d <- d[runif(nrow(d)) < ifelse(d$vowel == "a", 0.95, ifelse(d$context == "labial", 0.5, 0.75)), ]
d$x <- round(rnorm(nrow(d), 2, 1), 3)
sp <- factor(d$speaker)
u <- matrix(rnorm(24 * 3), 24) %*% chol(matrix(c(1, .3, -.2, .3, .6, .2, -.2, .2, .5), 3))
v <- match(d$vowel, c("a", "i", "u"))
mu <- c(5, 3, 3.6)[v] + ifelse(d$context == "labial", c(0.2, -0.6, 0.9)[v], 0) + 0.3 * d$x
mu <- mu + u[cbind(as.integer(sp), 1)] + ifelse(v == 2, u[cbind(as.integer(sp), 2)], 0) +
    ifelse(v == 3, u[cbind(as.integer(sp), 3)], 0)
d$y <- round(mu + rnorm(nrow(d), 0, 0.8), 4)
eta <- c(0.8, -0.5, 0.1)[v] + ifelse(d$context == "labial", c(0.1, -0.7, 0.8)[v], 0) + 0.8 * u[as.integer(sp), 1]
d$z <- rbinom(nrow(d), 1, plogis(eta))
d <- d[sample(nrow(d)), c("speaker", "vowel", "context", "x", "y", "z")]
write.table(d, data_file, sep = "\t", quote = FALSE, row.names = FALSE)

# ── Contrasts ────────────────────────────────────────────────────────
d <- read.delim(data_file, stringsAsFactors = TRUE)
coding <- function(f, sum, ref = levels(f)[1]) {
    f <- relevel(f, ref)
    l <- levels(f); k <- length(l)
    contrasts(f) <- matrix(rbind(if (sum) -1 else 0, diag(k - 1)), ncol = k - 1,
                           dimnames = list(l, paste0("[", l[-1], if (sum) "-mean", "]")))
    f
}
data_with <- function(vowel, context, vowel_ref = "a") {
    e <- d
    e$vowel <- coding(d$vowel, vowel, vowel_ref)
    e$context <- coding(d$context, context)
    e
}
d_sum <- data_with(TRUE, TRUE)
d_vowel <- data_with(TRUE, FALSE)
d_ref <- data_with(TRUE, TRUE, "u")

# ── Extraction ───────────────────────────────────────────────────────
emm <- function(m, f) {
    e <- summary(emmeans(m, f, lmer.df = "asymptotic"))
    list(levels = as.character(e[[1]]), estimate = e$emmean, se = e$SE)
}
# Phonometrica's names: "Intercept", and "vowel[i-mean]:context[labial]" for
# R's "contextlabial:vowel[i-mean]" (context with one column per level).
host_names <- function(n) {
    n[n == "(Intercept)"] <- "Intercept"
    sub("^context(coronal|labial):(.*)$", "\\2:context[\\1]", n)
}
out <- function(formula, m, emms = TRUE) {
    cf <- coef(summary(m))
    r <- list(formula = formula, names = host_names(rownames(cf)), estimate = unname(cf[, 1]), se = unname(cf[, 2]),
              loglik = as.numeric(logLik(m)), fitted = unname(fitted(m))[1:20])
    if (emms) r$emm_vowel <- emm(m, "vowel")
    if (inherits(m, "merMod")) {
        vc <- as.data.frame(VarCorr(m))
        r$ranef_sd <- vc$sdcor[is.na(vc$var2)]
    }
    r
}
quiet <- function(e) suppressMessages(e)
lmm <- lmerControl(optimizer = "bobyqa", optCtrl = list(rhoend = 1e-10, maxfun = 1e6))
glmm <- glmerControl(optimizer = "bobyqa", optCtrl = list(rhoend = 1e-9, maxfun = 1e6))

ref <- quiet(list(
    lm_sum = out("y ~ vowel * context + x", lm(y ~ vowel * context + x, d_sum)),
    lm_vowel = out("y ~ vowel * context + x", lm(y ~ vowel * context + x, d_vowel)),
    lm_ref = out("y ~ vowel * context + x", lm(y ~ vowel * context + x, d_ref)),
    # context has one column per level in the interaction (no main effect of vowel)
    lm_margin = out("y ~ context + vowel:context", lm(y ~ context + vowel:context, d_sum), FALSE),
    glm_sum = out("z ~ vowel * context", glm(z ~ vowel * context, binomial, d_sum,
                                             control = glm.control(epsilon = 1e-14))),
    lmer_ml = out("y ~ vowel * context + (1 + vowel | speaker)",
                  lmer(y ~ vowel * context + (1 + vowel | speaker), d_sum, REML = FALSE, control = lmm)),
    lmer_reml = out("y ~ vowel * context + (1 + vowel | speaker)",
                    lmer(y ~ vowel * context + (1 + vowel | speaker), d_sum, REML = TRUE, control = lmm)),
    glmer_sum = out("z ~ vowel * context + (1 | speaker)",
                    glmer(z ~ vowel * context + (1 | speaker), d_sum, binomial, control = glmm))
))
write_json(ref, file.path(self_dir, "reference_sum_contrasts.json"), auto_unbox = TRUE, digits = NA, pretty = TRUE)
for (n in names(ref)) { cat("\n", n, " loglik ", ref[[n]]$loglik, "\n", sep = ""); print(data.frame(ref[[n]]$names, ref[[n]]$estimate, ref[[n]]$se)); print(ref[[n]]$ranef_sd) }
cat("rows:", nrow(d), "\n")
