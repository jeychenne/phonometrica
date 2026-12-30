.. title:: Model diagnostics and residual plots
.. meta::
   :description: Check a regression model, a mixed model or a GAM with scaled residuals, plots and tests before you interpret its estimates.

.. _stat-diagnostics:

Diagnostics
===========

Before interpreting the estimates of a model, it is important to make sure that the model provides an adequate
description of the data. The **Diagnostics** tab offers several plots and tests for this purpose. To use it, select a model
in the list of models, open the tab and choose a plot in the **Plot** menu.

Although the most useful plot depends on the model, the following two are a good place to start, since they can be
interpreted in the same way for every type of outcome:

1. **Scaled Residuals Q-Q** helps you assess whether the type of outcome is appropriate for the response.
2. **Scaled Residuals vs Predicted** helps you detect a missing predictor or a missing interaction.

.. screenshot:: stat-diagnostics
   :alt: The quantile plot of the scaled residuals of a model of vowel duration, which leaves the diagonal, above three test results

   A linear mixed model of vowel duration (in ms). The points are far from the diagonal, which indicates a poor fit.

Recall that a *residual* is the difference between an observed value and the value predicted by the model. In the
residual plots and the Q-Q plots, each point represents one observation: if you click a point, the corresponding row is
selected in the source data table. This is particularly useful to track down measurement errors.

Common patterns
---------------

The table below lists the most common patterns, along with their likely cause and a possible remedy.

.. list-table::
   :header-rows: 1
   :widths: 36 32 32

   * - Pattern
     - Likely cause
     - Remedy
   * - The points of the Q-Q plots bend away from the diagonal, and most of the large residuals are positive
     - Skewed response, as is often the case with durations
     - Use the logarithm of the response (see :ref:`Transformations <transform>`)
   * - A few points are very far from all the others
     - Measurement errors, for example formant tracking errors
     - Click the points and correct the values, or use the **Continuous (robust)** outcome
   * - The spread of the residuals increases with the fitted values
     - Variability that increases with the mean
     - Use the logarithm of the response
   * - The middle line of **Scaled Residuals vs Predicted** is curved or tilted
     - Missing predictor or interaction, or non-linear effect
     - Add the missing term, or use a :ref:`smooth <stat-generalized-additive-models>`
   * - The verdict of the dispersion test is *Overdispersion*
     - Counts that vary more than the **Count** outcome allows
     - Use the **Overdispersed count** outcome
   * - The first bars of **Residual ACF** exceed the dashed lines
     - Correlation between successive measurements in a trajectory
     - Add :ref:`AR(1) residuals <ar1-residuals>`
   * - A bar of **Collinearity** exceeds 10
     - Predictors that are strongly correlated
     - Interpret their separate effects with caution (see :ref:`stat-collinearity`)

The model of vowel duration shown above illustrates the first pattern. If we use the logarithm of the duration instead,
the points move much closer to the diagonal: the distance *D* reported by the uniformity test drops from 0.208 to 0.065.
It must be noted, however, that the test is still significant. This is hardly surprising, since even small departures from
the model reach significance in a large data set (here, 14,223 vowels). In such cases, the size of the departure is more
informative than the *p*-value.

Types of plots
--------------

Residuals vs Fitted
~~~~~~~~~~~~~~~~~~~

This plot displays the residuals, in the unit of the response, as a function of the values predicted by the model. If the
model is adequate and the outcome is **Continuous**, the residuals form a horizontal band of constant height around zero.
For binary responses and counts, by contrast, raw residuals form bands or fan out even if the model is correct. The scaled
residuals should therefore be preferred for these outcomes.

.. screenshot:: stat-residuals
   :alt: Residuals of vowel duration: a dense band just below zero and a long tail of large positive residuals

   Residuals of the model of vowel duration. The many small negative residuals and the long tail of positive residuals are
   typical of a skewed response. Each column of points corresponds to a combination of vowel and speaker.

Normal Q-Q
~~~~~~~~~~

This plot compares the standardized residuals with the values expected under a normal distribution. If the points are
close to the diagonal, the **Continuous** outcome is appropriate. Small departures at both ends are common and seldom
problematic, whereas a curve or an S shape in the middle of the plot deserves attention. This plot is not informative for
the other outcomes.

.. _stat-scaled-residuals:

Scaled residuals
~~~~~~~~~~~~~~~~

Since raw residuals are difficult to interpret for binary responses and counts, Phonometrica also provides *scaled
residuals*, which have the same interpretation for all models. The method follows the R package DHARMa (Hartig, 2024):
1,000 data sets are simulated from the model, and each observed value is ranked among its simulated values. A scaled
residual of 0 means that the observed value is lower than all the simulated values, 0.5 that it lies in the middle, and
1 that it is higher than all of them. If the model is correct, the values between 0 and 1 are approximately equally likely. The
match is not exact, because the parameters of the model are estimated from the same data.

There are two plots of the scaled residuals:

- In **Scaled Residuals Q-Q**, the points should follow the diagonal.
- In **Scaled Residuals vs Predicted**, the points should be spread evenly over the whole plot. The three solid lines
  represent the quartiles of the residuals, from the lowest to the highest prediction, and should remain close to the
  dashed lines at 0.25, 0.5 and 0.75. They are only drawn if there are at least 30 observations.

In a mixed model, the data sets are simulated for the same speakers (or the same levels of any other grouping factor): the
estimated random effects are kept. As a result, each observation is compared with the values expected for its own speaker,
and an inappropriate outcome is not hidden by the differences between speakers. In a script, the data sets can also be
simulated for new speakers (see :func:`dharma`), which makes it possible to assess the distribution of the random effects as well.

Residual ACF
~~~~~~~~~~~~

This plot is available for frequentist :ref:`GAMs <stat-generalized-additive-models>`. It represents the autocorrelation
function of the residuals, i.e. the correlation between residuals that are 1, 2, 3... rows apart (the *lag*). If the series are known,
only the pairs of residuals that belong to the same series are used: this is the case for a model with AR(1) residuals, and for a concordance in long layout,
in which each match is a series. In any other data table, the last rows of a series are also compared with the first rows of the next one, as in
the function ``acf()`` of R, and the correlation at lag 1 is then slightly underestimated (e.g. 0.54 instead of 0.60 with series of 10 rows). Successive
measurements of a formant or of f0 are usually correlated, and if a GAM ignores this correlation, its *p*-values are too
small. If the first bars exceed the dashed lines, :ref:`AR(1) residuals <ar1-residuals>` should be added to the model. The
plot then displays the correlation that remains after this correction.

.. screenshot:: stat-residual-acf
   :alt: Autocorrelation of the residuals of a GAM: above 0.5 at lag 1, then falling to zero by lag 5

   A GAM of formant tracks without AR(1) residuals. Neighboring measurements are strongly correlated.

.. _stat-collinearity:

Collinearity
~~~~~~~~~~~~

Two predictors are *collinear* if they are strongly correlated, for instance the duration of a vowel and the speech rate. In
such a case, the data contain little information about the effect of each predictor when the other one is held constant, and
the standard errors of both coefficients increase. The *variance inflation factor* (VIF) measures this increase. A VIF of 1
means that a term is unrelated to the other terms of the model, and a VIF of 9 that its standard error is three times larger
(the square root of 9) than if this were the case.

The plot displays one bar for each term, and two dashed lines at 5 and 10. These limits are widely used, but they are only
conventions. The table below the plot contains the following columns:

- **df** is the number of coefficients of the term. A factor with five levels has a single VIF, which covers its four coefficients
  (see :ref:`technical-collinearity`).
- **SE factor** is the square root of the VIF.
- **As coded** is only displayed if the model contains an interaction (see below).
- **Main source** is displayed if a VIF is 5 or more. It is the term whose removal would lower this VIF most.

**Interactions.** In a model such as ``F1 ~ Duration * F0``, the VIFs that are calculated from the coefficients are usually very
high, even if the two predictors are unrelated. This is hardly surprising: the coefficient of *Duration* is its effect when *F0* is
equal to 0 Hz, which is far from all the observations, and the product of the two predictors is therefore correlated with each of
them. The same is true, to a lesser extent, of factors with treatment contrasts, whose coefficients describe the
reference level of the other factor. This inflation depends on the coding of the predictors, and it does not indicate any problem
with the data. For this reason, Phonometrica calculates the VIFs at the mean of the numeric predictors and on average over the
levels of the factors, as for the :ref:`tests of the terms <stat-tests-of-the-terms>`. An interaction does not inflate these
values by itself. The usual values, which most programs report, are given in the column **As coded**. If they are high while the VIFs
are low, no correction is needed. :ref:`Centering <transform>` the numeric predictors makes the coefficients easier to
interpret, but it changes neither the predictions nor the test of the interaction.

**Remedies.** A high VIF is not in itself a reason to remove a predictor. The estimates are not biased, and the predictions within
the range of the data are not affected. If the purpose of the predictor is only to control for a source of variation, its VIF
can be ignored. If, on the other hand, the effect of each predictor is of interest, collinearity means that the data do not
allow us to separate them with precision. More data, or a design in which the two predictors vary independently, are the only real
solution. When two predictors measure the same property, however, it is reasonable to keep only one of them. Finally, a high
VIF for an interaction can indicate that some combinations of its variables have few observations.

If a VIF is 10 or more, a note is displayed below the table of the fixed effects in the :ref:`summary <stat-model-summary>`
of the model. In a GAM, only the parametric terms are compared: their overlap with the smooth terms is not measured. In a
Bayesian model, the VIFs are calculated from the posterior distribution of the coefficients, and informative priors lower
them. The plot is not available if the model has fewer than two terms, or if it has no intercept (unless a factor takes its
place). In a script, the values are returned by :func:`vif`.

Plots for Bayesian models
~~~~~~~~~~~~~~~~~~~~~~~~~

Two additional plots are available for Bayesian models: the
:ref:`posterior predictive check <stat-posterior-predictive-check>` and the
:ref:`posterior densities <stat-posterior-densities>`.

.. _stat-residual-tests:

Statistical tests
-----------------

The plots of the scaled residuals are accompanied by three tests, whose results are displayed in cards below the plot. The
verdict is green if the test detects no problem, and amber if it is significant (*p* < .05).

Uniformity
   This test assesses whether the scaled residuals are evenly distributed between 0 and 1. *D* is the largest distance
   between the points of the Q-Q plot and the diagonal. The test is sensitive to most problems with the shape of
   the response.

Dispersion
   This test compares the variability of the response with the variability predicted by the model. A ratio above 1 indicates
   overdispersion, and a ratio below 1 underdispersion. The test is only informative for the **Count** outcome; for the
   other outcomes, the card displays the ratio without a verdict.

Outliers
   This test compares the number of extreme observations with the number expected under the model. An excess of outliers may
   be due to measurement errors or to an inappropriate outcome. Conversely, if there are fewer outliers than expected,
   the model predicts more variability than there is in the data.

These results call for a few words of caution. First, the absence of a significant result does not prove that the model is
correct: the tests are conservative, and they are not sensitive to missing predictors, which are easier to detect in the plot
against the predictions. Second, a significant result does not necessarily invalidate the model, especially if there are
thousands of observations. Finally, a *p*-value close to .05 may depend on the simulations. Phonometrica always uses the same
random seed, so that your results are reproducible, but you can try other seeds in a script (see :func:`dharma`).

If the model has too many coefficients with respect to the number of observations, for instance because of a factor with
hundreds of levels, the tests are not reliable and the cards display a note instead of a verdict. In this case, consider
treating this factor as a random effect. Random effects also count as coefficients, but only in part, since their estimates
are pulled towards zero. If the note appears for a mixed model with few observations per speaker or per word, the function
:func:`dharma` provides tests that remain reliable, with the option ``random_effects = "unconditional"``. They are, however,
much less sensitive. Likewise, if the fit itself raised a warning, for example because the
model did not converge, the warning is displayed above the cards and should be dealt with first.

Export
------

The **Colors…** button allows you to choose the colors of the plots (see :ref:`Colors <stat-plot-colors>`).
The **Save as** menu saves the plot as a PDF, SVG, PNG or TIFF file (see :ref:`figure-formats`). It can also copy a script that
reproduces the plot with the function :func:`plot`. The **Detach** button opens the plot in a separate window, which can be
resized.

.. seealso::

   :ref:`technical-scaled-residuals` describes the computation of the residuals and of the tests, and
   :ref:`validation-dharma` compares them with those of the R package DHARMa.
