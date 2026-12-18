# =====================================================================
# gen_reference_gam_ml.R — generates reference_gam_ml.json for
# test_gam_ml.phon (fix batch 28): GAMs whose smoothing parameters are
# selected by ML (mgcv's method = "ML"), and compare() between GAMs on their
# ML scores (itsadug's compareML).
#
# 1. ML fits against mgcv::gam(..., method = "ML"):
#   G1   y ~ s(t)
#   G2   y ~ c + s(t) + s(t, by=c)   (difference smooth: mgcv with c ordered)
#   G3   y ~ c + s(t, by=c)          (a curve per level)
#   G4   y ~ s(t) + s(t, by=isB)     (binary difference smooth, isB numeric 0/1)
#   G5   y ~ c + s(t) + s(spk, bs=re)
#   G6   y ~ s(t) + s(t, spk, bs=fs, m=1, k=5)   (thin plate random smooth)
#   G7   y ~ c + s(t) + s(t, by=c) + s(t, spk, bs=fs, xt=cr, k=5)
#   G8   y ~ grp + s(t) + s(t, spk, bs=fs, m=1, k=5)   (a between-speaker factor)
#   G9   y_gauss ~ vowel + te(duration, age, k=c(6, 4))
#   G10  y_gauss ~ s(duration, k=8) + s(age, k=8) + ti(duration, age)
#   G11, G12  AR(1) residuals (rho = 0.6, AR.start), see below
#   N1-N5  binomial, Poisson, negative binomial, beta, Student t
# mgcv's bam() has no exact ML criterion: its method = "ML" fits the model of
# the QR-reduced data and its score differs from gam()'s by 0.02 to 0.1 on
# these data, not by a constant (bam's REML score differs from gam()'s by a
# constant only, which gen_reference_gam_ar.R takes out); gam() has no AR(1)
# residuals. The reference of G11 and G12 is therefore gam()'s ML criterion
# written out below (ml_criterion: checked against gam() on G1, G6 and G9 to
# 1e-8) on the AR(1)-transformed data of bam(rho, AR.start) and minimised by
# optim(), and the rest of the fit is bam(..., method = "ML") at these
# smoothing parameters; bam's own ML score is recorded too (bam_score).
#
# 2. compare() against itsadug::compareML on gam(..., method = "ML") fits:
#   C1   difference smooth with random smooths   (tested)
#   C2   binary difference smooth                (tested)
#   C3   random intercept s(spk, bs=re)          (tested)
#   C4   a model without smooth terms (lm) and a GAM  (tested)
#   C5   s(t, k=5) and s(t, k=10): the same df   (no test, as compareML)
#   C6   the model with more df has the worse ML score (no test, as compareML;
#        not nested either: between nested models at their optima, the larger
#        one cannot have the worse score, the simpler being its limit)
#   C7   binomial difference smooth              (tested)
#   C8   AR(1), difference smooth, rho = 0.6     (tested; reference from ml_criterion)
#   C9   non-nested models with different df     (compareML tests; compare() does not)
# compareML's statistic is 2 |score1 − score2| on |df1 − df2| degrees of
# freedom, df = length(sp) + nsdf + sum of null.space.dim (itsadug 2.4.1).
#
# Every data file is simulated (see gen_reference_gam_fs_tp.R,
# gen_reference_gam.R, gen_reference_gam_ar.R); none is real speech data.
#
# Run from: test/statistics/frequentist/  (LC_ALL=C Rscript --vanilla ...)
# =====================================================================

suppressPackageStartupMessages({ library(mgcv); library(itsadug); library(jsonlite) })
options(contrasts = c("contr.treatment", "contr.treatment"))

d <- read.delim(file.path("..", "..", "data", "gam_fs_tp", "traj.tsv"), stringsAsFactors = FALSE)
d$start <- as.logical(d$start)
for (v in c("c", "spk", "grp")) d[[v]] <- factor(d[[v]])
d$c.ord <- factor(d$c, levels = c("A", "B"), ordered = TRUE)
d$isB <- as.numeric(d$c == "B")
g <- read.delim(file.path("..", "..", "data", "gam_test.csv"), stringsAsFactors = FALSE)
g$vowel <- factor(g$vowel); g$speaker <- factor(g$speaker)
e <- read.delim(file.path("..", "..", "data", "gam_ext.csv"), stringsAsFactors = FALSE)
e$vowel <- factor(e$vowel)
a <- read.delim(file.path("..", "..", "data", "gam_ar.csv"), stringsAsFactors = FALSE)
a$start <- as.logical(a$start)
for (v in c("vowel", "speaker")) a[[v]] <- factor(a[[v]])
a$vowel.ord <- factor(a$vowel, levels = levels(a$vowel), ordered = TRUE)

# ── gam()'s ML criterion, written out ───────────────────────────────
# V = D/(2φ) + n/2 log(2πφ) + ½ log|U_r'(X'X + S_λ)U_r| − ½ log|S_λ|₊ at
# φ = D/n, minus the log-determinant of the AR(1) transform (bam's
# correction of its scores), on the AR(1)-transformed X and y.
ml_setup <- function(f, dd, rho = 0, start = NULL) {
  G <- gam(f, data = dd, method = "ML", fit = FALSE)
  X <- G$X; y <- G$y; n <- nrow(X); p <- ncol(X)
  logdet <- 0
  if (rho != 0) {
    ld <- 1 / sqrt(1 - rho^2)
    Xw <- X; yw <- y
    for (i in 2:n) if (!start[i]) { Xw[i, ] <- (X[i, ] - rho * X[i - 1, ]) * ld; yw[i] <- (y[i] - rho * y[i - 1]) * ld }
    X <- Xw; y <- yw
    logdet <- (n - sum(start)) * log(ld)
  }
  Sk <- lapply(seq_along(G$S), function(k) { S <- matrix(0, p, p); i <- G$off[k] - 1 + seq_len(ncol(G$S[[k]])); S[i, i] <- G$S[[k]]; S })
  St <- Reduce(`+`, lapply(Sk, function(S) S / norm(S, "F")))
  es <- eigen(St, symmetric = TRUE)
  r <- sum(es$values > max(es$values) * 1e-10)
  list(X = X, y = y, n = n, p = p, Sk = Sk, Ur = es$vectors[, seq_len(r), drop = FALSE], logdet = logdet, G = G)
}
ml_criterion <- function(s, lsp) {
  S <- Reduce(`+`, Map(function(S, l) exp(l) * S, s$Sk, lsp))
  H <- crossprod(s$X) + S
  b <- solve(H, crossprod(s$X, s$y))
  D <- sum((s$y - s$X %*% b)^2) + as.numeric(t(b) %*% S %*% b)
  Sr <- t(s$Ur) %*% S %*% s$Ur
  ldS <- as.numeric(determinant(0.5 * (Sr + t(Sr)))$modulus)
  ldHr <- as.numeric(determinant(t(s$Ur) %*% H %*% s$Ur)$modulus)
  s$n / 2 * (1 + log(2 * pi * D / s$n)) + 0.5 * ldHr - 0.5 * ldS - s$logdet
}
ml_optimum <- function(s, lsp0) {
  o <- optim(lsp0, function(l) ml_criterion(s, l), method = "BFGS", control = list(reltol = 1e-14, maxit = 2000))
  o <- optim(o$par, function(l) ml_criterion(s, l), method = "Nelder-Mead", control = list(reltol = 1e-15, maxit = 20000))
  o <- optim(o$par, function(l) ml_criterion(s, l), method = "BFGS", control = list(reltol = 1e-15, maxit = 2000))
  list(lsp = o$par, score = o$value)
}

# ── References ──────────────────────────────────────────────────────
ref_model <- function(m, formula, family, dd, score = m$gcv.ubre, opts = NULL, extra = list()) {
  s <- summary(m)
  has_F <- "F" %in% colnames(s$s.table)
  fit <- list(nobs = nrow(dd), loglik = round(as.numeric(logLik(m)), 6), score = signif(score, 13))
  if (family == "gaussian") { fit$scale <- signif(sqrt(m$sig2), 10); fit$r2_adj <- round(s$r.sq, 6) }
  fam <- m$family$family
  if (grepl("^Negative Binomial", fam)) fit$theta <- signif(m$family$getTheta(TRUE), 8)
  if (grepl("^Beta regression", fam)) fit$phi <- signif(m$family$getTheta(TRUE), 8)
  if (grepl("^Scaled t", fam)) { th <- m$family$getTheta(TRUE); fit$nu <- signif(th[1], 8); fit$sigma <- signif(th[2], 8) }
  c(list(formula = formula, family = family, method = "ML", options = opts, fit = fit,
         fixef = list(names = I(rownames(s$p.table)), estimate = I(signif(as.numeric(s$p.table[, "Estimate"]), 10)),
                      se = I(signif(as.numeric(s$p.table[, "Std. Error"]), 10))),
         smooths = list(names = I(rownames(s$s.table)), edf = I(round(as.numeric(s$edf), 7)),
                        ref_df = I(round(as.numeric(s$s.table[, "Ref.df"]), 6)),
                        F = I(round(as.numeric(s$s.table[, if (has_F) "F" else "Chi.sq"]), 6)),
                        p = I(signif(as.numeric(s$s.table[, "p-value"]), 6)),
                        log10_sp = I(round(log10(m$sp), 6)))), extra)
}
G <- function(f, dd = d, family = gaussian(), ...)
  suppressWarnings(gam(f, data = dd, method = "ML", family = family, control = gam.control(epsilon = 1e-10), ...))

out <- list(models = list())
add <- function(name, f, formula, dd = d, family = gaussian(), fam = "gaussian") {
  m <- G(f, dd, family)
  out$models[[name]] <<- ref_model(m, formula, fam, dd)
  invisible(m)
}
m_g1 <- add("G1", y ~ s(t, bs = "cr"), "y ~ s(t)")
add("G2", y ~ c + s(t, bs = "cr") + s(t, by = c.ord, bs = "cr"), "y ~ c + s(t) + s(t, by=c)")
add("G3", y ~ c + s(t, by = c, bs = "cr"), "y ~ c + s(t, by=c)")
add("G4", y ~ s(t, bs = "cr") + s(t, by = isB, bs = "cr"), "y ~ s(t) + s(t, by=isB)")
add("G5", y ~ c + s(t, bs = "cr") + s(spk, bs = "re"), "y ~ c + s(t) + s(spk, bs=re)")
m_g6 <- add("G6", y ~ s(t, bs = "cr") + s(t, spk, bs = "fs", m = 1, k = 5), "y ~ s(t) + s(t, spk, bs=fs, m=1, k=5)")
add("G7", y ~ c + s(t, bs = "cr") + s(t, by = c.ord, bs = "cr") + s(t, spk, bs = "fs", xt = "cr", k = 5),
    "y ~ c + s(t) + s(t, by=c) + s(t, spk, bs=fs, xt=cr, k=5)")
# Phonometrica orders the two penalties of the null space of s(t, spk, bs=fs,
# xt=cr) (its intercepts and its slopes) the other way round.
out$models$G7$smooths$log10_sp <- I(out$models$G7$smooths$log10_sp[c(1, 2, 3, 5, 4)])
add("G8", y ~ grp + s(t, bs = "cr") + s(t, spk, bs = "fs", m = 1, k = 5), "y ~ grp + s(t) + s(t, spk, bs=fs, m=1, k=5)")
m_g9 <- add("G9", y_gauss ~ vowel + te(duration, age, bs = "cr", k = c(6, 4)), "y_gauss ~ vowel + te(duration, age, k=c(6, 4))", dd = g)
add("G10", y_gauss ~ s(duration, bs = "cr", k = 8) + s(age, bs = "cr", k = 8) + ti(duration, age, bs = "cr", k = 5),
    "y_gauss ~ s(duration, k=8) + s(age, k=8) + ti(duration, age)", dd = g)
add("N1", bin ~ c + s(t, bs = "cr") + s(t, spk, bs = "fs", m = 1, k = 5), "bin ~ c + s(t) + s(t, spk, bs=fs, m=1, k=5)",
    family = binomial(), fam = "binomial")
add("N2", cnt ~ c + s(t, bs = "cr") + s(spk, bs = "re"), "cnt ~ c + s(t) + s(spk, bs=re)", family = poisson(), fam = "poisson")
add("N3", y_nb ~ s(duration, bs = "cr", k = 8), "y_nb ~ s(duration, k=8)", dd = g, family = nb(), fam = "negbin")
add("N4", y_beta ~ s(duration, bs = "cr", k = 8) + s(age, bs = "cr", k = 8), "y_beta ~ s(duration, k=8) + s(age, k=8)",
    dd = e, family = betar(), fam = "beta")
add("N5", y_t ~ vowel + s(duration, bs = "cr", k = 8), "y_t ~ vowel + s(duration, k=8)", dd = e, family = scat(min.df = 2),
    fam = "student")

# The criterion written out reproduces gam()'s ML score.
for (chk in list(list(m_g1, y ~ s(t, bs = "cr"), d), list(m_g6, y ~ s(t, bs = "cr") + s(t, spk, bs = "fs", m = 1, k = 5), d),
                 list(m_g9, y_gauss ~ vowel + te(duration, age, bs = "cr", k = c(6, 4)), g))) {
  v <- ml_criterion(ml_setup(chk[[2]], chk[[3]]), log(chk[[1]]$sp))
  cat(sprintf("ml_criterion - gam ML score: %.3g\n", v - chk[[1]]$gcv.ubre))
  stopifnot(abs(v - chk[[1]]$gcv.ubre) < 1e-8 * abs(v))
}

# AR(1) residuals: the criterion on bam's transform, bam at its optimum.
ar_model <- function(name, f, formula, dd, rho, opts) {
  s <- ml_setup(f, dd, rho, dd$start)
  b0 <- bam(f, data = dd, rho = rho, AR.start = start, method = "ML", discrete = FALSE)
  o <- ml_optimum(s, log(b0$sp))
  b <- bam(f, data = dd, rho = rho, AR.start = start, method = "ML", discrete = FALSE, sp = exp(o$lsp))
  b$sp <- b$full.sp <- setNames(exp(o$lsp), names(b$full.sp))
  out$models[[name]] <<- ref_model(b, formula, "gaussian", dd, score = o$score, opts = opts,
                                   extra = list(bam_score = signif(b0$gcv.ubre, 12)))
  cat(sprintf("%s: ML score %.8f (bam's own ML: %.8f)\n", name, o$score, b0$gcv.ubre))
  invisible(o)
}
ar_model("G11", y_ar ~ c + s(t, bs = "cr") + s(t, by = c.ord, bs = "cr") + s(t, spk, bs = "fs", m = 1, k = 5),
         "y_ar ~ c + s(t) + s(t, by=c) + s(t, spk, bs=fs, m=1, k=5)", d, 0.6, list(rho = 0.6, ar_start = "start"))
ar_model("G12", y ~ vowel + s(time, bs = "cr") + s(time, by = vowel.ord, bs = "cr"),
         "y ~ vowel + s(time) + s(time, by=vowel)", a, 0.6, list(rho = 0.6, ar_start = "start"))

# ── compare(): compareML ─────────────────────────────────────────────
cml <- function(m1, m2) {
  r <- compareML(m1, m2, print.output = FALSE)
  list(score1 = r$m1$Score, df1 = r$m1$Df, score2 = r$m2$Score, df2 = r$m2$Df, table = r$table)
}
pair <- function(name, f1, f2, phon1, phon2, dd = d, family = gaussian(), fam = "gaussian", expect, m1 = NULL) {
  if (is.null(m1)) m1 <- G(f1, dd, family)
  m2 <- G(f2, dd, family)
  r <- suppressWarnings(cml(m1, m2))
  df <- abs(r$df2 - r$df1)
  chisq <- 2 * abs(r$score1 - r$score2)
  tested <- abs(round(r$df2 - r$df1)) >= 0.5 && ((r$score1 < r$score2) == (r$df1 > r$df2))
  p <- if (tested) pchisq(chisq, df, lower.tail = FALSE) else NA
  # The same numbers as compareML's table.
  if (tested) stopifnot(r$table$Df[2] == sprintf("%.3f", df),
                        r$table$Difference[2] == sprintf("%.3f", abs(r$score1 - r$score2)))
  stopifnot(tested == (expect %in% c("tested", "not nested")))
  out$compare[[name]] <<- list(m1 = list(formula = phon1, family = fam), m2 = list(formula = phon2, family = fam),
                               score1 = signif(r$score1, 13), score2 = signif(r$score2, 13), df1 = r$df1, df2 = r$df2,
                               chisq = signif(chisq, 10), df = df, p = if (tested) signif(p, 10) else NULL,
                               compareML_tests = tested, expect = expect)
  cat(sprintf("%-4s df %g vs %g, scores %.6f vs %.6f: %s%s\n", name, r$df1, r$df2, r$score1, r$score2, expect,
              if (tested) sprintf(" (chisq %.4f on %g df, p = %.4g)", chisq, df, p) else ""))
}
out$compare <- list()
fs5 <- "s(t, spk, bs = 'fs', m = 1, k = 5)"
pair("C1", as.formula(paste("y ~ s(t, bs = 'cr') +", fs5)),
     as.formula(paste("y ~ c + s(t, bs = 'cr') + s(t, by = c.ord, bs = 'cr') +", fs5)),
     "y ~ s(t) + s(t, spk, bs=fs, m=1, k=5)", "y ~ c + s(t) + s(t, by=c) + s(t, spk, bs=fs, m=1, k=5)", expect = "tested")
pair("C2", y ~ s(t, bs = "cr"), y ~ s(t, bs = "cr") + s(t, by = isB, bs = "cr"), "y ~ s(t)", "y ~ s(t) + s(t, by=isB)",
     expect = "tested")
pair("C3", y ~ c + s(t, bs = "cr"), y ~ c + s(t, bs = "cr") + s(spk, bs = "re"), "y ~ c + s(t)", "y ~ c + s(t) + s(spk, bs=re)",
     expect = "tested")
pair("C4", y ~ c, y ~ c + s(t, bs = "cr"), "y ~ c", "y ~ c + s(t)", expect = "tested")
pair("C5", y ~ s(t, bs = "cr", k = 5), y ~ s(t, bs = "cr", k = 10), "y ~ s(t, k=5)", "y ~ s(t, k=10)", expect = "equal df")
pair("C6", y ~ s(t, bs = "cr") + s(spk, bs = "re"), y ~ c + grp + s(t, bs = "cr"), "y ~ s(t) + s(spk, bs=re)",
     "y ~ c + grp + s(t)", expect = "worse score")
pair("C7", bin ~ s(t, bs = "cr"), bin ~ c + s(t, bs = "cr") + s(t, by = c.ord, bs = "cr"), "bin ~ s(t)",
     "bin ~ c + s(t) + s(t, by=c)", family = binomial(), fam = "binomial", expect = "tested")
pair("C9", y ~ c + s(t, bs = "cr"), y ~ grp + s(t, bs = "cr") + s(spk, bs = "re"), "y ~ c + s(t)", "y ~ grp + s(t) + s(spk, bs=re)",
     expect = "not nested")

# C8: AR(1), the scores of ml_criterion (compareML's rule on them).
f8a <- y ~ s(time, bs = "cr"); f8b <- y ~ vowel + s(time, bs = "cr") + s(time, by = vowel.ord, bs = "cr")
s8a <- ml_setup(f8a, a, 0.6, a$start); s8b <- ml_setup(f8b, a, 0.6, a$start)
o8a <- ml_optimum(s8a, log(bam(f8a, data = a, rho = 0.6, AR.start = start, method = "ML", discrete = FALSE)$sp))
o8b <- ml_optimum(s8b, log(bam(f8b, data = a, rho = 0.6, AR.start = start, method = "ML", discrete = FALSE)$sp))
df8a <- length(o8a$lsp) + ncol(s8a$X) - ncol(s8a$Ur); df8b <- length(o8b$lsp) + ncol(s8b$X) - ncol(s8b$Ur)
b8a <- bam(f8a, data = a, rho = 0.6, AR.start = start, method = "ML", discrete = FALSE)
b8b <- bam(f8b, data = a, rho = 0.6, AR.start = start, method = "ML", discrete = FALSE)
r8 <- suppressWarnings(cml(b8a, b8b))
stopifnot(r8$df1 == df8a, r8$df2 == df8b)
out$compare$C8 <- list(m1 = list(formula = "y ~ s(time)", family = "gaussian", options = list(rho = 0.6, ar_start = "start")),
                       m2 = list(formula = "y ~ vowel + s(time) + s(time, by=vowel)", family = "gaussian",
                                 options = list(rho = 0.6, ar_start = "start")),
                       score1 = signif(o8a$score, 13), score2 = signif(o8b$score, 13), df1 = df8a, df2 = df8b,
                       chisq = signif(2 * (o8a$score - o8b$score), 10), df = df8b - df8a,
                       p = signif(pchisq(2 * (o8a$score - o8b$score), df8b - df8a, lower.tail = FALSE), 10),
                       compareML_tests = TRUE, expect = "tested",
                       bam = list(score1 = r8$score1, score2 = r8$score2,
                                  chisq = 2 * abs(r8$score1 - r8$score2)))
cat(sprintf("C8   df %g vs %g, scores %.6f vs %.6f: chisq %.4f (compareML on bam: %.4f)\n", df8a, df8b, o8a$score, o8b$score,
            2 * (o8a$score - o8b$score), 2 * abs(r8$score1 - r8$score2)))

out$meta <- list(engine = "mgcv::gam, bam; itsadug::compareML",
                 version = paste("mgcv", packageVersion("mgcv"), "itsadug", packageVersion("itsadug")),
                 R_version = R.version$version.string, data = "gam_fs_tp/traj.tsv, gam_test.csv, gam_ext.csv, gam_ar.csv",
                 generated = format(Sys.time(), "%Y-%m-%d %H:%M:%S %Z"))
write(toJSON(out, pretty = TRUE, auto_unbox = TRUE, digits = NA, null = "null"), "reference_gam_ml.json")
cat("Written: reference_gam_ml.json\n")
for (nm in names(out$models)) {
  mo <- out$models[[nm]]
  cat(sprintf("  %-4s score=%.8f EDF=%s log10(sp)=%s\n", nm, mo$fit$score, paste(mo$smooths$edf, collapse = " "),
              paste(mo$smooths$log10_sp, collapse = " ")))
}
