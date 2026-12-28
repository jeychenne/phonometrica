# test/data/quadrature

Data of `test/statistics/frequentist/test_quadrature.phon`: mixed models whose likelihood is computed by adaptive
Gauss-Hermite quadrature (the `quadrature` option of `fit()`), and of the quadrature section of
`tools/test_model_comparison.cpp`.

**Every file in this folder is constructed or simulated.** None contains real speech data.

The files are written by `test/statistics/frequentist/gen_reference_quadrature.py`, which also computes the
references of the test (`reference_quadrature.json`). The lme4 values of the same files are in
`reference_quadrature_lme4.json` (`gen_reference_quadrature_lme4.R`).

| File | Content |
|---|---|
| `bin_clustered.tsv` | 40 speakers with 2 binary rows each, in two groups of 20 (`x` = −0.5 or 0.5); most speakers give the same response in both rows (13, 2, 5 and 6, 2, 12 speakers with 0, 1, 2 successes). The set of the external audit of 2026-12-28, on which the Laplace approximation gives 17.4 for the coefficient of `x` where integration gives 6.53 |
| `bin_rare.tsv` | the same layout with rare events (17, 2, 1 and 12, 3, 5 speakers) |
| `bin_four.tsv` | 40 speakers with 4 rows each (10, 2, 2, 1, 5 and 5, 1, 2, 2, 10 speakers with 0 to 4 successes) |
| `bin_regular.tsv` | 40 speakers with 4 rows each who differ little (5, 5, 4, 4, 2 and 2, 4, 4, 5, 5): the Laplace approximation is close |
| `bin_moderate.tsv` | 40 speakers with 2 rows each, moderate clustering (11, 6, 3 and 6, 6, 8): the Laplace approximation gives 1.40 for the SD of the speakers where integration gives 1.78 |
| `counts.tsv` | 120 speakers with 3 rows each: `x` between speakers, `w` within, `log_exposure`, a Poisson count `cnt` and a negative binomial count `nb` (θ = 1.5), speaker SD 1.3; simulated with numpy's `default_rng(11)` |

The binomial files are tables of counts written row by row, without random numbers.
