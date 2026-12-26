.. _analysis-view:

Statistical analysis
====================

Phonometrica provides a dedicated environment for fitting, comparing and interpreting statistical models. To create an
analysis, open a concordance or a dataset and click **Analyze**. The analysis can be saved in a ``.phon-analysis`` file,
which contains the models and can be reopened from the project.

.. screenshot:: analysis
   :alt: The formula at the top, the columns and the models on the left, the summary of a model on the right

   A (simplistic) mixed model of vowel height.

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

Suppose that a concordance contains the first formant (*F1*) of a large number of vowels produced by several speakers, along
with columns for the vowel (*Vowel*), the speaker (*Speaker*) and their sex (*Sex*). A typical analysis proceeds as follows:

1. **Data.** Open the concordance, use **Filter** to exclude implausible measurements and click **Subset** to create a new table
   from the remaining rows (see :ref:`Concordances <concordance-view>`). This step is necessary because models are always fitted
   to the whole table, even if a filter is applied. Then click **Analyze** in the new table.
2. **Formula.** Right-click *F1* in the list of columns and choose *Set as response*. Double-click *Vowel* and *Sex* to add
   them as predictors, then right-click *Speaker* and choose *Add as grouping factor*. The formula is now
   ``F1 ~ Vowel + Sex + (1 | Speaker)``: the last term is a random intercept, which accounts for the fact that some
   speakers have a higher F1 than others.
3. **Fit.** Make sure that the outcome is **Continuous** and click **Fit**. The **Summary** tab displays the results.
4. **Diagnostics.** Open the **Diagnostics** tab and check that the model provides an adequate description of the data.
5. **Comparison.** Fit a second model without *Sex*, select both models and click **Compare…** to test whether this predictor
   improves the model.
6. **Post-hoc tests.** In the **Post-hoc** tab, compare the levels of *Vowel* to determine which vowels differ from each other.

.. _stat-model-builder:

Model builder
-------------

The following settings are available above the results:

- **Formula**: the specification of the model, in the syntax of R (e.g. ``F1 ~ Vowel + Sex``). See
  :ref:`Formulas <stat-formulas>`.
- **Outcome**: the type of the response variable (see the table below).
- **Estimation**: **Frequentist** (the default) or **Bayesian** (see :ref:`Bayesian models <stat-bayesian-models>`).
- **Fit**: fits the model and adds it to the list of models. You can also press ``Enter`` in the formula field.
- **Fitting options** (|settings|): the default type of estimation, the maximum number of iterations and the method used to
  estimate :ref:`mixed models <stat-maximum-likelihood-and-reml>` and :ref:`GAMs <stat-smoothing-parameters>`.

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
     - Number of schwas deleted by each speaker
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
   * - *Set reference level...*
     - Choice of the level with which the others are compared. By default, this is the first level in the order of the
       character codes
   * - *Set contrasts...*
     - Comparison of the levels of a factor with the reference level (treatment contrasts, the default) or with the mean of the levels
       (sum contrasts; see :ref:`stat-coding-of-factors`). The variables with sum contrasts are marked *sum* in the list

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

The results of Phonometrica are systematically compared with those of R packages (see :ref:`Validation <stat-validation>`).
Their degree of maturity depends on the type of model:

- **Regression and mixed models** can be reported as they are.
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


.. |settings| image:: ../../icons/settings.svg
   :width: 16px
   :height: 16px
