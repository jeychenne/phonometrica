.. _stat-post-hoc-tests:

Post-hoc tests
==============

The Post-hoc tab provides estimated marginal means (EMMs) and pairwise contrasts for the
categorical factors in the selected model. This is the standard approach for post-hoc
analysis in linear and generalized linear models.

The bar at the top of the tab has **Copy** and **Save as** menus: copy the results as tab-separated text (to paste
into a spreadsheet), as LaTeX tables, or as an image of the report; save them as a text file, a LaTeX file, or a PNG
image.

.. screenshot:: stat-posthoc
   :alt: The estimated marginal mean of each vowel with its interval

   Estimated marginal means of the vowels.

Below it, the choices read like a sentence:

- **Compare**: the categorical variable whose levels are compared.
- **within**: a second factor, to compare the levels of the first one separately at each level of this one (e.g. the
  vowels within each gender). Leave as "(None)" to average over the other factors. The adjustment for multiple
  comparisons is then applied within each level of this factor: each level is a family of its own, as with a ``by``
  factor in emmeans (the **Pairs** tile counts the pairs of all the levels).
- **slopes of**: a numeric variable, to compare its slope at each level of the factor (emtrends mode, see below).
  Leave as "(None)" for estimated marginal means. With a **within** factor too, the slopes are compared at each level
  of the factor within each level of the **within** factor.
- **Adjustment**: the method used to correct *p*-values for multiple comparisons:

  - *Holm* (default): Holm's step-down procedure. Uniformly more powerful than Bonferroni
    while still controlling the family-wise error rate.
  - *Bonferroni*: multiply each *p*-value by the number of tests.
  - *None*: no adjustment (raw *p*-values).

- **Level**: the confidence level of the intervals (default: 0.95).

The results are shown as a report. Its heading names the comparison (e.g. *Comparisons of vowel*, with the model),
the corresponding ``emmeans`` specification, and how many pairs differ. Tiles below it give the number of levels, the
number of pairs, how many of them are significant, and the adjustment. If the fit carries a warning that makes its
standard errors doubtful (a model that is not well identified by the data, separated data, a fit that did not
converge, a standard error that could not be computed), the report repeats it above the tables; the tables are
computed all the same.

The levels come in the order Phonometrica gives them: the reference level first, then the others in the order of
their character codes (uppercase before lowercase, IPA characters after the Latin alphabet). A contrast "a − b" is
the mean of *a* minus the mean of *b*. R orders the levels of a factor by the rules of the language of the computer,
so R may print the same contrast as "b − a", with the opposite sign.

.. _stat-estimated-marginal-means:

Estimated marginal means
------------------------

EMMs are predictions of the model at each level of the target factor. Other categorical
factors in the model are balanced (equal weight across their levels), numeric covariates
are held at their means over the rows used in the fit, and the offset, if the model has one, is held at its mean
(as emmeans does; the caption gives its value). This ensures that the estimated means are not biased by
unequal sample sizes or covariate imbalances.

In a model with smooth terms the smooths are evaluated at the same point, as emmeans does on a ``gam``: the
covariate of ``s(x)`` at its mean (both covariates of ``te(x, z)`` or ``ti(x, z)`` at their means), a smooth
``s(x, by = f)`` with the curve of the level of *f* of the mean (averaged with equal weights over the levels of *f*
when the means average over *f*), and the random-effect smooths ``s(g, bs = "re")`` left out (a typical speaker, as
``predict()`` with ``re_smooths = "none"``). The mean of a level is then exactly ``predict()`` at that level and the
covariate means, and the contrasts of ``y ~ a + s(x, by = a)`` are the differences between the curves of the levels
at the mean of *x*. The slope of a covariate of a smooth (**slopes of**) is the derivative of the smooth at the mean
of the covariate. Against mgcv and emmeans fitted by REML, the means agree to about 2e-5 relative and the slopes to
3e-4, the difference between the smoothing parameters of the two programs; at the same smoothing parameters they
agree to rounding. (emmeans' ``emtrends()`` uses a forward difference whose error is of the order of its step: call
it with a small ``delta.var`` to compare.) The degrees of freedom are those of the coefficients, :math:`n -` EDF, for
a Gaussian model.

Some conventions differ from those of emmeans, and matter when comparing results:

- A numeric predictor with only two distinct values (a 0/1 code, say) is held at its mean, like any other numeric
  predictor. emmeans puts both values in the grid and averages over them, which amounts to its value halfway between
  the two. To compare with emmeans, call it with ``cov.keep = 0``, or code the predictor as a factor in both programs.
- In ``y ~ a + a:b`` the grid crosses every level of *a* with every level of *b*. emmeans treats *b* as nested in *a*
  and averages it within each level of *a*; ``nesting = NULL`` in emmeans gives Phonometrica's values.
- A polynomial in a covariate is fitted with a computed column, since functions are not allowed in formulas (for
  example a column ``x2`` holding the square of ``x``). The post hoc functions treat that column as a covariate of its
  own: they hold it at its own mean (the mean of the squares, not the square of the mean), and the slopes of ``x``
  are those of its linear term alone. Marginal means and slopes are therefore not meaningful for a covariate that
  also enters the model through a computed column.

The **Estimated marginal means** card lists, for each level of the factor (and of the **within** factor, if any):

- the **mean**: the estimated marginal mean on the response scale, with its unit if the response has one;
- its **confidence interval**, as numbers and as a bar on a common axis, so that the levels can be compared at a
  glance;
- its **standard error**.

For models with a non-identity link function (e.g. logistic or Poisson regression), the means are on the response
scale; hover over a mean to see its value on the link scale. The response-scale CIs are obtained by
back-transforming the link-scale CI endpoints through the inverse link function, which
produces asymmetric but more accurate intervals than the delta method.

.. _stat-emtrends-mode:

Emtrends mode
-------------

When a numeric variable is selected in **slopes of**, the tab switches to
*emtrends* mode. Instead of estimated marginal means, it computes the slope (trend) of
the selected continuous variable at each level of the factor, and, with a **within** factor, at each level of the
factor within each level of that factor (``emtrends(~ a | b, var = "x")``).

This is useful for testing whether a continuous effect differs across groups. For example,
with the model ``F2 ~ frequency * group``, comparing "group" with slopes of "frequency"
will estimate the slope of frequency for each group. The pairwise contrasts then test
whether these slopes differ significantly.

Trends are reported on the link scale. For Gaussian models with identity link, these are
the response-scale slopes (e.g. Hz per unit of frequency). For models with a log or logit
link, they represent the change in the linear predictor per unit of the trend variable
(e.g. change in log-odds per unit of frequency for logistic regression); the caption says so.

If the model has no interaction of the factor with the variable (``F2 ~ frequency + group``), the slope is the same
at every level by construction: the contrasts are 0 and have no test (their *p*-value is shown as NA, with a note).

.. _stat-pairwise-contrasts:

Pairwise contrasts
------------------

The **Pairwise contrasts** card shows all pairwise differences between levels, with:

- **Contrast**: the pair being compared (e.g. "a − i").
- **Difference**: the difference between the two EMMs (or trends) on the link scale.
- a bar showing the difference and its (unadjusted) interval on a common axis; the vertical line is zero, i.e. no
  difference.
- **SE**: the standard error of the contrast, accounting for the covariance between EMMs.
- **t** or **z**: the Wald test statistic: *t* for Gaussian models, with the residual degrees of freedom for a model
  without random effects and Satterthwaite's degrees of freedom of each contrast for a mixed model (as ``emmeans``
  with ``lmer.df = "satterthwaite"``; emmeans' own default for ``lmer`` fits is Kenward and Roger's method, which gives
  other degrees of freedom and, for a fit by maximum likelihood, larger standard errors); *z* for GLMs and the other
  mixed models.
- **p**: the *p*-value after adjustment for multiple comparisons.

Significant contrasts (*p* < .05) are shown in bold, with a filled mark and their *p*-value highlighted. The text
and LaTeX exports keep the full precision and add the usual significance codes
(\*\*\* < 0.001, \*\* < 0.01, \* < 0.05, . < 0.1).

.. _stat-mathematical-background:

Mathematical background
-----------------------

EMMs are computed following Searle, Speed & Milliken (1980), using the terminology
of Lenth (2016). For a model with fixed-effects coefficient vector :math:`\boldsymbol{\beta}`
and covariance matrix :math:`\mathbf{V}`, the EMM for each level is a linear function
:math:`\mathbf{L}\boldsymbol{\beta}` where :math:`\mathbf{L}` is a prediction matrix (the
"reference grid"). Standard errors are obtained from

.. math::

   \mathrm{SE} = \sqrt{\mathrm{diag}(\mathbf{L}\,\mathbf{V}\,\mathbf{L}^{\top})},

and confidence intervals use the appropriate :math:`t` or :math:`z` quantiles: for a Gaussian mixed model, the
:math:`t` quantile with Satterthwaite's degrees of freedom of that row's linear function
:math:`\mathbf{l}^{\top}\boldsymbol{\beta}` (see :ref:`Tests of the fixed effects <stat-tests-of-the-fixed-effects>`), so that each EMM, contrast and trend
has its own degrees of freedom; for a linear model, the residual degrees of freedom; :math:`z` otherwise.

For generalized linear models, response-scale standard errors are computed via the
delta method, and confidence intervals use endpoint back-transformation through the
inverse link function.

In a mixed model, the estimated means are those of a typical speaker (or item), whose random effects are zero. On the response
scale of a logistic or Poisson model, this is not the average of the speakers' means; Phonometrica has no counterpart of
``emmeans``' ``bias.adjust``.

The covariance matrix is that of the coefficients (see :ref:`Tests of the fixed effects <stat-tests-of-the-fixed-effects>`): for a Gaussian mixed model, the one that
``lme4`` and ``lmerTest`` use; for the other mixed models, the one that ``glmmTMB`` uses.
