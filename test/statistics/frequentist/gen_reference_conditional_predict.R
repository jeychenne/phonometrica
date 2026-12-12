# =====================================================================
# gen_reference_conditional_predict.R — conditional prediction of mixed
# models: the standard error and interval of x'b + z'u, and the
# random-effects row of new data.
# =====================================================================
# Run:    Rscript --vanilla gen_reference_conditional_predict.R
#
# Regression tests for audit findings A7-F6 and A7-F11 (methods-paper
# audit, 2026-12-12):
#   * F6: with re_form = "all" (or a group), predict() returned the SE of
#     x'b alone. The SE of a conditional prediction is the square root of
#     its prediction-error variance, [x z] C^-1 [x z]' (Henderson's
#     mixed-model equations at the estimated variance parameters), its
#     interval t on Satterthwaite's df of that variance (A = lmerTest's
#     vcov_varpar, g = numerical gradient of the variance in lme4's
#     (theta, sigma)). Random intercept, random slope, crossed speakers and
#     items (all, and one group: the other group's effect is 0, a typical
#     item, and adds no variance). The direct computation agrees with
#     lme4's predict(se.fit = TRUE) for one grouping factor (checked here).
#     Logistic random intercept: m'Vm + z'H_uu^-1 z, V the covariance of
#     glmmTMB's fixed effects, H the Hessian of the penalised
#     log-likelihood in (b, u) at glmmTMB's estimates; glmmTMB's own
#     se.fit, which adds the uncertainty of the variance parameter, is
#     recorded for the documentation, not tested.
#   * F11: the random-effects row of new data is built from the random
#     terms: a nested group (1 | speaker/sess), a random slope with no
#     fixed counterpart (numeric, and a factor), a model without a fixed
#     intercept; conditional predictions against lme4.
#
# Writes test/data/conditional_predict/*.csv and
# reference_conditional_predict.json.
# =====================================================================

suppressPackageStartupMessages({ library(jsonlite); library(lmerTest); library(lme4); library(numDeriv); library(glmmTMB) })

self_dir <- (function() {
    args <- commandArgs(trailingOnly = FALSE)
    file_arg <- grep("^--file=", args, value = TRUE)
    if (length(file_arg) > 0L) return(normalizePath(dirname(gsub("~+~", " ", sub("^--file=", "", file_arg[1]), fixed = TRUE))))
    getwd()
})()
data_dir <- file.path(self_dir, "..", "..", "data", "conditional_predict")
dir.create(data_dir, showWarnings = FALSE, recursive = TRUE)
write_tsv <- function(d, name) {
    d[] <- lapply(d, function(v) if (is.numeric(v)) trimws(formatC(v, digits = 17, format = "g")) else v)
    write.table(d, file.path(data_dir, name), sep = "\t", quote = FALSE, row.names = FALSE)
    read.delim(file.path(data_dir, name), stringsAsFactors = FALSE)
}
byte_levels <- function(v) sort(unique(v), method = "radix")
tight <- lmerControl(optimizer = "bobyqa", optCtrl = list(rhoend = 1e-12, maxfun = 1e5), check.conv.singular = "ignore")

set.seed(20261212)
ns <- 24; ni <- 12
sp <- sprintf("s%02d", 1:ns); it <- sprintf("i%02d", 1:ni)
nper <- sample(2:14, ns, TRUE)
D <- data.frame(speaker = rep(sp, nper), stringsAsFactors = FALSE)
n <- nrow(D)
D$item <- sample(it, n, TRUE)
D$sess <- sample(c("A", "B"), n, TRUE)
D$a <- sample(c("k", "p", "t"), n, TRUE)
D$b <- sample(c("f", "m"), n, TRUE)
D$x <- round(rnorm(n, 2, 1), 3)
us <- setNames(rnorm(ns, 0, 0.9), sp); ui <- setNames(rnorm(ni, 0, 0.6), it); usl <- setNames(rnorm(ns, 0, 0.3), sp)
uss <- rnorm(ns * 2, 0, 0.5); names(uss) <- paste(rep(sp, each = 2), c("A", "B"), sep = ":")
ub <- setNames(rnorm(ns, 0, 0.4), sp)
eta <- 1 + 0.8 * (D$a == "p") - 0.4 * (D$a == "t") + 0.3 * D$x + us[D$speaker] + usl[D$speaker] * (D$x - 2) + ui[D$item]
D$y <- round(eta + uss[paste(D$speaker, D$sess, sep = ":")] + ub[D$speaker] * (D$b == "m") + rnorm(n, 0, 0.7), 4)
D$yb <- rbinom(n, 1, plogis(-0.5 + 0.8 * (D$a == "p") + 0.4 * D$x + 1.2 * us[D$speaker]))
D <- write_tsv(D, "d.csv")
# New rows: known speakers, items and sessions, one unknown speaker (NaN).
ND <- data.frame(speaker = c("s01", "s02", "s05", "s11", "s17", "s23", "zz"), item = c("i01", "i04", "i07", "i10", "i12", "i03", "i02"),
                 sess = c("A", "B", "A", "B", "A", "B", "A"), a = c("k", "p", "t", "k", "p", "t", "k"), b = c("f", "m", "f", "m", "m", "f", "f"),
                 x = c(0.5, 2, 3.25, 1.75, 2.5, 4, 2), stringsAsFactors = FALSE)
ND <- write_tsv(ND, "new.csv")
invisible(write_tsv(ND[, names(ND) != "sess"], "new_nosess.csv"))
for (v in c("speaker", "item", "sess", "a", "b")) { D[[v]] <- factor(D[[v]], levels = byte_levels(D[[v]])) }
known <- ND$speaker != "zz"
NDk <- ND[known, ]
for (v in c("speaker", "item", "sess", "a", "b")) NDk[[v]] <- factor(NDk[[v]], levels = levels(D[[v]]))

# Henderson in lme4's form at varpar = c(theta, sigma): with Lambda (Zt'
# rows ordered as lme4's), H = [X'X, X'Z L; L'Z'X, L'Z'Z L + I] / sigma^2
# up to the factor, PEV = sigma^2 c' H0^-1 c, c = [x; L'z], H0 = without 1/sigma^2.
pev_fun <- function(m, varpar, Xn, Zn) {
    nth <- length(getME(m, "theta")); th <- varpar[1:nth]; s <- varpar[nth + 1]
    X <- getME(m, "X"); Z <- getME(m, "Z")
    Lt <- getME(m, "Lambdat"); Lt@x <- th[getME(m, "Lind")]; L <- t(Lt)
    ZL <- as.matrix(Z %*% L)
    H <- rbind(cbind(crossprod(X), crossprod(X, ZL)), cbind(crossprod(ZL, X), crossprod(ZL) + diag(ncol(ZL))))
    C <- rbind(t(Xn), as.matrix(t(L) %*% t(Zn)))
    s^2 * colSums(C * solve(H, C))
}
# The rows of new data: X from the fixed formula, Z from the random terms,
# with the columns of the groups left out (re.form) set to zero.
new_rows <- function(m, nd, keep = NULL) {
    # The new rows appended to the data of the fit (their levels are levels
    # of the fit), the design of all rows built by lme4, the new rows taken.
    d0 <- m@frame; nd2 <- nd
    for (v in names(d0)) if (!(v %in% names(nd2))) nd2[[v]] <- d0[[v]][1]
    all <- rbind(d0[, names(d0)], nd2[, names(d0)])
    lf <- lFormula(formula(m), all, control = lmerControl(check.nlev.gtr.1 = "ignore", check.nobs.vs.nlev = "ignore",
                                                         check.nobs.vs.nRE = "ignore"))
    idx <- nrow(d0) + seq_len(nrow(nd))
    Xn <- lf$X[idx, , drop = FALSE]
    Zn <- t(as.matrix(lf$reTrms$Zt))[idx, , drop = FALSE]
    stopifnot(ncol(Zn) == ncol(getME(m, "Z")), identical(colnames(Xn), colnames(getME(m, "X"))))
    if (!is.null(keep)) {
        grp <- rep(names(getME(m, "cnms")), diff(getME(m, "Gp")))
        Zn[, !(grp %in% keep)] <- 0
    }
    list(X = Xn, Z = Zn)
}
cond_ref <- function(m, nd, keep = NULL) {
    r <- new_rows(m, nd, keep)
    varpar <- c(getME(m, "theta"), sigma(m))
    pev <- pev_fun(m, varpar, r$X, r$Z)
    A <- as(m, "lmerModLmerTest")@vcov_varpar
    G <- jacobian(function(vp) pev_fun(m, vp, r$X, r$Z), varpar)
    df <- 2 * pev^2 / rowSums((G %*% A) * G)
    b <- getME(m, "b")   # the random effects in the order of the columns of Z
    fit <- drop(r$X %*% fixef(m) + r$Z %*% b)
    list(fit = I(fit), se = I(sqrt(pev)), df = I(df), lower = I(fit - qt(.975, df) * sqrt(pev)), upper = I(fit + qt(.975, df) * sqrt(pev)))
}

ref <- list(data = "conditional_predict/d.csv", newdata = "conditional_predict/new.csv", known = I(which(known)))

# F6: random intercept (one group: lme4's predict(se.fit) is the Henderson value).
m_ri <- lmer(y ~ a + x + (1 | speaker), D, REML = TRUE, control = tight)
c_ri <- cond_ref(m_ri, NDk)
lme4_se <- predict(m_ri, NDk, se.fit = TRUE)$se.fit
stopifnot(max(abs(lme4_se / c_ri$se - 1)) < 1e-8)
ref$ri <- list(formula = "y ~ a + x + (1 | speaker)", all = c_ri, none_se = I(predict(m_ri, NDk, re.form = NA, se.fit = TRUE)$se.fit))

# F6: random slope.
m_rs <- lmer(y ~ a + x + (1 + x | speaker), D, REML = TRUE, control = tight)
ref$rs <- list(formula = "y ~ a + x + (1 + x | speaker)", all = cond_ref(m_rs, NDk))

# F6: crossed speakers and items; one group (the other's effect is 0).
m_cr <- lmer(y ~ a + x + (1 | speaker) + (1 | item), D, REML = TRUE, control = tight)
ref$crossed <- list(formula = "y ~ a + x + (1 | speaker) + (1 | item)", all = cond_ref(m_cr, NDk),
                    speaker = cond_ref(m_cr, NDk, "speaker"), item = cond_ref(m_cr, NDk, "item"))

# F6: logistic random intercept, against glmmTMB's estimates.
mt <- glmmTMB(yb ~ a + x + (1 | speaker), D, family = binomial)
V <- vcov(mt)$cond
X <- model.matrix(mt); Z <- as.matrix(getME(mt, "Z"))
u <- ranef(mt)$cond$speaker[, 1]
eta_hat <- drop(X %*% fixef(mt)$cond + Z %*% u); mu <- plogis(eta_hat); w <- mu * (1 - mu)
s2u <- VarCorr(mt)$cond$speaker[1, 1]
Huu <- crossprod(Z * sqrt(w)) + diag(1 / s2u, ncol(Z)); Hub <- crossprod(Z * w, X)
Xn <- model.matrix(~ a + x, NDk); Zn <- t(sapply(as.character(NDk$speaker), function(s) as.numeric(levels(D$speaker) == s)))
Wz <- solve(Huu, t(Zn)); M <- t(Xn) - t(Hub) %*% Wz
pev_b <- colSums(M * (V %*% M)) + colSums(t(Zn) * Wz)
fit_b <- drop(Xn %*% fixef(mt)$cond + Zn %*% u)
tmb <- predict(mt, NDk, se.fit = TRUE, type = "link")
ref$bin <- list(formula = "yb ~ a + x + (1 | speaker)", fit = I(fit_b), se = I(sqrt(pev_b)), glmmtmb_se = I(as.numeric(tmb$se.fit)),
                glmmtmb_fit = I(as.numeric(tmb$fit)), loglik = as.numeric(logLik(mt)))

# F11: random-effects rows built from the random terms, against lme4.
f11 <- list(
    nested = "y ~ a + x + (1 | speaker/sess)",
    slope_nofix = "y ~ a + (1 + x | speaker)",
    factor_slope_nofix = "y ~ a + x + (1 + b | speaker)",
    no_intercept = "y ~ 0 + a + x + (1 | speaker)",
    slope_only = "y ~ a + x + (0 + x | speaker) + (1 | item)")
ref$f11 <- list()
for (nm in names(f11)) {
    m <- lmer(as.formula(f11[[nm]]), D, REML = TRUE, control = tight)
    ref$f11[[nm]] <- list(formula = f11[[nm]], fit = I(as.numeric(predict(m, NDk))), loglik = as.numeric(logLik(m)),
                          se = I(cond_ref(m, NDk)$se))
}

out <- file.path(self_dir, "reference_conditional_predict.json")
writeLines(toJSON(ref, auto_unbox = TRUE, digits = NA, pretty = TRUE), out)
cat("wrote", out, "\n")
