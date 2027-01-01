# =====================================================================
# statistics/bayesian/gen_data_prior_defaults.R
# =====================================================================
# Writes the simulated data of test_prior_defaults.phon (fix batch 16:
# the default priors of Bayesian fits, audit A5a-F1, F2, F9, F10, F11)
# into test/data/prior_defaults/. The test needs no reference values:
# it compares fits of the same data in several parameterisations.
#
# Run from this folder:  LC_ALL=C Rscript --vanilla gen_data_prior_defaults.R
# =====================================================================

out <- file.path("..", "..", "data", "prior_defaults")
dir.create(out, showWarnings = FALSE, recursive = TRUE)
w <- function(d, f) write.table(d, file.path(out, f), sep = "\t", quote = FALSE, row.names = FALSE)

# 12 speakers x 10 tokens. x is a year of birth (1940-2000), far from 0:
# xc = x - 1970 (shifted), xk = 1000 x (another unit); z in [0, 1], zc = z - 0.5,
# zk = 1000 z. f has three levels.
set.seed(16101)
G <- 12; n <- 120
g <- rep(sprintf("s%02d", 1:G), each = 10)
gi <- rep(1:G, each = 10)
x <- round(runif(n, 1940, 2000), 2)
f <- sample(c("a", "b", "c"), n, replace = TRUE)
z <- round(runif(n), 4)
u0 <- rnorm(G, 0, 30); u1 <- rnorm(G, 0, 0.5)
t <- x - 1970
y <- round(500 + 1.2 * t + 30 * (f == "b") - 20 * (f == "c") + 0.8 * t * (f == "b") + u0[gi] + u1[gi] * t +
           60 * sin(2 * pi * z) + rnorm(n, 0, 35), 2)
v <- rbinom(n, 1, plogis(-0.3 + 0.04 * t + 0.5 * (f == "b") + rnorm(G, 0, 0.5)[gi]))
cnt <- rpois(n, exp(1 + 0.015 * t + 0.3 * (f == "b")))
d <- data.frame(y, ykhz = y / 1000, v, cnt, x, xc = round(t, 2), xk = round(1000 * x, 2), xck = round(1000 * t, 2), f, z, zc = z - 0.5,
                zk = 1000 * z, g)
# x0: x centred at its mean (to rounding), for the random-term priors (batch 16b).
d$x0 <- d$x - mean(d$x)
w(d, "main.tsv")

# The points at which predictions are compared, in the three units.
xn <- c(1940, 1970, 1985.5, 2000)
nd <- expand.grid(x = xn, f = c("a", "b", "c"), stringsAsFactors = FALSE)
nd$xc <- nd$x - 1970
nd$xk <- 1000 * nd$x
nd$xck <- 1000 * nd$xc
nd$z <- 0.3
nd$zc <- nd$z - 0.5
nd$zk <- 1000 * nd$z
nd$x0 <- nd$x - mean(d$x)
w(nd, "newdata.tsv")

# Contours of 12 speakers, 8 tokens each, 9 points in normalized time: a cubic curve (y3), a parabola (y2), and a voicing decision (v3).
# The powers of time are those of t (0 to 1), of c = t - 0.5, and of ms = 40 + 160 t. a and b are correlated (r = 0.995) and not powers.
set.seed(20270101)
d <- expand.grid(t = seq(0, 1, length.out = 9), token = 1:8, s = 1:12)
n <- nrow(d)
t <- d$t
ms <- 40 + 160 * t
u <- rnorm(12, 0, 90)[d$s]
a <- rnorm(n, 120, 20)
w(data.frame(y3 = round(1500 + 1900 * t - 5200 * t^2 + 3600 * t^3 + u + rnorm(n, 0, 70), 1), y2 = round(1500 + 700 * t - 700 * t^2 + u + rnorm(n, 0, 70), 1),
             v3 = rbinom(n, 1, plogis(-3 + 22 * t - 50 * t^2 + 31 * t^3)), t, t2 = t^2, t3 = t^3, c = t - 0.5, c2 = (t - 0.5)^2, c3 = (t - 0.5)^3,
             ms, ms2 = ms^2, ms3 = ms^3, a = round(a, 2), b = round(a + rnorm(n, 0, 2), 2), g = sprintf("s%02d", d$s)), "polynomial.tsv")
