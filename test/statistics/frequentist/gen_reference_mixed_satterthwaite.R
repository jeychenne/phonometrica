# =====================================================================
# gen_reference_mixed_satterthwaite.R — t tests of the fixed effects of
# Gaussian mixed models with Satterthwaite's degrees of freedom, against
# lmerTest 3.1-3 and emmeans (lmer.df = "satterthwaite").
# =====================================================================
# Run:    Rscript --vanilla gen_reference_mixed_satterthwaite.R
#
# Regression test for audit finding A3a-F4 (methods-paper audit,
# 2026-12-11). The fixed effects of Gaussian mixed models were tested
# against the standard normal distribution, under ML by default: with 12
# speakers and a between-speaker predictor a true null hypothesis was
# rejected at 5 % in 9 % of datasets. They are now tested with a t
# distribution on Satterthwaite's df (lmerTest's method), and REML is the
# default fitting method.
#
# Cases (data in test/data/mixed_satterthwaite/); `method` is stated for
# every fit, ML or REML:
#   sleep          lme4's sleepstudy, Reaction ~ Days + (1 + Days | Subject),
#                  ML and REML.
#   between        the audit's dataset (audit/repro/A3a/F4_between.tsv): 12
#                  speakers in two groups, 20 items, x varies between
#                  speakers, y ~ x + (1 | speaker) + (1 + x | item). REML:
#                  df 10.52, p 0.0628. ML too.
#   crossed12,     speakers x items (12 or 30 speakers, 20 items), g a two-
#   crossed30      level factor between speakers (within items), w a
#                  covariate within speakers and items,
#                  y ~ g * w + (1 + w | speaker) + (1 + g | item). REML.
#   cov3           20 speakers x vowel (a, i, u) x 8 repetitions,
#                  y ~ vowel + (1 + vowel | speaker): a 3 x 3 covariance and
#                  a fixed factor with three levels. REML.
#   dur_s, dur_ms  the same data with a duration in seconds and in
#                  milliseconds, y ~ dur + (1 + dur | speaker). REML. The df
#                  must be identical.
#   sing_speaker   a boundary (singular) fit: the speaker SD is 0 in lme4,
#                  y ~ x + (1 | speaker) + (1 + x | item). REML.
#   sing_corr      a boundary fit with a correlation of +-1 (or a slope SD
#                  of 0), y ~ w + (1 + w | speaker). REML.
# EMMs: cov3 (vowel: means, pairwise contrasts), crossed12 (g: means,
# contrast; trends of w by g and their contrast), with
# lmer.df = "satterthwaite", adjust = "none".
#
# The fits are lme4's with tight tolerances (best of bobyqa and
# nloptwrap, fitted through lmerTest::lmer); lmerTest's df and p-values
# are those of that fit. Nothing comes from Phonometrica.
# =====================================================================

suppressPackageStartupMessages({
    library(jsonlite)
    library(lme4)
    library(lmerTest)
    library(emmeans)
})

self_dir <- (function() {
    args <- commandArgs(trailingOnly = FALSE)
    file_arg <- grep("^--file=", args, value = TRUE)
    if (length(file_arg) > 0L) return(normalizePath(dirname(gsub("~+~", " ", sub("^--file=", "", file_arg[1]), fixed = TRUE))))
    getwd()
})()
data_dir <- file.path(self_dir, "..", "..", "data", "mixed_satterthwaite")
dir.create(data_dir, showWarnings = FALSE, recursive = TRUE)
invisible(Sys.setlocale("LC_COLLATE", "C"))   # byte-order levels, as Phonometrica sorts them

write_tsv <- function(d, file) {
    d[] <- lapply(d, function(v) if (is.numeric(v)) formatC(v, digits = 17, format = "g") else as.character(v))
    write.table(d, file.path(data_dir, file), sep = "\t", quote = FALSE, row.names = FALSE)
}

lmer_tight <- function(form, data, REML) {
    quiet <- function(e) suppressMessages(suppressWarnings(e))
    ctl <- function(opt, oc) lmerControl(optimizer = opt, optCtrl = oc, calc.derivs = FALSE,
                                         check.conv.singular = "ignore")
    fits <- list(
        quiet(lmerTest::lmer(form, data, REML = REML, control = ctl("bobyqa", list(rhoend = 1e-10, maxfun = 1e6)))),
        quiet(lmerTest::lmer(form, data, REML = REML, control = ctl("nloptwrap", list(xtol_abs = 1e-12, ftol_abs = 1e-12,
                                                                                 xtol_rel = 0, ftol_rel = 0, maxeval = 1e6)))))
    crit <- sapply(fits, function(f) lme4:::devCrit(f, REML = REML))
    fits[[which.min(crit)]]
}

models <- list()
emms <- list()

add_model <- function(tag, file, formula, method, data) {
    f <- lmer_tight(as.formula(formula), data, method == "REML")
    ft <- f
    ct <- summary(ft)$coefficients
    models[[tag]] <<- list(
        file = paste0("mixed_satterthwaite/", file), formula = formula, method = method,
        loglik = as.numeric(logLik(f)), coef = unname(ct[, "Estimate"]), se = unname(ct[, "Std. Error"]),
        df = unname(ct[, "df"]), t = unname(ct[, "t value"]), p = unname(ct[, "Pr(>|t|)"]),
        npar = attr(logLik(f), "df"), aic = AIC(f), singular = isSingular(f))
    ft
}

emm_table <- function(e) {
    s <- as.data.frame(summary(e))
    list(levels = I(as.character(s[[1]])), estimate = I(unname(s[[2]])), se = I(s$SE), df = I(s$df),
         lower = I(s$lower.CL), upper = I(s$upper.CL))
}
contrast_table <- function(e) {
    s <- as.data.frame(summary(pairs(e, adjust = "none")))
    list(labels = I(as.character(s$contrast)), estimate = I(s$estimate), se = I(s$SE), df = I(s$df),
         t = I(s$t.ratio), p = I(s$p.value))
}

# ── sleepstudy ────────────────────────────────────────────────────────
d <- lme4::sleepstudy
d$Subject <- paste0("S", d$Subject)
write_tsv(d[, c("Reaction", "Days", "Subject")], "sleepstudy.tsv")
for (method in c("ML", "REML"))
    add_model(paste0("sleep_", method), "sleepstudy.tsv", "Reaction ~ Days + (1 + Days | Subject)", method, d)

# ── the audit's between-speaker dataset ───────────────────────────────
audit_file <- file.path(self_dir, "..", "..", "data", "mixed_satterthwaite", "between.tsv")
if (!file.exists(audit_file)) stop("copy audit/repro/A3a/F4_between.tsv to ", audit_file)
d <- read.delim(audit_file, stringsAsFactors = FALSE)
for (method in c("ML", "REML"))
    add_model(paste0("between_", method), "between.tsv", "y ~ x + (1 | speaker) + (1 + x | item)", method, d)

# ── crossed speakers x items ──────────────────────────────────────────
sim_crossed <- function(J, I, seed) {
    set.seed(seed)
    d <- expand.grid(item = seq_len(I), speaker = seq_len(J))
    grp <- ifelse(seq_len(J) <= J / 2, "a", "b")
    d$g <- grp[d$speaker]
    d$w <- rnorm(nrow(d))
    us <- cbind(rnorm(J, 0, 0.8), rnorm(J, 0, 0.4))
    vi <- cbind(rnorm(I, 0, 0.6), rnorm(I, 0, 0.3))
    d$y <- 5 + 0.3 * (d$g == "b") + 0.5 * d$w - 0.2 * (d$g == "b") * d$w +
           us[d$speaker, 1] + us[d$speaker, 2] * d$w + vi[d$item, 1] + vi[d$item, 2] * (d$g == "b") +
           rnorm(nrow(d), 0, 1)
    data.frame(y = d$y, g = d$g, w = d$w, speaker = sprintf("s%02d", d$speaker), item = sprintf("i%02d", d$item))
}
form_cr <- "y ~ g * w + (1 + w | speaker) + (1 + g | item)"
for (J in c(12, 30)) {
    dd <- sim_crossed(J, 20, 8800 + J)
    write_tsv(dd, sprintf("crossed%d.tsv", J))
    ft <- add_model(sprintf("crossed%d", J), sprintf("crossed%d.tsv", J), form_cr, "REML", dd)
    if (J == 12) {
        e <- emmeans(ft, "g", lmer.df = "satterthwaite")
        tr <- emtrends(ft, "g", var = "w", lmer.df = "satterthwaite")
        emms[["crossed12_g"]] <- list(model = "crossed12", factor = "g", emm = emm_table(e), contrasts = contrast_table(e))
        emms[["crossed12_w_by_g"]] <- list(model = "crossed12", factor = "g", var = "w", emm = emm_table(tr),
                                           contrasts = contrast_table(tr))
    }
}

# ── a 3 x 3 covariance, a factor with three levels ────────────────────
set.seed(8831)
S <- 20
d <- expand.grid(rep = 1:8, vowel = c("a", "i", "u"), speaker = seq_len(S), stringsAsFactors = FALSE)
Ls <- t(chol(matrix(c(1.0, 0.3, -0.2, 0.3, 0.5, 0.1, -0.2, 0.1, 0.4), 3)))
us <- t(Ls %*% matrix(rnorm(3 * S), 3))
d$y <- 3 + 0.4 * (d$vowel == "i") - 0.3 * (d$vowel == "u") + us[d$speaker, 1] + us[d$speaker, 2] * (d$vowel == "i") +
       us[d$speaker, 3] * (d$vowel == "u") + rnorm(nrow(d), 0, 0.8)
d <- data.frame(y = d$y, vowel = d$vowel, speaker = sprintf("s%02d", d$speaker))
write_tsv(d, "cov3.tsv")
ft <- add_model("cov3", "cov3.tsv", "y ~ vowel + (1 + vowel | speaker)", "REML", d)
e <- emmeans(ft, "vowel", lmer.df = "satterthwaite")
emms[["cov3_vowel"]] <- list(model = "cov3", factor = "vowel", emm = emm_table(e), contrasts = contrast_table(e))

# ── a duration in seconds and in milliseconds ─────────────────────────
set.seed(8841)
S <- 15
d <- expand.grid(k = 1:12, speaker = seq_len(S))
d$dur_s <- runif(nrow(d), 0.05, 0.30)
us <- cbind(rnorm(S, 0, 40), rnorm(S, 0, 300))
d$y <- 500 + 800 * d$dur_s + us[d$speaker, 1] + us[d$speaker, 2] * d$dur_s + rnorm(nrow(d), 0, 30)
ds <- data.frame(y = d$y, dur = d$dur_s, speaker = sprintf("s%02d", d$speaker))
dm <- data.frame(y = d$y, dur = 1000 * d$dur_s, speaker = sprintf("s%02d", d$speaker))
write_tsv(ds, "dur_s.tsv")
write_tsv(dm, "dur_ms.tsv")
add_model("dur_s", "dur_s.tsv", "y ~ dur + (1 + dur | speaker)", "REML", ds)
add_model("dur_ms", "dur_ms.tsv", "y ~ dur + (1 + dur | speaker)", "REML", dm)

# ── boundary (singular) fits ──────────────────────────────────────────
# The first seed from 8851 on whose fit is singular in the way named.
seed <- 8851
repeat {
    set.seed(seed)
    J <- 8; I <- 10
    dd <- expand.grid(item = seq_len(I), speaker = seq_len(J))
    dd$x <- ifelse(dd$speaker <= J / 2, 0, 1)
    vi <- cbind(rnorm(I, 0, 0.6), rnorm(I, 0, 0.3))
    dd$y <- 5 + vi[dd$item, 1] + vi[dd$item, 2] * dd$x + rnorm(nrow(dd), 0, 1)   # no speaker variance
    dd <- data.frame(y = dd$y, x = dd$x, speaker = sprintf("s%02d", dd$speaker), item = sprintf("i%02d", dd$item))
    f <- lmer_tight(y ~ x + (1 | speaker) + (1 + x | item), dd, TRUE)
    vc <- as.data.frame(VarCorr(f))
    if (vc$vcov[vc$grp == "speaker"] == 0 &&
        all(vc$sdcor[vc$grp == "item" & is.na(vc$var2)] > 0.05) &&
        abs(vc$sdcor[vc$grp == "item" & !is.na(vc$var2)]) < 0.99) break
    seed <- seed + 1
}
write_tsv(dd, "sing_speaker.tsv")
add_model("sing_speaker", "sing_speaker.tsv", "y ~ x + (1 | speaker) + (1 + x | item)", "REML", dd)
models$sing_speaker$seed <- seed

seed <- 8871
repeat {
    set.seed(seed)
    J <- 10
    dd <- expand.grid(k = 1:10, speaker = seq_len(J))
    dd$w <- rnorm(nrow(dd))
    u <- rnorm(J, 0, 0.7)
    dd$y <- 2 + 0.3 * dd$w + u[dd$speaker] * (1 + 0.5 * dd$w) + rnorm(nrow(dd), 0, 1)   # perfectly correlated
    dd <- data.frame(y = dd$y, w = dd$w, speaker = sprintf("s%02d", dd$speaker))
    f <- lmer_tight(y ~ w + (1 + w | speaker), dd, TRUE)
    if (isSingular(f) && all(as.data.frame(VarCorr(f))$sdcor[1:2] > 0.05)) break
    seed <- seed + 1
}
write_tsv(dd, "sing_corr.tsv")
add_model("sing_corr", "sing_corr.tsv", "y ~ w + (1 + w | speaker)", "REML", dd)
models$sing_corr$seed <- seed

out <- list(
    generated = format(Sys.time(), "%Y-%m-%d"),
    r_version = R.version.string,
    packages = list(lme4 = as.character(packageVersion("lme4")), lmerTest = as.character(packageVersion("lmerTest")),
                    emmeans = as.character(packageVersion("emmeans"))),
    models = models,
    emmeans = emms)
writeLines(toJSON(out, auto_unbox = TRUE, digits = NA, pretty = TRUE),
           file.path(self_dir, "reference_mixed_satterthwaite.json"))
cat("wrote reference_mixed_satterthwaite.json:", length(models), "models,", length(emms), "EMM tables\n")
for (nm in names(models)) cat(sprintf("  %-14s %-5s df %s  singular %s\n", nm, models[[nm]]$method,
                                      paste(sprintf("%.3f", models[[nm]]$df), collapse = " "), models[[nm]]$singular))
