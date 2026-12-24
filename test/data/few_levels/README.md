# test/data/few_levels

Data of `test/statistics/bayesian/test_few_levels.phon` (Bayesian Gaussian mixed models with a random slope on a factor of
five levels). The reference, `test/statistics/bayesian/reference_few_levels.json`, is an exact computation (importance sampling
over the hyperparameters, everything else in closed form) written by the script below.

**The file in this folder is simulated.**

| File | Seed | Contents |
|---|---|---|
| `few_levels.tsv` | 20261223 | 480 rows: 12 subjects (`subj`) × 5 vowels (`vowel`) × 8 repetitions; `gender` = −0.5 or 0.5, between subjects; `flipped` = −`gender`; `sv` = subject × vowel; `distance` = Gaussian response |

Regenerate the file and the reference from any folder with

    python3 gen_reference_few_levels.py

(Python 3, numpy and scipy; about 30 seconds).
