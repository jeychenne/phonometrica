.. _stat-model-summary:

Model summary
=============

.. screenshot:: stat-summary
   :alt: The headline numbers and the fixed effects of a linear mixed model

   The report of a linear mixed model.

The Summary tab displays detailed results for the selected model. It can show them in two ways, with the switch on the
right of the tab's bar:

- **Report** (the default): a formatted summary. At the top, the model's name and kind (linear model, linear mixed
  model...), its formula, whether it converged, and the main facts: response (with its :ref:`unit <units>`), outcome,
  estimation method, number of observations and of levels of each grouping factor. Then:

  - **Headline numbers**: R² (marginal and conditional for mixed models), the typical error (residual standard
    deviation), AIC with BIC, and the log-likelihood; for Bayesian models, LOO-IC, WAIC and the log marginal likelihood.
  - **Fixed effects**: a table with readable term names (``vowel  i vs a`` rather than ``vowel[i]``, with the
    reference levels given once in the caption), the estimate, its 95% interval, an **effect plot** that shows each
    estimate and its interval on a common axis (the vertical line is zero, i.e. no effect), the standard error, the
    test statistic (*t* or *z*, see :ref:`Tests of the fixed effects <stat-tests-of-the-fixed-effects>`), for Gaussian mixed models the degrees of freedom of
    the *t* test, and the *p*-value as a colored chip (highlighted when *p* < .05). The intervals use the same
    reference as the test: the *t* quantile with the coefficient's degrees of freedom, or ±1.96 standard errors for a
    *z* test. Non-significant effects are shown in gray. Hover over a value for more detail.
  - **Smooth terms**, **random effects** (for random intercepts, the share of the variance due to each grouping
    factor and to the residual), and, for Bayesian models, **hyperparameters** and **priors**.
  - A warning banner with the warnings of the fit, whenever there are any: non-convergence (with its reason), a
    boundary (singular) fit, a random slope that the design does not identify, a Student *t* :math:`\nu` on a
    bound, a request for REML that was fitted by ML, the summary of a multistart fit.

- **R-style text**: the classic plain-text summary, similar to R's ``summary()``:

  - **Coefficient table**: estimated coefficients, standard errors, test statistics, and *p*-values with
    significance codes. The headings name the reference distribution of the tests (see :ref:`Tests of the fixed
    effects <stat-tests-of-the-fixed-effects>`): ``t value`` and ``Pr(>|t|)`` for Gaussian models (linear models, Gaussian GAMs, and Gaussian mixed
    models, these with a ``df`` column), ``z value`` and ``Pr(>|z|)`` for every other family, the Student *t*
    included.
  - **Goodness of fit**: AIC, BIC, and log-likelihood.
  - **Gaussian models**: residual standard error, R², and adjusted R² (see :ref:`Models without random effects <stat-models-without-random-effects>`).
  - **Binomial, Poisson and negative binomial models without random effects**: the null deviance and the residual
    deviance with their degrees of freedom, as R's ``summary.glm``.
  - **Smooth terms** (GAM): a separate table showing effective degrees of freedom (EDF),
    reference degrees of freedom, test statistic (*F* for Gaussian models, χ² for the other
    families), and approximate *p*-value for each smooth, computed as in mgcv's ``summary.gam``
    (Wood 2013a for splines, Wood 2013b for ``bs=re`` terms).
  - **Random effects** (mixed models): variance and standard deviation for each random term,
    plus the covariance structure (correlations between random slopes).
  - **Pseudo R²** (mixed models): Nakagawa & Schielzeth (2013) marginal and conditional R², with random slopes
    as in Johnson (2014) and the distribution-specific variances of Nakagawa, Johnson & Schielzeth (2017).
    The marginal R² measures the proportion of variance explained by fixed effects alone;
    the conditional R² measures the proportion explained by both fixed and random effects.
    Computed for all families (Gaussian, Binomial, Poisson, Negative binomial, Student *t*)
    using the appropriate distribution-specific variance.

Both show the same numbers. The choice applies to the Summary and Comparison tabs of the view; to open new analyses
with the R-style text, change **Show model results as** in the :ref:`preferences <preferences>` (Statistics
page).

The bar of the tab also provides:

- **Copy**: copy the summary as text, or the report as an image.
- **Save as**: save the summary as text, as a LaTeX table (the coefficient table), or the report as a PNG image.
- **Show random effects**: (enabled only for mixed-effects models) when checked, the summary
  includes a table of conditional modes (BLUPs) for each grouping factor. Each row shows one
  level of the grouping variable (e.g. one speaker) and the estimated deviation from the
  population mean for each random term (intercept, slopes).

  Conditional modes are best linear unbiased predictors (BLUPs) of the random effects, also
  known as *ranef* in R's lme4 terminology. They represent each group's estimated deviation
  from the population-level fixed effects. For example, a positive random intercept for
  speaker *A* means that speaker *A*'s response is estimated to be higher than the population
  mean, after accounting for the fixed effects.

  .. note::

     Conditional modes are shrinkage estimates: they are pulled toward zero relative to
     simple group-level means, with more shrinkage for groups with fewer observations or
     higher residual variance. This is a desirable property — it reduces overfitting to
     small groups.
