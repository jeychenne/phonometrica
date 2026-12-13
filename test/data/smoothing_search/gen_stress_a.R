# Stress set A for the smoothing-parameter search (written for the check of fix batch 13b, stage 2): 14 small
# simulated data sets (40 to 1,000 rows): pure noise, a line, a step, a spike, sin; three groups g, 8 speakers.
S <- commandArgs(TRUE)[1]; set.seed(4242)
for (d in 1:14) { n <- c(40, 60, 90, 150, 300, 600, 80, 120, 200, 400, 50, 250, 1000, 70)[d]
  x <- runif(n); z <- runif(n); g <- sample(c("a","b","c"), n, TRUE); spk <- sprintf("p%d", sample(8, n, TRUE))
  kind <- (d - 1) %% 7
  f <- switch(kind + 1, 0*x, 2*x, sin(8*x), sin(8*x)*z, exp(-((x - .5)/.05)^2), 3*(x > .5), sin(3*x) + cos(5*z))
  re <- rnorm(8, 0, c(0, .5, 1)[d %% 3 + 1])[as.integer(sub("p", "", spk))]
  eta <- f + re + (g == "b")*.5*x*(d %% 2)
  D <- data.frame(x = round(x, 5), z = round(z, 5), g, spk, y = round(eta + rnorm(n, 0, c(.2, 1)[d %% 2 + 1]), 5), cnt = rpois(n, exp(.3 + .6*eta)), bin = rbinom(n, 1, plogis(1.5*eta - .5)))
  write.table(D, file.path(S, sprintf("st%02d.tsv", d)), sep = "\t", quote = FALSE, row.names = FALSE) }
