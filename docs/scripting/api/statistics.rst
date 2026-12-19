.. _statistics-type:

Statistical functions
=====================

This page describes the statistical functions that are available in Phonometrica.


Array statistics
----------------

.. function:: mean(x [, dim])

Returns the mean of the array ``x``. If ``dim`` is specified, returns an ``Array`` in which each element
represents the mean over the given dimension in a two-dimensional array. If ``dim`` is equal to 1, the calculation is performed
over rows. If it is equal to 2, it is performed over columns.

See also: :func:`std`, :func:`sum`, :func:`variance`

------------

.. function:: std(x [, dim])

Returns the standard deviation of the array ``x``. If ``dim`` is specified, returns an ``Array`` in which each element
represents the standard deviation over the given dimension in a two-dimensional array. If ``dim`` is equal to 1, the calculation is performed
over rows. If it is equal to 2, it is performed over columns.

See also: :func:`variance`, :func:`mean`

------------

.. function:: sum(x [, dim])

Returns the sum of the elements in the array ``x``. If ``dim`` is specified, returns an ``Array`` in which each element
represents the sum over the given dimension in a two-dimensional array. If ``dim`` is equal to 1, the summation is performed
over rows. If it is equal to 2, summation is performed over columns.

------------

.. function:: variance(x)

Returns the sample variance of the array ``x``.

See also: :func:`std`

------------

.. function:: median(x)

Returns the median of the array ``x``. Missing values (NaN), which columns hold for missing cells, are left out, as in
:func:`quantile`, :func:`min` and :func:`max` on an array.

------------

.. function:: quantile(x, p)

Returns the quantile ``p`` (between 0 and 1) of the array ``x``, or an ``Array`` of quantiles if ``p`` is an ``Array``.
The quantiles are R's default (type 7: linear interpolation between order statistics).

Example::

   var f1 = get_column(ds, "F1")
   print(quantile(f1, @[0.25, 0.5, 0.75]))

------------

.. function:: count_values(values)

Returns a ``Table`` from each distinct value of ``values`` (a ``List``, for instance a text column from
:func:`get_column`, or an ``Array``) to the number of times it occurs. Missing numbers are left out.

Example::

   var counts = count_values(get_column(ds, "vowel"))
   print(counts["a"])

------------

.. function:: t_test(x [, options as Table])
              t_test(x, y [, options as Table])

Student's *t* test on the values of an ``Array`` (missing values left out): with one array, whether its mean differs
from ``mu``; with two, whether their means differ: Welch's test by default (unequal variances), Student's test with
``equal_variance = true``, or the test on paired values with ``paired = true`` (the pairs where a value is missing are
left out). Returns a ``Table`` with ``t``, ``df``, ``p`` and ``estimate`` (the mean, the difference of the means, or
the mean of the differences). Options: ``mu`` (one array, 0 by default), ``alternative`` (``"two_sided"``, the
default, ``"greater"`` or ``"less"``), ``equal_variance`` and ``paired`` (two arrays). The results are those of R's
``t.test``.

Example::

   var r = t_test(get_column(women, "F0"), get_column(men, "F0"))
   print("t(" & to_string(r["df"], 1) & ") = " & to_string(r["t"], 2) & ", p = " & to_string(r["p"], 3))

------------

.. function:: chi_square(table)

Pearson's chi-squared test of independence on a contingency table: a ``List`` of rows (``[[12, 7, 3], [5, 9, 11]]``)
or a two-dimensional ``Array`` of counts. Returns a ``Table`` with ``chi2``, ``df`` and ``p``. There is no continuity
correction, even for a 2 × 2 table: the results are those of R's ``chisq.test(x, correct = FALSE)``.

------------

.. function:: correlation(x, y)

Pearson's correlation between two ``Array`` of the same length, on the pairs where both values are known, with its
*t* test. Returns a ``Table`` with ``r``, ``t``, ``df`` and ``p`` (two-sided), as R's ``cor.test``.

------------


Model fitting
-------------

.. function:: fit(formula, data [, family])

Fits a frequentist statistical model from a formula string and a data table (concordance or dataset). This is the main entry
point for model fitting in Phonometrica.

``formula`` is an R-style formula string (e.g. ``"f1 ~ vowel + gender + (1|speaker)"``). ``data`` is a
``DataTable`` object (a concordance or dataset). ``family`` is an optional string specifying the
distributional family; the default is ``"gaussian"``.

The formula is read as R reads it, and factors are coded as in R's ``model.matrix``: in a
formula without an intercept or without the lower-order terms of an interaction, a factor
gets one column per level where R gives it one (``y ~ 0 + vowel`` has one coefficient per
vowel, ``vowel[a]``, ``vowel[i]``...). A column is numeric if every non-missing cell is a
number and categorical otherwise; the missing values are an empty cell, ``NA``, ``nan``,
``NaN``, ``undefined`` and ``--undefined--``. A model whose coefficients are not all
determined by the data (an empty cell of an interaction, a factor nested in another, a
duplicated predictor...) raises an error that names them. So does a GAM whose smooth terms overlap
(``x + s(x)``, ``z + s(x, by=z)`` for a numeric *z*, a numeric *z* as the ``by`` variable of two
smooths...), with the exception of difference smooths: with ``s(x)`` and ``s(x, by=g)`` in the same
formula, or two ``by``-factor smooths of *x*, the later ``by`` smooth leaves out the reference level
of its factor and describes the differences from the complete curve (see *Difference smooths* and
*Numeric by-variables* in the chapter on statistical analysis). A random smooth (a curve of *x* per level
of the factor *g*, mgcv's factor-smooth interaction), ``s(x, g, bs=fs)`` (mgcv's
``s(x, g, bs = "fs", m = 1)``, thin plate, with a random intercept; not mgcv's default, ``m = 2``, which
is refused) or ``s(x, g, bs=fs, xt=cr)`` (mgcv's ``xt = "cr"``, cubic), has no unpenalized part and combines with ``x``, ``g`` and ``s(x)`` (see *Random
smooths*, which says which to use when). See *How a formula is read* in the
chapter on statistical analysis for the rules. A frequentist model without random effects whose
response has no finite maximum-likelihood estimate at all raises an error too: a
binomial response with a single outcome, or counts (Poisson, negative binomial) that are all 0;
so does a Gaussian or Student-*t* GAM whose response is constant.
A Gaussian mixed model whose response has no residual variation (a response that is constant,
or constant within the levels of a grouping factor, or that the random intercept and slopes of
a grouping factor reproduce exactly within each of its levels) has no maximum of the likelihood
and raises an error that says so: "The residual variance is zero: ...". For every model, frequentist or Bayesian, a response outside the support of its family raises an
error that names the column, the number of offending rows and the first of them (with its row
in the data): a binomial response other than 0 and 1, a negative or non-integer count, a beta
response of 0 or 1 or outside (0, 1).
Separated data are fitted, with a ``warning`` that names the coefficients that cannot be
estimated (see *Models without random effects* in that chapter, and *Separation* under
*Mixed-effects models* for models with random effects).

Supported families:

* ``"gaussian"``: linear regression / LMM (identity link)
* ``"binomial"``: logistic regression / logistic GLMM (logit link). The response is 0 or 1, or a
  text variable with two values; proportions and aggregated counts are not supported.
* ``"poisson"``: Poisson regression / Poisson GLMM (log link). The response is a non-negative
  integer (a value within :math:`10^{-7}` of an integer is taken as that integer).
* ``"negbin"``: negative binomial regression / NB GLMM (log link). The response is a count, as for
  ``"poisson"``. In frequentist fits :math:`\theta` is at most :math:`10^6` (see ``theta``).
* ``"beta"``: beta regression / beta GLMM (logit link), for proportions strictly between 0 and 1.
  Values are used as they are; a ``warning`` says how many are within :math:`10^{-8}` of 0 or 1.
* ``"student"``: Student *t* regression / *t* mixed model (identity link), for continuous
  outcomes with heavy-tailed residuals (e.g. formant measurements with tracking errors).
  The scale parameter σ and the degrees-of-freedom parameter ν are estimated jointly
  with the regression coefficients. Observations with large residuals are automatically
  down-weighted, making the estimates robust to outliers. When ν → ∞, the model reduces
  to Gaussian regression.

Returns a ``Model`` object (see Model fields below).

Example::

   var ds = load("my_data.csv")
   var m = fit("f1 ~ vowel + gender + (1|speaker)", ds)
   summarize(m)
   print("AIC = {m.aic}")

   var m2 = fit("voicing ~ consonant + position + (1|speaker)", ds, "beta")
   summarize(m2)

   var m3 = fit("f1 ~ vowel + gender + (1|speaker)", ds, "student")
   summarize(m3)
   print("sigma = {m3.sigma}")
   print("nu    = {m3.nu}")

------------

.. function:: fit(formula, data [, family], options)

Fits a frequentist model with additional fitting options supplied as a ``Table`` argument:
the estimation method of Gaussian linear mixed models (REML, the default, or ML), reference
levels, and the AR(1) residuals of Gaussian GAMs.

``options`` is a ``Table`` of key/value pairs, written as a table literal such as
``{ "fit_method": "REML" }``.

Currently supported options:

* ``fit_method`` (string): ``"ML"`` or ``"REML"``; for a GAM (a formula with ``s()``,
  ``te()`` or ``ti()``), ``"REML"``, ``"ML"`` or ``"GCV"``. Without it, a Gaussian model with at
  least one random-effects term is fitted by **REML** (the default since version 1.0, as in
  lme4 and lmerTest: its variance components are not biased downwards with few speakers or
  items, and the Satterthwaite *t* tests of the fixed effects are computed on it), and every
  other model without smooth terms by ML. REML asked for a model it does not apply to is fitted
  by ML, and the model carries a note explaining why.

  For a GAM the method is the criterion that selects the smoothing parameters: **REML** by
  default (since version 1.0; Laplace REML for the families other than the Gaussian), or
  ``"GCV"``: GCV for Gaussian models and UBRE for Poisson and binomial ones, as ``mgcv``'s
  ``method = "GCV.Cp"``, or ``"ML"``: maximum likelihood, as ``mgcv``'s ``method = "ML"`` (the
  marginal likelihood with the penalized part of the smooths integrated out and the unpenalized
  coefficients estimated; its Laplace approximation for the families other than the Gaussian),
  whose score ``compare()`` tests between GAMs; prefer REML for estimates and tests.
  ``"UBRE"`` is accepted as another name for ``"GCV"``. Negative binomial, beta and Student *t*
  GAMs have no GCV: GCV asked for them gives REML, with a note. ML is available for every
  family, with AR(1) residuals; the model's ``smoothing_score`` is then the ML score (``mgcv``'s
  ``gcv.ubre``) and its ``fit_method`` is ``"ML"``. ``"GCV"`` for a model without smooth terms is
  ignored, with a note (the model is fitted by its default method). The key is named ``fit_method``
  rather than the more natural ``method`` because the latter is a reserved keyword in the
  scripting engine.
* ``reference_levels`` (table): the reference level of categorical variables, as a table
  mapping variable names to levels, e.g. ``{ "vowel": "u" }``. Variables not listed use
  their first level in the order of the character codes (uppercase before lowercase, ``10``
  before ``2``). This is the scripting counterpart of setting a reference level in the
  analysis view; it applies to fixed effects, random slopes, by-variables of smooths and a
  binary text response (whose reference level is coded 0). An entry for a variable that is
  not a categorical variable of the formula, or a level that does not occur in the rows the
  model uses, raises an error. Giving a reference level for a column that is numeric except
  for a few cells makes it a factor (without one, such a column is refused, because the
  cells that are not numbers are usually missing-value codes or mistakes).
* ``max_iter`` (integer): the maximum number of iterations of the optimiser (200 by default), as the analysis view's
  "Maximum iterations".
* ``prior`` (a ``Prior``): fit the model by Bayesian inference with these priors, as ``fit(formula, data, prior)``
  does, so that a Bayesian fit can also take ``reference_levels`` and ``max_iter``, e.g.
  ``fit("f1 ~ vowel", ds, prior = Prior(), reference_levels = {"vowel": "u"})``. The other keys apply to
  frequentist fits only and are refused with a prior.

Validation is strict: any unknown key, or any unrecognized value, raises an error rather
than being silently ignored (a typo like ``"RELM"`` should not silently demote a fit to ML).

Models with different fixed effects are compared by ML: :func:`compare` refits REML fits
by ML for such a comparison, as lme4's ``anova()`` does. The REML fit is the one to report.
See the *Analysis* user documentation for the rationale.

Example::

   var ds = load("my_data.csv")

   # Same model fitted with both methods
   var m_reml = fit("f1 ~ gender + (1|speaker)", ds)                      # REML, the default
   var m_ml   = fit("f1 ~ gender + (1|speaker)", ds, { "fit_method": "ML" })

   # With an explicit family
   var m_ml2 = fit("y ~ x + (1|g)", ds, "gaussian", { "fit_method": "ML" })

   summarize(m_reml)   # "Estimation: Frequentist (restricted maximum likelihood)"

------------

.. function:: export_r(models, data, folder [, options])

Exports frequentist models to R. ``models`` is a ``Model`` or a ``List`` of models, all
fitted on ``data``. Writes ``folder`` (created if needed; files of the same name are
overwritten) with:

* ``data.csv``: every row and column used by at least one model;
* ``fit.R``: an R script with one block per model, which fits it with ``lm()``, ``glm()``,
  ``glmmTMB()`` or, for a model with smooth terms, ``mgcv::gam()`` (on exactly the rows
  Phonometrica used) and
  prints Phonometrica's and R's estimates side by side, followed by a summary;
* ``phonometrica_estimates.csv``: Phonometrica's estimates, read by ``fit.R``;
* ``README.txt``: what the files are and how to read the comparison.

Returns the path of the folder. In a list, a model that cannot be exported (see
:func:`r_export_blocker`, or a model whose data has changed since it was fitted) is left out,
with a note printed on the output; an error is raised only if none can be exported. A single
``Model`` that cannot be exported raises an error.

``options`` is a ``Table`` with any of the following keys:

* ``comparison`` (Boolean, default ``true``): write ``phonometrica_estimates.csv`` and the
  comparison block of ``fit.R``.
* ``reference_levels`` (table): the same table passed to :func:`fit`. Only needed for a
  categorical variable that appears solely as a random slope; other levels are recorded
  in the model.
* ``analysis`` (string): a name shown in the header of ``fit.R`` and in the README.

Example::

   var ds = load("my_data.csv")
   var refs = { "vowel": "u" }
   var m1 = fit("f1 ~ vowel + gender + (1|speaker)", ds, { "reference_levels": refs })
   var m2 = fit("f1 ~ vowel * gender + (1 + vowel|speaker)", ds, { "reference_levels": refs })
   export_r([m1, m2], ds, "/home/me/f1_models_R", { "reference_levels": refs })

See the *Analysis* user documentation for which models are covered and how to read the
comparison.

------------

.. function:: r_export_blocker(model)

Returns an empty string if :func:`export_r` can export ``model``, and otherwise the
reason it cannot (e.g. a Bayesian fit, or a model saved by a version that did not record
its rows).

------------

.. function:: fit(formula, data, prior)
              fit(formula, data, family, prior)

Fits a **Bayesian** model using approximate Bayesian inference (INLA-style: Laplace approximations
and numerical integration over the variance parameters, not MCMC). Where its results can be reported
as they are, where they should be confirmed with a sampler such as brms, and which models are out of
its reach is stated in :ref:`bayesian-range`. The ``prior``
argument is a prior specification created with :func:`Prior` (see `Prior specification`_
below) that controls the prior distributions on all model parameters.

When ``family`` is omitted, ``"gaussian"`` is used. The function returns a ``Model`` object
with ``estimation`` set to ``"Bayesian"`` and the posterior summary fields populated
(see `Bayesian model fields`_ below).

At fit time, any prior fields left at their auto-scaled defaults are replaced by
data-dependent weakly informative priors (see `Prior specification`_).

A mixed model whose fit is likely to take two minutes or more (a non-Gaussian family with many
correlated random effects per group) prints a note before the fit starts, with the number of its
variance and correlation parameters and the expected order of the time; the fit goes on. A model
whose random terms have 10 or more variance and correlation parameters in all carries a ``warning``
that says so (see ``warning`` below).

Example::

   var ds = load("my_data.csv")

   # Bayesian fit with default priors
   var prior = Prior()
   var m = fit("f1 ~ vowel + (1|speaker)", ds, prior)
   summarize(m)
   print("pd for vowel[i] = {m.pd[2]}")

   # Bayesian fit with custom fixed-effects prior
   var prior2 = Prior()
   set_fixed(prior2, 0, 5)   # N(0, 5) for all slopes
   var m2 = fit("count ~ group + (1|subject)", ds, "poisson", prior2)
   summarize(m2)

------------

.. function:: summarize(model)

Prints a summary of a fitted ``Model`` object. The output adapts to the estimation method:

**Frequentist models**: fixed-effects coefficients (estimates, standard errors, z/t-values,
and *p*-values), random-effects variance components (if present), and overall fit statistics
(AIC, BIC, log-likelihood).

**Bayesian models**: fixed-effects posterior summaries (posterior mean, posterior SD, 95%
credible interval bounds, and probability of direction with significance codes), hyperparameter
posteriors (variance component SDs, dispersion parameters) with credible intervals when
available from grid integration, and Bayesian fit statistics (WAIC, LOO-IC with Pareto *k*
diagnostics, LPPD, log-marginal likelihood).

Example::

   var m = fit("f1 ~ vowel + (1|speaker)", ds)
   summarize(m)

   # Bayesian
   var prior = Prior()
   var mb = fit("f1 ~ vowel + (1|speaker)", ds, prior)
   summarize(mb)

------------

.. function:: get_coef(model)

Returns the estimated fixed-effects coefficients of a fitted model as an ``Array``. The
corresponding coefficient names are available in the model's ``coef_names`` field.

Example::

   var m = fit("f1 ~ vowel + gender", ds)
   var beta = get_coef(m)
   print(m.coef_names[1], "=", beta[1])

------------

.. function:: compare(model1, model2 [, options as Table])
              compare(models as List [, options as Table])

Compares two or more fitted models and returns the comparison as a ``Table``; with the option ``print = true``, it is
also printed as a table. The comparison method depends on the estimation type:

**Frequentist models**: a table of information criteria (AIC, BIC, log-likelihood, deviance) and the
likelihood-ratio test (LRT), with its chi-squared statistic and *p*-value. The test is given when one
model is nested in the other (a special case of it). There is none, and a message says why, for models
that are not nested, that have different offsets or families, or a model with smooth terms and a mixed
model: compare these with AIC.

**Models with smooth terms** (and a model without smooth terms or random effects compared with one)
are tested on their **ML scores**, as ``itsadug``'s ``compareML`` does: the table adds the ML score
(``mgcv``'s ``gcv.ubre`` under ``method = "ML"``, lower is better) and ``compareML``'s degrees of
freedom (smoothing parameters, parametric coefficients and the dimensions the penalties of the smooths
leave free), and the test is chi-squared on twice the difference of the scores, with the difference
of the degrees of freedom. A GAM fitted by REML or GCV is refitted by ML first (a note says so); a GAM
loaded from a saved analysis and not fitted by ML cannot be, and raises an error that asks for
``{ "fit_method": "ML" }``. As ``compareML``, no test when the degrees of freedom are the same or the
larger model has the worse score; unlike it, none for models that are not nested, whose AR(1)
coefficients differ, or that were fitted to different observations. The test is approximate, and
conservative when a smooth or random effect of the larger model is not needed (the null hypothesis
is then on the edge of the possible values).

**Bayesian models**: a table of WAIC and LOO-IC, the log Bayes factor, ΔWAIC and ΔLOO-IC with their
standard errors, and a summary of the Pareto *k* diagnostics. The differences are those of
``model1`` minus ``model2``, and a positive log Bayes factor favors ``model1``. There is no Bayes factor
between models whose smooths have different unpenalized parts (a GAM and a linear model, for
instance). Bayesian models cannot be compared with frequentist models.

The two models must have been fitted to the same observations: otherwise ``compare()`` raises an
error that says how many observations each model has. This happens when a variable of one model only
has missing values: refit both models on the rows that are complete for the variables of both. See
:doc:`../../analysis` for how to read a comparison.

**REML fits** (the default for Gaussian mixed models). Two REML fits with the same fixed
effects (models that differ in their random effects only) are compared by their REML
criteria. When the fixed effects differ, or when an ML fit and a REML fit are compared,
every REML fit is refitted by ML for the comparison, as lme4's ``anova()`` does: REML
criteria are not comparable between models whose fixed effects differ, nor with ML
log-likelihoods. A note printed above the table says which of these was done; the table
then shows the ML fits, and the models themselves are not changed. A model loaded from a
saved analysis cannot be refitted (its data are not stored with it): such a comparison
raises an error that asks for a refit with ``{ "fit_method": "ML" }``.

The number of parameters (``npar``) is the one used in the AIC and BIC: AIC − deviance = 2 npar. It
counts the fixed effects under REML as under ML (lme4's convention), and the total effective degrees
of freedom of a GAM.

The returned table has these keys (models are numbered by their position in the call):

* frequentist models: ``"models"``, a ``Dataset`` with one row per model (columns ``Model``, ``npar``, ``logLik``,
  ``AIC``, ``BIC``, ``deviance``, and ``ML score`` and ``ML df`` when the models are compared by their ML scores), and
  ``"tests"``, a ``Dataset`` with one row per test (``Larger``, ``Smaller``, ``df``, ``Chisq``, ``p``);
* Bayesian models: ``"models"`` (``Model``, ``npar``, ``logLik``, ``log marginal``, ``WAIC``, ``p_WAIC``, ``LOO-IC``,
  ``p_LOO``) and ``"pairs"``, one row per pair (``Model A``, ``Model B``, ``dWAIC``, ``SE dWAIC``, ``dLOO-IC``,
  ``SE dLOO-IC``, ``log BF``, ``SE log BF``; the differences are A minus B, and a positive log Bayes factor favours A);
* both: ``"notes"`` and ``"warnings"``, lists of sentences (the notes and warnings printed above the table).

Example (GAMs, as in the tutorials of Wieling 2018 and Sóskuthy 2021)::

   var opts = { "fit_method": "ML", "rho": 0.6, "ar_start": "start" }
   var m0 = fit("f2 ~ s(time) + s(time, speaker, bs=fs, m=1)", ds, "gaussian", opts)
   var m1 = fit("f2 ~ vowel + s(time) + s(time, by=vowel) + s(time, speaker, bs=fs, m=1)", ds, "gaussian", opts)
   compare(m0, m1, print = true)   # chi-square on the ML scores, 3 df (vowel, and the smoothing parameter
                                   # and the straight line of the difference smooth)

Example::

   var m1 = fit("f1 ~ vowel + (1|speaker)", ds)
   var m2 = fit("f1 ~ vowel + gender + (1|speaker)", ds)
   var c = compare(m1, m2)   # REML fits with different fixed effects: refitted by ML
   print(get_column(c["tests"], "p")[1])

   # Same fixed effects, different random effects: compared by REML
   var m3 = fit("f1 ~ vowel + (1|speaker)", ds)
   var m4 = fit("f1 ~ vowel + (1|speaker) + (1|word)", ds)
   compare([m3, m4], print = true)


Post-hoc analysis
-----------------

.. function:: emmeans(model, factor [, options as Table])

Computes estimated marginal means (EMMs) for the given categorical factor and returns them in a ``Table``:

* ``"means"``: a ``Dataset`` with one row per level: ``Level``, then on the link scale ``Estimate``, ``SE``,
  ``Lower`` and ``Upper`` (the interval), then ``Response`` (the estimate on the response scale) and ``df``;
* ``"contrasts"``, when an adjustment is given: a ``Dataset`` with one row per pair of levels: ``Contrast``,
  ``Estimate``, ``SE``, ``df``, ``Stat`` and ``p`` (for a Bayesian fit, ``pd`` followed by ``Lower`` and ``Upper``);
* ``"warning"``: the fit's warning when it makes the standard errors doubtful (see below), or an empty string.

Options: ``adjust`` (``"holm"``, ``"bonferroni"`` or ``"none"``: also compute the pairwise contrasts), ``by`` (a
conditioning factor, the Post-hoc tab's "within": the means and contrasts within each of its levels, the rows of both
datasets starting with a column ``By``, and the adjustment within each level), ``level`` (of the intervals, 0.95 by
default) and ``print`` (``true`` to print the tables, ``false`` by default).
EMMs are the model's predictions at each level of the factor, with other categorical
factors balanced, numeric covariates held at their means over the rows used in the fit and the offset, if the model
has one, at its mean (as emmeans does by default; a line under the title gives its value). See the Post-hoc tab in
the manual for the conventions that differ from emmeans' (numeric predictors with two values, nesting, polynomials).

The adjustment can be written in any case: ``"Holm"`` is ``"holm"``.

For a model with a non-identity link (logistic, Poisson...), the means are printed on the response scale, with
intervals back-transformed from the link scale, and the contrasts are differences on the link scale (log odds, or
logarithms of ratios of means); lines above the tables say so.

If the fit carries a warning that makes its standard errors doubtful (a model not well identified by the data,
separated data, a fit that did not converge, a standard error that could not be computed), the warning is in
``"warning"`` and printed above the tables.

Each row has its own degrees of freedom (``df`` column): for a Gaussian mixed model,
Satterthwaite's for that marginal mean or contrast (as ``emmeans`` with
``lmer.df = "satterthwaite"``), and the intervals and *p*-values use the *t* distribution with
them; the residual degrees of freedom for a linear model; :math:`n -` EDF for a Gaussian GAM, or
Satterthwaite's for one fitted by REML with a random term (``s(g, bs=re)``, ``s(x, g, bs=fs)``);
``Inf`` (the standard normal, a *z* test) for the other models.

For **Bayesian models**, the EMM table reports posterior SDs and credible intervals (columns ``SD``, ``lower.CrI``,
``upper.CrI``) instead of confidence intervals, and the contrast table reports the credible interval of each contrast
and its probability of direction (column ``pd``) instead of adjusted *p*-values. pd is the posterior probability that
the contrast has the sign of its estimate, between 0.5 and 1; it is not a *p*-value. Multiplicity adjustment does not
apply to pd values, and the table says so; the ``adjust`` option only asks for the contrasts. Intervals and pd
come from the posterior the coefficient table summarises (a mixture over the hyperparameters for mixed models and
models with smooth terms): the contrast of a level with the reference level has exactly the credible interval and pd
of that level's coefficient. For a model saved by an earlier version, whose posterior was not saved, they are a normal
approximation, and a line above the tables says so (see the Post-hoc tab in the manual).

For a model with **smooth terms**, the means are predictions with each smooth evaluated at the means of its
covariates (a by-factor smooth ``s(x, by = f)`` with the curve of each level of *f*, random-effect smooths left out),
as emmeans does on a ``gam``: the mean of a level equals ``predict()`` at that level and the covariate means with
``re_smooths = "none"``.

Example::

   var m = fit("f1 ~ vowel + gender + (1|speaker)", ds)
   var r = emmeans(m, "vowel", adjust = "holm")
   var contrasts = r["contrasts"]
   for i = 1 to contrasts.nrow do
       print(get_cell(contrasts, i, 1) & ": p = " & get_column(contrasts, "p")[i])
   end
   emmeans(m, "vowel", adjust = "holm", by = "gender", print = true)

------------

.. function:: emtrends(model, factor, variable [, options as Table])

Estimates the slope (trend) of a continuous variable at each level of a categorical factor, and returns the same
``Table`` as :func:`emmeans`, with the same options: the slopes in ``"means"``, their contrasts in ``"contrasts"``. This is
useful when the model includes an interaction between a numeric covariate and a factor (e.g.
``f2 ~ frequency * group``).

Results are reported on the link scale (a line says which for a model with a non-identity link). With an
adjustment, pairwise contrasts of the slopes across factor levels are computed. If the
model has no interaction of the factor with the variable, the slopes are equal by construction: the contrasts are 0,
their statistic and *p*-value are ``NA``, and a note says why.

``variable`` may be a covariate of a smooth term (``s(x)``, ``s(x, by = f)``, ``te(x, z)``): its slope is then the
derivative of the smooth at the mean of the covariate (the other covariates of a ``te()`` at their means), plus its
linear term if the formula also has one.

Example::

   var m = fit("f2 ~ frequency * group + (1|speaker)", ds)
   emtrends(m, "group", "frequency", adjust = "holm", print = true)


Analyses
--------

An analysis (a ``.phon-analysis`` file, under **Analyses** in the project) keeps models with the data they were fitted
on, to look at them again in the analysis view.

.. function:: create_analysis(data, models, path as String)

Writes an analysis of ``data`` (a ``Dataset`` or ``Concordance`` saved to a file) with ``models`` (a ``Model`` or a
``List`` of models fitted on ``data``) to ``path`` (the extension ``.phon-analysis`` is added if it is missing), adds
it to the project and returns it.

Example::

   var m1 = fit("F1 ~ vowel + (1|speaker)", ds)
   var m2 = fit("F1 ~ vowel * sex + (1|speaker)", ds)
   create_analysis(ds, [m1, m2], "/data/F1 models")

------------

.. function:: get_models(analysis)

Returns the models of an analysis, in order, as a ``List`` of ``Model`` values, which every function of this page
takes (:func:`summarize`, :func:`predict`, :func:`plot`...).

------------

.. function:: get_analyses()

Returns a list of the analyses of the project.


Prediction
----------

.. function:: predict(model as Model)

Returns a ``Dataset`` of model predictions at the training rows used to fit ``model``.
Equivalent in spirit to ``predict(model)`` in R for a freshly fit model. The resulting
dataset is registered in the project's Data folder.

The result has one row per observation in the original data and four columns:

* ``Fit``: predicted mean (on the response scale by default).
* ``SE fit``: standard error of the linear predictor.
* ``CI lower``, ``CI upper``: 95% confidence interval (frequentist models) or 95% credible
  interval (Bayesian models). The bounds are computed on the link scale and then transformed
  by the inverse link, so for non-identity-link models the interval is asymmetric on the
  response scale.

The interval is the estimate plus or minus a quantile times ``SE fit``, with the quantile of the estimated marginal
means, row by row: Student's *t* with :math:`n - p` degrees of freedom for a Gaussian model without random effects,
with Satterthwaite's degrees of freedom of that row's prediction for a Gaussian mixed model, with :math:`n -` EDF
degrees of freedom for a Gaussian model with smooth terms; the standard normal quantile for the other families and for
Bayesian models (see below for their credible intervals). At the point of a marginal mean, ``predict()`` gives the
interval of ``emmeans()``.

If the formula has an offset (``offset(log_dur)``), its value in each row is added to the linear predictor, as R's
``predict()`` does, so that ``predict(model)`` returns the fitted values (``model.fitted``) of a model without random
effects.

This call relies on the design matrix and the offset of the rows of the fit, which are saved with the analysis.
Models saved by earlier versions have no saved offset: call ``predict(model, data)`` with the data the model was
fitted on instead — see the next overload.

Example::

   var ds = load("vowel_data.csv")
   var m = fit("f1 ~ vowel + gender", ds)
   var p = predict(m)
   print(get_header(p, 1))          # "Fit"
   print(get_column(p, "Fit")[1])   # predicted F1 for the first row

------------

.. function:: predict(model as Model, newdata as Dataset)

Returns a ``Dataset`` of model predictions at the rows of ``newdata``. The result echoes all
of ``newdata``'s columns, followed by the four prediction columns described above.

``newdata`` must contain a column for every predictor in the model formula, and the offset column if the formula has
an offset (its value in each row is added to the linear predictor). Other columns are copied through unchanged. This is the form to use after saving and reloading a project, or
to predict on a held-out dataset.

If a row in ``newdata`` cannot be predicted — for example, the value of a categorical
predictor is a level that was not seen at fit time, or a cell in a numeric predictor is
empty or non-numeric, and so is the cell of the offset — the four prediction columns get ``NaN`` for that row,
while the echoed columns are passed through normally.

Errors are raised (no ``NaN`` fallback) for structural problems: a predictor column missing
(or the offset column) from ``newdata``, an unparseable formula, or a model type that is not yet supported (see
**Limitations** below).

Example::

   var ds = load("vowel_data.csv")
   var m = fit("f1 ~ vowel + gender", ds)
   var p = predict(m, ds)
   # p has all of ds's columns plus Fit, SE fit, CI lower, CI upper

------------

.. function:: predict(model as Model, newdata as Dataset, options as Table)

As above, but with an ``options`` table that controls the output. All fields are optional:

* ``type`` (``String``, default ``"ci"``): the kind of interval to compute. Only ``"ci"``, the interval of the
  mean, is available: there are no prediction intervals for a new observation (``"pi"``, ``"both"``).
* ``scale`` (``String``, default ``"response"``): the scale of ``Fit`` and the CI bounds.
  ``"response"`` returns predictions on the natural response scale (probabilities for
  binomial, counts for Poisson, etc.). ``"link"`` returns them on the linear-predictor
  scale (logit, log, identity, etc.). ``SE fit`` is always on the link scale.
* ``bare`` (``Boolean``, default ``false``): if ``true``, drop the echoed columns of
  ``newdata`` and return only the four prediction columns.
* ``ci_level`` (``Number``, default ``0.95``): coverage probability for the confidence /
  credible interval. Must be strictly between 0 and 1. The quantile is chosen as described
  under ``predict(model)``.
* ``re_form`` (``String``, default ``"none"``): how to handle random effects in mixed
  models.

  - ``"none"`` (default): **population-level prediction**. The random effects ``u`` are set
    to zero, giving ``η = X·β``. This is what ``ggpredict`` and ``predict.glmmTMB(re.form
    = NA)`` return by default.
  - ``"all"``: **conditional prediction**, summing the BLUPs across all random-effects
    groups present in the model. ``η = X·β + Σ_g Z_g·u_g``.
  - A specific group name (e.g. ``"speaker"``): conditional on that group only, with
    other random-effects groups set to ``u = 0``: the mean of that speaker for a typical
    item, whose effect is 0. This is how the **Effects** tab's ``Random`` drop-down builds
    per-speaker curves.

  For conditional prediction, ``newdata`` must contain the columns of the grouping factor
  (both columns of a nested factor such as ``speaker/session``) with values matching the
  levels seen at fit time, and those of the variables of the random terms (a random slope
  ``(1 + x | speaker)`` needs ``x`` even if the formula has no fixed ``x``). Rows whose grouping
  cell is empty or names a level not present in the fitted model get ``NaN`` for that row's
  prediction.

  The standard error of a conditional prediction is the square root of its
  prediction-error variance, :math:`\mathrm{Var}(x'\hat\beta + z'\hat u - x'\beta - z'u)`, from
  Henderson's mixed-model equations of the whole fit at the estimated variance parameters (for
  families other than Gaussian, the Hessian of the penalised log-likelihood at the fit, and the
  covariance of the coefficient table for the fixed effects): it is the uncertainty of the
  prediction as an estimate of that speaker's mean, which combines the uncertainty of the fixed
  effects with that of the speaker's random effect. For a model with one grouping factor it is
  ``lme4``'s ``predict(se.fit = TRUE)``. The interval uses Student's *t* with Satterthwaite's
  degrees of freedom of that variance for a Gaussian model, the standard normal otherwise. It
  does not include the uncertainty of the variance parameters in the random effects (``glmmTMB``
  adds it), so it is somewhat too narrow with few speakers or few observations per speaker: see
  "What conditional prediction means precisely" in the manual.
* ``re_smooths`` (``String``, default ``"all"``): which random-effect smooths
  (``s(g, bs=re)`` and ``s(g, by=x, bs=re)``) and random smooths (``s(x, g, bs=fs)``) of a GAM
  contribute to the prediction, named by their grouping factor ``g``. A random smooth gives the
  row the curve of its level of ``g`` (zero, the population curve, for a level not seen at fit
  time, where mgcv returns ``NA``).

  - ``"all"`` (default): all of them, as mgcv's ``predict.gam`` does. Each row gets the
    random intercept (and slope) of its level of ``g``. A level that was not seen at fit
    time gets a random effect of zero, i.e. the population-level prediction, and its interval
    is that of the population curve: it does not include the between-speaker variance, so it is
    not an interval for a new speaker.
  - ``"none"``: **population-level prediction**: every random-effect smooth is set to zero
    (mgcv's ``exclude`` argument). ``newdata`` then needs no column for the grouping factor.
  - A grouping-factor name (e.g. ``"speaker"``): only the random-effect smooths of that
    factor.

Example::

   var ds = load("vowel_data.csv")
   var m = fit("schwa ~ position + gender", ds, "binomial")

   # Prediction on the link (logit) scale, 99% CI, no echoed columns
   var opts = {}
   opts["scale"] = "link"
   opts["ci_level"] = 0.99
   opts["bare"] = true
   var p = predict(m, ds, opts)

Example (conditional prediction)::

   var ds = load("schwa.csv")
   var m = fit("realized ~ position + (1|speaker)", ds, "binomial")

   # Population-level: predicted probability for an "average" speaker
   var p_pop = predict(m, ds)

   # Conditional on speaker: per-speaker BLUPs added to η
   var opts = {}
   opts["re_form"] = "speaker"
   var p_cond = predict(m, ds, opts)

   # For training rows, p_cond["Fit"] matches m.fitted exactly.
   # The same call on a held-out dataset gives per-speaker predicted
   # probabilities for whichever speakers appear in newdata.

------------

**Mixed-effects models.** With the default ``re_form = "none"``, ``predict()`` returns the
**population-level** prediction: ``η = X·β`` with the random effects set to zero. This is
what ``ggpredict`` returns by default, and what most users want for "what does the model
say in general?". The ``Fit`` values do **not** match ``model.fitted``, which is the
conditional mean including the BLUP contribution per group. With a non-default
``re_form`` (``"all"`` or a specific group name), the BLUPs are folded in and ``Fit`` on
the response scale matches ``model.fitted`` at training rows.

**GAMs.** Smooth terms are evaluated at the new values exactly as mgcv's ``predict.gam``
does. At the same smoothing parameters the two programs give the same predictions and standard errors to rounding;
with the smoothing parameters each program estimates by REML, they agree to about 1e-4 relative for the predictions
and 5e-5 for the standard errors when the two programs reach the same optimum. For a smooth with little or no effect
they often do not: the criterion then has two minima (a straight line and a wiggly curve), mgcv can stop at the
higher one, and the predictions, EDF and tests of that smooth differ; Phonometrica's criterion is then the lower one
(see *Comparison with mgcv* in the chapter on statistical analysis). Outside
the range of the data, cubic regression splines continue linearly. For a by-factor smooth
``s(x, by=group)``, each row gets the curve of its own level of ``group``; a level that was
not seen at fit time cannot be predicted (``NaN``), and ``predict()`` prints a note giving the number of
such rows and the first unseen level (the same for a level of a factor of the parametric part). With difference smooths
(``group + s(x) + s(x, by=group)``), a row of the reference level gets ``s(x)`` and a row of another
level ``s(x)`` plus its difference smooth, with the standard error of that sum. A smooth with a
numeric by-variable *z* (``s(x, by=z)``) needs the column *z* in the new data: the row gets
*z*·*f*\ (*x*). Random-effect smooths are controlled by
``re_smooths`` (see above). Note the difference in defaults with ``(1|group)`` mixed models:
``re_form`` defaults to population-level prediction, whereas ``re_smooths``, like mgcv,
includes the random effects.

Example (by-factor smooth)::

   var ds = load("formants.csv")
   var m = fit("F2 ~ vowel + s(time, by=vowel) + s(speaker, bs=re)", ds)

   # Population-level F2 trajectory of each vowel, on the link scale
   var opts = {}
   opts["re_smooths"] = "none"
   var p = predict(m, ds, opts)

**Bayesian models.** ``Fit`` and ``SE fit`` are the posterior mean of the predicted value
and its posterior SD, because for Bayesian fits ``model.beta`` and ``model.vcov`` hold the
posterior mean and posterior covariance respectively. The ``CI lower`` and ``CI upper``
columns are then **credible intervals** taken from the posterior that the coefficient table
summarises (equal-tailed quantiles of the mixture over the hyperparameters for mixed models and
models with smooth terms), so that the prediction at the reference levels with the covariates at
0 has exactly the interval of the intercept. Two exceptions use the normal approximation (the
posterior mean plus or minus a normal quantile times the posterior SD): conditional predictions
(``re_form`` other than ``"none"``), and models saved by an earlier version, whose posterior was
not saved. The column names stay the same so script code does not need to branch on estimation
type — the interpretation comes from the model.

**Limitations.** The function refuses cleanly, with an explanatory error message, in the
following cases:

* ``opts["type"] = "pi"`` or ``"both"``: prediction intervals are not available.
* ``opts["re_form"]`` set to anything other than ``"none"`` for a model without random effects.
* ``opts["re_form"]`` set to anything other than ``"none"``, ``"all"``, or the name of a
  random-effects group present in the fitted model.
* ``opts["re_smooths"]`` set to anything other than ``"all"``, ``"none"``, or the grouping
  factor of a random-effect smooth in the model.

For visualizing predictions interactively, use the **Effects** tab in the analysis view
(see :ref:`analysis-view`); it calls into ``predict()`` internally, including for
conditional per-group prediction. In a script, :func:`plot` draws the same plots:
``plot(m, data, term = "time", by = "vowel")`` (see :ref:`plotting`).


Diagnostics
-----------

.. function:: dharma(model)
              dharma(model, options as Table)

Computes the simulation-based scaled residuals of ``model`` and their three tests, as the **Diagnostics** tab shows
them (see "Scaled residuals" in :ref:`analysis-view`), and returns them in a ``Table`` (printed with
``print = true``). The residuals are derived from the
R package DHARMa, version 0.4.7 [HAR2024]_. (This function was named ``test_residuals`` in the old engine.) The
function belongs to the application: it is not available in the statistics host used by the validation suites.
When the fit carries a warning (it did not converge, or it is not well identified), the printed results start
with it.
Three tests are performed:

* **Uniformity test** (Kolmogorov-Smirnov distance): tests whether the scaled residuals follow a uniform
  distribution, as expected if the model is correctly specified.
* **Dispersion test**: compares the variance of the raw residuals (the response minus the fixed-effects
  predictions) with the same variance in the simulated data sets (DHARMa's ``testDispersion``); a ratio above 1
  suggests overdispersion, below 1 underdispersion. It is informative for Poisson models only, and their observed
  variance is corrected for the coefficients estimated from the data (by the hat values of the fit, those of the
  penalized fit for a GAM without random-effect smooths, or by (*n* - 1)/(*n* - *p*) for mixed models and GAMs with
  random-effect smooths; the uncorrected ratio is printed too). For Gaussian, Student *t*, beta and negative binomial models the scale parameter
  is estimated from the same residuals, and for 0/1 responses the variance is fixed by the mean, so the ratio and
  *p*-value are printed with a note instead of a verdict.
* With too many estimated coefficients for the number of observations (*p*/√\ *n* above 3 for the uniformity and
  outlier tests, fewer than 5 observations per coefficient for the dispersion test; *p* counts the coefficients the
  simulations do not redraw), a test is printed with the note "Too many estimated coefficients (*p*) for the number
  of observations (*n*) for this test to be reliable" and no verdict (see "Scaled residuals" in
  :ref:`analysis-view`).
* **Outlier test**: counts the scaled residuals below 1/(*m* + 1) or above *m*/(*m* + 1), *m* the number of
  simulations (for a continuous response, the observations that lie below or above all their simulated values; for
  counts and 0/1 responses, randomized residuals that fall in those tails), and says whether there are more or fewer
  than expected when the difference is significant.

The responses are simulated from the fitted model (1000 simulated data sets by default, with the random effects of
mixed models drawn afresh for each: *unconditional* simulation). For a GAM with AR(1) residuals they follow the
fitted AR(1) process, and the observed and simulated responses are decorrelated series by series with the
transform of the fit before they are compared, so that the residuals are independent within a series. The *p*-values of the uniformity and outlier tests
are Monte Carlo *p*-values: the observed statistic is compared with the statistics of the simulated data sets, each
scored as the observed one. They take the correlation of the residuals within groups and the discreteness of counts
into account, and they are conservative.

For **Bayesian models**, the responses are simulated at the posterior mean (with random effects redrawn from their
estimated covariance for mixed-effects models), so that the posterior uncertainty is not reflected; the reported
*p*-values are frequentist *p*-values from the simulated data sets, and their interpretation is the same as for
frequentist fits.

``options`` may contain:

* ``"nsim"``: the number of simulated data sets, an integer from 2 to 5000 (default 1000);
* ``"seed"``: the seed of the simulations, an integer from 0 to 4294967295 (default 42);
* ``"print"``: ``true`` to print the results (``false`` by default).

The returned table has the keys ``nsim``, ``seed``, ``ks_statistic`` and ``ks_p`` (uniformity test),
``dispersion_ratio``, ``dispersion_p`` and ``dispersion_ratio_raw`` (the ratio before the correction for the
estimated coefficients), ``outliers``, ``outliers_expected``, ``outlier_p`` and ``outlier_direction`` (1 for more
outliers than expected, -1 for fewer), the booleans ``ks_reliable``, ``dispersion_informative``,
``dispersion_reliable`` and ``outliers_reliable`` (false where the printed results give no verdict), and
``scaled_residuals``, an ``Array`` with one residual per observation.

With the same seed and number of simulations, the same model always gives the same residuals and tests. Running the
function with a few other seeds shows how much a borderline *p*-value owes to the simulations.

Example::

   var m = fit("count ~ condition + (1|subject)", ds, "poisson")
   dharma(m, print = true)
   var d = dharma(m, seed = 7, nsim = 2000)
   if d["dispersion_reliable"] and d["dispersion_p"] < 0.05 then
       print("dispersion ratio: " & d["dispersion_ratio"])
   end


Advanced diagnostics
--------------------

The following functions expose the internals of the fitting engine. They are mainly useful
for validating a fit or investigating convergence issues; everyday analyses do not need them.

.. function:: evaluate(model)
              evaluate(model, overrides as Table)

Re-evaluates the model's (Laplace-approximated) log-likelihood, either at the fitted
parameter values or at a user-supplied point. The optional ``overrides`` table may contain
any of the following keys: ``beta`` (a ``List`` of fixed-effect coefficients), ``Sigma``
(a ``List`` of numeric matrices, one per random-effects group), ``sigma``, ``nu``,
``theta_nb``, ``phi`` (scalar dispersion parameters), ``u`` (a ``List`` of random-effect
values) and ``refit_u`` (a ``Boolean``; if true, the random effects are re-optimized at the
supplied parameters).

Returns a ``Table`` with the keys ``loglik``, ``laplace_nll``, ``cond_nll``, ``prior_nll``,
``log_det_Huu``, ``const_term``, ``reml_term``, ``u_refit``, ``laplace_method`` and ``u``.

For a Gaussian model fitted by **REML**, ``loglik`` is the REML criterion, as ``m.loglik``:
``reml_term`` (:math:`\tfrac12 \log|X^\top V^{-1} X| - \tfrac p2 \log 2\pi` on the
negative log-likelihood, 0 for ML fits) is then added to the other terms, which are computed at
the GLS estimate of the fixed effects and the conditional modes at the variance parameters
given. The REML criterion does not depend on the fixed effects or the random effects, so the
overrides ``beta`` and ``u`` are refused for such a model (refit it with
``{ "fit_method": "ML" }`` to evaluate the likelihood at given fixed effects).

Example::

   var m = fit("f1 ~ vowel + (1|speaker)", ds)
   var ev = evaluate(m)
   print(ev["loglik"])   # matches m.loglik (the REML criterion: the fit is by REML)

------------

.. function:: polish(model)

Re-runs the Student-*t* outer optimization from the model's converged σ and ν with tighter
tolerances. Only meaningful for Student-*t* models. Returns a ``Table`` with the keys
``ok`` (whether the polish step succeeded), ``delta`` (log-likelihood improvement),
``loglik`` and ``message``.

------------

.. function:: try_phase2(model)

Re-fits the same Student-*t* model with Phase 2 (joint β + θ + σ + ν optimization) enabled
and reports whether the joint optimization improves on the profiled fit. Only meaningful
for Student-*t* models, and only for models fitted in the current session. Returns a
``Table`` with the keys ``ok``, ``delta``, ``loglik`` and ``message``.


Model fields
------------

A ``Model`` object returned by :func:`fit` has the following read-only fields:

.. attribute:: formula

The formula string used to fit the model.

.. attribute:: family

The family name (e.g. ``"gaussian"``, ``"binomial"``, ``"poisson"``, ``"negbin"``, ``"beta"``, ``"student"``).

.. attribute:: link

The link function name (e.g. ``"identity"``, ``"logit"``, ``"log"``).

.. attribute:: nobs

Number of observations.

.. attribute:: aic

Akaike Information Criterion. For a GAM, the number of parameters is the total EDF plus the
scale and the family's extra parameters, plus one for the AR(1) coefficient ρ when it is
estimated (``"rho": "auto"``); a ρ given in the options is not counted.

.. attribute:: bic

Bayesian Information Criterion, with the same number of parameters as ``aic``.

.. attribute:: loglik

Log-likelihood at convergence. For mixed models with a non-Gaussian family it is the Laplace
approximation of the marginal log-likelihood. It is NaN (and ``converged`` false, with a
``warning`` saying why) when the likelihood cannot be evaluated at the point where the optimizer
stopped. (A negative binomial fit of counts that are not overdispersed used to be such a case,
with :math:`\theta` running off to infinity; :math:`\theta` is now bounded, see ``theta``.)

.. attribute:: deviance

:math:`-2` times the log-likelihood (``loglik``), for every model; it is what model
comparison uses. It is *not* R's ``deviance()`` except for a binary (binomial) response,
whose saturated log-likelihood is 0: for the residual deviance, see ``residual_deviance``.

.. attribute:: residual_deviance

Residual deviance of a frequentist model without random effects or smooths, as R's
``deviance()``: the residual sum of squares for a Gaussian model, :math:`2\sum[y\log(y/\mu)
- (y - \mu)]` for a Poisson model, :math:`-2` times the log-likelihood for a binomial
(binary) model, and for a negative binomial model the deviance at the estimated
:math:`\theta`, as ``MASS::glm.nb``. NaN for the beta and Student *t* families (they have
no saturated model in the sense of generalized linear models, and R's ``betareg`` and
glmmTMB do not report one), for mixed models, GAMs and Bayesian fits.

.. attribute:: null_deviance

Deviance of the null model, as R's ``null.deviance``: the model with the intercept alone
(and the offset, if there is one: the null model is then fitted by itself) when the formula
has an intercept, and the model :math:`\eta` = offset (:math:`\eta = 0` without offset)
when it has none, as in R, even when the formula without intercept is the same model as one
with an intercept (``y ~ 0 + a``). A negative binomial null model has the :math:`\theta` of
the fitted model, as ``glm.nb``. NaN where ``residual_deviance`` is. With
``residual_deviance``, it gives a likelihood-ratio test of the model against the null model
(:math:`\chi^2` on ``df_null - df`` degrees of freedom, for the binomial and Poisson
families) or a deviance-based pseudo-R², :math:`1 -` ``residual_deviance`` / ``null_deviance``.

.. attribute:: df_null

Degrees of freedom of the null model, as R's ``df.null``: :math:`n - 1` with an intercept,
:math:`n` without; 0 where ``null_deviance`` is NaN.

.. attribute:: r2

R² (Gaussian fixed-effects models only), :math:`1 - \mathrm{RSS}/\mathrm{TSS}`, both sums of
squares computed on the response minus the offset, if there is one. The total sum of
squares is always centred, :math:`\sum (y_i - o_i - \overline{y - o})^2`, whether or not the
formula has an intercept, so that ``y ~ 0 + a`` and ``y ~ a`` (the same model) have the same
R². R uses the uncentred sum :math:`\sum (y_i - o_i)^2` for a formula without intercept: its
R² is then larger, and not comparable with that of a model with an intercept. A model without
intercept and without a factor that can stand for it can have a negative R² (it fits worse
than a constant).

.. attribute:: adj_r2

Adjusted R² (Gaussian fixed-effects models only),
:math:`1 - [\mathrm{RSS}/(n - p)] / [\mathrm{TSS}/(n - 1)]`, with :math:`p` the number of
coefficients and the total sum of squares of ``r2``.

.. attribute:: r2_marginal

Nakagawa marginal R² (mixed models only).

.. attribute:: r2_conditional

Nakagawa conditional R² (mixed models only).

.. attribute:: rse

Residual standard error (Gaussian only).

.. attribute:: df

Residual degrees of freedom, :math:`n - p` for every family, as R's ``df.residual`` (for
GAMs, rounded :math:`n -` EDF; for mixed models, :math:`n - p` too, as lme4 reports for
GLMMs). It is the reference of the tests of linear models only; see ``coef_df``.

.. attribute:: coef_df

Array of the degrees of freedom of the reference distribution of each coefficient's test,
in the order of ``coef_names``:

- linear models (Gaussian, no random effects): the residual degrees of freedom
  :math:`n - p` (*t* test);
- Gaussian GAMs: :math:`n -` EDF for the parametric coefficients (*t* test), NaN for the basis
  coefficients of the smooths; with a random term (``s(g, bs=re)``, ``s(g, by=x, bs=re)``,
  ``s(x, g, bs=fs)``) and REML (the default), Satterthwaite's degrees of freedom of each
  parametric coefficient, as for the mixed models (``mgcv`` uses :math:`n -` EDF here too); the
  same rule gives the degrees of freedom of ``predict()`` intervals, marginal means, contrasts
  and trends;
- Gaussian mixed models: Satterthwaite's degrees of freedom of each coefficient, as lmerTest
  computes them (*t* test); NaN where they could not be computed, and then the *p*-value is
  NaN too (the ``warning`` says why);
- every other frequentist model (GLMs, non-Gaussian GAMs and mixed models, the negative
  binomial, beta and Student *t* families): ``inf``, the standard normal (*z* test).

Empty for Bayesian fits.

.. attribute:: theta

Dispersion parameter of the negative binomial (the ``size`` of R's ``dnbinom``, ``sigma()`` of a
glmmTMB ``nbinom2`` fit: the variance is :math:`\mu + \mu^2/\theta`, so that a larger
:math:`\theta` means less overdispersion); 0 for the other families. In frequentist fits it is at
most :math:`10^6`; a fit that stops below it is moved to it when its log-likelihood is not lower
there (see *Supported model types* in the chapter on statistical analysis). An estimate on that
bound means that the counts show no evidence of overdispersion: the fit is converged, its
log-likelihood is the negative binomial one at :math:`\theta = 10^6`, ``well_identified`` is false,
and ``warning`` says so and gives the factor :math:`1 + \mu/\theta` by which the variance still
exceeds the Poisson variance at the largest fitted mean (negligible for small counts; the Poisson
model is then the natural alternative).

.. attribute:: phi

Precision parameter (beta only; 0 otherwise).

.. attribute:: sigma

Scale parameter (Student *t* only; 0 otherwise).

.. attribute:: nu

Degrees of freedom (Student *t* only; 0 otherwise). It is restricted to [2, 1000]; an estimate on
either bound is not an estimate of :math:`\nu`, and the model then has ``well_identified`` set to
false and a ``warning`` that says which bound was reached.

.. attribute:: converged

Boolean indicating whether the optimizer converged. Binomial and Poisson models without random
effects are fitted by iteratively reweighted least squares (IRLS), which is converged when, after
a full step, the residual deviance changed by less than :math:`10^{-8}` of its magnitude (R's rule)
and no coefficient moved by more than :math:`10^{-8}` times the sum of its magnitude and its
standard error (both independent of the units of the predictors); at most 200 iterations. For mixed models the same rule is applied
however the optimizer stopped: the fit is converged when restarting the optimizer from the point
where it stopped no longer improves the log-likelihood by more than :math:`10^{-8}` times its
magnitude. A Gaussian mixed model whose residual standard deviation is so small relative to the
standard deviations of its random effects that its fixed effects cannot be computed accurately in
double precision (fewer than four significant digits left in their information matrix) is not
converged either. A fit that did not converge always has a ``warning`` that says why.

.. attribute:: niter

Number of iterations (0 for OLS).

.. attribute:: optimizer

Name of the optimizer that produced the fit (e.g. ``"newton"``).

.. attribute:: well_identified

Boolean indicating whether the fit is well identified, that is, whether none of the following
was detected (each one sets it to false and comes with a ``warning``):

- a boundary (singular) fit of a frequentist mixed model: a random-effect standard deviation
  estimated as zero, or a correlation between random effects of :math:`\pm 1` (more generally,
  a covariance matrix of the random effects of a grouping factor that is singular);
- a random slope for a predictor that is constant within every level of its grouping factor;
- a Student *t* :math:`\nu` on a bound of [2, 1000];
- a Gaussian mixed model whose fixed effects cannot be computed accurately because its residual
  standard deviation is tiny relative to the standard deviations of its random effects (see
  ``converged``);
- a negative binomial :math:`\theta` on its upper bound, :math:`10^6` (frequentist fits): the
  counts show no evidence of overdispersion (see ``theta``);
- separated data in a binomial model, or, in a Poisson or negative binomial model, coefficients
  that describe only observations whose response is 0 (see ``warning``), with or without smooth
  terms or random effects;
- for a GAM, a smoothing parameter that stopped on the lower bound of its search although the
  criterion still decreases beyond it and the fit would still change there (the search was cut
  short; a smooth already at its unpenalized fit is not flagged);
- for a non-Gaussian mixed model, a Hessian of the log-likelihood in all the parameters that
  is not positive definite at the estimates: the standard errors are then those given the
  variance parameters, which are too small (the ``warning`` says so).

Other forms of weak identification are not detected: for example, the variance of a grouping
factor that is also entered as a fixed effect is not identified by the data, but such a fit is not
flagged.

.. attribute:: warning

A warning string describing potential problems detected during fitting, or an empty
string if there were none. Several warnings are separated by newlines. They include a boundary
(singular) fit, which names the random effects concerned ("the standard deviation of the random
effect 'x' by 'speaker' is estimated as zero", "the correlation between the random effects
'Intercept' and 'x' by 'speaker' is estimated as +1"); non-convergence, with its reason; the
structural and Student *t* conditions listed under ``well_identified``; a request for REML that was
fitted by ML; the summary of a multistart fit; separated data ("the data are separated: ...
the coefficient g[t] cannot be estimated ...", which names every coefficient that cannot be
estimated and says that the others are valid; in a Bayesian fit, "The data are separated: for
g[t], the posterior rests on the prior on one side and is skewed, so its normal approximation is
rough"; in a frequentist mixed model, "The data are separated by the fixed effects: ... the
coefficient g[t] cannot be estimated ...", first, which says that the other coefficients and the
variances of the random effects are those of the fit without the separated observations); a negative binomial :math:`\theta` on its upper
bound ("the counts show no evidence of overdispersion, so theta is not estimated ... at most 1 + ..."); beta responses within :math:`10^{-8}` of 0 or 1 ("5 of the 300 responses are within 1e-8
of 0 or 1 ..."); for a GAM, a random-effect smooth whose variance is estimated as zero ("Boundary
(singular) fit: the standard deviation of the random-effect smooth s(g, bs=re) is estimated as zero
...", a note that leaves ``well_identified`` true), a smoothing parameter whose search was cut short
on its lower bound, and difference smooths without the main effect of their factor (a note: the
levels are then given the same mean height); standard errors that could not be computed;
an essentially perfect fit of a linear model (a residual variance below :math:`10^{-30}` times the mean square of the fitted values, R's rule: the standard errors, tests and log-likelihood are then not meaningful); for a Gaussian mixed model, fixed effects that cannot be computed accurately because the residual standard deviation is tiny (see ``converged``); and, for a Bayesian mixed model whose random terms have 10 or more variance and correlation parameters in all (a term with :math:`q` correlated effects counts :math:`q(q+1)/2`: one term of four correlated effects, or two crossed terms of three), a note that gives the total, names each term with its variances, correlations and effects, says that such results have not been compared with a sampler and should be confirmed with one if a conclusion rests on them, and how to write uncorrelated effects (it leaves ``well_identified`` true; see :ref:`bayesian-range`). As in lme4, a boundary fit is a warning, not a
failure: the estimates are a maximum of the likelihood, but a simpler random-effects structure
fits the data as well. :func:`summarize` prints every warning.

.. attribute:: prior_warning

A warning string emitted when a custom prior looks misconfigured relative to the data
scale (see :ref:`prior-scale-awareness`); empty otherwise.

.. attribute:: fitted

Array of fitted values from the model.

.. attribute:: residuals

Array of response residuals (observed − fitted) from the model.

.. attribute:: coef_names

List of fixed-effect coefficient names (e.g. ``"Intercept"``, ``"vowel[i]"``), in the same
order as the arrays returned by :func:`get_coef` and the ``se``, ``stat`` and ``p`` fields.
The terms come in the order of the formula; ``vowel[i]`` is the column of level ``i``
(a contrast with the reference level, or the indicator of the level when the factor is coded
by one column per level, as in ``y ~ 0 + vowel``) and ``vowel[i]:gender[M]`` a column of
their interaction.

.. attribute:: se

Array of standard errors of the fixed-effect coefficients. A standard error that cannot be
computed is NaN, and so are its statistic and *p*-value.

.. attribute:: stat

Array of test statistics (z or t values) of the fixed-effect coefficients.

.. attribute:: p

Array of *p*-values of the fixed-effect coefficients, from the distribution given by
``coef_df`` (*t* with those degrees of freedom, or the standard normal). They are computed
from the upper tail of the distribution, so that small values keep their accuracy down to
about :math:`10^{-300}` (they used to be 0 below about :math:`10^{-16}`): ``log(m.p[k])``
and multiplicity corrections are meaningful.

.. attribute:: ranef_names

List of random-effect standard-deviation labels (e.g. ``"sd(Intercept|speaker)"``,
``"sd(residual)"``). Empty for fixed-effects-only models.

.. attribute:: ranef_sd

Array of random-effect standard deviations, in the same order as ``ranef_names``. For a Bayesian fit, their
values at θ*, the mode of the posterior of the hyperparameters, in which the coefficients are integrated out
(their posterior means and intervals are ``hyper_posterior_mean`` and the following fields); the same holds for
``rse``, ``theta``, ``phi``, ``sigma`` and ``nu``.

.. attribute:: estimation

A string indicating the estimation method: ``"Frequentist"`` or ``"Bayesian"``.
Available on all models.

.. attribute:: fit_method

A string indicating which frequentist method was used: ``"ML"`` or ``"REML"``. REML applies
only to Gaussian linear mixed models, and is their default; for the other fits without smooth
terms this is ``"ML"``. For a GAM it names the criterion that selected the smoothing
parameters: ``"REML"`` (the default), ``"GCV"`` (Gaussian) or ``"UBRE"`` (Poisson, binomial);
a GAM saved by an earlier version without a method reads ``"GCV"`` or ``"UBRE"``, its default
then. With ``"rho": "auto"``, ρ is chosen by the profile of the REML criterion whatever
``fit_method`` says (the summary's *Estimation* line says both). For Bayesian fits, this returns
``"ML"`` (``"REML"`` for Bayesian GAMs), so use ``estimation`` to distinguish Bayesian from
frequentist fits.

.. attribute:: waic

WAIC (Watanabe–Akaike information criterion). NaN for frequentist models.

.. attribute:: loo_ic

LOO-IC (leave-one-out information criterion): computed without draws for mixed models, GAMs and models without random
effects in the negative binomial, beta and Student-*t* families (see ``loo_flagged``), by PSIS-LOO on the posterior
draws otherwise (Gaussian, binomial and Poisson models without random effects). NaN for frequentist models.

.. attribute:: p_waic

Effective number of parameters from WAIC. NaN for frequentist models.

.. attribute:: p_loo

Effective number of parameters from LOO-IC. NaN for frequentist models.

.. attribute:: se_waic

Standard error of WAIC. NaN for frequentist models.

.. attribute:: se_loo

Standard error of LOO-IC. NaN for frequentist models.

.. attribute:: lppd

Log pointwise predictive density. NaN for frequentist models.

.. attribute:: pareto_k

Array of per-observation Pareto *k* diagnostics from PSIS-LOO, equal to those of the R package loo on
the same draws. Empty for frequentist models and for models whose LOO-IC is computed without draws (see
``loo_flagged``). LOO-IC is reliable when they are all below
``pareto_k_threshold``; above it, LOO-IC may be unreliable, and so may WAIC. A value can be infinite.

.. attribute:: pareto_k_threshold

The value of *k* above which an observation is problematic: :math:`\min(1 - 1/\log_{10} S,\, 0.7)`
for *S* posterior draws, as in loo (0.67 for 1000 draws). NaN for frequentist models and without draws.

.. attribute:: loo_flagged

For models whose WAIC and LOO-IC are computed without draws (see ``loo_ic``), an array with one value per
observation: 1 when its leave-one-out value may be unreliable, 0 otherwise (see *Flagged observations* in the chapter on
statistical analysis). Empty for the other models, which have ``pareto_k``.

.. attribute:: p_waic_i

Array of the contributions of the observations to ``p_waic``. Empty for frequentist models. WAIC may be
unreliable when some are above 0.4.

.. attribute:: log_marginal

Log-marginal likelihood, :math:`\log p(y)`, with the coefficients, the random effects and the hyperparameters
integrated out under their priors (normalising constants included, so that it does not depend on the origin or
the unit of a predictor under the default priors, and moves by :math:`-n \log c` when the response of a Gaussian
or Student-*t* model is multiplied by :math:`c`; in a GAM, by :math:`-(n - M) \log c`, *M* the number of
directions of the smooths that their penalties leave unpenalized, whose prior is flat): by quadrature over σ for a Gaussian model without random effects; otherwise as
the integral over the hyperparameters that the fit computes, in which the coefficients (and random effects) are
integrated out, exactly for a Gaussian response and by the Laplace approximation otherwise (corrected by adaptive
Gauss–Hermite quadrature over the random effects of each level in binomial, Poisson and negative binomial models with
one random term, and by importance sampling in Bayesian GAMs). NaN for frequentist models.

.. attribute:: log_marginal_se

The Monte Carlo standard error of ``log_marginal``: 0 when no sampling was involved (a Gaussian model without random
effects, one or two hyperparameters), positive when the integral over the hyperparameters was computed by sampling
(three hyperparameters or more, GAMs), and infinite when the sampling was too uneven for an error to be estimated.
It does not include the error of the Laplace approximation. NaN for frequentist models.

Models that contain smooth terms (GAMs, e.g. ``f0 ~ s(time)``) additionally expose:

.. attribute:: n_smooth

Number of smooth terms in the model (0 if none).

.. attribute:: smooth_names

List of smooth-term labels, the same as in the summaries (e.g. ``"s(time)"``; ``"s(time):vowel[a]"`` for
level *a* of a by-factor smooth, mgcv's ``s(time):vowela``; ``"s(time):vowel[i-a]"`` for the difference smooth
of level *i* from the reference level *a*, in ``F2 ~ vowel + s(time) + s(time, by=vowel)``; ``"s(time):z"``
for a numeric by-variable *z*; ``"s(speaker, bs=re)"`` for a random-effect smooth and ``"s(speaker):dur"``
for a random slope ``s(speaker, by=dur, bs=re)``; ``"te(time,dur)"`` and ``"ti(time,dur)"`` for tensor
products;
``"s(time, speaker, bs=fs)"`` or ``"s(time, speaker, bs=fs, xt=cr)"`` for a random smooth (thin plate or
cubic), with ``":vowel[i]"`` for the level of a ``by``-factor
and ``":vowel[i-a]"`` for a random difference smooth). The coefficients of a random smooth are named
``s(time,speaker).1``, ... (with the same suffixes), as in mgcv.

.. attribute:: smooth_edf

Array of effective degrees of freedom, one per smooth term.

.. attribute:: smooth_F

Array of test statistics, one per smooth term: *F* for Gaussian GAMs (the scale is estimated), the χ²
statistic (mgcv's ``Chi.sq``) for the other families.

.. attribute:: smooth_ref_df

Array of the reference degrees of freedom of the tests (the summary's ``Ref.df``), one per smooth term.
For a Gaussian GAM, ``smooth_F`` is the χ² statistic divided by this number. For a random-effect smooth or
a random smooth it is the number of non-zero eigenvalues of the covariance of its coefficients (those
above :math:`10^{-9}` of the largest): with an intercept in the model, the effects of 12 speakers count 11.

.. attribute:: smooth_p

Array of approximate *p*-values, one per smooth term. Values below :math:`10^{-10}` are returned as 0:
the routine that computes them is accurate to about :math:`10^{-11}` in absolute terms, so the digits of
a smaller value would be noise (``mgcv`` returns 0 below about :math:`2 \times 10^{-5}`).

.. attribute:: smooth_log_lambda

Array of log10 smoothing parameters, one per smooth term, except that a tensor product
smooth ``te()`` or ``ti()`` has one per margin (in the order of its variables), a thin plate random
smooth ``s(x, g, bs=fs)`` two (the wiggliness of its curves, then the random intercept), and a cubic
random smooth ``s(x, g, bs=fs, xt=cr)`` three (the wiggliness, then the ridges of the two directions of their
straight lines; see *Random smooths* in the chapter on statistical analysis). They are on
``mgcv``'s scale (``log10(m$sp)``) for the response as given, the Student-*t* family included (its
fit is made on a rescaled response and carried back, so that it is the same model in every unit:
multiplying the response by *c* shifts these values by :math:`-2 \log_{10} c`; a Bayesian fit too, at
the posterior mode of the hyperparameters).

.. attribute:: smoothing_score

The criterion of the smoothing parameters at the optimum (mgcv's ``gcv.ubre``): the REML score (the
negative restricted log-likelihood, with the log-determinant of the AR(1) transform) or the GCV score. NaN
for UBRE fits (Poisson and binomial GAMs fitted with ``fit_method = "GCV"``) and for models without smooth
terms.

.. attribute:: rho

The AR(1) coefficient ρ of the residuals of a Gaussian GAM (given, or estimated with ``"rho": "auto"``); 0
without AR(1).

.. attribute:: ar_series

The number of AR(1) series (0 without AR(1)). With a ``series`` column and no ``time`` column, a series
starts wherever the value of the column changes, so a value whose rows are not contiguous starts several
series: the fit then warns, and the summary gives the number of distinct values next to the number of
series.

.. attribute:: normalized_residuals

The residuals of an AR(1) GAM passed through the AR(1) transform of the fit (mgcv's ``std.rsd``): the first
residual of each series as it is, then :math:`(e_t - \rho e_{t-1})/\sqrt{1 - \rho^2}`. They should show no
autocorrelation if ρ is right.


.. _prior-specification:

Prior specification
-------------------

A prior specification (a ``PriorSpec`` object) controls the prior distributions used for
Bayesian model fitting. Create one by calling the :func:`Prior` factory function, then
optionally configure individual priors before passing it to :func:`fit`.

When a prior field is left at its default, Phonometrica replaces it at fit time with a
data-dependent weakly informative prior, which does not depend on the units of the response
nor on the origin and units of the predictors (the rule of Gelman et al., 2008; for a Gaussian
response, the documented default of rstanarm). These are not brms's defaults. Setting a prior
explicitly disables auto-scaling for that component. The values are checked when they are set
(a standard deviation or a scale must be positive, α between 0 and 1, a shape or a rate positive,
η positive), and again by :func:`fit`, which also refuses a prior set by name on a coefficient
the model does not have, and lists the coefficients.

.. _prior-scale-awareness:

.. warning::

   **Match the prior scale to the response scale.**  Custom priors supplied via
   :func:`set_fixed`, :func:`set_variance`, and :func:`set_residual` are applied on the
   *link scale* of the model, which for identity-link families (Gaussian, Student-t) is
   the raw response scale.  Data on a Hz scale (e.g. F1 formant values in the hundreds)
   will have slope coefficients of similar magnitude, so a tight prior like ``N(0, 10)``
   acts as a very strong shrinkage toward zero — pulling coefficients away from their
   data-supported values and, for Student-t specifically, causing the optimizer to
   inflate ``sigma`` and push ``nu`` to its upper bound as it compensates.

   For logit-link families (Binomial, Beta) and log-link families (Poisson, Negative
   Binomial), coefficients live on a transformed scale and are typically O(1), so
   ``N(0, 10)`` is a loose prior by default.  Custom priors on these families can
   usually use moderate scales without issue.

   When in doubt, omit the ``set_fixed`` call and let the auto-scaled defaults apply
   (the factory default is to auto-scale every field).  Phonometrica will emit a
   ``prior_warning`` on the fitted model when the residual scale of an identity-link
   fit exceeds 1.5 × sd(*y*), which reliably flags this class of misconfiguration.

.. function:: Prior()

Creates a new prior specification with all fields set to auto-scaled defaults. (``Prior``
is a factory function returning a ``PriorSpec`` value; classes are not constructible
directly in the new engine.) With *s* = 2.5 × sd(*y*) for the Gaussian and Student *t*
families, and *s* = max(2.5, 2.5 × sd(*y*)) on the logit or log scale for the others,
computed on the rows the model uses, the defaults are:

* Intercept: Normal(*m*, *s*) on the value of the linear predictor at the means of the
  predictors, *m* the mean of *y* (the logit of the proportion of ones, the log of the mean
  count, for binomial, beta and count responses); in a model without an intercept whose first
  factor gives the means of its levels (``y ~ 0 + vowel``), the same prior on each level mean at
  the means of the other predictors
* Slopes: Normal(0, *s* / *d*), *d* the standard deviation of a numeric predictor (the
  product of the standard deviations of the numeric predictors of an interaction), 1 for the
  levels of a factor; a term that interacts with a numeric predictor is taken at the mean of
  that predictor (the effect of a factor at the mean of *x* in ``x * f``)
* Variance components: PC(*s*, 0.05); PC(*s* / *d*, 0.05) for a random slope of a numeric
  predictor; PC(2.5, 0.05) for the smooths of a binomial GAM
* Correlations of random effects: LKJ(1). In a term with a random intercept and random slopes
  of numeric predictors, this prior and those of the standard deviations are on the effects with
  the predictors at their means (the random intercept at the mean of each predictor)
* Residual SD (Gaussian) and scale σ (Student *t*): PC(*s*, 0.05)
* NB θ: Gamma(1, 0.01), in every negative binomial model
* Beta φ: Gamma(1, 0.01), in every beta model
* Student *t* ν: Gamma(2, 0.1), restricted to [2, 1000]

See the priors section of the Analysis chapter for the reasons.

Example::

   var prior = Prior()

------------

.. function:: set_fixed(prior, mean, sd)

Sets the prior of every slope coefficient to Normal(``mean``, ``sd``), as given, in the units
of the coefficients (it is not divided by the standard deviation of the predictor). The
intercept keeps its automatic prior, at the means of the predictors, unless it is set by name
with ``set_fixed(prior, "Intercept", mean, sd)``. Disables auto-scaling for the slopes.

.. note::

   The ``sd`` value is on the link scale of the model.  For identity-link families
   (Gaussian, Student-t) fit to data on a Hz or dB scale, a small ``sd`` such as ``10``
   strongly shrinks coefficients toward the prior mean and may produce a degenerate
   fit.  See :ref:`prior-scale-awareness` for details.

Example::

   var prior = Prior()
   set_fixed(prior, 0, 5)   # N(0, 5) for all slopes

------------

.. function:: set_fixed(prior, name, mean, sd)

Sets a Normal prior for a specific coefficient identified by ``name`` (e.g.
``"Intercept"``, ``"age"``), as named in ``coef_names``. This overrides the default
fixed-effects prior for that coefficient only. A prior on ``"Intercept"`` is a prior on the
intercept itself, the value of the linear predictor when every predictor is zero (the
automatic one is at the means of the predictors).

Example::

   var prior = Prior()
   set_fixed(prior, "Intercept", 500, 100)  # informative prior for intercept (e.g. F1 in Hz)

------------

.. function:: set_variance(prior, type, scale)
              set_variance(prior, type, param1, param2)

Sets the prior for random-effect standard deviations (variance components), which is also
the prior for the standard deviation of each smooth term of a GAM. ``type`` is one
of ``"pc"`` (penalized complexity), ``"half_cauchy"`` (Half-Cauchy), or ``"half_normal"``
(Half-Normal). Disables auto-scaling for variance components: the prior applies as given to
every standard deviation, random slopes included, and with the LKJ prior it is on the random
effects as they are in the model (the random intercept at zero on each predictor), not at the
means of the predictors.

Without this call, the scale is set from the data, except for binomial GAMs, whose smooths
(``s(g, bs=re)`` included) get PC(2.5, 0.05). Binomial mixed models keep the data-scaled
prior, so ``(1|g)`` and ``s(g, bs=re)`` have different defaults for a binary response; call
``set_variance()`` to give both the same prior. See the priors section of the Analysis
chapter.

For ``"pc"``, two parameters are required: ``param1`` is the upper bound *u* and ``param2``
is the tail probability α, such that P(σ > *u*) = α. For ``"half_cauchy"`` and
``"half_normal"``, only ``scale`` (the scale parameter) is needed.

Example::

   var prior = Prior()
   set_variance(prior, "pc", 50, 0.05)          # PC prior: P(σ > 50) = 0.05
   set_variance(prior, "half_cauchy", 25)       # Half-Cauchy(25)

------------

.. function:: set_residual(prior, type, scale)
              set_residual(prior, type, param1, param2)

Sets the prior for the residual standard deviation of the Gaussian family, which is also the
prior of the scale σ of the Student *t*. Same syntax as :func:`set_variance`. Disables
auto-scaling for the residual prior. In every Gaussian model, with or without random effects,
the residual standard deviation is integrated out under this prior.

Example::

   var prior = Prior()
   set_residual(prior, "pc", 100, 0.05)

------------

.. function:: set_negbin_theta(prior, shape, rate)

Sets a Gamma(``shape``, ``rate``) prior for the negative binomial overdispersion parameter θ,
used in every negative binomial model (with or without random effects or smooth terms).

Example::

   var prior = Prior()
   set_negbin_theta(prior, 2, 0.1)  # Gamma(2, 0.1) — more informative than default

------------

.. function:: set_beta_phi(prior, shape, rate)

Sets a Gamma(``shape``, ``rate``) prior for the beta regression precision parameter φ, used in
every beta model.

Example::

   var prior = Prior()
   set_beta_phi(prior, 1, 0.01)

------------

.. function:: set_lkj(prior, eta)

Sets an LKJ prior on the correlation matrix of correlated random effects (e.g. a random
intercept and random slope for the same grouping factor). The density is

.. math::

   p(R \mid \eta) \propto |R|^{\eta - 1}

where *R* is the correlation matrix derived from the random-effect covariance.

``eta`` must be strictly positive. The default is ``1.0``, which is uniform over
correlation matrices (equivalent to placing no prior on the correlation structure).
Values greater than 1 concentrate posterior mass toward the identity (favouring
independent random terms); values less than 1 push toward strongly correlated random
terms. ``eta = 2`` is a common mildly regularising choice — it downweights extreme
correlations (±1) that would indicate a degenerate covariance — and matches the
convention used in brms and in Vasishth et al. (2018).

The prior is only active when a grouping factor has two or more random terms (e.g. an
intercept plus a slope); for intercept-only random effects it has no effect. Set with this
function, it is on the correlations of the random effects as they are in the model (the random
intercept at zero on each predictor), and so are the priors of their standard deviations; the
default LKJ(1) is on those of the effects with the numeric predictors at their means.

Reference: Lewandowski, Kurowicka & Joe (2009), *J. Multivariate Anal.*

Example::

   var prior = Prior()
   set_lkj(prior, 2)   # LKJ(2): mildly regularising

------------

.. function:: set_student_nu(prior, type, a, b)

Sets the prior of the degrees of freedom ν of the Student *t* family. With ``type`` =
``"gamma"``, Gamma(``a``, ``b``) (shape, rate; the default is Gamma(2, 0.1)); with ``"uniform"``,
the uniform distribution between ``a`` and ``b``, which must satisfy 2 ≤ ``a`` < ``b`` ≤ 1000.
Either way ν is restricted to [2, 1000].

Example::

   var prior = Prior()
   set_student_nu(prior, "gamma", 2, 0.1)      # the default
   set_student_nu(prior, "uniform", 2, 1000)   # flat on [2, 1000]


.. _bayesian-model-fields:

Bayesian model fields
---------------------

When a model is fitted with Bayesian estimation (by passing a prior specification to
:func:`fit`), the following additional fields are available on the ``Model`` object.
These fields are empty arrays for frequentist models.

.. attribute:: posterior_mean

Array of posterior means for each fixed-effect coefficient (length = number of fixed effects).
This is the quantity reported as "Estimate" in the Bayesian summary.

.. attribute:: posterior_mode

Array of posterior modes (MAP estimates) for each fixed-effect coefficient. For binomial and
Poisson models without random effects, this is the mode of the posterior, found by Newton's
method (it is finite also when the data are separated). For models whose variance or
dispersion parameters are integrated out (mixed models, GAMs, Gaussian models without random
effects, negative binomial, beta and Student *t* models), it is the conditional mode at θ*, the
mode of the posterior of those parameters with the coefficients integrated out (for a
Gaussian model without random effects, the mode of log σ). For symmetric posteriors, the mode
equals the mean; they may differ for small samples.

.. attribute:: posterior_median

Array of posterior medians (0.5 quantile of the marginal posterior) for each fixed-effect
coefficient. Computed from the CDF of the mixture for models integrated over their hyperparameters.

.. attribute:: posterior_sd

Array of posterior standard deviations for each fixed-effect coefficient. This is the
quantity reported as "Est.Error" in the Bayesian summary.

.. attribute:: ci_lower

Array of lower bounds of the 95% credible interval for each fixed-effect coefficient.

.. attribute:: ci_upper

Array of upper bounds of the 95% credible interval for each fixed-effect coefficient.

.. attribute:: pd

Array of probability-of-direction values for each fixed-effect coefficient. The pd is
defined as max(P(β > 0), P(β < 0)) and ranges from 0.5 (no evidence for either direction)
to 1.0 (certainty). It is the Bayesian counterpart to a two-sided *p*-value. It comes from the
same posterior distribution as ``ci_lower`` and ``ci_upper`` (for a mixed model, the CDF at 0 of
the mixture over the hyperparameters), so that it is at least 0.975 exactly when the 95% credible
interval excludes 0.

.. attribute:: hyper_names

List of hyperparameter labels (e.g. ``"sd(Intercept|speaker)"``, ``"cor(Intercept,x|speaker)"``,
``"sd(residual)"``, ``"theta(NB)"``, ``"phi(beta)"``, ``"sigma(student)"``, ``"nu(student)"``). A
Bayesian GAM has one for the standard deviation of each smooth: ``"sd(s(x))"``,
``"sd(s(x:a))"`` for level ``a`` of a by-factor smooth, ``"sd(s(x):g[b-a])"`` for a difference
smooth, ``"sd(s(x):z)"`` for a numeric by-variable, ``"sd(te(x*z))[x]"`` for each
variable of a tensor product smooth, ``"sd(Intercept|g)"`` for ``s(g, bs=re)``, and
``"sd(s(x|g))[1]"`` and ``"[2]"`` for a thin plate random smooth ``s(x, g, bs=fs)`` (the wiggliness
of the curves, then the random intercept), ``"[1]"`` to ``"[3]"`` for a cubic one ``s(x, g, bs=fs, xt=cr)`` (the
wiggliness, then the two straight-line directions).

.. attribute:: hyper_posterior_mean

Array of hyperparameter posterior means, in the same order as ``hyper_names``: the mean of the parameter itself
(the standard deviation, the correlation, σ, θ, φ or ν), not of its logarithm. For mixed models the posterior
of the hyperparameters is that with the coefficients and the random effects integrated out (exactly for a
Gaussian model, by the Laplace approximation otherwise); it is summarized over the weighted points of the
integration over the hyperparameters (see the section *Estimation method* of the manual's chapter on
statistical analysis), as are those of GAMs and of negative binomial, beta and Student *t* models without random
effects.

.. attribute:: hyper_posterior_sd

Array of hyperparameter posterior standard deviations (of the parameter itself, as the mean).

.. attribute:: hyper_ci_lower

Array of lower bounds of the 95% credible intervals for the hyperparameters: the 2.5% quantile of the weighted
points, taken on the scale of the logarithm (a standard deviation or a dispersion parameter) or of the Fisher
transform (a correlation) and transformed back. With one hyperparameter the density tabulated along its axis is
interpolated between the points; with two, each point of the lattice is spread over its cell. The mean, the SD and
the interval describe the same distribution. The bounds rest on the tails of the posterior and are less accurate
than the mean, especially for a standard deviation close to zero.

.. attribute:: hyper_ci_upper

Array of upper bounds of the 95% credible intervals for the hyperparameters (the 97.5% quantile, as above).

.. attribute:: integration_points

The number of values of the hyperparameters that the posterior is mixed over (an integer): the nodes of the
density tabulated along its axis (one hyperparameter), the points of the lattice (two), or the 256 + 128 *d*
points sampled (*d* ≥ 3, at most 1024; 128 + 64 *d*, at most 512, for a GAM). 0 for a fit that is not integrated
over hyperparameters (a frequentist fit, a Bayesian binomial or Poisson model without random effects).

.. attribute:: integration_ess

The effective sample size of the weights of the sampled points, 1 / Σ w², with the weights normalized
(three or more hyperparameters in a mixed model, every Bayesian GAM): between 1 and ``integration_points``, and
low when a few points carry most of the weight. Below 15% of ``integration_points`` the fit also warns that the
posterior of the hyperparameters was hard to integrate. NaN for the deterministic rules of one and two
hyperparameters, and for fits that are not integrated over hyperparameters.

Example::

   var prior = Prior()
   var m = fit("f1 ~ vowel + gender + (1|speaker)", ds, prior)

   print("Estimation: {m.estimation}")           # "Bayesian"
   print("Intercept posterior mean: {m.posterior_mean[1]}")
   print("Intercept 95% CrI: [{m.ci_lower[1]}, {m.ci_upper[1]}]")
   print("Intercept pd: {m.pd[1]}")

   # Frequentist fields (AIC, BIC, loglik) remain available
   print("AIC = {m.aic}")

.. note::

   WAIC, LOO-IC, and log-marginal likelihood are available both through :func:`summarize`
   and as individual model fields (``waic``, ``loo_ic``, ``log_marginal``, etc.; see
   `Model fields`_).


References
----------

.. [HAR2024] Hartig, Florian. 2024. DHARMa: Residual Diagnostics for Hierarchical (Multi-Level / Mixed) Regression Models. R package version 0.4.7. https://CRAN.R-project.org/package=DHARMa.
