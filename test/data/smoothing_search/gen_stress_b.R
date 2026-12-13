# Second stress set for the smoothing-parameter search: other seeds and shapes.
S <- commandArgs(TRUE)[1]; set.seed(777)
ns <- c(30, 45, 60, 80, 100, 130, 160, 200, 250, 320, 400, 500, 650, 800, 1000, 1200)
for (d in seq_along(ns)) { n <- ns[d]
  x <- runif(n); z <- runif(n)
  g <- sample(c("a", "b", "c"), n, TRUE, prob = c(.8, .15, .05))          # a nearly empty level
  nsp <- c(3, 4, 5)[d %% 3 + 1]; spk <- sprintf("q%d", sample(nsp, n, TRUE))   # few levels
  kind <- (d - 1) %% 8
  f <- switch(kind + 1, 0*x, -1.5*x, cos(6*x), 2*exp(-((x - .3)/.08)^2), 1.5*(x > .7), 4*(x - .5)^2, x*z*3, sin(10*x*z))
  re <- rnorm(nsp, 0, c(0, .3, .8, 1.5)[d %% 4 + 1])[as.integer(sub("q", "", spk))]
  eta <- f + re + (g == "b") * x * (d %% 2) - .3 * (g == "c")
  sdv <- c(.1, .5, 1.5)[d %% 3 + 1]
  mu <- exp(.2 + .5*eta)
  D <- data.frame(x = round(x, 5), z = round(z, 5), g, spk,
                  y = round(eta + rnorm(n, 0, sdv), 5), cnt = rpois(n, mu), nb = rnbinom(n, size = 2, mu = mu),
                  bin = rbinom(n, 1, plogis(2*eta)), prop = round(pmin(pmax(rbeta(n, plogis(eta)*15, (1 - plogis(eta))*15), 1e-4), 1 - 1e-4), 6),
                  yt = round(eta + .3*rt(n, 3), 5))
  write.table(D, file.path(S, sprintf("sx%02d.tsv", d)), sep = "\t", quote = FALSE, row.names = FALSE) }
