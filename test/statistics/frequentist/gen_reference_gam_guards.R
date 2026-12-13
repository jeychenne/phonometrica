# =====================================================================
# gen_reference_gam_guards.R — generates reference_gam_guards.json for
# test_gam_guards.phon (audit A4-F1, F2, F3, F11 item 2; fix batch 13),
# and the data files of test/data/gam_guards/.
#
#   * Difference smooths. Phonometrica's y ~ g + s(x) + s(x, by=g)
#     leaves out the reference level of g in the by-factor smooth; the
#     reference is mgcv's
#         g + s(x, bs = "cr") + s(x, by = g.ord, bs = "cr")
#     with g.ord an ordered copy of g (reference level first), for which
#     smoothCon builds no smooth for the first level. The parametric g is
#     the unordered factor with treatment contrasts (the same columns as
#     g.ord with contr.treatment). Two and three levels, default and
#     non-default reference level, with and without s(spk, bs = "re"),
#     Gaussian (GCV and REML) and Poisson (UBRE and REML), and the model
#     without the main effect of g. Each model also has predict.gam(type =
#     "link", se.fit = TRUE) at a grid of x for every level.
#   * The identified models g + s(x, by=g) and s(x, by=g) on the data of
#     the audit's check_edge.R: their log-likelihoods must stay what
#     they were before the batch (written in test_gam_guards.phon).
#   * Student-t GAMs in four units (the audit's F2 data): mgcv's
#     scat(min.df = 2) by REML for cog ~ s(time) + s(spk, bs = "re") in Hz
#     and in Hz x 10.
#   * Wieling (2018) and Sóskuthy (2021): a complete by-factor smooth with
#     difference smooths by other factors (m9.ord), binary difference smooths
#     (numeric 0/1 by: m2.bin, m9.bin, m9b.bin), a continuous varying
#     coefficient and a constant by-variable, and the two orders of two
#     by-factor smooths, against mgcv with the later factors ordered.
#   * F3 data: separated, constant and all-zero responses (no R needed).
#
# Run from: test/statistics/frequentist/  (LC_ALL=C Rscript --vanilla ...)
# =====================================================================

suppressPackageStartupMessages({ library(mgcv); library(jsonlite) })
options(contrasts = c("contr.treatment", "contr.treatment"))

data_dir <- file.path("..", "..", "data", "gam_guards")
dir.create(data_dir, showWarnings = FALSE)
write_tsv <- function(d, name) write.table(d, file.path(data_dir, name), sep = "\t", quote = FALSE, row.names = FALSE)

# ── Data ─────────────────────────────────────────────────────────────
set.seed(13)
mk <- function(nlev, n = 360, nspk = 0, fam = "gaussian") {
  x <- round(runif(n), 5); g <- factor(sample(letters[1:nlev], n, TRUE))
  f <- c(a = 0, b = 1, c = -0.5)[as.character(g)] * sin(2 * pi * x) + c(a = 0, b = 0.3, c = 0.6)[as.character(g)]
  eta <- 1 + sin(2 * pi * x) + f
  d <- data.frame(x = x, g = g)
  if (nspk > 0) {
    spk <- factor(sprintf("s%02d", sample(1:nspk, n, TRUE))); u <- rnorm(nspk, 0, 0.4)
    eta <- eta + u[as.integer(spk)]; d$spk <- spk
  }
  d$y <- if (fam == "gaussian") round(100 * eta + rnorm(n, 0, 60), 4) else rpois(n, exp(eta / 2))
  d
}
d2 <- mk(2); d3 <- mk(3); d3s <- mk(3, nspk = 12); p3 <- mk(3, fam = "poisson"); p3s <- mk(3, nspk = 10, fam = "poisson")
write_tsv(d2, "diff2.tsv"); write_tsv(d3, "diff3.tsv"); write_tsv(d3s, "diff3_spk.tsv")
write_tsv(p3, "diff3_pois.tsv"); write_tsv(p3s, "diff3_pois_spk.tsv")

# check_edge.R's data (audit A4), for the identified models.
set.seed(21)
n <- 300
e <- data.frame(x = runif(n), z = runif(n), g = factor(sample(c("a", "b", "c"), n, TRUE)))
e$y <- 1500 + 100 * sin(2 * pi * e$x) + 40 * (e$g == "b") + 60 * e$x * (e$g == "c") + rnorm(n, 0, 30)
e$h <- factor(sample(c("p", "q"), n, TRUE))
# A grouping factor with no effect on y (its random-effect variance is estimated as zero), and a response that is an
# exact smooth function of x, which a penalized fit interpolates best (its smoothing parameter wants to go to 0).
e$nospk <- factor(sprintf("n%02d", sample(1:10, n, TRUE)))
# `inspan` is a cubic regression spline with the knots of s(x) (k = 10) and wiggly coefficients, without noise
# (`inspan_noisy`: with noise of SD 0.001): the residuals vanish as lambda goes to 0, so the criterion keeps decreasing
# below the lower bound of the search, but the fit is already the unpenalized one there and no longer moves.
sm <- smoothCon(s(x, bs = "cr", k = 10), data = e, absorb.cons = FALSE)[[1]]
e$inspan <- round(as.numeric(sm$X %*% c(0, 3, -2, 4, -3, 1, 2, -4, 3, 0)), 12)
e$inspan_noisy <- round(e$inspan + rnorm(n, 0, 0.001), 12)
write.table(e, file.path(data_dir, "edge.tsv"), sep = "\t", quote = FALSE, row.names = FALSE, col.names = TRUE)

# ── Difference smooths against mgcv ──────────────────────────────────
grid_x <- c(0.1, 0.35, 0.6, 0.9)
diff_model <- function(tag, d, fam, method, ref = "a", spk = FALSE, main = TRUE) {
  levs <- c(ref, setdiff(sort(levels(d$g)), ref))
  d$g <- factor(as.character(d$g), levels = levs)
  d$g.ord <- factor(as.character(d$g), levels = levs, ordered = TRUE)
  rhs <- paste(if (main) "g +" else "", "s(x, bs = 'cr') + s(x, by = g.ord, bs = 'cr')")
  prhs <- paste(if (main) "g +" else "", "s(x) + s(x, by=g)")
  if (spk) { rhs <- paste(rhs, "+ s(spk, bs = 're')"); prhs <- paste(prhs, "+ s(spk, bs=re)") }
  famR <- if (fam == "gaussian") gaussian() else poisson()
  m <- gam(as.formula(paste("y ~", rhs)), data = d, family = famR, method = if (method == "REML") "REML" else "GCV.Cp")
  s <- summary(m)
  nd <- expand.grid(x = grid_x, g = levs, stringsAsFactors = FALSE)
  nd$g.ord <- factor(nd$g, levels = levs, ordered = TRUE)
  if (spk) nd$spk <- levels(d$spk)[1]
  pr <- predict(m, nd, type = "link", se.fit = TRUE)
  write_tsv(nd[, setdiff(names(nd), "g.ord")], paste0("pred_", tag, ".tsv"))
  has_F <- "F" %in% colnames(s$s.table)
  fit <- list(nobs = nrow(d), loglik = round(as.numeric(logLik(m)), 4))
  if (fam == "gaussian") fit$scale <- round(sqrt(m$sig2), 6)
  list(formula = paste("y ~", trimws(prhs)), family = fam, method = method, reference = ref,
       fit = fit,
       fixef = list(names = I(rownames(s$p.table)),
                    estimate = I(round(as.numeric(s$p.table[, "Estimate"]), 6)),
                    se = I(round(as.numeric(s$p.table[, "Std. Error"]), 6))),
       smooths = list(names = I(rownames(s$s.table)),
                      edf = I(round(as.numeric(s$edf), 5)),
                      F = I(round(as.numeric(s$s.table[, if (has_F) "F" else "Chi.sq"]), 5)),
                      p = I(signif(as.numeric(s$s.table[, "p-value"]), 6)),
                      log10_sp = I(round(as.numeric(log10(m$sp)), 4))),
       predict = list(data = paste0("pred_", tag, ".tsv"), x = I(nd$x), g = I(nd$g), fit = I(round(as.numeric(pr$fit), 6)),
                      se = I(round(as.numeric(pr$se.fit), 6))))
}

out <- list(models = list())
out$models$D1 <- diff_model("D1", d2, "gaussian", "REML")
out$models$D2 <- diff_model("D2", d2, "gaussian", "GCV")
out$models$D3 <- diff_model("D3", d3, "gaussian", "REML")
out$models$D4 <- diff_model("D4", d3, "gaussian", "REML", ref = "b")
out$models$D5 <- diff_model("D5", d3s, "gaussian", "REML", spk = TRUE)
out$models$D6 <- diff_model("D6", d3s, "gaussian", "GCV", spk = TRUE)
out$models$D7 <- diff_model("D7", p3, "poisson", "GCV")
out$models$D8 <- diff_model("D8", p3s, "poisson", "REML", ref = "c", spk = TRUE)
# Without the main effect of g: the levels share one mean height.
out$models$D9 <- diff_model("D9", d3, "gaussian", "REML", main = FALSE)
# Files of each model.
files <- c(D1 = "diff2.tsv", D2 = "diff2.tsv", D3 = "diff3.tsv", D4 = "diff3.tsv", D5 = "diff3_spk.tsv",
           D6 = "diff3_spk.tsv", D7 = "diff3_pois.tsv", D8 = "diff3_pois_spk.tsv", D9 = "diff3.tsv")
for (k in names(files)) out$models[[k]]$data <- files[[k]]

# ── Wieling (2018) and Sóskuthy (2021) models ───────────────────────
# The data (tutorial_models.tsv, pred_tutorial_models.tsv) are simulated here: only their structure and variable names
# follow the models of Wieling (2018); they are not his data. A trajectory over normalised time x for two languages (Lang) and two
# conditions (Tenth), with speakers. ENT, NLT: two-level factors ("no"/"yes")
# for Tenth within each language; isT, isENT, isNLT: the same as 0/1 numbers
# (binary difference smooths); z: a continuous by-variable (a varying
# coefficient, response yz); c2: a constant by-variable (mgcv keeps the
# centring constraint).
set.seed(2018)
n <- 800
w <- data.frame(x = round(runif(n), 5), Lang = sample(c("EN", "NL"), n, TRUE), Tenth = sample(c("no", "yes"), n, TRUE))
w$spk <- sprintf("s%02d", sample(1:16, n, TRUE))
eta <- sin(2 * pi * w$x) + 0.4 * (w$Lang == "NL") * cos(2 * pi * w$x) +
  (w$Tenth == "yes") * ifelse(w$Lang == "EN", 0.6 * w$x^2 + 0.2, 0.5 * sin(4 * pi * w$x)) + rnorm(16, 0, 0.3)[as.integer(factor(w$spk))]
w$y <- round(100 * eta + rnorm(n, 0, 40), 4)
w$z <- round(runif(n, 0.5, 2), 4)
w$yz <- round(100 * w$z * sin(2 * pi * w$x) + rnorm(n, 0, 40), 4)
w$ENT <- ifelse(w$Lang == "EN" & w$Tenth == "yes", "yes", "no")
w$NLT <- ifelse(w$Lang == "NL" & w$Tenth == "yes", "yes", "no")
w$isT <- as.numeric(w$Tenth == "yes"); w$isENT <- as.numeric(w$ENT == "yes"); w$isNLT <- as.numeric(w$NLT == "yes")
w$c2 <- 2
write_tsv(w, "tutorial_models.tsv")
wr <- w
for (v in c("Lang", "Tenth", "ENT", "NLT", "spk")) wr[[v]] <- factor(wr[[v]])
for (v in c("Tenth", "ENT", "NLT")) wr[[paste0(v, ".ord")]] <- factor(wr[[v]], levels = c("no", "yes"), ordered = TRUE)
wr$Lang.ord <- factor(wr$Lang, levels = c("EN", "NL"), ordered = TRUE)
wn <- expand.grid(x = c(0.1, 0.4, 0.7, 0.95), Lang = c("EN", "NL"), Tenth = c("no", "yes"), stringsAsFactors = FALSE)
wn$ENT <- ifelse(wn$Lang == "EN" & wn$Tenth == "yes", "yes", "no"); wn$NLT <- ifelse(wn$Lang == "NL" & wn$Tenth == "yes", "yes", "no")
wn$isT <- as.numeric(wn$Tenth == "yes"); wn$isENT <- as.numeric(wn$ENT == "yes"); wn$isNLT <- as.numeric(wn$NLT == "yes")
wn$z <- 1.3; wn$c2 <- 2; wn$spk <- "s01"
write_tsv(wn, "pred_tutorial_models.tsv")
wnr <- wn
for (v in c("Tenth", "ENT", "NLT")) wnr[[paste0(v, ".ord")]] <- factor(wnr[[v]], levels = c("no", "yes"), ordered = TRUE)
wnr$Lang.ord <- factor(wnr$Lang, levels = c("EN", "NL"), ordered = TRUE)
w_model <- function(pf, rf, method = "REML") {
  m <- gam(as.formula(rf), data = wr, method = method)
  s <- summary(m)
  pr <- predict(m, wnr, type = "link", se.fit = TRUE)
  list(formula = pf, family = "gaussian", method = if (method == "REML") "REML" else "GCV", reference = "a",
       data = "tutorial_models.tsv",
       fit = list(nobs = nrow(wr), loglik = round(as.numeric(logLik(m)), 4), scale = round(sqrt(m$sig2), 6)),
       fixef = list(names = I(rownames(s$p.table)), estimate = I(round(as.numeric(s$p.table[, "Estimate"]), 6)),
                    se = I(round(as.numeric(s$p.table[, "Std. Error"]), 6))),
       smooths = list(names = I(rownames(s$s.table)), edf = I(round(as.numeric(s$edf), 5)),
                      F = I(round(as.numeric(s$s.table[, "F"]), 5)), p = I(signif(as.numeric(s$s.table[, "p-value"]), 6)),
                      log10_sp = I(round(as.numeric(log10(m$sp)), 4))),
       predict = list(data = "pred_tutorial_models.tsv", fit = I(round(as.numeric(pr$fit), 6)), se = I(round(as.numeric(pr$se.fit), 6))))
}
out$wieling <- list(
  m2_ord = w_model("y ~ Tenth + s(x) + s(x, by=Tenth)", "y ~ Tenth + s(x, bs='cr') + s(x, by=Tenth.ord, bs='cr')"),
  m2_bin = w_model("y ~ s(x) + s(x, by=isT)", "y ~ s(x, bs='cr') + s(x, by=isT, bs='cr')"),
  m9_ord = w_model("y ~ Lang + ENT + NLT + s(x, by=Lang) + s(x, by=ENT) + s(x, by=NLT, k=20)",
                   "y ~ Lang + ENT + NLT + s(x, by=Lang, bs='cr') + s(x, by=ENT.ord, bs='cr') + s(x, by=NLT.ord, k=20, bs='cr')"),
  m9_bin = w_model("y ~ Lang + s(x, by=Lang) + s(x, by=isENT) + s(x, by=isNLT, k=20)",
                   "y ~ Lang + s(x, by=Lang, bs='cr') + s(x, by=isENT, bs='cr') + s(x, by=isNLT, k=20, bs='cr')"),
  m9b_bin = w_model("y ~ Lang + s(x, by=Lang) + s(x, by=isT) + s(x, by=isNLT) + s(spk, bs=re)",
                    "y ~ Lang + s(x, by=Lang, bs='cr') + s(x, by=isT, bs='cr') + s(x, by=isNLT, bs='cr') + s(spk, bs='re')"),
  vc = w_model("yz ~ s(x, by=z)", "yz ~ s(x, by=z, bs='cr')", "GCV.Cp"),
  const_by = w_model("y ~ s(x, by=c2)", "y ~ s(x, by=c2, bs='cr')"),
  # The order of two by-factor smooths: the first is complete, the second the differences. Two different models
  # (their penalties differ), in mgcv as in Phonometrica; each is compared with mgcv's.
  swap_gh = w_model("y ~ Lang + Tenth + s(x, by=Lang) + s(x, by=Tenth)",
                    "y ~ Lang + Tenth + s(x, by=Lang, bs='cr') + s(x, by=Tenth.ord, bs='cr')"),
  swap_hg = w_model("y ~ Lang + Tenth + s(x, by=Tenth) + s(x, by=Lang)",
                    "y ~ Lang + Tenth + s(x, by=Tenth, bs='cr') + s(x, by=Lang.ord, bs='cr')"))

# ── Student-t GAMs: mgcv's scat(min.df = 2), REML ─────────────────────
f2 <- read.delim(file.path(data_dir, "student_units.tsv"))
f2$spk <- factor(f2$spk)
st <- list()
for (resp in c("cog_spk_hz", "cog_spk_x10")) {
  m <- gam(as.formula(paste(resp, "~ s(time, bs = 'cr') + s(spk, bs = 're')")), data = f2,
           family = scat(min.df = 2), method = "REML")
  th <- m$family$getTheta(TRUE)
  st[[resp]] <- list(edf = I(round(as.numeric(summary(m)$edf), 5)), log10_sp = I(round(log10(m$sp), 4)),
                     nu = round(th[1], 6), sigma = round(th[2], 6), loglik = round(as.numeric(logLik(m)), 4),
                     reml = round(m$gcv.ubre, 4))
}
out$student <- st

writeLines(toJSON(out, auto_unbox = TRUE, digits = NA, pretty = TRUE), "reference_gam_guards.json")
cat("wrote reference_gam_guards.json\n")
