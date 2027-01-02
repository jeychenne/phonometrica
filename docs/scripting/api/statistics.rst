.. _statistics-type:

Statistics
==========

The functions on this page calculate descriptive statistics, perform simple tests, and fit the same models as the :ref:`analysis view <analysis-view>`. The options and the results are described here; for the interpretation of the models, see the
chapter on :ref:`statistics <analysis-view>`.

The following script fits a mixed model, displays its summary and compares the vowels with each other:

.. code:: phon

   var data = load("/home/ana/vowels.csv")
   var m = fit("F1 ~ Vowel + Gender + (1 | Speaker)", data)
   summarize(m)
   emmeans(m, "Vowel", adjust = "holm", print = true)

In the other examples, ``data`` represents this dataset and ``m`` a model.


Descriptive statistics
----------------------

These functions take an ``Array``, such as the content of a numeric column (see :func:`get_column`).

.. function:: mean(x [, dim])
              std(x [, dim])
              sum(x [, dim])

Return the mean, the standard deviation or the sum of ``x``. For a two-dimensional array, ``dim`` applies the function separately over rows (1) or columns (2), and the result is an ``Array``.

If ``x`` contains a missing value (``nan``), the result is ``nan``: contrary to ``min``, ``max``, :func:`median` and :func:`quantile`, these functions and :func:`variance` do not ignore missing values. To leave them out, select the other values first:

.. code:: phon

   var f1 = @[300, nan, 500]
   print(mean(f1), median(f1))              # nan 400

   var known = Array([x for x in f1 if not is_nan(x)])
   print(mean(known))                       # 400

------------

.. function:: variance(x)

Returns the sample variance of ``x``, or ``nan`` if a value is missing.

------------

.. function:: median(x)

Returns the median of ``x``. Missing values are ignored, as in :func:`quantile`.

------------

.. function:: quantile(x, p)

Returns the quantile ``p`` (between 0 and 1) of ``x``, or an ``Array`` if ``p`` is an ``Array``. The method is the default method of R (type 7).

.. code:: phon

   var f1 = get_column(data, "F1")
   print(quantile(f1, @[0.25, 0.5, 0.75]))

------------

.. function:: count_values(values)

Returns a ``Table`` that associates each distinct value of ``values`` with its number of occurrences. ``values`` is a ``List``, for example a text column, or an ``Array``. The missing numbers of an ``Array`` are ignored, whereas those of a ``List`` are counted.

.. code:: phon

   var counts = count_values(get_column(data, "Vowel"))
   print(counts["a"])


Simple tests
------------

These tests ignore missing values and return a ``Table``. Their results are identical to those of the R functions mentioned below.

.. function:: t_test(x [, options as Table])
              t_test(x, y [, options as Table])

Performs Student's *t* test (``t.test`` in R). With one array, the mean of ``x`` is compared with ``mu``. With two arrays, their means are compared, by default with Welch's test, which does not assume equal variances.

.. list-table::
   :header-rows: 1
   :widths: 25 75

   * - Option
     - Value
   * - ``mu``
     - Reference value, with one array (0 by default)
   * - ``alternative``
     - ``"two_sided"`` (the default), ``"greater"`` or ``"less"``
   * - ``equal_variance``
     - ``true`` for Student's original test, with two arrays
   * - ``paired``
     - ``true`` if the values of the two arrays are paired

The keys of the result are ``t``, ``df``, ``p`` and ``estimate`` (the mean, or the difference between the means).

.. code:: phon

   var women = filter(data, "Gender == 'F'")
   var men = filter(data, "Gender == 'M'")
   var r = t_test(get_column(women, "F1"), get_column(men, "F1"))
   print("t({to_string(r["df"], 1)}) = {to_string(r["t"], 2)}, p = {to_string(r["p"], 3)}")

------------

.. function:: chi_square(table)

Performs Pearson's chi-squared test of independence on a contingency table, which is a list of rows, such as ``[[12, 7, 3], [5, 9, 11]]``, or a two-dimensional ``Array``. The keys of the result are ``chi2``, ``df`` and ``p``. There is no
continuity correction, as in ``chisq.test(x, correct = FALSE)``.

------------

.. function:: correlation(x, y)

Calculates Pearson's correlation between two arrays that have the same length (``cor.test`` in R). The keys of the result are ``r``, ``t``, ``df`` and ``p``.


Models
------

.. function:: fit(formula, data [, family] [, options as Table])
              fit(formula, data [, family], prior [, options as Table])

Fits a model and returns a ``Model``, whose content is described in :ref:`model-fields`. The formula follows the syntax of R (see :ref:`stat-formulas`); a name that contains spaces or parentheses must be written between single quotes, as in ``"'log(Duration)' ~ Vowel"``. ``data`` is a dataset or a concordance. With a ``prior``, the model is
:ref:`Bayesian <scripting-bayesian>`.

.. list-table:: Families
   :header-rows: 1
   :widths: 20 45 35

   * - Family
     - Response
     - Link
   * - ``"gaussian"``
     - Any numeric variable (the default)
     - Identity
   * - ``"student"``
     - Numeric variable with extreme values
     - Identity
   * - ``"binomial"``
     - 0 and 1, or a text variable with two values
     - Logit
   * - ``"poisson"``
     - Counts
     - Log
   * - ``"negbin"``
     - Overdispersed counts
     - Log
   * - ``"beta"``
     - Proportions strictly between 0 and 1
     - Logit

See :ref:`stat-model-families` for more details on the families.

.. code:: phon

   var m1 = fit("Realized ~ Position + (1 | Speaker)", data, "binomial")
   var m2 = fit("F1 ~ Vowel + (1 | Speaker)", data, reference_levels = { "Vowel": "i" })
   var m3 = fit("F1 ~ Vowel * Gender", data, contrasts = "sum")
   var m4 = fit("Realized ~ Position + (1 | Speaker)", data, "binomial", quadrature = 25)
   var m5 = fit("F1 ~ Vowel * Gender", data, Prior(), contrasts = "sum")

.. list-table:: Options
   :header-rows: 1
   :widths: 25 75

   * - Option
     - Value
   * - ``reference_levels``
     - Table that associates categorical variables with their reference level, as in ``{ "Vowel": "i", "Gender": "F" }``. By default, the reference is the first level in alphabetical order (uppercase letters come before lowercase letters, and
       ``10`` before ``2``).
   * - ``contrasts``
     - Coding of the categorical variables: ``"treatment"`` (the default) for differences from the reference level, or ``"sum"`` for deviations from the mean of the levels (see :ref:`stat-coding-of-factors`). It is either a single value for all the
       variables, or a table such as ``{ "Vowel": "sum" }``.
   * - ``fit_method``
     - ``"REML"`` or ``"ML"``, and ``"GCV"`` for a GAM. Gaussian mixed models and GAMs are fitted by REML by default, and the other models by ML (see :ref:`stat-maximum-likelihood-and-reml` and :ref:`stat-smoothing-parameters`).
   * - ``max_iter``
     - Maximum number of iterations (200 by default)
   * - ``quadrature``
     - Number of nodes, from 1 to 101, of the :ref:`adaptive quadrature <adaptive-quadrature>` of the likelihood, for a binomial, Poisson or negative binomial model with one random term that has a single effect per group, such as
       ``(1 | Speaker)``. The default (1) is the Laplace approximation.
   * - ``prior``
     - Prior of a Bayesian model, which can also be given before the options. It can only be combined with ``reference_levels``, ``contrasts`` and ``max_iter``.
   * - ``rho``
     - :ref:`AR(1) residuals <ar1-residuals>` of a Gaussian GAM: the correlation, between -1 and 1, or ``"auto"`` to estimate it
   * - ``series``
     - With ``rho``: column that identifies each trajectory
   * - ``time``
     - With ``rho``: column that orders the rows of a trajectory, if they are not already sorted
   * - ``ar_start``
     - With ``rho``, instead of ``series``: column that contains *TRUE* in the first row of each trajectory

If the model cannot be estimated, for example because two predictors are redundant or the response does not correspond to the family, an error describes the problem. If it can be estimated but requires caution, its field ``warning`` contains
a message (see :ref:`stat-fit-warnings`).

.. note::

   ``"REML"`` is replaced with ``"ML"`` if it does not apply to the model, and ``"GCV"`` with ``"REML"`` for the negative binomial, beta and Student *t* families. A message in ``warning`` indicates it.

------------

.. function:: summarize(model)

Displays the summary of a model: its coefficients, the :ref:`tests of its terms <stat-tests-of-the-terms>`, its random effects and its goodness of fit (see :ref:`stat-model-summary`).

------------

.. function:: get_coef(model)

Returns the coefficients of the fixed effects in an ``Array``. Their names are in the field ``coef_names``, in the same order. In a model with smooth terms, the coefficients of the basis functions come after those of the other predictors.

.. code:: phon

   var m = fit("F1 ~ Vowel + Gender", data)
   var beta = get_coef(m)
   for i, name in m.coef_names do
       print(name, round(beta[i], 1), round(m.p[i], 4))
   end

------------

.. function:: get_random_effects(model [, group as String])

Returns the :ref:`random effects of each group <stat-random-effects-of-each-group>`, for example the deviation of each speaker from the population, for all the grouping factors or for ``group`` alone. The result is a ``Dataset``, which is not added to the project, with the columns ``Group``, ``Level``, ``Term``, ``Estimate`` and ``SE``. There is one row per level and per effect: in a model with the term ``(1 + Rate | Speaker)``, each speaker has one row for the intercept and another one for the slope of ``Rate``.

.. code:: phon

   var m = fit("F1 ~ Vowel + (1 | Speaker)", data)
   var effects = get_random_effects(m, "Speaker")
   for i = 1 to effects.nrow do
       print(effects[i, "Level"], round(effects[i, "Estimate"], 1))
   end

The smooth terms of the form ``s(Speaker, bs=re)`` are included, but not the curves of ``s(Time, Speaker, bs=fs)``. It must be noted that the standard errors of a term such as ``(1 | Speaker)`` do not take the uncertainty of the standard deviations of the random effects into account, even in a Bayesian model.

------------

.. function:: linear_combination(model, weights [, options as Table])

Calculates a linear combination of the coefficients of a model, such as the difference between two of them, with its interval and its test. ``weights`` is a table that associates the names of some coefficients with their weights, the others being equal to zero, or an array with one weight per coefficient.

.. code:: phon

   var m = fit("F1 ~ Vowel + (1 | Speaker)", data, Prior())
   var r = linear_combination(m, { "Vowel[i]": 1, "Vowel[u]": -1 }, rope = [-20, 20])
   print(round(r["estimate"]), round(r["lower"]), round(r["upper"]), r["rope"])

.. list-table::
   :header-rows: 1
   :widths: 18 82

   * - Option
     - Value
   * - ``level``
     - Confidence level of the interval (0.95 by default)
   * - ``rope``
     - Limits of a *region of practical equivalence*, for a Bayesian model: the values that are considered negligible

The result is a ``Table`` with the following keys:

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Key
     - Content
   * - ``estimate``, ``se``
     - Estimate and standard error (posterior mean and standard deviation for a Bayesian model)
   * - ``lower``, ``upper``
     - Limits of the interval
   * - ``stat``, ``df``, ``p``
     - Statistic, degrees of freedom (``inf`` for a *z* test) and *p*-value, for a frequentist model
   * - ``pd``
     - Probability of direction, for a Bayesian model
   * - ``rope``
     - Posterior probability that the value lies between the limits of the region, if the option is used
   * - ``warning``
     - Warning of the model if it affects the standard errors, or an empty text

The values are on the scale of the link, for example in log-odds for a binomial model. The *p*-values are not corrected for multiple comparisons. To compare the levels of a factor in a model that contains other predictors, :func:`emmeans` is easier to use.


Model comparison
----------------

.. function:: compare(model1, model2 [, options as Table])
              compare(models as List [, options as Table])

Compares two or more models that were fitted to the same observations, and returns the results in a ``Table``. With ``print = true``, they are also displayed.

- **Frequentist models** are compared with AIC, BIC and, if they are nested, with a likelihood-ratio test. If some of them were fitted by REML and their fixed effects are different, they are refitted by ML for the comparison (see :ref:`compare-reml`). A message is displayed before each model is refitted, since this can take time.
- **GAMs** are compared on the basis of their ML scores (see :ref:`compare-gams`).
- **Bayesian models** are compared with WAIC, LOO-IC and Bayes factors (see :ref:`stat-comparison-of-bayesian-models`). They cannot be compared with frequentist models.

.. list-table::
   :header-rows: 1
   :widths: 18 82

   * - Key
     - Content
   * - ``models``
     - ``Dataset`` with one row per model. Its columns are ``Model``, ``npar``, ``logLik``, ``AIC``, ``BIC`` and ``deviance`` (and ``ML score`` and ``ML df`` for GAMs), or ``Model``, ``npar``, ``logLik``, ``log marginal``, ``WAIC``,
       ``p_WAIC``, ``LOO-IC`` and ``p_LOO`` for Bayesian models.
   * - ``tests``
     - Frequentist models: ``Dataset`` with one row per test, and the columns ``Larger``, ``Smaller``, ``df``, ``Chisq`` and ``p``
   * - ``pairs``
     - Bayesian models: ``Dataset`` with one row per pair, and the columns ``Model A``, ``Model B``, ``dWAIC``, ``SE dWAIC``, ``dLOO-IC``, ``SE dLOO-IC``, ``log BF`` and ``SE log BF``. The differences are A minus B, and a positive log Bayes
       factor favors A.
   * - ``notes``, ``warnings``
     - Lists of messages, for example if a model was refitted

.. code:: phon

   var m1 = fit("F1 ~ Vowel + (1 | Speaker)", data)
   var m2 = fit("F1 ~ Vowel + Gender + (1 | Speaker)", data)
   var result = compare(m1, m2, print = true)
   print(get_column(result["tests"], "p")[1])

A GAM that was loaded from a saved analysis cannot be refitted, nor can a mixed model whose data table is no longer available. If the comparison requires it, an error invites you to fit the model again with ``fit_method = "ML"``.


Post-hoc tests
--------------

.. function:: emmeans(model, factor [, options as Table])

Calculates the :ref:`estimated marginal means <stat-post-hoc-tests>` of a categorical variable and, if an adjustment is requested, their pairwise contrasts.

.. list-table::
   :header-rows: 1
   :widths: 18 82

   * - Option
     - Value
   * - ``adjust``
     - ``"holm"``, ``"bonferroni"`` or ``"none"``: also calculate the contrasts, with this correction. For a Bayesian model, any of these values adds the contrasts, which are not corrected.
   * - ``by``
     - Second factor: the calculations are performed separately for each of its levels
   * - ``level``
     - Confidence level of the intervals (0.95 by default)
   * - ``print``
     - ``true`` to display the results

The result is a ``Table`` with the following keys:

.. list-table::
   :header-rows: 1
   :widths: 18 82

   * - Key
     - Content
   * - ``means``
     - ``Dataset`` with one row per level, and the columns ``Level``, ``Estimate``, ``SE``, ``Lower``, ``Upper``, ``Response`` (the estimate on the scale of the response; for a Bayesian model, its posterior mean) and ``df``. The other columns are on the scale of the link.
   * - ``contrasts``
     - ``Dataset`` with one row per pair, and the columns ``Contrast``, ``Estimate``, ``SE``, ``df``, ``Stat`` and ``p``. For a Bayesian model, ``p`` is replaced with ``pd``, ``Lower`` and ``Upper``.
   * - ``warning``
     - Warning of the model if it affects the standard errors, or an empty text

With the option ``by``, the first column of both datasets is ``By``. The computations are described in :ref:`technical-marginal-means`.

.. code:: phon

   var m = fit("F1 ~ Vowel * Gender + (1 | Speaker)", data)
   var result = emmeans(m, "Vowel", adjust = "holm", by = "Gender")
   var contrasts = result["contrasts"]
   for i = 1 to contrasts.nrow do
       print(get_cell(contrasts, i, "By"), get_cell(contrasts, i, "Contrast"), get_cell(contrasts, i, "p"))
   end

------------

.. function:: emtrends(model, factor, variable [, options as Table])

Calculates the slope of a numeric variable for each level of a factor, and compares the slopes. The options and the result are the same as for :func:`emmeans`. The formula should contain an interaction between the factor and the variable; otherwise, the slopes are equal by definition.

.. code:: phon

   var m = fit("F1 ~ Duration * Vowel + (1 | Speaker)", data)
   emtrends(m, "Vowel", "Duration", adjust = "holm", print = true)

If the variable is in a smooth term, the slope is that of the curve at the mean of the variable.

------------

.. function:: joint_tests(model [, options as Table])

Tests each term of the fixed part of a frequentist model as a whole (see the :ref:`tests of the terms <stat-tests-of-the-terms>`): all the levels of a
factor together, or all the coefficients of an interaction. Each term is tested on average over the other factors and at the
mean of the other numeric predictors, so that the tests do not depend on the coding of the factors. The only option is
``print`` (``true`` to display the table).

The result is a ``Table`` with the following keys:

.. list-table::
   :header-rows: 1
   :widths: 18 82

   * - Key
     - Content
   * - ``tests``
     - ``Dataset`` with one row per term, and the columns ``Term``, ``df1``, ``df2``, ``F`` and ``p``. For a model whose
       coefficients are tested with a *z* statistic, ``df2`` is infinite and the test is a Wald test: its :math:`\chi^2`
       statistic is ``F`` multiplied by ``df1``.
   * - ``warning``
     - Warning of the model if it affects the standard errors, or an empty text

.. code:: phon

   var m = fit("F1 ~ Vowel * Gender + (1 | Speaker)", data)
   var tests = joint_tests(m, print = true)["tests"]
   for i = 1 to tests.nrow do
       print(get_cell(tests, i, "Term"), get_cell(tests, i, "F"), get_cell(tests, i, "p"))
   end

The function raises an error for a Bayesian model. The computations are described in :ref:`technical-joint-tests`.

------------

.. function:: vif(model [, options as Table])

Calculates the :ref:`variance inflation factor <stat-collinearity>` of each term of the fixed part of a model, which measures the
collinearity of the predictors. The only option is ``print`` (``true`` to display the table and its interpretation).

The result is a ``Table`` with the following keys:

.. list-table::
   :header-rows: 1
   :widths: 18 82

   * - Key
     - Content
   * - ``terms``
     - ``Dataset`` with one row per term, and the columns ``Term``, ``df``, ``GVIF``, ``VIF``, ``SE factor``, ``VIF as coded`` and
       ``Source``. ``VIF`` is the generalized VIF raised to the power 1/``df``, and ``SE factor`` its square root. An interaction inflates
       ``VIF as coded``, but not ``VIF``. ``Source`` is the term that contributes most to a ``VIF`` of 5 or more.
   * - ``notes``
     - ``List`` of sentences that interpret the results
   * - ``warning``
     - Warning of the model if it affects the standard errors, or an empty text

.. code:: phon

   var m = fit("F1 ~ Vowel * Duration + Rate + (1 | Speaker)", data)
   var terms = vif(m, print = true)["terms"]
   for i = 1 to terms.nrow do
       if get_cell(terms, i, "VIF") >= 10 then
           print(get_cell(terms, i, "Term"), "overlaps with", get_cell(terms, i, "Source"))
       end
   end

The function raises an error if the model has fewer than two terms. The computations are described in :ref:`technical-collinearity`.


Prediction
----------

.. function:: predict(model [, newdata as Dataset] [, options as Table])

Returns a ``Dataset`` with the predictions of a model. Without ``newdata``, there is one row for each observation that was used to fit the model. Otherwise, there is one row for each row of ``newdata``, whose columns are copied to the result. ``newdata`` must contain all
the predictors of the formula. The options require ``newdata``.

The following columns are added:

- ``Fit``: the predicted mean, on the scale of the response; for a Bayesian model, its posterior mean;
- ``SE fit``: the standard error, on the scale of the link;
- ``CI lower`` and ``CI upper``: the 95% confidence interval, or credible interval for a Bayesian model.

If a row cannot be predicted, because a value is missing or a level was not in the original data, these columns are empty.

.. list-table::
   :header-rows: 1
   :widths: 18 82

   * - Option
     - Value
   * - ``scale``
     - ``"response"`` (the default) or ``"link"``, for example for predictions in log-odds
   * - ``ci_level``
     - Confidence level (0.95 by default)
   * - ``bare``
     - ``true`` to omit the columns of ``newdata``
   * - ``re_form``
     - Random effects of a mixed model: ``"none"`` (the default) for the prediction of the population, ``"all"``, or the name of a grouping factor
   * - ``re_smooths``
     - Random effects of a GAM (``bs=re`` and ``bs=fs``): ``"all"`` (the default, as in ``mgcv``), ``"none"``, or the name of a grouping factor

.. code:: phon

   var m = fit("Realized ~ Position + (1 | Speaker)", data, "binomial")

   # Probability of realization for an average speaker
   var population = predict(m, data)

   # Probability for each speaker
   var speakers = predict(m, data, re_form = "Speaker")

By default, the predictions of a mixed model thus represent an average speaker, whose random effects are equal to zero, and they differ from the field ``fitted``, which includes the random effects. With another value of ``re_form``, ``newdata`` must also contain the
grouping factor. It must be noted that the default is different for GAMs.

Only the interval of the mean is available, and not the interval in which a new observation would lie. The computations are described in :ref:`technical-predictions`. To draw predictions, see :ref:`plotting`.


Diagnostics
-----------

.. function:: dharma(model [, options as Table])

Calculates the :ref:`scaled residuals <stat-scaled-residuals>` of a model with the method of the package DHARMa [HAR2024]_, and tests them in the same way as the tab **Diagnostics**.

.. list-table::
   :header-rows: 1
   :widths: 18 82

   * - Option
     - Value
   * - ``nsim``
     - Number of simulated data sets, from 2 to 5000 (1000 by default)
   * - ``seed``
     - Seed of the simulations (42 by default). The same seed always yields the same results.
   * - ``random_effects``
     - ``"conditional"`` (default) to keep the estimated random effects in the simulated data sets, or ``"unconditional"`` to draw new ones
   * - ``print``
     - ``true`` to display the results

The result is a ``Table``:

.. list-table::
   :header-rows: 1
   :widths: 42 58

   * - Keys
     - Content
   * - ``scaled_residuals``
     - ``Array`` with one residual per observation
   * - ``ks_statistic``, ``ks_p``
     - Uniformity test
   * - ``dispersion_ratio``, ``dispersion_p``
     - Dispersion test. ``dispersion_ratio_raw`` is the ratio without the correction for the number of coefficients.
   * - ``outliers``, ``outliers_expected``, ``outlier_p``
     - Outlier test. ``outlier_direction`` is 1 if there are more outliers than expected, and -1 if there are fewer.
   * - ``ks_reliable``, ``dispersion_reliable``, ``outliers_reliable``
     - ``false`` if the model has too many coefficients for the test to be reliable
   * - ``dispersion_informative``
     - ``false`` if the dispersion test does not apply to the family of the model
   * - ``nsim``, ``seed``, ``random_effects``
     - Options that were used

.. code:: phon

   var m = fit("Count ~ Gender + (1 | Speaker)", data, "poisson")
   var d = dharma(m, nsim = 2000, print = true)
   if d["dispersion_reliable"] and d["dispersion_p"] < 0.05 then
       print("dispersion ratio: {d["dispersion_ratio"]}")
   end

The interpretation of these tests is discussed in :ref:`stat-residual-tests`, and the method in :ref:`technical-scaled-residuals`.


Analyses
--------

An analysis (``.phon-analysis``) contains models and the reference of their data. It can be opened in the :ref:`analysis view <analysis-view>`.

.. function:: create_analysis(data, models, path as String)

Saves one model, or a list of models, to the file ``path``, adds this analysis to the project and returns it. The data must have been saved to a file.

.. code:: phon

   var m1 = fit("F1 ~ Vowel + (1 | Speaker)", data)
   var m2 = fit("F1 ~ Vowel * Gender + (1 | Speaker)", data)
   create_analysis(data, [m1, m2], "/home/ana/F1 models.phon-analysis")

------------

.. function:: get_analyses()

Returns the list of the analyses of the project.

------------

.. function:: get_models(analysis)

Returns the list of the models of an analysis.

------------

.. function:: export_r(models, data, folder [, options as Table])

:ref:`Exports <stat-exporting-an-analysis-to-r>` a model, or a list of models, to R, and returns the path of the folder. The latter is created if necessary, and its files are replaced.

Frequentist models are written to the script ``fit.R``, and Bayesian models to ``fit_bayes.R``, which refits them with Stan (see :ref:`stat-verification-with-stan`).

.. code:: phon

   var m = fit("F1 ~ Vowel + (1 | Speaker)", data, Prior())
   export_r(m, data, "/home/ana/F1_R")

.. list-table::
   :header-rows: 1
   :widths: 25 75

   * - Option
     - Value
   * - ``comparison``
     - ``false`` to omit the comparison with the estimates of Phonometrica. For Bayesian models, ``fit_bayes.R`` then displays the results of Stan alone.
   * - ``reference_levels``
     - Table that was given to :func:`fit`. It is only necessary for a categorical variable that is used in a random slope but not in the fixed effects.
   * - ``analysis``
     - Name of the analysis in the header of the script

Models that cannot be exported are left out of a list, with a message. If there is none left, or if a single model cannot be exported, an error occurs.

------------

.. function:: r_export_blocker(model)

Returns an empty text if a model can be exported to R, and the reason otherwise, for example if the model was saved by an older version that did not record its priors.


.. _scripting-bayesian:
.. _prior-specification:

Bayesian models
---------------

A model is Bayesian if :func:`fit` receives a prior. ``Prior()`` represents the default priors, which are appropriate in most cases:

.. code:: phon

   var m = fit("F1 ~ Vowel + (1 | Speaker)", data, Prior())
   summarize(m)

The default priors are calculated from the data and described in :ref:`stat-priors`. To change some of them, create a prior, modify it with the functions below, and then fit the model. The other priors keep their default values:

.. code:: phon

   var prior = Prior()
   set_fixed(prior, 0, 100)
   set_fixed(prior, "Intercept", 500, 200)
   set_variance(prior, "pc", 100, 0.05)
   var m = fit("F1 ~ Vowel + (1 | Speaker)", data, prior)

All the priors are expressed on the scale of the link, i.e. in the unit of the response for a Gaussian or Student *t* model, and in log-odds or logarithms for the others. The field ``prior_warning`` contains a message if a prior seems to be
:ref:`on the wrong scale <prior-scale-mismatch>`.

The method is approximate. Its limits are described in :ref:`bayesian-range`: in particular, models with many correlated random effects can be slow, and some of them should be confirmed with a sampler. :func:`export_r` writes a script that refits a model with Stan for this purpose.

.. function:: Prior()

Returns a new set of priors with the default values.

------------

.. function:: get_draws(model [, n as Integer])

Draws ``n`` values (4,000 by default) of the parameters of a Bayesian model from their posterior distribution. The result is a ``Dataset``, which is not added to the project, with one row per draw and one column per parameter. The parameters of a row are drawn together, so that any quantity that depends on several of them can be calculated row by row, together with its credible interval. For instance, the following script estimates the ratio of the F1 of two vowels:

.. code:: phon

   var m = fit("F1 ~ Vowel + (1 | Speaker)", data, Prior())
   set_seed(42)
   var d = get_draws(m)
   var ratio = (d[:, "Intercept"] + d[:, "Vowel[i]"]) / d[:, "Intercept"]
   print(mean(ratio), quantile(ratio, @[0.025, 0.975]))

The first columns contain the coefficients, with the names of ``coef_names``. They are followed by the standard deviations and the correlations of the random effects and by the dispersion parameters, with the names of ``hyper_names``, except in binomial and Poisson models without random effects, which have no such parameters, and in GAMs that do not belong to the Gaussian family. The standard deviations of the smooth terms are not included, nor are the random effects of a term such as ``(1 | Speaker)``. In order to compare two speakers, for example, write this term ``s(Speaker, bs=re)``: each speaker then has its own coefficient, such as ``s(Speaker).1``, in the order of the levels of :func:`get_random_effects`. These coefficients are drawn from a normal approximation.

The fields of the model should be preferred for the interval of a single parameter, as they are more accurate than a sample. This is particularly true of the parameters that are not coefficients, which only take the values that were used in the :ref:`integration <stat-bayesian-estimation-method>`. Likewise, :func:`linear_combination` does not require any draw.

------------

.. function:: set_fixed(prior, mean, sd)
              set_fixed(prior, name, mean, sd)

Sets a normal prior for all the slopes or, with a ``name``, for a single coefficient. The names are those of the field ``coef_names``, for example ``"Intercept"`` or ``"Vowel[i]"`` (``"Vowel[i-mean]"`` with sum contrasts). A prior on ``"Intercept"`` concerns the value of the response when all the
predictors are equal to zero, whereas the default prior concerns its value at the mean of the predictors.

------------

.. function:: set_variance(prior, type, scale)
              set_variance(prior, type, u, alpha)

Sets the prior of the standard deviations of the random effects and of the smooth terms. ``type`` is ``"half_normal"`` or ``"half_cauchy"``, with a scale, or ``"pc"``, with two values such that the probability that the standard deviation exceeds ``u`` is ``alpha``.

.. code:: phon

   var prior = Prior()
   set_variance(prior, "half_cauchy", 25)
   set_variance(prior, "pc", 50, 0.05)       # P(sd > 50) = 0.05

------------

.. function:: set_residual(prior, type, scale)
              set_residual(prior, type, u, alpha)

Sets the prior of the residual standard deviation of a Gaussian model, or of the scale of a Student *t* model. The arguments are the same as for :func:`set_variance`.

------------

.. function:: set_lkj(prior, eta)

Sets an LKJ prior on the correlations between the random effects of a grouping factor. With the default value, 1, all the correlation matrices are equally likely. A value of 2 moderately favors weak correlations.

------------

.. function:: set_negbin_theta(prior, shape, rate)
              set_beta_phi(prior, shape, rate)

Set a gamma prior for the parameter :math:`\theta` of the negative binomial family, or for the parameter :math:`\varphi` of the beta family.

------------

.. function:: set_student_nu(prior, type, a, b)

Sets the prior of the degrees of freedom :math:`\nu` of the Student *t* family. ``type`` is ``"gamma"``, with a shape and a rate, or ``"uniform"``, with a minimum and a maximum between 2 and 1000.


.. _model-fields:

Fields of a model
-----------------

The content of a model is available in its fields, for example ``m.aic``. Fields that do not apply to a model contain ``nan``, 0 or an empty array.

General information
~~~~~~~~~~~~~~~~~~~

.. list-table::
   :header-rows: 1
   :widths: 32 68

   * - Field
     - Content
   * - ``formula``, ``family``, ``link``
     - Specification of the model
   * - ``nobs``
     - Number of observations
   * - ``estimation``
     - ``"Frequentist"`` or ``"Bayesian"``
   * - ``fit_method``
     - ``"ML"`` or ``"REML"``, and for a GAM also ``"GCV"`` or ``"UBRE"``
   * - ``quadrature``
     - Number of nodes of the :ref:`quadrature <adaptive-quadrature>` of the likelihood, or 1 if the model was fitted with the Laplace approximation
   * - ``quadrature_error``, ``quadrature_shift``
     - Verification of the likelihood at the estimates against a finer quadrature rule, for a model fitted by quadrature or with the Laplace approximation: change of the log-likelihood, and expected change of the estimates in units of their standard
       errors (see :ref:`technical-adaptive-quadrature`). Both are ``nan`` if quadrature is not available for the model.
   * - ``converged``
     - ``false`` if the best estimates were not found, in which case the results should not be interpreted
   * - ``well_identified``
     - ``false`` if the data do not contain enough information to estimate all the parameters, for example because of a :ref:`singular fit <stat-singular-fits>` or of :ref:`separation <separation>`
   * - ``warning``
     - Description of the problems, one per line, or an empty text
   * - ``niter``, ``optimizer``
     - Number of iterations and name of the optimization algorithm
   * - ``fitted``, ``residuals``
     - Arrays with the fitted values and the residuals (observed value minus fitted value)

Coefficients
~~~~~~~~~~~~

The following arrays, and the list ``coef_names``, contain one value per coefficient, in the same order as :func:`get_coef`. The basis functions of a smooth term are not tested one by one: their values of ``stat``, ``coef_df`` and ``p`` are ``nan``.

.. list-table::
   :header-rows: 1
   :widths: 32 68

   * - Field
     - Content
   * - ``coef_names``
     - Names, for example ``"Intercept"``, ``"Vowel[i]"`` or ``"Vowel[i]:Gender[M]"``. With sum contrasts, they are of the form ``"Vowel[i-mean]"``
   * - ``se``
     - Standard errors
   * - ``stat``
     - Values of *t* or *z*
   * - ``coef_df``
     - Degrees of freedom of the *t* tests, or ``inf`` for *z* tests (see :ref:`stat-tests-of-the-fixed-effects`)
   * - ``p``
     - *p*-values
   * - ``vcov``
     - Covariance matrix of the coefficients: ``m.vcov[1, 2]`` is the covariance of the first two

Goodness of fit
~~~~~~~~~~~~~~~

For a Bayesian model, these values are calculated at the estimates of the posterior distribution, and therefore depend on the priors. To compare Bayesian models, use the :ref:`Bayesian criteria <bayesian-model-criteria>` instead.

.. list-table::
   :header-rows: 1
   :widths: 32 68

   * - Field
     - Content
   * - ``loglik``
     - Log-likelihood, or REML criterion if the model was fitted by REML
   * - ``deviance``
     - :math:`-2` times ``loglik``. This is not the result of the function ``deviance()`` in R, which corresponds to ``residual_deviance``.
   * - ``aic``, ``bic``
     - Information criteria
   * - ``df``
     - Residual degrees of freedom
   * - ``r2``, ``adj_r2``
     - R² and adjusted R² of a linear model
   * - ``r2_marginal``, ``r2_conditional``
     - R² of a mixed model
   * - ``residual_deviance``, ``null_deviance``, ``df_null``
     - Deviance of the model, deviance of the model without predictors and its degrees of freedom, as in R, for models without random effects or smooth terms. They are not defined for the beta and Student *t* families.

Variance and dispersion
~~~~~~~~~~~~~~~~~~~~~~~

.. list-table::
   :header-rows: 1
   :widths: 32 68

   * - Field
     - Content
   * - ``ranef_names``, ``ranef_sd``
     - Names and values of the standard deviations of the random effects, for example ``"sd(Intercept|Speaker)"``, and of the residual in a Gaussian model
   * - ``rse``
     - Residual standard error of a Gaussian model
   * - ``theta``
     - :math:`\theta` of the negative binomial family
   * - ``phi``
     - :math:`\varphi` of the beta family
   * - ``sigma``, ``nu``
     - Scale and degrees of freedom of the Student *t* family

Smooth terms
~~~~~~~~~~~~

The arrays contain one value per smooth term, unless otherwise indicated.

.. list-table::
   :header-rows: 1
   :widths: 32 68

   * - Field
     - Content
   * - ``n_smooth``
     - Number of smooth terms
   * - ``smooth_names``
     - Names, for example ``"s(Time)"``, ``"s(Time):Vowel[a]"`` for a level of a factor, or ``"s(Time):Vowel[i-a]"`` for a :ref:`difference smooth <difference-smooths>`
   * - ``smooth_edf``, ``smooth_ref_df``
     - Effective and reference degrees of freedom
   * - ``smooth_F``, ``smooth_p``
     - Test of each smooth: *F* for a Gaussian model, :math:`\chi^2` for the others. *p*-values below :math:`10^{-10}` are equal to 0.
   * - ``smooth_log_lambda``
     - Logarithm (base 10) of the smoothing parameters. Tensor products and random smooths have several of them.
   * - ``smoothing_score``
     - REML, ML or GCV score of the model
   * - ``rho``, ``ar_series``
     - Correlation and number of series of the AR(1) residuals
   * - ``normalized_residuals``
     - Residuals without their AR(1) correlation

.. _bayesian-model-fields:

Posterior distribution
~~~~~~~~~~~~~~~~~~~~~~

The fields that start with ``posterior``, as well as ``ci_lower``, ``ci_upper`` and ``pd``, contain one value per coefficient. For the basis functions of a smooth term, only the posterior mean and standard deviation are given, and the other values are ``nan``. The fields that start with ``hyper`` concern the other parameters: standard deviations, correlations and dispersion.

.. list-table::
   :header-rows: 1
   :widths: 42 58

   * - Field
     - Content
   * - ``posterior_mean``, ``posterior_sd``
     - Posterior mean and standard deviation, which are the estimates of the summary
   * - ``posterior_median``, ``posterior_mode``
     - Posterior median and mode
   * - ``ci_lower``, ``ci_upper``
     - Limits of the 95% credible interval
   * - ``pd``
     - Probability of direction, between 0.5 and 1
   * - ``hyper_names``
     - Names of the other parameters, for example ``"sd(Intercept|Speaker)"``, ``"cor(Intercept,x|Speaker)"``, ``"sd(residual)"`` or ``"sd(s(Time))"``
   * - ``hyper_posterior_mean``, ``hyper_posterior_sd``
     - Their posterior means and standard deviations
   * - ``hyper_ci_lower``, ``hyper_ci_upper``
     - Limits of their 95% credible intervals
   * - ``prior_warning``
     - Message if a prior is on the :ref:`wrong scale <prior-scale-mismatch>`, or if the default priors pull the coefficients of :ref:`strongly correlated predictors <prior-correlated-predictors>` away from the data
   * - ``integration_points``, ``integration_ess``
     - Number of points used for the integration over the hyperparameters, and their effective sample size if they were sampled (see :ref:`stat-bayesian-estimation-method`)

.. code:: phon

   var m = fit("F1 ~ Vowel + (1 | Speaker)", data, Prior())
   for i, name in m.coef_names do
       print("{name}: {round(m.posterior_mean[i])} [{round(m.ci_lower[i])}, {round(m.ci_upper[i])}]")
   end

.. _bayesian-model-criteria:

Bayesian criteria
~~~~~~~~~~~~~~~~~

.. list-table::
   :header-rows: 1
   :widths: 42 58

   * - Field
     - Content
   * - ``waic``, ``p_waic``, ``se_waic``
     - WAIC, its effective number of parameters and its standard error
   * - ``loo_ic``, ``p_loo``, ``se_loo``
     - The same for LOO-IC
   * - ``mcse_loo``
     - Monte Carlo error of LOO-IC (0 if there was no sampling). It is not known for some GAMs, nor for models saved with an older version.
   * - ``lppd``
     - Log pointwise predictive density
   * - ``log_marginal``, ``log_marginal_se``
     - Log marginal likelihood, from which the Bayes factors are calculated, and its Monte Carlo error (0 if there was no sampling)
   * - ``pareto_k``, ``pareto_k_threshold``
     - Reliability of LOO-IC for each observation: it is doubtful if some values exceed the threshold. These fields only exist if LOO-IC was calculated from draws: binomial and Poisson models without random effects or smooth terms, many binomial, Poisson and negative binomial models with one random term, those with several random terms, and some GAMs. The *k* of an outlier whose contribution was calculated separately is 0 (see :ref:`technical-bayesian-comparison`).
   * - ``loo_flagged``
     - For the other models: 1 for the observations whose contribution to LOO-IC is doubtful
   * - ``p_waic_i``
     - Contribution of each observation to ``p_waic``. WAIC may be unreliable if some values exceed 0.4.

The interpretation of these criteria is described in :ref:`stat-comparison-of-bayesian-models`, and their computation in :ref:`technical-bayesian-comparison`.


Advanced functions
------------------

The following functions give access to the internal calculations, in order to verify a fit. They are not necessary in ordinary analyses.

.. function:: evaluate(model [, values as Table])

Calculates the log-likelihood of a model for given values of its parameters, or for the estimated values by default. The keys of ``values`` can be ``beta`` (list of coefficients), ``Sigma`` (list of covariance matrices, one per grouping factor), ``sigma``, ``nu``, ``theta_nb``,
``phi``, ``u`` (list of random effects) and ``refit_u`` (``true`` to optimize the random effects for the given parameters). For a REML fit, ``beta`` and ``u`` are not accepted.

The main key of the result is ``loglik``. The others are its components: ``laplace_nll``, ``cond_nll``, ``prior_nll``, ``log_det_Huu``, ``const_term``, ``reml_term``, ``u_refit``, ``laplace_method`` and ``u``. For a model fitted by
:ref:`quadrature <adaptive-quadrature>`, ``loglik`` is computed with the rule of the model, and the other keys describe the Laplace approximation.

.. code:: phon

   var m = fit("F1 ~ Vowel + (1 | Speaker)", data)
   print(evaluate(m)["loglik"], m.loglik)

------------

.. function:: polish(model)
              try_phase2(model)

Optimize a Student *t* model again, with stricter criteria or with all the parameters at the same time, in order to verify its convergence. The keys of the result are ``ok``, ``delta`` (improvement of the log-likelihood), ``loglik`` and ``message``.


References
----------

.. [HAR2024] Hartig, Florian. 2024. DHARMa: Residual Diagnostics for Hierarchical (Multi-Level / Mixed) Regression Models. R package version 0.4.7. https://CRAN.R-project.org/package=DHARMa.
