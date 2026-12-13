# Stress data for the smoothing-parameter search

Small, noisy simulated data sets on which a Newton search of the smoothing parameters, started from a common λ, ends in
a worse local minimum than the derivative-free search of earlier versions (or on a plateau at the upper bound). They are
read by `tools/test_smoothing_search.cpp` (ctest `smoothing_search`), which checks that the search ends at a criterion
no higher than the old search's on them.

- `st07.tsv`, `st09.tsv`, `st11.tsv`: from `gen_stress_a.R` (seed 4242; 80, 200 and 50 rows; 8 speakers).
- `sx03.tsv`, `sx13.tsv`: from `gen_stress_b.R` (seed 777; 60 and 650 rows; a nearly empty level of `g`, 4 and 5 speakers).

Regenerate with `Rscript --vanilla gen_stress_a.R <folder>` (writes st01..st14.tsv) and
`Rscript --vanilla gen_stress_b.R <folder>` (writes sx01..sx16.tsv), R 4.5.0.
