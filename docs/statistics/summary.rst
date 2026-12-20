.. _stat-model-summary:

Model summary
=============

The **Summary** tab displays the results of the selected model, either as a report (the default) or as text. You can switch
between the two formats with the buttons on the right of the toolbar. Both contain the same values. To change the default format,
use the option **Show model results as** in the :ref:`preferences <preferences>`.

.. screenshot:: stat-summary
   :alt: The headline numbers and the fixed effects of a linear mixed model

   The report of a linear mixed model.

Report
------

The report starts with a description of the model: its formula, the response, the method of estimation, the number of
observations, and the number of levels of each grouping factor. A badge indicates whether the model converged. If the fit raised
any :ref:`warnings <stat-fit-warnings>`, they are displayed at the top of the report.

The cards below provide an overview of the quality of the model:

- **R²** represents the proportion of variance explained by the model. For a mixed model, the *marginal* R² only includes the
  fixed effects, whereas the *conditional* R² also includes the random effects.
- **Typical error** is the residual standard deviation, in the unit of the response.
- **AIC**, **BIC** and the **log-likelihood** are used to :ref:`compare models <stat-model-comparison>`. They cannot be
  interpreted in isolation. Bayesian models display LOO-IC, WAIC and the log marginal likelihood instead.

The following tables depend on the type of model.

**Fixed effects.** Each row describes a coefficient. For a categorical predictor, the coefficient is the difference between a
level and the reference level (e.g. *i vs a*), which is indicated above the table. The plot in the **Effect** column represents
the estimate and its 95% interval. If the interval does not cross the vertical line, which represents zero, the effect is
significant at the 5% level. See :ref:`stat-tests-of-the-fixed-effects` for the computation of the *p*-values.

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

The **R-style text** format is similar to the output of ``summary()`` in R. The coefficients are named as in R, for example
``Vowel[i]``, and significance codes are added to the *p*-values. Depending on the model, the text also contains the residual
standard error, the null and residual deviance or the correlations between random effects.

Random effects of each group
----------------------------

In a mixed model, check **Show random effects** to display the estimated deviation of each speaker (or any other group) from the
population, i.e. the *conditional modes*, also known as BLUPs. For instance, if the random intercept of a speaker is 25 Hz, the F1
of this speaker is about 25 Hz higher than that of an average speaker, all other things being equal. These values are useful
to identify atypical speakers.

Note that these estimates are drawn toward zero, especially if there are few observations for the speaker. They are
therefore less extreme than the raw means.

Export
------

**Copy** copies the summary as text, or the report as an image. **Save as** saves the summary as text, the coefficients as a
LaTeX table, or the report as a PDF, SVG, PNG or TIFF file (see :ref:`figure-formats`).
