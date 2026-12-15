# =====================================================================
# gen_reference_gam_satterthwaite.R — Satterthwaite's degrees of freedom
# of the parametric terms of Gaussian GAMs fitted by REML with a random
# term, against lmerTest 3.1-3 and emmeans (lmer.df = "satterthwaite") on
# the mixed models that the GAMs are; mgcv 1.9-3 for the fits of the GAMs
# that have no lme4 equivalent.
# =====================================================================
# Run:    LC_ALL=C Rscript --vanilla gen_reference_gam_satterthwaite.R
#
# Regression test for audit finding A4-F12 (methods-paper audit,
# 2026-12-13). With s(speaker, bs=re), a term that varies between
# speakers was tested on n - EDF degrees of freedom (as mgcv's
# summary.gam does): 11 % rejections of a true null at the 5 % level with
# 6 speakers. Phonometrica now gives these terms Satterthwaite's df when
# the GAM is Gaussian and fitted by REML (the default since A4-F4).
#
# Data (simulated here, written to test/data/gam_satterthwaite/; the seed
# of each set is given below and in the README there):
#   re6      6 speakers x 50 tokens (balanced), grp between speakers (3 and
#            3), vowel (a, i, u) and x (a covariate) within speakers;
#            speaker SD 50, residual SD 40, no effect of grp. Seed 14001.
#   slope8   8 speakers with 25 to 46 tokens each (unbalanced), grp between
#            speakers, x within; random intercepts (SD 50) and random
#            slopes in x (SD 8), uncorrelated. Seed 14002.
#   traj     10 speakers (5 per group) x 4 trajectories x 11 points in
#            normalized time t; each speaker a random intercept (SD 1), a
#            random slope in t (SD 1) and a random wiggle; noise SD 0.5.
#            Seed 14003. y_milli = 1000 y (the same data in another unit);
#            traj_shuffled.tsv: the same rows in a random order.
#
# Models and references:
#   re6_between  y ~ grp + s(speaker, bs=re) = lmer(y ~ grp + (1 | speaker)):
#                balanced, so the df of grp is exactly J - 2 = 4.
#   re6          y ~ grp + vowel + x + s(speaker, bs=re)
#                = lmer(y ~ grp + vowel + x + (1 | speaker)).
#   slope8       y ~ grp + x + s(speaker, bs=re) + s(speaker, by=x, bs=re)
#                = lmer(y ~ grp + x + (1 | speaker) + (0 + x | speaker)).
#   For each: REML fit by lme4 with tight tolerances (best of bobyqa and
#   nloptwrap, fitted through lmerTest::lmer), lmerTest's estimates, SEs,
#   df, t and p of every coefficient, the REML criterion; emmeans of grp
#   (and vowel for re6) with their pairwise contrasts; contest1D of a
#   population prediction (a row of the design); and mgcv's own p-values
#   (gam(method = "REML"), t on n - EDF), which differ.
#   traj_re, traj_fs  y ~ grp + s(t) + s(speaker, bs=re) and
#                y ~ grp + s(t) + s(t, speaker, bs=fs, k=5) (mgcv's
#                s(t, speaker, bs="fs", xt="cr", k=5)): mgcv's REML fit
#                (estimates, SEs, EDF of the smooths, p-values on n - EDF).
#                No exact df reference exists; the test checks invariances
#                and bounds instead.
#   precision    mgcv's REML smoothing parameters at its tightest tolerance for
#                three Gaussian models of test/data/gam_test.csv (audit A4-F5:
#                Phonometrica's must agree to 1e-5 in log10).
#
# Nothing comes from Phonometrica.
# =====================================================================

suppressPackageStartupMessages({
    library(jsonlite)
    library(lme4)
    library(lmerTest)
    library(emmeans)
    library(mgcv)
})

self_dir <- (function() {
    args <- commandArgs(trailingOnly = FALSE)
    file_arg <- grep("^--file=", args, value = TRUE)
    if (length(file_arg) > 0L) return(normalizePath(dirname(gsub("~+~", " ", sub("^--file=", "", file_arg[1]), fixed = TRUE))))
    getwd()
})()
data_dir <- file.path(self_dir, "..", "..", "data", "gam_satterthwaite")
dir.create(data_dir, showWarnings = FALSE, recursive = TRUE)
invisible(Sys.setlocale("LC_COLLATE", "C"))   # byte-order levels, as Phonometrica sorts them

write_tsv <- function(d, file) {
    d[] <- lapply(d, function(v) if (is.numeric(v)) trimws(formatC(v, digits = 17, format = "g")) else as.character(v))
    write.table(d, file.path(data_dir, file), sep = "\t", quote = FALSE, row.names = FALSE)
}

lmer_tight <- function(form, data) {
    quiet <- function(e) suppressMessages(suppressWarnings(e))
    ctl <- function(opt, oc) lmerControl(optimizer = opt, optCtrl = oc, calc.derivs = FALSE,
                                         check.conv.singular = "ignore")
    fits <- list(
        quiet(lmerTest::lmer(form, data, REML = TRUE, control = ctl("bobyqa", list(rhoend = 1e-12, maxfun = 1e6)))),
        quiet(lmerTest::lmer(form, data, REML = TRUE, control = ctl("nloptwrap", list(xtol_abs = 1e-14, ftol_abs = 1e-14,
                                                                                 xtol_rel = 0, ftol_rel = 0, maxeval = 1e6)))))
    crit <- sapply(fits, function(f) lme4:::devCrit(f, REML = TRUE))
    fits[[which.min(crit)]]
}

emm_table <- function(e) {
    s <- as.data.frame(summary(e))
    list(levels = I(as.character(s[[1]])), estimate = I(unname(s[[2]])), se = I(s$SE), df = I(s$df))
}
contrast_table <- function(e) {
    s <- as.data.frame(summary(pairs(e, adjust = "none")))
    list(labels = I(as.character(s$contrast)), estimate = I(s$estimate), se = I(s$SE), df = I(s$df),
         t = I(s$t.ratio), p = I(s$p.value))
}

models <- list()

add_lmer <- function(tag, file, gam_formula, lmer_formula, data, pred = NULL, emm = character(0)) {
    f <- lmer_tight(as.formula(lmer_formula), data)
    ct <- summary(f)$coefficients
    dg <- data
    dg[] <- lapply(dg, function(v) if (is.character(v)) factor(v) else v)
    g <- gam(as.formula(gsub("bs=re", "bs=\"re\"", gam_formula)), data = dg, method = "REML")
    sg <- summary(g)
    e <- list(
        file = paste0("gam_satterthwaite/", file), formula = gam_formula, lmer_formula = lmer_formula,
        nobs = nrow(data), reml = -as.numeric(logLik(f)),   # the REML criterion (negative restricted log-likelihood)
        coef = unname(ct[, "Estimate"]), se = unname(ct[, "Std. Error"]), df = unname(ct[, "df"]),
        t = unname(ct[, "t value"]), p = unname(ct[, "Pr(>|t|)"]),
        mgcv_coef = unname(sg$p.coeff), mgcv_se = unname(sg$se[seq_along(sg$p.coeff)]),
        mgcv_p = unname(sg$p.pv), mgcv_residual_df = g$df.residual, mgcv_reml = as.numeric(g$gcv.ubre))
    if (!is.null(pred)) {
        # A population prediction: the row L of the fixed-effects design.
        L <- pred$L
        cc <- contest1D(f, L, ddf = "Satterthwaite")
        # The row as new data (a speaker of the data, left out with
        # re_smooths = "none").
        nd <- as.data.frame(pred$newdata, stringsAsFactors = FALSE)
        nd$speaker <- data$speaker[1]
        nd$y <- 0
        write_tsv(nd, paste0("pred_", tag, ".tsv"))
        q <- qt(0.975, cc$df)
        e$pred <- list(newdata = pred$newdata, file = paste0("gam_satterthwaite/pred_", tag, ".tsv"), L = I(L), estimate = cc$Estimate, se = cc[["Std. Error"]], df = cc$df,
                       lower = cc$Estimate - q * cc[["Std. Error"]], upper = cc$Estimate + q * cc[["Std. Error"]])
    }
    em <- list()
    for (v in emm) {
        x <- emmeans(f, v, lmer.df = "satterthwaite")
        em[[v]] <- list(factor = v, emm = emm_table(x), contrasts = contrast_table(x))
    }
    if (length(em)) e$emm <- em
    models[[tag]] <<- e
}

# ── re6: balanced, 6 speakers ─────────────────────────────────────────
set.seed(14001)
J <- 6; m <- 50
d <- expand.grid(k = seq_len(m), speaker = seq_len(J))
d$grp <- ifelse(d$speaker <= J / 2, "g1", "g2")
d$vowel <- c("a", "i", "u")[(d$k - 1) %% 3 + 1]
d$x <- rnorm(nrow(d))
b <- rnorm(J, 0, 50)
d$y <- 500 + 20 * (d$vowel == "i") - 15 * (d$vowel == "u") + 10 * d$x + b[d$speaker] + rnorm(nrow(d), 0, 40)
re6 <- data.frame(y = d$y, grp = d$grp, vowel = d$vowel, x = d$x, speaker = sprintf("s%d", d$speaker))
write_tsv(re6, "re6.tsv")
add_lmer("re6_between", "re6.tsv", "y ~ grp + s(speaker, bs=re)", "y ~ grp + (1 | speaker)", re6,
         pred = list(newdata = list(grp = "g2"), L = c(1, 1)), emm = "grp")
add_lmer("re6", "re6.tsv", "y ~ grp + vowel + x + s(speaker, bs=re)", "y ~ grp + vowel + x + (1 | speaker)", re6,
         pred = list(newdata = list(grp = "g2", vowel = "i", x = 1), L = c(1, 1, 1, 0, 1)), emm = c("grp", "vowel"))

# ── slope8: unbalanced, random intercepts and slopes ──────────────────
set.seed(14002)
J <- 8
counts <- sample(25:46, J, replace = TRUE)
spk <- rep(seq_len(J), counts)
d <- data.frame(speaker = spk)
d$grp <- ifelse(d$speaker <= J / 2, "g1", "g2")
d$x <- rnorm(nrow(d), 2, 1)
b0 <- rnorm(J, 0, 50); b1 <- rnorm(J, 0, 8)
d$y <- 500 + 10 * d$x + b0[d$speaker] + b1[d$speaker] * d$x + rnorm(nrow(d), 0, 40)
slope8 <- data.frame(y = d$y, grp = d$grp, x = d$x, speaker = sprintf("s%d", d$speaker))
write_tsv(slope8, "slope8.tsv")
add_lmer("slope8", "slope8.tsv", "y ~ grp + x + s(speaker, bs=re) + s(speaker, by=x, bs=re)",
         "y ~ grp + x + (1 | speaker) + (0 + x | speaker)", slope8,
         pred = list(newdata = list(grp = "g2", x = 3), L = c(1, 1, 3)), emm = "grp")
models$slope8$counts <- I(counts)

# ── traj: trajectories with a smooth of time ──────────────────────────
set.seed(14003)
J <- 10; ntok <- 4; tt <- seq(0, 1, length.out = 11)
d <- expand.grid(t = tt, token = seq_len(ntok), speaker = seq_len(J))
d$grp <- ifelse(d$speaker <= J / 2, "A", "B")
b0 <- rnorm(J); b1 <- rnorm(J); w <- rnorm(J, 0, 0.7); ph <- runif(J, 0, 2 * pi)
d$y <- sin(2 * pi * d$t) + b0[d$speaker] + b1[d$speaker] * d$t + w[d$speaker] * sin(2 * pi * d$t + ph[d$speaker]) +
       rnorm(nrow(d), 0, 0.5)
traj <- data.frame(y = d$y, y_milli = 1000 * d$y, grp = d$grp, t = d$t, speaker = sprintf("s%02d", d$speaker),
                   token = sprintf("s%02d_%d", d$speaker, d$token))
write_tsv(traj, "traj.tsv")
# The same rows in another order (no random draw beyond this permutation).
write_tsv(traj[sample(nrow(traj)), ], "traj_shuffled.tsv")
traj$speaker <- factor(traj$speaker)
add_gam <- function(tag, phon_formula, mgcv_formula) {
    g <- gam(mgcv_formula, data = traj, method = "REML")
    sg <- summary(g)
    models[[tag]] <<- list(file = "gam_satterthwaite/traj.tsv", formula = phon_formula, nobs = nrow(traj),
                           mgcv_coef = unname(sg$p.coeff), mgcv_se = unname(sg$se[seq_along(sg$p.coeff)]),
                           mgcv_p = unname(sg$p.pv), mgcv_residual_df = g$df.residual,
                           mgcv_edf = unname(sg$edf), mgcv_reml = as.numeric(g$gcv.ubre))
}
add_gam("traj_re", "y ~ grp + s(t) + s(speaker, bs=re)", y ~ grp + s(t, bs = "cr") + s(speaker, bs = "re"))
add_gam("traj_fs", "y ~ grp + s(t) + s(t, speaker, bs=fs, xt=cr, k=5)",
        y ~ grp + s(t, bs = "cr") + s(t, speaker, bs = "fs", xt = "cr", k = 5))

# ── Precision of the smoothing-parameter search (audit A4-F5) ─────────
# mgcv's REML optimum to its tightest tolerance, for Gaussian models whose
# smoothing parameters are all interior, on the existing test/data/gam_test.csv.
gt <- read.csv(file.path(self_dir, "..", "..", "data", "gam_test.csv"), sep = "\t", stringsAsFactors = TRUE)
ctl <- gam.control(epsilon = 1e-12, newton = list(conv.tol = 1e-12, maxNstep = 5, maxSstep = 2, maxHalf = 60))
precision <- list()
add_prec <- function(tag, phon_formula, mgcv_formula) {
    g <- gam(mgcv_formula, data = gt, method = "REML", control = ctl)
    precision[[tag]] <<- list(file = "gam_test.csv", formula = phon_formula, log10_sp = I(unname(log10(g$sp))),
                              reml = as.numeric(g$gcv.ubre), edf = I(unname(summary(g)$edf)))
}
add_prec("R1", "y_gauss ~ s(duration, bs=cr, k=10)", y_gauss ~ s(duration, bs = "cr", k = 10))
add_prec("R2", "y_gauss ~ s(duration, bs=cr, k=8) + s(age, bs=cr, k=8)", y_gauss ~ s(duration, bs = "cr", k = 8) + s(age, bs = "cr", k = 8))
add_prec("R3", "y_gauss ~ duration + s(speaker, bs=re)", y_gauss ~ duration + s(speaker, bs = "re"))

out <- list(
    precision = precision,
    meta = list(generated = format(Sys.time(), "%Y-%m-%d"), R = R.version.string,
                lme4 = as.character(packageVersion("lme4")), lmerTest = as.character(packageVersion("lmerTest")),
                emmeans = as.character(packageVersion("emmeans")), mgcv = as.character(packageVersion("mgcv"))),
    models = models)
writeLines(toJSON(out, auto_unbox = TRUE, digits = NA, null = "null", pretty = TRUE),
           file.path(self_dir, "reference_gam_satterthwaite.json"))
cat("wrote reference_gam_satterthwaite.json\n")
