# =====================================================================
# gen_reference_model_comparison.R — data and references of
# frequentist/test_model_comparison.phon, bayesian/test_comparison.phon
# and tools/test_model_comparison.cpp (audit A6: which models compare()
# tests, refuses or only lists).
#
# Usage (from this folder):
#   LC_ALL=C Rscript --vanilla gen_reference_model_comparison.R
#
# Writes ../../data/model_comparison/nesting.tsv (240 observations of 24
# speakers), nesting_complete.tsv (the rows of nesting.tsv where z1 is
# known), speakers.tsv (a between-speaker predictor) and
# reference_model_comparison.json: the log-likelihoods, degrees of freedom
# and likelihood ratio tests of lm, glm and lmer (lme4).
#
# Columns of nesting.tsv: y, cnt, b (0 in the first 120 rows): responses;
# x, z, w: covariates; a: a factor with three levels; g: the speaker; grp: a
# factor between speakers; ldur: an offset; z1, w1: z and w with 20 missing
# values each, in different rows; far: 100000 + z (a covariate far from
# its origin); z_tiny: z * 1e-7; t: the order of the rows within each
# speaker, shuffled.
# =====================================================================
suppressPackageStartupMessages({library(lme4); library(jsonlite)})
dir <- "../../data/model_comparison"
dir.create(dir, showWarnings = FALSE, recursive = TRUE)

set.seed(60030)
n <- 240
g <- rep(sprintf("s%02d", 1:24), each = 10)
G <- as.integer(factor(g))
a <- sample(c("a", "i", "u"), n, TRUE)
grp <- c("f", "m")[1 + (G > 12)]
x <- round(runif(n), 4)
z <- round(rnorm(n), 4)
w <- round(rnorm(n), 4)
u <- rnorm(24, 0, .4)
y <- round(1 + .4 * (a == "i") + sin(6 * x) + u[G] + rnorm(n, 0, .6), 4)
cnt <- rpois(n, exp(.8 + .3 * z + .3 * u[G]))
ldur <- round(rnorm(n, 0, .5), 4)
z1 <- z; z1[1:20] <- NA
w1 <- w; w1[101:120] <- NA
b <- c(rep(0L, 120), rbinom(120, 1, .5))
d <- data.frame(y, x, z, w, a, g, grp, cnt, ldur, z1, w1, b, far = 1e5 + z,
                z_tiny = sprintf("%.11f", z * 1e-7), t = unlist(lapply(1:24, function(i) sample(10))))
wr <- function(d, f) write.table(d, file.path(dir, f), sep = "\t", quote = FALSE, row.names = FALSE, na = "")
wr(d, "nesting.tsv")
wr(d[!is.na(d$z1), ], "nesting_complete.tsv")

# 24 speakers, 10 observations each: gender varies between speakers only.
set.seed(60080)
gender <- c("f", "m")[1 + (G > 12)]
xs <- round(rnorm(n), 3)
ys <- round(1 + 1.2 * (G > 12) + .3 * xs + rnorm(24, 0, .6)[G] + rnorm(n, 0, .5), 4)
wr(data.frame(y = ys, x = xs, gender, speaker = g), "speakers.tsv")

d$a <- factor(d$a); d$g <- factor(d$g); d$far <- as.numeric(d$far); d$z_tiny <- as.numeric(d$z_tiny)
one <- function(m) { l <- logLik(m); list(loglik = as.numeric(l), npar = attr(l, "df"), aic = AIC(m), bic = BIC(m)) }
pair <- function(m1, m2) {
  a <- one(m1); b <- one(m2)
  chisq <- 2 * (b$loglik - a$loglik); df <- b$npar - a$npar
  list(a = a, b = b, chisq = chisq, df = df, p = pchisq(chisq, df, lower.tail = FALSE))
}
ml <- function(f) lmer(f, d, REML = FALSE)
ref <- list(
  # y ~ z + (1 | g) and y ~ z + (1 + z | g), by REML as in the script (same fixed effects).
  same_model    = pair(lm(y ~ a, d), lm(y ~ 0 + a, d)),
  no_intercept  = pair(lm(y ~ a, d), lm(y ~ 0 + a + z, d)),
  nested_slopes = pair(lm(y ~ z, d), lm(y ~ a + a:z, d)),
  cell_means    = pair(lm(y ~ 1, d), lm(y ~ 0 + a, d)),
  random_slope  = suppressMessages(pair(lmer(y ~ z + (1 | g), d), lmer(y ~ z + (1 + z | g), d))),
  random_intercept = pair(lm(y ~ z, d), ml(y ~ z + (1 | g))),
  offset_same   = pair(glm(cnt ~ z + offset(ldur), poisson, d), glm(cnt ~ z + w + offset(ldur), poisson, d)),
  far           = pair(lm(y ~ far, d), lm(y ~ far + w, d)),
  units         = pair(lm(y ~ z, d), lm(y ~ z_tiny + w, d)),
  complete      = pair(lm(y ~ z1, d), lm(y ~ z1 + x, d))
)
write_json(list(models = ref, versions = list(R = as.character(getRversion()), lme4 = as.character(packageVersion("lme4")))),
           "reference_model_comparison.json", digits = NA, auto_unbox = TRUE, pretty = TRUE)
