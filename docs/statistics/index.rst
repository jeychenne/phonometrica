.. title:: Statistical analysis for phonetics
.. meta::
   :description: Fit, compare and interpret regression models, mixed models and GAMs in Phonometrica, directly from the measurements of a speech corpus.

.. _analysis-view:

Statistical analysis
====================

Phonometrica provides a dedicated environment for fitting, comparing and interpreting statistical models. To create an
analysis, open a concordance or a dataset and click **Analyze**. The analysis can be saved in a ``.phon-analysis`` file,
which contains the models and can be reopened from the project.

.. screenshot:: analysis
   :alt: The formula at the top, the columns and the models on the left, the summary of a model on the right

   A mixed model of vowel height. It is described in the :ref:`example <stat-worked-example-formant-analysis-with-a-mixed-model>` below.

.. _stat-toolbar:

The view has four parts: a toolbar, which applies to the whole analysis; the model builder, where models are specified; a
panel on the left, which lists the columns of the data and the models; and a series of tabs on the right, which display the
results of the selected model.

.. list-table::
   :header-rows: 1
   :widths: 22 78

   * - Tab
     - Content
   * - :ref:`Summary <stat-model-summary>`
     - Coefficients, random effects and goodness of fit of the selected model
   * - :ref:`Comparison <stat-model-comparison>`
     - Information criteria and tests for several models
   * - :ref:`Post-hoc <stat-post-hoc-tests>`
     - Marginal means, slopes and pairwise contrasts
   * - :ref:`Diagnostics <stat-diagnostics>`
     - Residual plots and tests of the assumptions of the model
   * - :ref:`Effects <stat-effects-plots>`
     - Predicted effect of each variable
   * - :ref:`Explore <stat-exploratory-plots>`
     - Plots of the data, with or without a model

.. _stat-worked-example-formant-analysis-with-a-mixed-model:

Example: a mixed model of vowel height
--------------------------------------

The model shown at the top of this page describes the first formant (*F1*) of the seven monophthongs of Korean in spontaneous speech. The
data are 49,899 vowels produced by 40 speakers of the Seoul Corpus (Yun et al., 2015), 20 women and 20 men. The question is whether the low
vowel [a] is reduced in fast speech, when speakers have less time to open their mouth. The concordance contains the following columns:

- *Vowel*, *Speaker*, *Gender* and *Word*;
- *Height*: *low* for [a], *mid* for [ɛ] and [ʌ], and *high* for [i], [ɯ], [u] and [o]. This column was created by
  :ref:`recoding <data-tables>` the vowels. Although [o] is usually described as a mid vowel, its F1 is very close to that of [u] in these data;
- *Place*: the place of articulation of the preceding consonant, *vowel* if the preceding segment is a vowel, or *none* after a pause;
- *Rate*: the speech rate of the utterance, in syllables per second, minus its mean (6.4). Utterances are delimited by pauses.

*Place*, *Word* and the speech rate were calculated by a :ref:`script attached to the query <query-script>`. The analysis proceeds as follows:

1. **Data.** Open the concordance, use **Filter** to exclude implausible measurements and click **Subset** to create a new data table
   from the remaining rows (see :ref:`Concordances <concordance-view>`). This step is necessary because models are always fitted
   to the whole data table, even if a filter is applied. Then click **Analyze** in the new data table.
2. **Formula.** Type ``F1 ~ Vowel * Gender + Vowel * Rate + Place + (1 + Height | Speaker) + (1 | Word)``, or build the formula from the
   :ref:`list of columns <stat-columns-panel>`. The interactions allow the effects of gender and speech rate to be different for each vowel. Note that the report writes
   ``Vowel * Rate`` in full, as ``Rate + Vowel:Rate``, because *Vowel* is already in ``Vowel * Gender``.
   The reference levels are *a*, *female* and *alveolar*, which come first in alphabetical order; to choose another one, right-click the column.
3. **Fit.** Make sure that the outcome is **Continuous** and click **Fit**. The **Summary** tab displays the results.
4. **Diagnostics.** Open the **Diagnostics** tab and check that the model provides an adequate description of the data. In this example, many
   of the largest residuals are high vowels with a very high F1, which are probably tracking errors: click the points to examine them.
5. **Interpretation.** In the **Effects** tab, choose the effect of *Rate* by *Vowel*. In the **Post-hoc** tab, compare the vowels, or the slopes
   of *Rate*.

The random effects deserve some explanation. ``(1 + Height | Speaker)`` contains a random intercept and random slopes: speakers may differ
in their F1 in general, and in the distance between their high, mid and low vowels. Without these slopes, the model would treat the
thousands of vowels as independent evidence about the difference between women and men, although there are only 40 speakers, and the
*p*-values of the interaction between *Vowel* and *Gender* would be too small. ``(1 | Word)`` accounts for the fact that the vowels of the same
word resemble each other.

A slope for each vowel, ``(1 + Vowel | Speaker)``, would be more precise, but it requires 28 variances and correlations instead of 6. With 40
speakers, this model is :ref:`singular <stat-singular-fits>`: the random-effects structure is more complex than the data can support. Grouping
the vowels by height is a compromise: the speakers are assumed to differ in the same way for all the vowels of the same height.

.. rubric:: Results

The effect of speech rate depends on the vowel: the interaction between *Vowel* and *Rate* is significant (*F*\ (6, 43319) = 19.6, *p* < .001).
F1 decreases by about 11 Hz in [a] for each additional syllable per second. The decrease is about 4 Hz in [ɛ] and 2 Hz in
[ʌ] and [ɯ], and the slope is close to zero in [i], [o] and [u]. In other words, the low vowel is raised in fast speech whereas the high
vowels hardly change, which is consistent with vowel reduction. The F1 of men is lower than that of women by about 120 Hz in [a], but only by
35 to 82 Hz in the other vowels. Finally, F1 is lower after a velar (about 12 Hz) or a glottal consonant (about 35 Hz) than after an alveolar.

.. _stat-model-builder:

Model builder
-------------

The following settings are available above the results:

- **Formula**: the specification of the model, in the syntax of `R <https://www.r-project.org>`_ (e.g. ``F1 ~ Vowel + Gender``). See
  :ref:`Formulas <stat-formulas>`.
- **Outcome**: the type of the response variable (see the table below).
- **Estimation**: **Frequentist** (the default) or **Bayesian** (see :ref:`Bayesian models <stat-bayesian-models>`).
- **Fit**: fits the model and adds it to the list of models. You can also press ``Enter`` in the formula field.
- **Fitting options** (|settings|): the default type of estimation, the maximum number of iterations, the method used to
  estimate :ref:`mixed models <stat-maximum-likelihood-and-reml>` and :ref:`GAMs <stat-smoothing-parameters>`, and the number of
  :ref:`quadrature nodes <adaptive-quadrature>` of a non-Gaussian mixed model.

Two other groups of settings appear below the formula if they apply to the model. Click their title to open them:

- **Priors**: the :ref:`priors <stat-priors>` of a Bayesian model.
- **AR(1) residuals**: the :ref:`autocorrelation <ar1-residuals>` of the residuals in a frequentist Gaussian model with smooth terms.

.. list-table::
   :header-rows: 1
   :widths: 26 42 32

   * - Outcome
     - Type of response
     - Examples
   * - **Continuous**
     - Measurements
     - Formants, durations, f0
   * - **Continuous (robust)**
     - Measurements with outliers
     - Formants with extreme values
   * - **Binary**
     - Two categories
     - Presence or absence of schwa
   * - **Count**
     - Number of occurrences
     - Number of pauses in a turn
   * - **Overdispersed count**
     - Counts with extra variability
     - Number of hesitations produced by each speaker
   * - **Proportion**
     - Values strictly between 0 and 1
     - Proportion of voicing in a fricative

See :ref:`Model families <stat-model-families>` for the statistical family that corresponds to each outcome.

.. _stat-columns-panel:

List of columns
---------------

The panel on the left displays the type of each column (**#** for numeric columns, **Aa** for categorical columns), followed by its
:ref:`unit <units>` or its number of levels. The columns that appear in the formula are in bold. If there are more than
eight columns, you can type part of a name in the **Filter columns** field.

Although you can type the formula yourself, it is often easier to build it from this list. Double-click a column to add it
as a predictor (or as the response, if the formula is empty), or right-click it to access the following commands:

.. list-table::
   :header-rows: 1
   :widths: 42 58

   * - Command
     - Result
   * - *Set as response*
     - The column becomes the response
   * - *Add as predictor*, *Remove from formula*
     - ``+ a``
   * - *Add with main effects and interaction*
     - ``a * b``
   * - *Add interaction only with...*
     - ``a:b``, without the main effects
   * - *Add as smooth*
     - ``s(x)``, ``s(x, by = f)`` or a tensor product, for numeric columns (see
       :ref:`GAMs <stat-generalized-additive-models>`)
   * - *Add as grouping factor*
     - ``(1 | g)``, a random intercept
   * - *Add as nested grouping factor in...*
     - ``(1 | school:classroom)``, next to ``(1 | school)``
   * - *Add correlated slope in...*
     - ``(1 + a | g)``
   * - *Add independent slope in...*
     - ``(0 + x | g)``, in a separate term next to those of *g*, for numeric columns (see
       :ref:`Random effects <stat-uncorrelated-effects>` for a factor)
   * - *Add smooth for grouping*
     - ``s(g, bs=re)``, the equivalent of a random intercept in a GAM
   * - *Add smooth for random slope in...*
     - ``s(g, by=x, bs=re)``, the equivalent of a random slope in a GAM
   * - *Add as offset*
     - ``offset(z)``
   * - *Transform...*
     - A new variable calculated from a numeric column, for example its logarithm (see :ref:`Transformations <transform>`). It is
       added to the list and to the source data. The formula of the model is not modified
   * - *Set reference level...*
     - Choice of the level with which the others are compared. By default, this is the first level in the order of the
       character codes
   * - *Set contrasts...*
     - Comparison of the levels of a factor with the reference level (treatment contrasts, the default) or with the mean of the levels
       (sum contrasts; see :ref:`stat-coding-of-factors`). The variables with sum contrasts are marked *sum* in the list
   * - *Order of the levels in plots...*
     - Order of the levels in the **Explore** and **Effects** tabs (see :ref:`Order <stat-level-order>`). The models are not modified

.. _stat-models-panel:

List of models
--------------

Each model is represented by a card with its name, the terms that it adds to the previous model, its formula, its family and its
AIC (or LOO-IC for a Bayesian model). Click a card to display the results of the model, or use ``Ctrl`` + click to select several models.

- **Compare…** compares the selected models, or all models if fewer than two are selected.
- The **⋯** menu contains the commands **Rename…**, **Delete** and **Add to data…**, which adds the fitted values, the
  residuals or the :ref:`scaled residuals <stat-scaled-residuals>` of the model to the source data. These commands are also available with a right-click, along with
  **Refit**.

.. _stat-tips:

Reliability of the results
--------------------------

The results of Phonometrica are systematically compared with those of `R <https://www.r-project.org>`_ packages: :ref:`Benchmarks <benchmarks-statistics>` summarizes
the replication of four published studies, and :ref:`Validation <stat-validation>` presents the tests of each type of model. Their degree
of maturity depends on the type of model:

- **Frequentist regression and mixed models** can be reported as they are.
- **Generalized additive models** are more recent. We recommend that you check them in R before you publish them.
- **Bayesian models** are estimated with a fast approximation instead of Markov chain Monte Carlo (see
  :ref:`bayesian-mcmc-and-inla`). Some of its steps use
  importance sampling with a fixed seed, so that the results are reproducible. Most models with one or two random
  terms can be reported as they are, but some types of models should be confirmed with another program, and a few are out
  of reach. The conditions are described in :ref:`bayesian-range`.

In order to check a frequentist model, click **Export to R…** in the toolbar: Phonometrica writes a script that fits the same
models in R and displays both sets of estimates side by side (see
:ref:`Exporting an analysis to R <stat-exporting-an-analysis-to-r>`). If you notice a discrepancy, please report it, if possible
with the data and the formula. The same command also exports Bayesian models, which are refitted with Stan (see
:ref:`stat-verification-with-stan`).

.. _stat-relationship-to-r:

Relationship to R
-----------------

`R <https://www.r-project.org>`_ is a free programming language and environment for statistics. It is widely used in linguistics, and
its features can be extended with thousands of packages, such as ``lme4`` for mixed models and ``mgcv`` for GAMs.

Phonometrica does not require R: it has its own statistical engine. Although we initially experimented with embedding R in the program,
we abandoned this solution because it was complex and fragile, for three reasons:

- **Compilation.** On Windows, R is built with the MinGW compiler. Embedding it would have tied Phonometrica to this compiler, and to a
  version compatible with both R and Qt (the library used for the graphical interface) instead of the Microsoft compiler.
- **Dependencies.** Users would have had to install and maintain R and a set of packages. The installation of a package may fail, and
  the results may depend on its version.
- **Bayesian models.** Packages based on Stan, such as ``brms``, require a C++ compiler, which many users would find difficult to
  install and configure.

Developing a new engine required more work, but it has two main advantages. First, it allows a level of integration that would have been
difficult to achieve with R. Statistics are available as soon as Phonometrica is installed. The
models use the data of the project directly, are saved with the analysis, and can be fitted from the interface or from a script. The
observations also remain linked to their source: in most residual plots, for example, you can click a point to open the corresponding row of
the data, and return from a concordance to the recording. Second, Bayesian models are fast: most common models are fitted in a few seconds,
without any compilation (see :ref:`bayesian-mcmc-and-inla`).

Phonometrica's statistical engine has not been used as widely as corresponding R packages. For this reason, its results
are systematically compared with those of R packages (see :ref:`Validation <stat-validation>`), and most models can be
:ref:`exported to R <stat-exporting-an-analysis-to-r>`. Phonometrica is not intended to replace R, which offers a much wider range of
models and remains the best choice for analyses that go beyond those described in this manual.

.. _stat-development:

Development of the statistical engine
-------------------------------------

The author of Phonometrica wrote the original estimation routines for linear, logistic, and Poisson regression models without random effects by hand.
The remainder of the statistical engine was implemented under the author’s direction with assistance from Claude Opus 4.6 and
subsequent versions (Anthropic), drawing on published algorithms, open-source libraries, and their documentation. Fable 5.2 (Anthropic)
and ChatGPT Astra 6.3 (OpenAI) were also used occasionally to audit the implementation and improve its numerical accuracy.

The author reviewed the code and tested it against reference programs (see
:ref:`Validation <stat-validation>`), and remains solely responsible for any errors. The sources are listed in
:ref:`Adapted code <adapted-code>`.

If you find an error or an unexpected result, please report it on `GitHub <https://github.com/jeychenne/phonometrica/issues>`_, if possible
with some data and the formula of the model.


.. |settings| image:: ../../icons/settings.svg
   :width: 16px
   :height: 16px
