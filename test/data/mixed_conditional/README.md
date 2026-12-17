# test/data/mixed_conditional

Data of `test/statistics/bayesian/test_mixed_conditional.phon` (fix batch 20: the posterior of the fixed effects
given the hyperparameters in Bayesian mixed models; audit A5b-F3, F5, F10).

**Every file in this folder is simulated.** The first six are the audit's own cases (`audit/repro/A5b/data_cases/` of
the methods paper, written by `check_robust.R` and `check_rules_glmm.R` there, seeds below); the Stan references of
`nb1`, `be1`, `s1` and `s2` are those of the audit's `check_disp_mixed_stan.R` (`out/check_disp_mixed_stan.txt`),
copied into the test with their Monte Carlo error.

| File | Seed | What it is |
|---|---|---|
| `nb1.tsv` | 5705 | 8 speakers (`g`) × 6; `x` standard normal; negative binomial counts `v`, log 1 + 0.3x + speaker N(0, 0.6²), θ = 2 |
| `be1.tsv` | 5706 | the same design; beta `v`, logit 0.3 + 0.5x + the same speaker effects, φ = 8, clipped to [0.001, 0.999] |
| `s1.tsv` | 5702 | 10 × 6; `y` = 5 + 0.5x + speaker N(0, 1) + N(0, 1) |
| `s2.tsv` | 5703 | the same `x` and speakers; `y` = 5 + 0.5x + speaker N(0, 1) + 0.5 t(2.2) |
| `p1.tsv` | 5306 | 8 × 6 Poisson counts `v`, log −0.3 + 0.4x + speaker N(0, 0.8²) |
| `b3.tsv` | 5303 | 20 × 4 Bernoulli `v`, logit 0.5 + 0.7x + speaker N(0, 2.5²) |
| `slope_400.tsv` | 2001 | 400 × 5; `y` = 1 + 0.5x + speaker N(0, 0.8²) + speaker N(0, 0.4²) · x + N(0, 0.7²) (written by the R code below) |
| `x0.tsv` | | one row, x = 0 (`predict` at the intercept) |

`slope_400.tsv`, with R 4.5.0:

    set.seed(2001); G <- 400; g <- rep(1:G, each = 5); x <- round(rnorm(5 * G), 3)
    u0 <- rnorm(G, 0, 0.8); u1 <- rnorm(G, 0, 0.4)
    d <- data.frame(y = round(1 + 0.5 * x + u0[g] + u1[g] * x + rnorm(5 * G, 0, 0.7), 4), x, g = sprintf("s%03d", g))
    write.table(d, "slope_400.tsv", sep = "\t", quote = FALSE, row.names = FALSE)
