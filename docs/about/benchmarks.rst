.. _benchmarks:

Benchmarks
==========

This page compares the results of Phonometrica with those of the programs that phoneticians commonly use: Praat for acoustic
measurements, and R for statistics. Its goal is to help you decide how far you can rely on Phonometrica in your own work.

.. list-table::
   :header-rows: 1
   :widths: 27 25 48

   * - Results
     - Reference
     - Agreement
   * - Formants (F1 to F3)
     - Praat
     - Typical difference of 1 to 7 Hz; at least 94% of the vowels within 5%
   * - Pitch
     - Praat
     - Typical difference of 0.1 Hz; different voicing decision in 3 to 4% of the vowels
   * - Intensity
     - Praat
     - Typical difference of 0.1 dB
   * - Jitter, shimmer, HNR
     - Praat
     - Within 1% for at least 98% of the vowels
   * - Fast Track formants
     - Plugin for Praat, hand measurements
     - Same accuracy as the plugin
   * - Mixed models and GAMs
     - ``lme4``, ``mgcv``
     - Practically identical coefficients; same conclusions
   * - Bayesian mixed models
     - ``brms`` (Stan)
     - Practically identical coefficients; slightly larger differences for random effects

The *typical difference* is the median of the absolute differences: half of the vowels are closer than this value.

.. _benchmarks-acoustics:

Acoustic measurements
---------------------

We measured about 350,000 vowels in Phonometrica and in Praat, with the same settings. They come from two corpora of spontaneous speech, the
Buckeye Corpus of American English and the Seoul Corpus of Korean, with 40 speakers each. Formants were measured at the midpoint of the
vowel, pitch near its beginning, and intensity over the whole vowel.

Two correct analyses of the same vowel are never perfectly identical, because the result depends on the exact position of the analysis windows. In order to
estimate the size of this effect, we also compared Praat with itself, after removing the first 5 ms of each recording. The
speech is the same, but the windows are placed differently. The last column of the following tables shows the result.

.. list-table::
   :header-rows: 1
   :widths: 19 27 27 27

   * - Measurement
     - Typical difference with Praat
     - Vowels within 5% of Praat
     - Praat and itself, within 5%
   * - F1
     - 1.1–1.4 Hz
     - 94.5–97.7%
     - 96.5–98.8%
   * - F2
     - 2.6–4.0 Hz
     - 94.5–97.7%
     - 96.4–98.7%
   * - F3
     - 4.2–6.8 Hz
     - 94.5–97.3%
     - 97.3–98.9%
   * - Pitch
     - 0.11–0.13 Hz
     - 99.1–99.3%
     - 99.1–99.3%

Each cell gives the values of the two corpora. For pitch, the table only includes the vowels that both programs consider voiced.

The remaining differences in formants are mostly due to the reading of the values: Phonometrica analyzes a window centered on the point that you
measure, whereas Praat interpolates between the two nearest windows. If both programs analyze the same windows, the typical difference is
less than 1 Hz, and about 99% of the values are within 5%. Formant *bandwidths* are more sensitive to this effect: only 57 to
74% of them are within 5% of Praat's, against 82 to 92% for Praat and itself.

The two programs disagree on whether the vowel is voiced at the point of measurement in 3 to 4% of cases, which is slightly less than between Praat
and itself (4 to 5%).

Voice quality
~~~~~~~~~~~~~

The :ref:`voice report <voice-report>` was calculated for the 250,000 vowels that last at least 50 ms:

.. list-table::
   :header-rows: 1
   :widths: 30 35 35

   * - Measure
     - Vowels within 1% of Praat
     - Praat and itself, within 1%
   * - Jitter (local)
     - 98.5–98.8%
     - 69–74%
   * - Shimmer (local)
     - 98.4–98.6%
     - 62–63%
   * - HNR
     - 99.0%
     - 38–42%

Phonometrica places its windows as Praat does in this case, which explains why the agreement is so high. The last column calls for some
caution, whichever program you use: in short vowels, a shift of a few milliseconds is enough to change these measures.

Fast Track
~~~~~~~~~~

The :ref:`automatic selection of the maximum frequency <automatic-formants>` was compared with the original Fast Track plugin for Praat (Barreda, 2021) on the
1,668 vowels of Hillenbrand et al. (1995), whose formants were measured by hand. The table shows the mean error of each program:

.. list-table::
   :header-rows: 1
   :widths: 40 20 20 20

   * - Program
     - F1
     - F2
     - F3
   * - Phonometrica
     - 17.9 Hz
     - 39.0 Hz
     - 50.6 Hz
   * - Fast Track plugin
     - 17.8 Hz
     - 38.9 Hz
     - 50.1 Hz

The two programs were also compared on 4,000 vowels of each of the two corpora. The typical difference is between 0.4 and 2.1 Hz, depending on the
formant and the corpus.

.. _benchmarks-statistics:

Statistical models
------------------

The statistical engine is validated by a large test suite of more than 100 scripts, most of which compare its results with those of R packages,
Stan or exact calculations. The suite covers all the model families, mixed models and GAMs, both frequentist and Bayesian, and is run
automatically when the engine is modified (see :ref:`stat-validation`).

In addition, we replicated the analyses of four published studies in phonetics, whose data are available online, in order to illustrate this
agreement with real analyses. Each model was fitted to the same data in Phonometrica and in R:

.. list-table::
   :header-rows: 1
   :widths: 25 40 35

   * - Study
     - Topic
     - Models
   * - Nance et al. (2023)
     - Rhoticity in the North-West of England
     - Linear and logistic mixed models, GAMs
   * - Wieling (2018)
     - Tongue position in *tent* and *tenth*
     - GAMs
   * - Vasishth et al. (2018)
     - Voice onset time in Mandarin and English
     - Bayesian linear mixed models
   * - Chui et al. (2025)
     - Discrimination of Mandarin tones
     - Bayesian logistic mixed models

The following table presents some of the main effects, with their standard error in parentheses or their 95% credible interval in brackets:

.. list-table::
   :header-rows: 1
   :widths: 40 30 30

   * - Effect
     - R
     - Phonometrica
   * - Year of birth on rhoticity (Nance et al., log-odds)
     - −0.136 (0.052)
     - −0.136 (0.053)
   * - Rhoticity on F3 − F2 in *north* words (Nance et al., Hz)
     - −245.5 (52.4)
     - −245.5 (52.4)
   * - *Tenth* compared with *tent* (Wieling)
     - 0.614 (0.113)
     - 0.617 (0.113)
   * - Gender on Mandarin VOT (Vasishth et al., ms)
     - 13.5 [3.7, 23.5]
     - 13.5 [3.5, 23.5]
   * - Gender on English VOT (Vasishth et al., ms)
     - 6.6 [−5.7, 18.8]
     - 6.7 [−5.6, 19.0]
   * - Session on discrimination (Chui et al., log-odds)
     - 0.21 [0.09, 0.32]
     - 0.21 [0.09, 0.32]

Taken together, the results are as follows:

- **Conclusions.** The two programs agree on the significance of all the effects that we compared (79 coefficients, 14 smooths and 14 model
  comparisons), i.e. on whether *p* is below .05 or the credible interval excludes zero.
- **Frequentist models.** The coefficients differ by at most 0.03 standard errors.
- **Bayesian models.** The coefficients differ by at most 0.04 posterior standard deviations. The differences are larger for the standard
  deviations and the correlations of the random effects: up to 0.1 for the estimates, and up to 0.25 for the limits of their credible intervals.
- **Bayes factors.** Five out of six fall in the same category of evidence. The sixth is close to the limit of 1/10 (0.08 in Phonometrica, 0.11
  in R), and also varies from one run to the next in R.

Stan itself is not exact, since it draws random samples. For the models of Vasishth et al., we therefore also calculated a more precise
reference, which relies neither on Stan nor on Phonometrica. The estimates of Phonometrica are within 0.02 posterior standard deviations of this
reference, and those of Stan within 0.03.

.. _benchmarks-interpretation:

Interpretation
--------------

These results suggest that you can expect very similar values to those of Praat, and the same conclusions as in R, for the types of analyses
presented on this page. The following points should nevertheless be kept in mind:

- **Agreement is not accuracy.** Praat and Phonometrica may make the same error, for example if the maximum frequency of the formants is not appropriate for a
  speaker. Always check your measurements, in particular extreme values.
- **Use the same settings.** Pitch was measured with the **Praat** method, which corresponds to *raw autocorrelation* in Praat. Praat 6.4
  and later versions use *filtered autocorrelation* by default, which gives different results.
- **Bandwidths** differ more than the other measurements. If you analyze them, measure all your data with the same program.
- **Other models.** The four studies do not include all the models that Phonometrica offers, such as robust (Student *t*) regression. The
  others are covered by the test suite: :ref:`stat-validation` presents the results, and :ref:`bayesian-range` indicates the Bayesian models that should be
  confirmed with another program.
- **Check your own models.** If a result is important, :ref:`export the analysis to R <stat-exporting-an-analysis-to-r>`: the script fits the same models in R and
  displays the two sets of results side by side.

.. _benchmarks-versions:

Versions and references
-----------------------

The comparisons were made in December 2026 with Phonometrica 1.1, Praat 6.4.49 and R 4.5.2 (``lme4`` 1.1-38, ``mgcv`` 1.9-4, ``brms`` 2.23.0 and
``rstan`` 2.32.7).

- Barreda, S. (2021). Fast Track: fast (nearly) automatic formant-tracking using Praat. *Linguistics Vanguard*, 7(1).
- Chui, Y.-T., Lai, S. & Qin, Q.Z. (2025). Aging and distributional tone learning: the role of pitch memory in older adults' discrimination of
  Mandarin lexical tones. *Language and Cognition*, 17, e80.
- Hillenbrand, J., Getty, L.A., Clark, M.J. & Wheeler, K. (1995). Acoustic characteristics of American English vowels. *Journal of the
  Acoustical Society of America*, 97(5), 3099–3111.
- Nance, C., Dewhurst, M., Fairclough, L., Forster, P., Kirkham, S., Nagamine, T., Turton, D. & Wang, D. (2023). Acoustic and articulatory
  characteristics of rhoticity in the North-West of England. *Proceedings of the 20th International Congress of Phonetic Sciences*.
- Pitt, M.A., Dilley, L., Johnson, K., Kiesling, S., Raymond, W., Hume, E. & Fosler-Lussier, E. (2007). *Buckeye Corpus of Conversational
  Speech* (2nd release). Columbus, OH: Department of Psychology, Ohio State University.
- Vasishth, S., Nicenboim, B., Beckman, M.E., Li, F. & Kong, E.J. (2018). Bayesian data analysis in the phonetic sciences: A tutorial
  introduction. *Journal of Phonetics*, 71, 147–161.
- Wieling, M. (2018). Analyzing dynamic phonetic data using generalized additive mixed modeling: A tutorial focusing on articulatory
  differences between L1 and L2 speakers of English. *Journal of Phonetics*, 70, 86–116.
- Yun, W., Yoon, K., Park, S., Lee, J., Cho, S., Kang, D., Byun, K., Hahn, H. & Kim, J. (2015). The Korean Corpus of Spontaneous Speech.
  *Phonetics and Speech Sciences*, 7(2), 103–109.
