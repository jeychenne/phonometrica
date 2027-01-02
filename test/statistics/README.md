# Statistics validation suite

Validates Phonometrica's regression engine against gold-standard
references. The architecture is the same across families and engines:

```
R generates a JSON reference  →  phon test loads JSON  →  phon test fits
                                                          and compares
```

R is the source of truth (frequentist: `lm` + `glmmTMB`; Bayesian:
`brms`). JSON is the interchange format — it's a strict subset of the
phon scripting language, so `load_json(read_file(path))` parses it
directly.

## Subdirectories

- `lib/stat_assert.phon` — shared assertion harness used by every
  `test_<family>.phon`: helpers (`check`, `check_fit`, `start_section`,
  `end_section`, `report`) and counters that accumulate across imports.
  `lib/bayes_assert.phon` adds the accuracy rules of the Bayesian suite.

- `summarize_checks.py` — summary of the log of a run (see below).

- `frequentist/` — `lm` / `glmmTMB` references, six families
  (gaussian, binomial, poisson, negbin, beta, student) plus a
  real-data binomial test on `schwa_eychenne2019.csv`. See
  `frequentist/README.md`.

- `bayesian/` — references from `brms` (Stan), R-INLA (`bayesian/inla/`)
  and exact calculations, with the matching phon tests, in the same
  layout as `frequentist/`. See `bayesian/README.md`.

## Why a JSON reference instead of cross-language IPC?

Generating a JSON reference once, committing it, and comparing against
it from phon means:

- The phon test runs in a single process — no subprocess to R, no
  PATH/version drift.
- A fresh checkout can run the validation suite without R
  installed (R is needed only when the reference needs regenerating).
- Regression bisects are straightforward — the JSON is text and
  diffs cleanly.

The cost is that references must be regenerated whenever R, the
reference packages, or the `_helpers.R` formatter changes.

## Target and guard

Every numerical comparison has a target, the accuracy expected from the
engine, and a guard, the limit beyond which the run fails. They are equal
for most checks, and three outcomes are counted:

| Error | Outcome |
|---|---|
| within the target | passed |
| beyond the target, within the guard | known gap |
| beyond the guard | failed |

A run ends with the list of the known gaps and the tally:

```
 Results: N passed, G known gaps, F failed
```

The exit status depends on the failures alone, so that the suite still
detects regressions, but a known gap is never counted as a pass.

- **Recording a gap.** Give the check a guard of its own, for one summary of
  one model, with the measured error and the date in a comment. Never move
  the target. If the reference is at fault, or is itself uncertain, say so
  in the note of the check (`note`), which is shown in the list.
- **Closing a gap.** A check that has a guard wider than its target and meets
  the target is listed under "Closed gaps": remove its guard.
- **Seeds.** Some results are averages over sampled points, and another seed
  (`PHON_HYPER_SEED`) gives slightly different ones. A guard that covers this
  variation, and not a gap measured with the seed of the engine, is given with
  `spread = true`. Such a check is an ordinary pass within its target, and a
  known gap beyond it.
- **Tighter guards.** A guard can be tighter than the target, for instance
  where an exact reference is matched to 0.02 posterior SD. It fails earlier
  and cannot hide anything.

## Log of the checks

A run writes one line per check if the current directory has an empty file
named `checks.tsv` (a file with content is left as it is):

```
: > checks.tsv
phon_stats -I test/statistics/lib test/statistics/bayesian/run_all.phon
python3 test/statistics/summarize_checks.py checks.tsv
```

It works in the same way for one test file. The columns are `test`, `label`,
`kind`, `actual`, `expected`, `error`, `scale`, `target`, `guard` and
`outcome` (`pass`, `gap`, `closed` or `fail`); `scale` is the posterior SD of
the reference where the rule uses one, and 0 otherwise. The summary gives the
distribution of the errors relative to the targets, the errors in posterior
SDs, the checks close to their target, and the known gaps.

## Naming conventions used by both sides

- **Coefficient names** follow R's `model.matrix` defaults:
  `(Intercept)`, `vowelI`, `genderM`, `vowelI:genderM`, …
- **Random-effect SD names** follow the format
  `sd(<term>|<group>)` plus a final `sd(residual)` for Gaussian
  mixed models — matching what Phonometrica's
  `model_get_field("ranef_names")` produces in
  `phon/application/data_table.cpp`. See `frequentist/_helpers.R`
  for the matching R-side formatter.

## Running

See `frequentist/README.md` for the full workflow. The short version:

```
cd frequentist
Rscript gen_reference_all.R                      # once, after R/glmmTMB updates
phonometrica run_all.phon                        # any time after that
```
