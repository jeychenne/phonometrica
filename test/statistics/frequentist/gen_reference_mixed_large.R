# =====================================================================
# gen_reference_mixed_large.R — Gaussian mixed models with many random
# effects, against lme4 1.1-38 and lmerTest 3.1-3.
# =====================================================================
# Run:    Rscript --vanilla gen_reference_mixed_large.R
#
# Regression test for audit finding A3a-F8 (methods-paper audit,
# 2026-12-11). The Gaussian objective assembled and factorised a dense
# matrix of the size of the number of random effects at every
# evaluation: a random intercept for 5,000 words took 7 minutes, 10,000
# did not finish in 25. The cross-products are now accumulated once per
# fit and the random-effects block is factorised sparsely (see
# GaussianSystem in phon/statistics/mixed_model.cpp).
#
# Cases (data in test/data/mixed_large/); the method is stated for every
# fit, ML and REML:
#   words2000       2,000 words x 5 tokens, a token-level covariate x and
#                   a word-level covariate wf, y ~ x + wf + (1 | word)
#                   (Satterthwaite df of wf near J - 2, of x near n).
#   words4000       4,000 words x 5 tokens, y ~ x + (1 | word): the model
#                   of the ctest timing guard stats_mixed_timing.
#   crossed         40 speakers x 60 items, every speaker reads every
#                   item: y ~ x + (1 + x | speaker) + (1 | item).
#   slopes2         30 speakers x 30 tokens, two correlated random slopes:
#                   y ~ x1 + x2 + (1 + x1 + x2 | speaker).
#   words_speakers  1,500 words x 4 tokens, each token read by one of
#                   100 speakers drawn at random:
#                   y ~ x + (1 | word) + (1 + x | speaker) (sparse coupling
#                   of the two grouping factors).
#   zipf            30,000 observations, 6,000 words with Zipf-like
#                   frequencies crossed with 40 speakers,
#                   y ~ x + cond + (1 | word) + (1 | speaker): the
#                   optimiser's stopping rules (relative to |log-likelihood|
#                   before, now absolute) are checked: ML and REML within
#                   1e-7 of lme4's maximum.
#   words_phrases   3,000 words in 1,500 overlapping phrases,
#                   y ~ x + (1 | word) + (1 | phrase): the case where the
#                   sparse LDL' is chosen over the dense remainder.
#
# The fits are lme4's with tight tolerances (best of bobyqa and
# nloptwrap, fitted through lmerTest::lmer); the df and p-values are
# lmerTest's (Satterthwaite) for that fit. Nothing comes from
# Phonometrica.
# =====================================================================

suppressPackageStartupMessages({
    library(jsonlite)
    library(lme4)
    library(lmerTest)
})

self_dir <- (function() {
    args <- commandArgs(trailingOnly = FALSE)
    file_arg <- grep("^--file=", args, value = TRUE)
    if (length(file_arg) > 0L) return(normalizePath(dirname(gsub("~+~", " ", sub("^--file=", "", file_arg[1]), fixed = TRUE))))
    getwd()
})()
data_dir <- file.path(self_dir, "..", "..", "data", "mixed_large")
dir.create(data_dir, showWarnings = FALSE, recursive = TRUE)
invisible(Sys.setlocale("LC_COLLATE", "C"))   # byte-order levels, as Phonometrica sorts them

# The numbers are generated rounded (2 or 3 decimals): 15 significant
# digits write them exactly, and the file is the data the references
# were computed from.
write_tsv <- function(d, file) {
    d[] <- lapply(d, function(v) if (is.numeric(v)) sprintf("%.15g", v) else as.character(v))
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

# groups: the grouping factors in the order of the formula, so that the
# SDs come in the order of Phonometrica's ranef_sd (each group's terms,
# then the residual SD).
add_model <- function(tag, file, formula, method, data, groups) {
    f <- lmer_tight(as.formula(formula), data, method == "REML")
    ct <- summary(f)$coefficients
    vc <- VarCorr(f)
    sds <- unlist(lapply(groups, function(g) unname(attr(vc[[g]], "stddev"))))
    models[[tag]] <<- list(
        file = paste0("mixed_large/", file), formula = formula, method = method,
        loglik = as.numeric(logLik(f)), coef = unname(ct[, "Estimate"]), se = unname(ct[, "Std. Error"]),
        df = unname(ct[, "df"]), t = unname(ct[, "t value"]), p = unname(ct[, "Pr(>|t|)"]),
        ranef_sd = c(sds, sigma(f)), singular = isSingular(f))
}

# ── words ─────────────────────────────────────────────────────────────
sim_words <- function(J, m, seed, word_cov) {
    set.seed(seed)
    w <- rep(sprintf("w%05d", seq_len(J)), each = m)
    x <- round(rnorm(J * m), 3)
    wf <- round(rnorm(J), 3)
    y <- 500 + 20 * x + rep(rnorm(J, 0, 40), each = m) + rnorm(J * m, 0, 50)
    d <- data.frame(y = round(y, 2), x = x, word = w)
    if (word_cov) {
        d$wf <- rep(wf, each = m)
        d$y <- round(d$y + 15 * d$wf, 2)
    }
    d
}
d <- sim_words(2000, 5, 9101, TRUE)
write_tsv(d, "words2000.tsv")
for (method in c("ML", "REML"))
    add_model(paste0("words2000_", method), "words2000.tsv", "y ~ x + wf + (1 | word)", method, d, "word")

d <- sim_words(4000, 5, 9102, FALSE)
write_tsv(d, "words4000.tsv")
for (method in c("ML", "REML"))
    add_model(paste0("words4000_", method), "words4000.tsv", "y ~ x + (1 | word)", method, d, "word")

# ── speakers x items, a random slope by speaker ───────────────────────
set.seed(9103)
S <- 40; I <- 60
d <- expand.grid(item = seq_len(I), speaker = seq_len(S))
d$x <- round(rnorm(nrow(d)), 3)
B <- matrix(rnorm(2 * S), S) %*% chol(matrix(c(1600, 120, 120, 100), 2))
bi <- rnorm(I, 0, 25)
d$y <- round(500 + 20 * d$x + B[d$speaker, 1] + d$x * B[d$speaker, 2] + bi[d$item] + rnorm(nrow(d), 0, 50), 2)
d <- data.frame(y = d$y, x = d$x, speaker = sprintf("s%03d", d$speaker), item = sprintf("i%03d", d$item))
write_tsv(d, "crossed.tsv")
for (method in c("ML", "REML"))
    add_model(paste0("crossed_", method), "crossed.tsv", "y ~ x + (1 + x | speaker) + (1 | item)", method, d,
              c("speaker", "item"))

# ── two correlated random slopes ──────────────────────────────────────
set.seed(9104)
S <- 30; m <- 30
d <- expand.grid(k = seq_len(m), speaker = seq_len(S))
d$x1 <- round(rnorm(nrow(d)), 3)
d$x2 <- round(runif(nrow(d), -1, 1), 3)
Ls <- t(chol(matrix(c(400, 60, -40, 60, 100, 25, -40, 25, 64), 3)))
us <- t(Ls %*% matrix(rnorm(3 * S), 3))
d$y <- round(300 + 25 * d$x1 - 10 * d$x2 + us[d$speaker, 1] + us[d$speaker, 2] * d$x1 + us[d$speaker, 3] * d$x2 +
             rnorm(nrow(d), 0, 20), 2)
d <- data.frame(y = d$y, x1 = d$x1, x2 = d$x2, speaker = sprintf("s%02d", d$speaker))
write_tsv(d, "slopes2.tsv")
for (method in c("ML", "REML"))
    add_model(paste0("slopes2_", method), "slopes2.tsv", "y ~ x1 + x2 + (1 + x1 + x2 | speaker)", method, d, "speaker")

# ── words read by speakers drawn at random ────────────────────────────
set.seed(9105)
J <- 1500; m <- 4; S <- 100
d <- data.frame(word = rep(seq_len(J), each = m), speaker = sample.int(S, J * m, replace = TRUE))
d$x <- round(rnorm(nrow(d)), 3)
bw <- rnorm(J, 0, 30)
B <- matrix(rnorm(2 * S), S) %*% chol(matrix(c(900, 60, 60, 64), 2))
d$y <- round(400 + 15 * d$x + bw[d$word] + B[d$speaker, 1] + d$x * B[d$speaker, 2] + rnorm(nrow(d), 0, 40), 2)
d <- data.frame(y = d$y, x = d$x, word = sprintf("w%05d", d$word), speaker = sprintf("s%03d", d$speaker))
write_tsv(d, "words_speakers.tsv")
for (method in c("ML", "REML"))
    add_model(paste0("words_speakers_", method), "words_speakers.tsv", "y ~ x + (1 | word) + (1 + x | speaker)",
              method, d, c("word", "speaker"))

# ── Zipf-distributed words crossed with speakers (30,000 observations) ─
# The design of the main session's check of fix batch 6 (seed 20261212):
# with |log-likelihood| near 46,000 the outer optimiser stopped 2.7e-5 below
# lme4's maximum under ML (speaker SD 8e-4 too small), because its stopping
# rules were relative to |f|. Values rounded to 4 decimals.
set.seed(20261212)
nw <- 6000; ns <- 40; n <- 30000
pw <- 1 / (1:nw)^0.7; word <- sample(nw, n, TRUE, pw); word[1:nw] <- 1:nw; spk <- sample(ns, n, TRUE); x <- rnorm(n)
cond <- sample(c("a", "b", "c"), n, TRUE)
y <- 5 + 0.4 * x + c(a = 0, b = 0.3, c = -0.2)[cond] + rnorm(nw, 0, 0.8)[word] + rnorm(ns, 0, 0.5)[spk] + rnorm(n)
d <- data.frame(y = round(unname(y), 4), x = round(x, 4), cond = cond, word = sprintf("w%04d", word),
                speaker = sprintf("s%02d", spk))
write_tsv(d, "zipf.tsv")
for (method in c("ML", "REML"))
    add_model(paste0("zipf_", method), "zipf.tsv", "y ~ x + cond + (1 | word) + (1 | speaker)", method, d,
              c("word", "speaker"))

# ── Words in overlapping phrases (the sparse factorisation) ──────────────
# 3,000 words, 1,500 phrases: each word occurs three times in its own phrase
# and once in the next one. Once the words are eliminated, the phrases are
# coupled only to their neighbours: the sparse LDL' needs far fewer
# operations than a dense 1,500 x 1,500 remainder and is the one chosen.
set.seed(9106)
J <- 3000; P <- 1500
w <- rep(seq_len(J), each = 4)
ph <- ((w - 1) %/% 2 + c(0, 0, 0, 1)) %% P + 1
x <- round(rnorm(length(w)), 3)
d <- data.frame(y = round(300 + 10 * x + rnorm(J, 0, 20)[w] + rnorm(P, 0, 15)[ph] + rnorm(length(w), 0, 25), 2),
                x = x, word = sprintf("w%04d", w), phrase = sprintf("p%04d", ph))
write_tsv(d, "words_phrases.tsv")
for (method in c("ML", "REML"))
    add_model(paste0("words_phrases_", method), "words_phrases.tsv", "y ~ x + (1 | word) + (1 | phrase)", method, d,
              c("word", "phrase"))

ref <- list(
    generator = "gen_reference_mixed_large.R",
    r_version = R.version.string,
    lme4_version = as.character(packageVersion("lme4")),
    lmerTest_version = as.character(packageVersion("lmerTest")),
    models = models)
out <- file.path(self_dir, "reference_mixed_large.json")
writeLines(toJSON(ref, auto_unbox = TRUE, digits = NA, pretty = TRUE), out)
cat("wrote", out, "\n")
for (nm in names(models)) cat(sprintf("%-22s loglik %.6f  singular %s\n", nm, models[[nm]]$loglik, models[[nm]]$singular))
