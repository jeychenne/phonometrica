# =====================================================================
# gen_data_slopes.R -- simulated data of the Stan exports with random
# slopes (test_export_r.phon, cases bayes_rs_*).
#
# Writes into test/data/export_stan/:
#   slopes.tsv  24 speakers x 10 items. year (of birth, 1940-2000) and dur
#               (a duration in ms) are far from zero, so that the matrix T of
#               the default priors of a random term matters; decade and durz
#               are the same predictors near zero, for the priors set by the
#               user, which are on the columns as they are written. c has two
#               levels, f three. One response per family. "durée (ms)" and
#               "voix (type)", with accents, are copies of dur and c under
#               names that R cannot read without backticks.
#   few.tsv     6 speakers x 10 tokens, for the mutations of T (year) and of
#               the LKJ prior (decade: at year 0, the correlation is close to
#               -1 whatever the prior).
#
# Run from this folder:  LC_ALL=C.UTF-8 Rscript --vanilla gen_data_slopes.R
# =====================================================================

out <- file.path("..", "..", "data", "export_stan")
dir.create(out, showWarnings = FALSE, recursive = TRUE)
w <- function(d, f) write.table(d, file.path(out, f), sep = "\t", quote = FALSE, row.names = FALSE,
                                fileEncoding = "UTF-8")

# Correlated effects of G groups: SDs s, correlation matrix R.
effects <- function(G, s, R) matrix(rnorm(G * length(s)), G) %*% chol(diag(s) %*% R %*% diag(s))

set.seed(20261221)
G <- 24; I <- 10; n <- G * I
gi <- rep(seq_len(G), each = I)
ii <- rep(seq_len(I), times = G)
year <- round(runif(n, 1940, 2000), 1)
dur <- round(runif(n, 60, 180), 1)
decade <- round((year - 1970) / 10, 3)
durz <- round((dur - 120) / 35, 3)
c2 <- sample(c("hi", "lo"), n, replace = TRUE)
f <- sample(c("a", "b", "c"), n, replace = TRUE)
lo <- as.numeric(c2 == "lo"); fb <- as.numeric(f == "b"); fc <- as.numeric(f == "c")

# The effects of a speaker: intercept (at decade = durz = 0), decade, durz, lo, b, c.
R <- diag(6)
R[1, 2] <- R[2, 1] <- 0.5; R[1, 3] <- R[3, 1] <- -0.3; R[1, 4] <- R[4, 1] <- -0.4; R[5, 6] <- R[6, 5] <- 0.4
z <- effects(G, c(1, 0.6, 0.6, 0.8, 0.7, 0.9), R)
item <- rnorm(I, 0, 0.6)
u <- z[gi, 1] + z[gi, 2] * decade + z[gi, 3] * durz + z[gi, 4] * lo + z[gi, 5] * fb + z[gi, 6] * fc
eta <- 0.5 * decade + 0.3 * durz + 0.5 * lo + 0.4 * fb - 0.3 * fc
y <- round(500 + 40 * (eta + u + item[ii]) + rnorm(n, 0, 30), 2)
yt <- round(500 + 40 * (eta + u) + 25 * rt(n, 4), 2)
us <- z[gi, 1] + z[gi, 2] * decade   # the other families: intercept and slope of year only
v <- rbinom(n, 1, plogis(0.2 + 0.5 * decade + 1.2 * us))
cnt <- rpois(n, exp(1.2 + 0.15 * decade + 0.4 * us))
nb <- rnbinom(n, mu = exp(1.6 + 0.15 * decade + 0.4 * us), size = 4)
mu <- plogis(0.3 + 0.3 * decade + 0.6 * us)
b <- round(pmin(pmax(rbeta(n, mu * 15, (1 - mu) * 15), 0.001), 0.999), 5)
d <- data.frame(g = sprintf("s%02d", gi), item = sprintf("w%02d", ii), year, decade, dur, durz, c = c2, f,
                y, yt, v, cnt, nb, b, a1 = dur, a2 = ifelse(c2 == "lo", "bas", "élevé"), check.names = FALSE)
names(d)[names(d) == "a1"] <- "durée (ms)"
names(d)[names(d) == "a2"] <- "voix (type)"
w(d, "slopes.tsv")

set.seed(11)
G <- 6; m <- 10; n <- G * m
gi <- rep(seq_len(G), each = m)
year <- round(runif(n, 1940, 2000), 1)
z <- effects(G, c(40, 25), matrix(c(1, 0.9, 0.9, 1), 2))
y <- round(500 + 15 * (year - 1970) / 10 + z[gi, 1] + z[gi, 2] * (year - 1970) / 10 + rnorm(n, 0, 30), 2)
w(data.frame(g = sprintf("s%02d", gi), year, decade = round((year - 1970) / 10, 3), y), "few.tsv")
