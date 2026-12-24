# =====================================================================
# gen_reference_joint_tests.R -- joint tests of the terms of a model,
# against emmeans::joint_tests(), car::Anova(type = 3) and lmerTest.
# =====================================================================
# Run:    Rscript --vanilla gen_reference_joint_tests.R
#
# Reads test/data/sum_contrasts.csv (written by
# gen_reference_sum_contrasts.R: 24 speakers, a factor `vowel` with three
# levels, a factor `context` with two, a covariate x, a continuous
# response y and a binary response z; unbalanced) and writes
# reference_joint_tests.json.
#
# The main reference is joint_tests() of emmeans, whose method
# Phonometrica follows, with Satterthwaite's degrees of freedom for lmer
# models. Two independent references are added for models with factors
# only, where the joint tests are the type III tests: car::Anova on sum
# contrasts for lm and glm, and anova() of lmerTest for lmer. Nothing comes
# from Phonometrica.
# =====================================================================

suppressPackageStartupMessages({
    library(jsonlite)
    library(lme4)
    library(lmerTest)
    library(emmeans)
    library(car)
    library(mgcv)
})

self_dir <- (function() {
    args <- commandArgs(trailingOnly = FALSE)
    file_arg <- grep("^--file=", args, value = TRUE)
    if (length(file_arg) > 0L) return(normalizePath(dirname(gsub("~+~", " ", sub("^--file=", "", file_arg[1]), fixed = TRUE))))
    getwd()
})()
d <- read.delim(file.path(self_dir, "..", "..", "data", "sum_contrasts.csv"), stringsAsFactors = TRUE)
d_sum <- d
contrasts(d_sum$vowel) <- contr.sum(3)
contrasts(d_sum$context) <- contr.sum(2)

# ── Extraction ───────────────────────────────────────────────────────
# The table of joint_tests(): the terms as "vowel", "vowel:context"; F is
# the F ratio (the chi-square statistic divided by df1 when df2 is Inf).
joint <- function(m, ...) {
    j <- as.data.frame(joint_tests(m, ...))
    list(term = as.character(j[["model term"]]), df1 = j$df1, df2 = ifelse(is.finite(j$df2), j$df2, -1),
         F = j$F.ratio, p = j$p.value)
}
out <- function(formula, m, ...) {
    list(formula = formula, loglik = as.numeric(logLik(m)), joint = joint(m, ...))
}
# The F test of a term of an lmer model by contestMD() of lmerTest, on an
# orthonormal basis of the contrasts between the marginal means of the term
# (the rows of the reference grid of emmeans, covariates at their mean minus
# and plus one). The denominator df of a term with several contrasts depend
# on the basis: those of joint_tests() and of anova() differ for this reason.
# Phonometrica uses this basis, which gives the same df for every coding of
# the factors.
orthonormal <- function(m, terms) {
    rg <- ref_grid(m, cov.reduce = function(x) mean(x) + c(-1, 1))
    r <- lapply(terms, function(term) {
        vars <- strsplit(term, ":", fixed = TRUE)[[1]]
        g <- suppressMessages(emmeans(rg, vars))
        C <- 1
        # the first variable varies fastest in the grid of emmeans
        for (v in rev(names(g@levels))) {
            k <- length(g@levels[[v]])
            C <- kronecker(C, t(qr.Q(qr(cbind(1, contr.helmert(k))))[, -1, drop = FALSE]))
        }
        contestMD(m, C %*% g@linfct)
    })
    list(term = terms, df1 = sapply(r, function(x) x$NumDF), df2 = sapply(r, function(x) x$DenDF),
         F = sapply(r, function(x) x[["F value"]]), p = sapply(r, function(x) x[["Pr(>F)"]]))
}
out_lmer <- function(formula, m) {
    r <- out(formula, m, lmer.df = "satterthwaite")
    r$orthonormal <- orthonormal(m, r$joint$term)
    r
}
# Type III tests of car on sum contrasts, without the intercept and the
# residuals.
type3 <- function(m, stat) {
    a <- as.data.frame(Anova(m, type = 3))
    a <- a[!(rownames(a) %in% c("(Intercept)", "Residuals")), ]
    list(term = rownames(a), df = a$Df, stat = a[[stat]], p = a[[ncol(a)]])
}
quiet <- function(e) suppressMessages(e)
lmm <- lmerControl(optimizer = "bobyqa", optCtrl = list(rhoend = 1e-10, maxfun = 1e6))
glmm <- glmerControl(optimizer = "bobyqa", optCtrl = list(rhoend = 1e-9, maxfun = 1e6))

m_lmer <- lmer(y ~ vowel * context + (1 + vowel | speaker), d, REML = TRUE, control = lmm)
m_lmer_sum <- lmer(y ~ vowel * context + (1 + vowel | speaker), d_sum, REML = TRUE, control = lmm)
a3 <- as.data.frame(anova(m_lmer_sum, type = 3, ddf = "Satterthwaite"))

ref <- quiet(list(
    lm = out("y ~ vowel * context + x", lm(y ~ vowel * context + x, d)),
    lm_factors = c(out("y ~ vowel * context", lm(y ~ vowel * context, d)),
                   list(type3 = type3(lm(y ~ vowel * context, d_sum), "F value"))),
    # a covariate in an interaction: the factor is tested at the mean of x,
    # the slope of x on average over the vowels
    lm_slopes = out("y ~ vowel * x + context", lm(y ~ vowel * x + context, d)),
    lm_three = out("y ~ vowel * context * x", lm(y ~ vowel * context * x, d)),
    glm = c(out("z ~ vowel * context", glm(z ~ vowel * context, binomial, d, control = glm.control(epsilon = 1e-14))),
            list(type3 = type3(glm(z ~ vowel * context, binomial, d_sum, control = glm.control(epsilon = 1e-14)),
                               "LR Chisq"))),
    poisson = out("z ~ vowel + context + x", glm(z ~ vowel + context + x, poisson, d,
                                                  control = glm.control(epsilon = 1e-14))),
    lmer = c(out_lmer("y ~ vowel * context + (1 + vowel | speaker)", m_lmer),
             list(type3 = list(term = rownames(a3), df1 = a3$NumDF, df2 = a3$DenDF, F = a3[["F value"]],
                               p = a3[["Pr(>F)"]]))),
    lmer_x = out_lmer("y ~ vowel * context + x + (1 | speaker)",
                      lmer(y ~ vowel * context + x + (1 | speaker), d, REML = TRUE, control = lmm)),
    lmer_slopes = out_lmer("y ~ vowel * x + context + (1 + vowel | speaker)",
                           lmer(y ~ vowel * x + context + (1 + vowel | speaker), d, REML = TRUE, control = lmm)),
    glmer = out("z ~ vowel * context + (1 | speaker)",
                glmer(z ~ vowel * context + (1 | speaker), d, binomial, control = glmm))
))
# The Wald type III chi-square tests of car for the binomial model, which
# are the joint tests (the likelihood ratio tests above are not).
ref$glm$wald3 <- (function() {
    a <- as.data.frame(Anova(glm(z ~ vowel * context, binomial, d_sum, control = glm.control(epsilon = 1e-14)),
                             type = 3, test.statistic = "Wald"))
    a <- a[rownames(a) != "(Intercept)", ]
    list(term = rownames(a), df = a$Df, stat = a$Chisq, p = a[[ncol(a)]])
})()

write_json(ref, file.path(self_dir, "reference_joint_tests.json"), auto_unbox = TRUE, digits = NA, pretty = TRUE)
for (n in names(ref)) {
    cat("\n", n, ": ", ref[[n]]$formula, "\n", sep = "")
    print(as.data.frame(ref[[n]]$joint))
    if (!is.null(ref[[n]]$orthonormal)) print(as.data.frame(ref[[n]]$orthonormal), digits = 10)
    if (!is.null(ref[[n]]$type3)) print(as.data.frame(ref[[n]]$type3))
    if (!is.null(ref[[n]]$wald3)) print(as.data.frame(ref[[n]]$wald3))
}
