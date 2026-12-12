# =====================================================================
# gen_reference_posthoc.R — marginal means, contrasts, trends and
# predictions: level labels, slopes within a factor, offsets, quantiles.
# =====================================================================
# Run:    Rscript --vanilla gen_reference_posthoc.R
#
# Regression tests for audit findings A7-F1, F3, F4 and F5 (methods-paper
# audit, 2026-12-12):
#   * F1: the reference grid was rebuilt from the coefficient names, split
#     on ':' and '['. A level such as "i:" (SAMPA) or "CV:C" made marginal
#     means, contrasts and trends silently wrong, for the other factors of
#     the model too. The three models of the audit's reproducer, and
#     levels with '[', ']', '*', ',', spaces, a leading digit, IPA
#     characters and a level that is the name of another variable, in
#     linear, mixed and logistic models.
#   * F4: slopes within a factor (the Post-hoc tab's "within" with
#     "slopes of"): emtrends(~ a | b, var = "x").
#   * F3: offsets. predict(m) is the fitted values; predict(m, newdata)
#     reads the offset column; marginal means hold the offset at its mean
#     (emmeans' default).
#   * F5: the interval of predict() uses the quantile of the marginal
#     means: t on n - p, Satterthwaite's df for Gaussian mixed models.
#
# The levels are put in the order Phonometrica uses (byte order, the
# reference level first), so that R's contrasts are Phonometrica's, pair
# for pair, in the same order. emmeans is called with
# lmer.df = "satterthwaite" (Phonometrica's df for mixed models).
#
# Writes test/data/posthoc/*.csv (tab-separated) and reference_posthoc.json.
# =====================================================================

suppressPackageStartupMessages({ library(jsonlite); library(emmeans); library(lmerTest); library(lme4) })
emm_options(msg.interaction = FALSE, msg.nesting = FALSE)

self_dir <- (function() {
    args <- commandArgs(trailingOnly = FALSE)
    file_arg <- grep("^--file=", args, value = TRUE)
    if (length(file_arg) > 0L) return(normalizePath(dirname(gsub("~+~", " ", sub("^--file=", "", file_arg[1]), fixed = TRUE))))
    getwd()
})()
data_dir <- file.path(self_dir, "..", "..", "data", "posthoc")
dir.create(data_dir, showWarnings = FALSE, recursive = TRUE)

write_csv17 <- function(d, name) {
    d[] <- lapply(d, function(v) if (is.numeric(v)) trimws(formatC(v, digits = 17, format = "g")) else v)
    write.table(d, file.path(data_dir, name), sep = "\t", quote = FALSE, row.names = FALSE, fileEncoding = "UTF-8")
    read.delim(file.path(data_dir, name), stringsAsFactors = FALSE, encoding = "UTF-8", quote = "", comment.char = "")
}

# Phonometrica's order of levels: byte order (C locale).
byte_levels <- function(v) sort(unique(v), method = "radix")
as_factors <- function(d, vars) { for (v in vars) d[[v]] <- factor(d[[v]], levels = byte_levels(d[[v]])); d }

lcl <- function(s) if ("lower.CL" %in% names(s)) s$lower.CL else s$asymp.LCL
ucl <- function(s) if ("upper.CL" %in% names(s)) s$upper.CL else s$asymp.UCL
# Link scale (the host's columns Estimate, SE, Lower, Upper), and the
# estimate on the response scale (its column Response) if asked.
emm_ref <- function(e, response = FALSE) {
    s <- as.data.frame(summary(e, infer = TRUE))
    out <- list(levels = I(as.character(s[[1]])), estimate = I(s$emmean), se = I(s$SE), lower = I(lcl(s)), upper = I(ucl(s)),
                df = I(ifelse(is.finite(s$df), s$df, -1)))
    if (response) {
        r <- as.data.frame(summary(e, type = "response"))
        out$response <- I(r[[intersect(c("prob", "rate", "response"), names(r))[1]]])
    }
    out
}
trend_ref <- function(t) {
    s <- as.data.frame(summary(t, infer = TRUE))
    list(levels = I(as.character(s[[1]])), estimate = I(s[[2]]), se = I(s$SE), df = I(ifelse(is.finite(s$df), s$df, -1)),
         lower = I(lcl(s)), upper = I(ucl(s)))
}
pairs_ref <- function(e, adjust) {
    s <- as.data.frame(summary(pairs(e, adjust = adjust)))
    stat <- if ("t.ratio" %in% names(s)) s$t.ratio else s$z.ratio
    list(estimate = I(s$estimate), se = I(s$SE), stat = I(stat), p = I(s$p.value), df = I(ifelse(is.finite(s$df), s$df, -1)))
}

ref <- list()

# ── F1: level labels ─────────────────────────────────────────────────
set.seed(7101)
n <- 480
v_lev <- c("a", "e", "i:", "u:"); sp_lev <- c("CV", "CV:C")
w_lev <- c("[x]", "a*b", "two words", "1st", "ɑː", "x", "k]", "a,b")
spk <- sprintf("spk%02d", 1:12)
L <- data.frame(v = sample(v_lev, n, TRUE), sp = sample(sp_lev, n, TRUE), w = rep(w_lev, length.out = n),
                spk = rep(spk, each = n / 12), x = round(rnorm(n, 10, 3), 3), stringsAsFactors = FALSE)
L <- L[sample(n), ]
veff <- c(a = 670, e = 530, "i:" = 325, "u:" = 365)
weff <- setNames(seq(-60, 60, length.out = length(w_lev)), w_lev)
speff <- setNames(rnorm(12, 0, 20), spk)
L$f1 <- round(veff[L$v] + 22 * (L$sp == "CV:C") + weff[L$w] + (6 + 0.4 * (L$v == "u:")) * L$x + speff[L$spk] +
              rnorm(n, 0, 30), 3)
L$yb <- rbinom(n, 1, plogis(-0.5 + 0.02 * weff[L$w] + 0.08 * (L$x - 10)))
L <- write_csv17(L, "labels.csv")
Lf <- as_factors(L, c("v", "sp", "w"))

lab <- list(data = "posthoc/labels.csv", mean_x = mean(L$x), new = "posthoc/labels_new.csv")
# One row per level of w at the mean of x: the grid points of the marginal means of f1 ~ w + x.
invisible(write_csv17(data.frame(w = byte_levels(L$w), x = mean(L$x)), "labels_new.csv"))
m <- lm(f1 ~ v + x, Lf)
lab$colon <- list(formula = "f1 ~ v + x", emm_v = emm_ref(emmeans(m, "v")),
                  pairs_v = pairs_ref(emmeans(m, "v"), "none"))
m <- lm(f1 ~ v * sp + x, Lf)
lab$colon_int <- list(formula = "f1 ~ v * sp + x", emm_v = emm_ref(emmeans(m, "v")),
                      emm_sp = emm_ref(emmeans(m, "sp")), pairs_v = pairs_ref(emmeans(m, "v"), "holm"),
                      pairs_sp = pairs_ref(emmeans(m, "sp"), "none"))
m <- lm(f1 ~ v * x, Lf)
lab$colon_slope <- list(formula = "f1 ~ v * x", emm_v = emm_ref(emmeans(m, "v")), trend_v = trend_ref(emtrends(m, "v", var = "x")),
                        pairs_trend = pairs_ref(emtrends(m, "v", var = "x"), "holm"))
m <- lm(f1 ~ w * sp + x, Lf)
lab$weird <- list(formula = "f1 ~ w * sp + x", emm_w = emm_ref(emmeans(m, "w")),
                  emm_sp = emm_ref(emmeans(m, "sp")), pairs_w = pairs_ref(emmeans(m, "w"), "holm"))
m <- lm(f1 ~ w * x + v, Lf)
lab$weird_slope <- list(formula = "f1 ~ w * x + v", trend_w = trend_ref(emtrends(m, "w", var = "x")),
                        pairs_trend = pairs_ref(emtrends(m, "w", var = "x"), "bonferroni"), emm_v = emm_ref(emmeans(m, "v")))
m <- lmer(f1 ~ w + x + (1 | spk), Lf, REML = TRUE)
lab$weird_mixed <- list(formula = "f1 ~ w + x + (1 | spk)", emm_w = emm_ref(emmeans(m, "w", lmer.df = "satterthwaite")),
                        pairs_w = pairs_ref(emmeans(m, "w", lmer.df = "satterthwaite"), "bonferroni"))
m <- glm(yb ~ w + x, binomial, Lf, control = glm.control(epsilon = 1e-12, maxit = 100))
lab$weird_bin <- list(formula = "yb ~ w + x", emm_w = emm_ref(emmeans(m, "w"), TRUE),
                      pairs_w = pairs_ref(emmeans(m, "w"), "none"))
ref$labels <- lab

# ── F4: slopes of x for each level of a, within each level of b ──────
set.seed(7104)
n <- 360
B <- data.frame(a = sample(c("k", "p", "t"), n, TRUE), b = sample(c("f", "m:"), n, TRUE), x = round(runif(n, 0, 100), 2),
                stringsAsFactors = FALSE)
sl <- c(k = 0.02, p = 0.04, t = -0.03)
B$y <- round(2 + 1.5 * (B$a == "p") - (B$a == "t") + 0.8 * (B$b == "m:") + (sl[B$a] + 0.015 * (B$b == "m:") * (B$a != "k")) * B$x +
             rnorm(n, 0, 1), 4)
B$cnt <- rpois(n, exp(0.5 + 0.3 * (B$a == "p") + (0.004 + 0.003 * (B$b == "m:") * (B$a == "t")) * B$x))
B <- write_csv17(B, "by_trend.csv")
Bf <- as_factors(B, c("a", "b"))
invisible(write_csv17(data.frame(a = c("k", "p", "t"), x = mean(B$x)), "interval_gam_new.csv"))
by_ref <- function(m, var = NULL, adjust = "holm") {
    e <- if (is.null(var)) emmeans(m, ~ a | b) else emtrends(m, ~ a | b, var = var)
    s <- as.data.frame(summary(e, infer = TRUE)); p <- as.data.frame(summary(pairs(e, adjust = adjust)))
    stat <- if ("t.ratio" %in% names(p)) p$t.ratio else p$z.ratio
    list(by = I(as.character(s$b)), level = I(as.character(s$a)), estimate = I(s[[3]]), se = I(s$SE),
         df = I(ifelse(is.finite(s$df), s$df, -1)), lower = I(lcl(s)), upper = I(ucl(s)),
         pairs_by = I(as.character(p$b)), pairs_estimate = I(p$estimate), pairs_se = I(p$SE), pairs_stat = I(stat),
         pairs_p = I(p$p.value))
}
m <- lm(y ~ a * b * x, Bf)
mp <- glm(cnt ~ a * b * x, poisson, Bf, control = glm.control(epsilon = 1e-12, maxit = 100))
ref$by_trend <- list(data = "posthoc/by_trend.csv", formula = "y ~ a * b * x", trends = by_ref(m, "x"), means = by_ref(m),
                     pois_formula = "cnt ~ a * b * x", pois_trends = by_ref(mp, "x", "bonferroni"))

# ── F3: offsets ─────────────────────────────────────────────────────
# The audit's reproducer (F3_offset.R): pauses in utterances of different durations.
set.seed(711)
n <- 90
O <- data.frame(style = sample(c("read", "spont"), n, TRUE), dur = round(runif(n, 5, 60), 1)); O$log_dur <- round(log(O$dur), 6)
O$n_pauses <- rpois(n, O$dur * exp(-2.2 + 0.6 * (O$style == "spont")))
O$spk <- rep(sprintf("s%02d", 1:10), length.out = n)
u <- setNames(rnorm(10, 0, 0.3), sprintf("s%02d", 1:10))
O$n_mixed <- rpois(n, O$dur * exp(-2.2 + 0.6 * (O$style == "spont") + u[O$spk]))
O$y <- round(3 + 0.5 * (O$style == "spont") + 0.05 * O$dur + O$log_dur + rnorm(n, 0, 0.5), 4)
O$x <- round(runif(n, 0, 10), 3)
O$yg <- round(1 + 0.3 * (O$style == "spont") + sin(O$x / 2) + O$log_dur + rnorm(n, 0, 0.3), 4)
O <- write_csv17(O, "offset.csv")
ND <- data.frame(style = c("read", "spont", "read"), dur = c(10, 10, 60)); ND$log_dur <- round(log(ND$dur), 6)
ND <- write_csv17(ND, "offset_new.csv")
invisible(write_csv17(data.frame(style = c("read", "spont"), dur = c(10, 10)), "offset_new_nocol.csv"))
invisible(write_csv17(data.frame(style = c("read", "spont", "read"), dur = c(10, 10, 60),
                                 log_dur = c("2.302585", "", "4.094345")), "offset_new_missing.csv"))
Of <- as_factors(O, "style"); NDf <- ND; NDf$style <- factor(NDf$style, levels = levels(Of$style))
mo <- glm(n_pauses ~ style + offset(log_dur), poisson, Of, control = glm.control(epsilon = 1e-12, maxit = 100))
mg <- lm(y ~ style + offset(log_dur), Of)
m0 <- glm(n_pauses ~ offset(log_dur), poisson, Of, control = glm.control(epsilon = 1e-12, maxit = 100))
ref$offset <- list(data = "posthoc/offset.csv", new = "posthoc/offset_new.csv", nocol = "posthoc/offset_new_nocol.csv",
                   missing = "posthoc/offset_new_missing.csv", mean_offset = mean(O$log_dur),
                   pois = list(formula = "n_pauses ~ style + offset(log_dur)", fitted = I(unname(fitted(mo))),
                               new_response = I(unname(predict(mo, NDf, type = "response"))),
                               new_link = I(unname(predict(mo, NDf))),
                               emm = emm_ref(emmeans(mo, "style"), TRUE), pairs = pairs_ref(emmeans(mo, "style"), "none")),
                   gauss = list(formula = "y ~ style + offset(log_dur)", fitted = I(unname(fitted(mg))),
                                new_response = I(unname(predict(mg, NDf))), emm = emm_ref(emmeans(mg, "style"))),
                   only = list(formula = "n_pauses ~ offset(log_dur)", fitted = I(unname(fitted(m0))),
                               new_response = I(unname(predict(m0, NDf, type = "response")))),
                   mixed_formula = "n_mixed ~ style + offset(log_dur) + (1 | spk)",
                   gam_formula = "yg ~ style + s(x) + offset(log_dur)")

# ── F5: the quantile of the intervals of predict() ───────────────────
# The audit's reproducer (F5_predict_interval.R): 12 tokens; 6 speakers.
set.seed(710)
D <- data.frame(a = rep(c("k", "p", "t"), each = 4), x = round(rnorm(12, 100, 20), 1)); D$y <- round(500 + 60 * (D$a == "p") - 40 * (D$a == "t") + .5 * D$x + rnorm(12, 0, 25), 2)
sp <- sprintf("s%02d", 1:6); M <- data.frame(speaker = rep(sp, each = 8), grp = rep(rep(c("old", "young"), each = 3), each = 8))
u <- setNames(rnorm(6, 0, 30), sp); M$y <- round(500 + 40 * (M$grp == "young") + u[M$speaker] + rnorm(48, 0, 25), 2)
D <- write_csv17(D, "interval_lm.csv"); M <- write_csv17(M, "interval_lmm.csv")
invisible(write_csv17(data.frame(a = c("k", "p", "t"), x = mean(D$x)), "interval_lm_new.csv"))
invisible(write_csv17(data.frame(speaker = "s01", grp = c("old", "young")), "interval_lmm_new.csv"))
Df <- as_factors(D, "a"); Mf <- as_factors(M, "grp")
fl <- lm(y ~ a + x, Df)
pl <- predict(fl, data.frame(a = factor(c("k", "p", "t"), levels = levels(Df$a)), x = mean(D$x)), interval = "confidence")
pl80 <- predict(fl, data.frame(a = factor(c("k", "p", "t"), levels = levels(Df$a)), x = mean(D$x)), interval = "confidence", level = 0.8)
fr <- lmer(y ~ grp + (1 | speaker), Mf, REML = TRUE); fm <- lmer(y ~ grp + (1 | speaker), Mf, REML = FALSE)
ref$interval <- list(lm = list(data = "posthoc/interval_lm.csv", new = "posthoc/interval_lm_new.csv", formula = "y ~ a + x",
                               fit = I(unname(pl[, "fit"])), lower = I(unname(pl[, "lwr"])), upper = I(unname(pl[, "upr"])),
                               lower80 = I(unname(pl80[, "lwr"])), upper80 = I(unname(pl80[, "upr"]))),
                     lmm = list(data = "posthoc/interval_lmm.csv", new = "posthoc/interval_lmm_new.csv",
                                formula = "y ~ grp + (1 | speaker)",
                                reml = emm_ref(emmeans(fr, "grp", lmer.df = "satterthwaite")),
                                ml = emm_ref(emmeans(fm, "grp", lmer.df = "satterthwaite"))))

out <- file.path(self_dir, "reference_posthoc.json")
writeLines(toJSON(ref, auto_unbox = TRUE, digits = NA, pretty = TRUE), out)
cat("wrote", out, "\n")
