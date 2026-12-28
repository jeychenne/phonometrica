# test/data/gam_ar_gaps

Data of `test/statistics/frequentist/test_gam_ar_gaps.phon`: AR(1) series whose time column has gaps or repeated
values (external audit of 2026-12-28).

**Every file in this folder is simulated.** None contains real speech data.

The files are written by `test/statistics/frequentist/gen_data_gam_ar_gaps.py` from `../gam_b15/ar_sorted.tsv`
(40 trajectories of 12 points, `token` t01..t40, `pt` 1..12, `time` = (pt − 1)/11; see the README of that folder),
without random numbers.

| File | Content |
|---|---|
| `full.tsv` | every row, with two more columns: `pt_uneven`, the point number moved by −0.1 to 0.1 (steps of 0.85 and 1.1), and `pair`, which groups the tokens two by two, so that a pair has two rows at each point |
| `gaps.tsv` | the tokens of condition b without their points 5 to 8: 20 of the 40 series go from point 4 to point 9 |
| `one_gap.tsv` | token t07 without its point 6: one series with a step of 2 |
