# test/data/integration_rule

Data of `test/statistics/bayesian/test_integration_rule.phon` (fix batch 21: the integration over the hyperparameters
of Bayesian mixed models; audit A5b-F1, F2, F4, F6). **Every file in this folder is simulated.**

The files are those of the audit A5b (`audit/repro/A5b/data_cases/<ID>.tsv` in the paper folder, written by its
`check_robust.R`, with the generators of `cases_gauss.R` and `check_rules_glmm.R`), except `n1.tsv`, written as the
audit's `check_nore_disp.R` draws case N1. The reference values in the test are the audit's exact posteriors
(`out/regression_targets.txt`, `out/check_rules_glmm.txt`, `out/check_nore_disp.txt`): for the Gaussian models, the
posterior given the hyperparameters in closed form, integrated over them on a fine lattice (d = 2: step 0.25 SD, out
to 25 log units below the mode) or by importance sampling with 60,000 points (d ≥ 4; d = 3: lattice of step 0.4 SD,
cross-checked by importance sampling); for the binary, Poisson and negative binomial models, quadrature over the
coefficients, each random effect and the hyperparameter.

| File | Audit case | Seed | What it is |
|---|---|---|---|
| `g1.tsv` | G1 | 5201 | 5 speakers (`g`) × 8; `x` within, `z` between speakers; Gaussian `y` |
| `g3.tsv` | G3 | 5203 | 10 × 6, no speaker variance; a two-level factor `grp` between speakers |
| `g8.tsv` | G8 | 5208 | 8 speakers crossed with 9 items (`item`) |
| `g10.tsv` | G10 | 5210 | 8 × 10, a random slope of the centred `xc`, true correlation 1 |
| `b0.tsv` | B0 | — | the main session's binary data `nb1.tsv` of batch 18 (9 speakers × 8; `v` binary) |
| `b3.tsv` | B3 | 5303 | binary, 20 × 4, speaker SD 2.5 (some speakers all 0 or all 1) |
| `p1.tsv` | P1 | 5306 | Poisson counts `v`, 8 × 6 |
| `sep.tsv` | SEP | 5704 | binary, 8 × 8, `v` = 1 exactly where `x` > 0.1 (complete separation by `x`) |
| `n1.tsv` | N1 | 5501 | negative binomial counts `y`, 30 rows, log 1 + 0.4x, θ = 2 (`x` centred) |
| `s2.tsv` | S2 | 5702, 5703 | Student-t `y`, 10 speakers × 6, true ν 2.2 (fix batch 26; reference: Stan, the audit's `check_disp_mixed_stan.R`) |

`n1.tsv` was written with R 4.5.0 by

    mk <- function(seed, n) { set.seed(seed); x <- rnorm(n); x <- round(x - mean(x), 4); x <- x - mean(x); data.frame(x = x) }
    d <- mk(5501, 30); set.seed(5501); d$y <- rnbinom(30, mu = exp(1 + 0.4 * d$x), size = 2)
    write.table(d[, c("y", "x")], "n1.tsv", sep = "\t", quote = FALSE, row.names = FALSE)
