.. _analysis-view:

Statistical analysis
====================

Phonometrica provides a dedicated environment for fitting and comparing statistical models.
To open an analysis, create one from a concordance or dataset using the **Analyze** command,
or open an existing ``.phon-analysis`` file. The analysis view is divided into four areas:
a **toolbar** for the analysis as a whole, a **model builder** for entering formulas, a **left panel** with column and
model lists, and a **right panel** with tabs for results, model comparisons, post-hoc tests, diagnostics, effects and
exploratory plots.

.. screenshot:: analysis
   :alt: The formula at the top, the columns and the models on the left, the summary of a model on the right

   A mixed model of vowel height.

How far to trust the results
----------------------------

- **Regression and mixed models** of every family can be reported as they are. They are compared with ``lm``, ``lme4``,
  ``glmmTMB`` and ``MASS``.
- **Generalized additive models** are compared with ``mgcv`` in the same way, but they are newer: check them in R before you
  publish.
- **Bayesian models** are fitted by fast approximations, not by sampling, and are compared with ``brms``. Models with one or
  two random terms and two or three correlated effects per group can be reported as they are. A few kinds of model need
  confirmation with ``brms``, and models with many correlated random effects per group are out of reach: see
  :ref:`bayesian-range`.

For all but the Bayesian models, :ref:`Export to R <stat-exporting-an-analysis-to-r>` writes a script that refits every model
in R and prints both sets of estimates side by side. :doc:`validation` describes the comparisons. If you find a discrepancy,
please report it, with a dataset and a formula if you can.

.. _stat-toolbar:

Toolbar
-------

The toolbar at the top of the view applies to the whole analysis:

- |save| **Save analysis**: save the analysis (``Ctrl+S``).
- **Export to R…**: write the data and an R script that refits all the models in R. See
  :ref:`Exporting an analysis to R <stat-exporting-an-analysis-to-r>`.
- **Help** (|help|): opens this page.

The commands that concern one result (copying or saving a summary or a comparison) are in the bar of the corresponding
tab, and those that concern one model are in the menu of the Models panel.

.. _stat-model-builder:

Model builder
-------------

The model builder, under the toolbar, contains the following elements:

- **Formula**: an editable text field where you enter your model formula using R-style syntax
  (e.g. ``F1 ~ vowel + context``). Press Enter or click **Fit** to fit the model.
- **Outcome**: a drop-down menu to select the type of response variable: Continuous (for
  measurements such as formant frequencies or durations), Continuous (robust) (for continuous
  measurements that may contain outliers, such as formant values with tracking errors),
  Binary (for binary outcomes such as
  present/absent), Count (for count data), Overdispersed count (for count data with extra
  variability), or Proportion (for values strictly between 0 and 1). Hover over each option
  to see the corresponding statistical family and link function.
- **Fit**: fits the model described by the current formula and outcome type. The fitted model is
  added to the model list.
- **Estimation**: a switch between **Frequentist** (maximum likelihood with Wald-based *p*-values,
  the default) and **Bayesian** (approximate Bayesian inference with weakly informative priors,
  reporting posterior means, credible intervals, and probability of direction). See
  :ref:`Bayesian models <stat-bayesian-models>`.
- **Fitting options** (|settings|): a gear-icon popup with additional controls — default
  estimation type, maximum number of optimizer iterations, and (for Gaussian linear mixed
  models) the choice between **ML** and **REML**. See :ref:`Maximum likelihood and REML <stat-maximum-likelihood-and-reml>`
  below.

.. _stat-columns-panel:

Columns panel
-------------

The left panel lists all the columns available in the source data; their number is shown beside the heading. Each
column shows its type (**#** for numeric columns, **Aa** for categorical ones) and, on the right, its
:ref:`unit <units>` or its number of levels. When the data has more than eight columns, a **Filter columns** field
above the list shows only the columns whose name contains what you type.

- **Double-click** a column to add it as a fixed-effects predictor.
- **Right-click** a column to open a context menu with the following options:

  - *Set as response*: place this column on the left-hand side of the formula.
  - *Remove from formula*: remove this variable from the formula.
  - *Add as predictor*: add as a fixed-effects term.
  - *Add with main effects and interaction*: create an ``a * b`` term with another variable already in the formula.
  - *Add interaction only with...*: create an ``a:b`` interaction term without adding main effects.
    Without its main effects, a factor in the interaction gets one column per level (see
    :ref:`How a formula is read <how-a-formula-is-read>`): with a covariate this gives one slope per level (``x:a``); with
    two factors and an intercept the columns overlap with the intercept, and the fit asks
    you to remove the intercept (``0 + a:b``) or to add the main effects.
  - *Add as smooth*: (numeric columns only) add a smooth term ``s(x)`` with preset or custom *k*.
    A submenu offers *with by variable* to create ``s(x, by=factor)`` terms.
  - *Add as grouping factor*: add a random intercept ``(1 | group)`` for mixed-effects models.
  - *Add as nested grouping factor in...*: (submenu) for an inner factor like ``classroom``,
    nest it inside an existing grouping factor like ``school``. Appends a term
    ``(1 | school:classroom)`` to the formula, leaving any existing ``(1 | school)`` term
    in place. The combined model is equivalent to lme4's ``(1 | school/classroom)``.
    The submenu lists existing top-level grouping factors; synthetic groups already
    nested are not offered (edit the formula directly to extend such a chain).
    If the outer term carries random slopes, e.g. ``(1 + time | school)``, the slopes
    are *not* propagated onto the synthetic group — to do that, edit the formula by
    hand to use the slash form.
  - *Add smooth for grouping*: (categorical columns only) add a penalized random intercept
    ``s(group, bs=re)`` for use in GAM models.
  - *Add smooth for random slope in...*: (categorical columns only) add a penalized random
    slope ``s(group, by=numeric, bs=re)`` for use in GAM models. A submenu lists the
    available numeric columns as slope variables.
  - *Add correlated slope in...*: add this variable as a random slope inside an existing random term
    (e.g. ``(1 + a | speaker)``).
  - *Add independent slope in...*: add this variable as a random slope in a new random term
    for the same group (e.g. ``(0 + a | speaker)``).
  - *Set reference level...*: (categorical columns only) choose which level is used as the
    reference for treatment contrasts. By default, the first level in the order of the
    character codes is used (uppercase before lowercase). Setting a reference level also
    makes a column that is mostly numbers a factor (see :ref:`How a formula is read <how-a-formula-is-read>`).

The columns that are currently used in the formula have their name in bold and a check mark on the right.

.. _stat-models-panel:

Models panel
------------

Below the columns panel, the **Models** list shows all fitted models (their number is shown beside the heading), as
cards: the model's name, the terms it adds
to the previous model, its formula, and a summary line (family, estimation method, AIC). Clicking a model displays its
summary, diagnostics and effects. You can select multiple models using Ctrl+click or Shift+click.

- **Compare…**: compare the selected models (or all models if fewer than two are selected). See :ref:`Model comparison <stat-model-comparison>`
  below.
- **⋯**: a menu with **Rename…**, **Delete** and **Add to data…** (append fitted values or residuals of the selected
  model to the source data).

Right-clicking a model gives further commands: **Refit**, **Rename…**, **Add to data…** and
**Delete**.

.. _stat-tips:

Tips
----

- Use the **Outcome** dropdown to match your response variable: Continuous for measurements
  (e.g. formant frequencies, durations), Continuous (robust) for measurements that may contain
  outliers or tracking errors, Binary for binary outcomes (e.g. correct/incorrect),
  Count or Overdispersed count for count data, or Proportion for values between 0 and 1
  (e.g. voicing ratios, coarticulation indices, rates of realization). If your proportion
  data include exact 0s or 1s, consider a small adjustment (e.g. squeezing toward 0.5 by
  a tiny amount) before fitting, or use Binary as an alternative.
- Start with a simple model and build up complexity. Use **Compare** to test whether
  additional terms improve the fit.
- Check the **Diagnostics** tab after fitting. Poor residual patterns suggest the model
  may need a different outcome type, additional predictors, or data transformation.
  For Bayesian fits, the **Posterior Predictive Check** plot is a quick eye-ball test
  of whether the response family captures the shape of your data — useful before
  trusting the coefficient table.
- For vowel formant plots, choose **Formant chart** as the **Plot** in the Explore tab. This reverses
  both axes (F1 × F2 convention) and renames the X / Y slots to F2 / F1 as a reminder. The
  legacy *Formant* checkbox is still available when the plot type is plain Scatter, for the
  occasional case where you want a formant-style scatter with custom overlays.
- When fitting a GAM with speaker or item effects, use ``s(speaker, bs=re)`` rather than
  a fixed effect for the grouping variable. This estimates the between-group variance and
  shrinks group estimates toward the population mean, reducing overfitting — especially
  when some groups have few observations. If the effect of a covariate varies by speaker,
  add a random slope: ``s(speaker, by=duration, bs=re)``.
- After fitting a model with a categorical predictor, switch to the **Post-hoc** tab to
  see which levels differ from each other. The Holm adjustment (default) controls the
  family-wise error rate while being more powerful than Bonferroni.
- For interaction models (e.g. ``F2 ~ frequency * group``), use **slopes of** in
  the Post-hoc tab to test whether the slope of a continuous variable differs across groups.
- For mixed-effects models, check **Show random effects** in the Summary toolbar to inspect
  the conditional modes (BLUPs) for each speaker, item, or other grouping factor. Large
  deviations from zero may indicate influential groups worth investigating.

.. _stat-worked-example-formant-analysis-with-a-mixed-model:

Worked example: formant analysis with a mixed model
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

Suppose you have a concordance with formant measurements (F1, F2) for several vowels produced
by multiple speakers, along with metadata columns for *vowel*, *gender*, and *speaker*.

1. **Prepare the data**: in the concordance view, use **Metric column** to compute z-scores
   on F1 grouped by speaker, then filter out rows where the absolute z-score exceeds 3 to
   remove outliers. Click **Subset** to create a clean dataset.

2. **Open the analysis**: click **Analyze** in the concordance or dataset toolbar. The analysis
   view opens with the formula bar at the top and the column list on the left.

3. **Build the formula**: right-click on *F1* and choose *Set as response*. Double-click on
   *vowel* and *gender* to add them as fixed effects. Right-click on *speaker* and choose
   *Add as grouping factor* to add a random intercept ``(1|speaker)``. The formula bar now
   reads ``F1 ~ vowel + gender + (1|speaker)``.

4. **Fit the model**: make sure the Outcome dropdown is set to **Continuous** and click **Fit**.
   The Summary tab displays the fixed-effects coefficients, the random-effects variance, and
   goodness-of-fit statistics.

5. **Check diagnostics**: switch to the **Diagnostics** tab and select *Scaled Residuals vs Predicted*.
   The points should be scattered uniformly between 0 and 1 with no pattern, and the three
   quantile lines should stay flat. Check the residual tests below the plot: the uniformity and
   outlier tests should be non-significant if the model is well specified (the dispersion card
   has no verdict for a Gaussian model).

6. **Post-hoc comparisons**: switch to the **Post-hoc** tab and compare *vowel*. The first card shows the
   estimated marginal mean of F1 for each vowel; the second shows all pairwise contrasts with Holm-adjusted
   *p*-values.

7. **Compare models**: fit a second model without *gender* (``F1 ~ vowel + (1|speaker)``), then
   select both models in the Models panel and click **Compare…** to run a likelihood ratio test.

This same workflow applies to other response types: select **Binary** for a logistic model
of categorical outcomes, **Overdispersed count** for count data with extra variability (e.g.
frequency of schwa deletion per speaker), or **Proportion** for voicing ratios or similar
bounded continuous measures.


.. |save| image:: ../../icons/save.svg
   :width: 16px
   :height: 16px

.. |help| image:: ../../icons/circle-help.svg
   :width: 16px
   :height: 16px

.. |settings| image:: ../../icons/settings.svg
   :width: 16px
   :height: 16px
