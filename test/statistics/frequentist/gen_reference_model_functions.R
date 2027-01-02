# =====================================================================
# gen_reference_model_functions.R — reference values for test_model_functions.phon
# =====================================================================
# Run:    Rscript gen_reference_model_functions.R
#
# Covariance matrices of the coefficients (vcov), linear combinations of
# coefficients (by hand for lm and glm, contest1D() of lmerTest for
# Satterthwaite's df), and random effects with their standard errors, on
# ../../data/sleepstudy.tsv and ../../data/ppc/ppc.tsv.
#
# The standard error of a random effect is the root of the variance of
# u_hat - u, from the inverse of Henderson's mixed model equations at the
# variance parameters of lme4 (at the conditional modes and their working
# weights for the binomial model): unlike the condVar of lme4, it includes
# the uncertainty of the fixed effects.
# =====================================================================

suppressPackageStartupMessages({ library(lme4); library(lmerTest); library(jsonlite) })

self <- sub("^--file=", "", grep("^--file=", commandArgs(FALSE), value = TRUE))
here <- if (length(self)) dirname(normalizePath(self)) else getwd()
read <- function(f) read.delim(file.path(here, "..", "..", "data", f), stringsAsFactors = TRUE)
sleep <- read("sleepstudy.tsv")
ppc <- read("ppc/ppc.tsv")

by_hand <- function(m, l, df) {
    est <- sum(l * coef(m)); se <- sqrt(drop(t(l) %*% vcov(m) %*% l))
    q <- qt(0.975, df)
    list(estimate = est, se = se, df = df, stat = est / se, p = 2 * pt(-abs(est / se), df), lower = est - q * se, upper = est + q * se)
}

random_effects <- function(m) {
    X <- getME(m, "X"); Zt <- getME(m, "Zt"); L <- getME(m, "Lambda")
    s2 <- sigma(m)^2
    w <- if (isLMM(m)) rep(1 / s2, nrow(X)) else if (family(m)$family == "poisson") fitted(m) else fitted(m) * (1 - fitted(m))
    XZ <- as.matrix(cbind(X, t(Zt)))
    C <- crossprod(XZ * sqrt(w))
    G <- as.matrix(L %*% t(L)) * if (isLMM(m)) s2 else 1
    k <- ncol(X) + seq_len(nrow(Zt))
    C[k, k] <- C[k, k] + solve(G)
    se <- sqrt(diag(solve(C)))[k]
    # The order of b in lme4: terms, then levels, then the effects of a level
    out <- NULL
    pos <- 0
    cnms <- getME(m, "cnms"); fl <- getME(m, "flist")
    b <- as.numeric(getME(m, "b"))
    for (t in seq_along(cnms)) {
        levs <- levels(fl[[names(cnms)[t]]])
        for (lev in levs) for (e in cnms[[t]]) {
            pos <- pos + 1
            out <- rbind(out, data.frame(group = names(cnms)[t], level = lev, term = sub("(Intercept)", "Intercept", e, fixed = TRUE),
                                         estimate = b[pos], se = se[pos]))
        }
    }
    out
}

ctrl <- lmerControl(optimizer = "nloptwrap", optCtrl = list(xtol_abs = 1e-10, ftol_abs = 1e-10))
gctrl <- glmerControl(optimizer = "bobyqa", optCtrl = list(rhoend = 1e-8))
m1 <- lm(gaussian ~ x + a, ppc)
lmm <- lmer(Reaction ~ Days + (1 + Days | Subject), sleep, control = ctrl)
glm1 <- glm(binomial ~ x, binomial, ppc)
glmm <- glmer(binomial ~ x + (1 | g), ppc, family = binomial, control = gctrl)
crossed <- glmer(poisson ~ x + (1 | g) + (1 | w), ppc, family = poisson, control = gctrl)

contest <- function(m, l) {
    r <- contest1D(m, l, confint = TRUE)
    list(estimate = r$Estimate, se = r$`Std. Error`, df = r$df, stat = r$`t value`, p = r$`Pr(>|t|)`, lower = r$lower, upper = r$upper)
}
ref <- list(
    lm = list(vcov = unname(vcov(m1)), combination = by_hand(m1, c(0, 0, 1, -1), df.residual(m1))),
    lmm = list(vcov = unname(as.matrix(vcov(lmm))), combination = contest(lmm, c(1, 5)), effects = random_effects(lmm)),
    crossed = list(effects = random_effects(crossed)),
    glm = list(vcov = unname(vcov(glm1)), combination = by_hand(glm1, c(1, 10), Inf)),
    glmm = list(effects = random_effects(glmm))
)
ref$glm$combination$df <- NULL
write_json(ref, file.path(here, "reference_model_functions.json"), digits = 12, auto_unbox = TRUE, pretty = TRUE, dataframe = "columns")
