.. _stat-model-summary:

Model summary
=============

The **Summary** tab displays the results of the selected model, either as a report (the default) or as text. You can switch
between the two formats with the buttons on the right of the toolbar. The coefficients and their tests are the same in both, but
some information is only given in one of them: the intervals and the :ref:`tests of the terms <stat-tests-of-the-terms>` are in the report, and
the deviances and the correlations between random effects in the text. For a Bayesian model, the estimates are medians in the report, whereas the text gives the
mean, the mode and the median of each coefficient. To change the default format, use the option **Show model
results as** in the :ref:`preferences <preferences>`.

.. screenshot:: stat-summary
   :alt: The headline numbers and the fixed effects of a linear mixed model

   The report of the :ref:`mixed model of vowel height <stat-worked-example-formant-analysis-with-a-mixed-model>`.

Report
------

The report starts with a description of the model: its formula, the response, the method of estimation, the number of
observations, and the number of levels of each grouping factor. A badge indicates whether the model converged. If the fit raised
any :ref:`warnings <stat-fit-warnings>`, they are displayed at the top of the report.

The cards below provide an overview of the quality of the model:

- **R²** represents the proportion of variance explained by the model. For a mixed model, the *marginal* R² only includes the
  fixed effects, whereas the *conditional* R² also includes the random effects. See
  :ref:`Goodness of fit <stat-models-without-random-effects>` for its interpretation in the families other than Gaussian.
- **Typical error** is the residual standard deviation of a Gaussian model, in the unit of the response.
- The other families have one or two cards for their own parameters: **Scale** (:math:`\sigma`) and **Tail heaviness** (:math:`\nu`)
  for Student *t* models, **Overdispersion** (:math:`\theta`) for negative binomial models, and **Precision** (:math:`\varphi`) for beta models.
- **AIC**, **BIC** and the **log-likelihood** are used to :ref:`compare models <stat-model-comparison>`. They cannot be
  interpreted in isolation. Bayesian models display LOO-IC, WAIC and the log marginal likelihood instead.

The following tables depend on the type of model.

**Fixed effects.** Each row describes a coefficient. For a categorical predictor, the coefficient is the difference between a
level and the reference level (e.g. *i vs a*), which is indicated above the table. If the predictor has
:ref:`sum contrasts <stat-coding-of-factors>`, the coefficient is the deviation of a level from the mean of the levels instead
(e.g. *i vs mean*), and the text above the table indicates the level whose deviation is implied. If the predictor is involved in an
interaction, its coefficient is that of the reference level of the other factor (or of the mean of its levels, if this factor has
sum contrasts), or of the value zero of a numeric variable. In a
formula without an intercept, the coefficients of the first factor are the means of its levels instead. The plot in the
**Effect** column represents the estimate and its 95% interval. In a frequentist model, the effect is significant at the 5% level
if the interval does not cross the vertical line, which represents zero (see :ref:`stat-tests-of-the-fixed-effects` for the
computation of the *p*-values). In a Bayesian model, the interval is a credible interval and does not correspond to a
significance test (see :ref:`stat-summary-of-a-bayesian-model`).

.. _stat-tests-of-the-terms:

**Tests of the terms.** A factor with three levels or more has several coefficients, none of which tests the factor as a whole.
This table provides one test for each term of a frequentist model: the test that all the levels of a factor have the same mean, or
that an interaction is absent altogether. The table is displayed if the model contains a term with several coefficients or an
interaction. Each term is tested on average over the other factors, with equal weights, and at the mean of the other numeric
predictors. In ``F1 ~ Vowel * Gender``, the test of *Vowel* is therefore that of its main effect, averaged over the two genders,
whereas the coefficients of *Vowel* only describe the reference level of *Gender* with treatment contrasts. These tests do not
depend on the :ref:`coding of the factors <stat-coding-of-factors>` or on their reference levels. In a design that only
contains factors, they are known as type III tests. The statistic is an *F* ratio for linear models and Gaussian mixed models,
with Satterthwaite's degrees of freedom for the latter, and a Wald :math:`\chi^2` for the other models (see
:ref:`technical-joint-tests`). The method is that of ``joint_tests()`` in the R package ``emmeans``. Smooth terms have their own
table, and Bayesian models have no such table: in order to assess a term as a whole, :ref:`compare <stat-model-comparison>` the
model with a model that does not contain it. In a script, the table is returned by :func:`joint_tests`.

If a term overlaps strongly with other terms, a note below the fixed effects refers to the
:ref:`collinearity plot <stat-collinearity>` in the **Diagnostics** tab.

**Random effects.** The table contains the standard deviation of each random effect. In a model with random intercepts, it also
shows how the variation that remains after accounting for the fixed effects is divided between the grouping factors and
the residual. In a model of F1, for instance, a large share for the speakers means that their vowels are systematically higher
or lower.

**Smooth terms.** For a GAM, the table contains the effective degrees of freedom (EDF) and an approximate *p*-value for each
smooth. An EDF close to 1 indicates a straight line, and a higher value a more complex curve (see
:ref:`stat-generalized-additive-models`).

**Hyperparameters and priors.** These tables are specific to :ref:`Bayesian models <stat-summary-of-a-bayesian-model>`.

Text
----

The **R-style text** format is similar to the output of ``summary()`` in R. The coefficients of a factor are named after the variable and
the level, for example ``Vowel[i]`` (``Voweli`` in R), or ``Vowel[i-mean]`` with sum contrasts, which are described below the table, and significance codes are added to the *p*-values. The table of the
:ref:`tests of the terms <stat-tests-of-the-terms>` and the note about collinearity are displayed under the same conditions as in the report. Depending on the model, the text also contains the residual
standard error, the null and residual deviance or the correlations between random effects.

.. _stat-random-effects-of-each-group:

Random effects of each group
----------------------------

In a mixed model, check **Show random effects** to display the estimated deviation of each speaker (or any other group) from the
population, i.e. the *conditional modes*, also known as BLUPs. For instance, if the random intercept of a speaker is 25 Hz, the F1
of this speaker is about 25 Hz higher than that of an average speaker, all other things being equal. These values are useful
to identify atypical speakers. In a script, they are returned by :func:`get_random_effects`.

Note that these estimates are drawn toward zero, especially if there are few observations for the speaker. They are
therefore less extreme than the raw means.

Export
------

**Copy** copies the summary as text, or the report as an image. **Save as** saves the summary as text, its tables in
LaTeX (the coefficients, the tests of the terms, the random effects and the smooth terms), or the report as a PDF, SVG, PNG or TIFF file (see :ref:`figure-formats`).
