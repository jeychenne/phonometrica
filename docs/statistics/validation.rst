.. _stat-validation:

Validation
==========

Phonometrica's statistical engine is tested against reference implementations in R. This page says what is compared, and how
closely the results agree.

.. _validation-scope:

What is compared
----------------


* **Regression models** of every supported family (Gaussian, binomial, Poisson, negative
  binomial, beta, Student *t*), with fixed effects, random intercepts and slopes, and
  crossed and nested grouping factors, under ML and REML, are compared with ``lm``,
  ``lme4``, ``glmmTMB`` and ``MASS``: coefficients, standard errors, variance components,
  estimated marginal means, residual diagnostics and information criteria. They are ready
  for use in published work.
* **Generalized additive models** are compared with ``mgcv`` in the same way, for every
  family. They cover a subset of what ``mgcv`` offers (see :ref:`Generalized additive models <stat-generalized-additive-models>`) and are
  newer than the regression models, so you are encouraged to cross-check them in R before publishing.
* **Bayesian models** are fitted with deterministic approximations in the spirit of INLA
  — Laplace approximations and numerical integration over the variance parameters (see
  :ref:`Bayesian estimation method <stat-bayesian-estimation-method>`) — rather than by MCMC sampling, and results come in seconds. They
  are validated against exact posteriors where these can be computed, against R-INLA, and
  against ``brms`` (Stan): for models with one or two random terms and two or three correlated
  effects per grouping factor, in every family and in GAMs, posterior means agree with
  ``brms`` to within a small fraction of a posterior standard deviation and posterior SDs to
  within a few percent, and the results can be reported as they are. Model comparison between
  non-Gaussian models with crossed random terms, Student *t* models with ν close to 2,
  separated data and a few other cases call for confirmation with ``brms`` when a conclusion
  hinges on them, and models with many correlated random effects per group are out of reach
  (see :ref:`What to expect of the approximation <bayesian-range>`).


Optimizers and convergence criteria differ between implementations, so expect agreement to several digits rather than to machine
precision.

.. _validation-compare-gams:

Comparison of GAMs
------------------

A likelihood ratio test on the penalized fits, with the parametric coefficients as degrees of freedom, rejected a true null
hypothesis in a third of the cases or more: this is why GAMs are compared by their ML scores. In simulations with no effect,
the test on the ML scores rejected at the 5 % level about as often as it should for a parametric term or a covariate, and
less often for an absent difference smooth or random intercept: the null hypothesis then lies on the edge of the possible
values (a smooth penalized to its straight line, a variance of zero). Tests on REML scores rejected a true null hypothesis
far too often in the simulations of Sóskuthy (2021).

The count of degrees of freedom is that of ``compareML()``. Unlike ``compareML()``, Phonometrica refuses models that are not
nested: it checks the column spaces of their whole designs, smooths included.

.. _validation-dharma:

Scaled residuals and DHARMa
---------------------------

Phonometrica's residuals are those of DHARMa 0.4.7's
``simulateResiduals()`` with ``n = 1000`` (DHARMa's default is 250), ``refit = FALSE`` and
unconditional simulation of the random effects, which is what ``simulate()`` does by default
for models fitted with lme4 (``lmer``/``glmer``) and glmmTMB. DHARMa 0.5.0 and later simulate
*conditionally* by default (holding the estimated random effects fixed); with those versions,
pass ``simulateREs = "unconditional"`` to compare. With lme4, ``re.form = NULL`` also gives
conditional simulation, which Phonometrica does not use.

The residuals, the Kolmogorov–Smirnov statistic (for a continuous response), the dispersion
test (``testDispersion()``, its default ``type = "DHARMa"``) and the number of outliers (as
``testOutliers()`` with ``type = "binomial"`` counts them) are those DHARMa 0.4.7 computes from
the same simulations. The *p*-values of the uniformity and outlier tests are not DHARMa's:
DHARMa refers the statistic to Kolmogorov's distribution and the count of outliers to a
binomial distribution (or, by default for counts with up to 500 observations, to a
bootstrap), which assume independent residuals, where Phonometrica uses the simulated data sets (see :ref:`Scaled residuals <stat-scaled-residuals>`). For a mixed model with large groups DHARMa's two tests may therefore be
significant where Phonometrica's are not. Phonometrica's x-axis of the plot against the
predictions is DHARMa's (the fixed-effects predictions, ranked). The random number generators
differ, so individual residuals and statistics are not expected to match between Phonometrica
and R; they agree on average over seeds.

.. _stat-gams-and-mgcv:

GAMs and mgcv
-------------

Phonometrica's ``s(duration, k=8)`` is ``mgcv``'s ``s(duration, bs = "cr", k = 8)``: the two
programs build the same basis, identifiability constraint and penalty, so smoothing
parameters are on the same scale and fits agree to several digits. If you write the R code
yourself, spell out the basis, because a bare ``s(duration)`` in ``mgcv`` is a thin plate
spline; **Export to R…** (see :ref:`Exporting an analysis to R <stat-exporting-an-analysis-to-r>`) does this for you. Two
differences remain:

- For a smooth with little or no effect (or one level of a by-factor smooth), the selection
  criterion is nearly flat and often has two minima, a straight line and a wiggly curve, the
  wiggly one sometimes in a narrow dip. The two programs can then settle on different
  smoothing parameters, and so report a different EDF and test for that smooth. Both programs
  use a Newton search, but Phonometrica starts it from the best common smoothing parameter on
  a grid, and after it has converged looks for the other minima along each smoothing
  parameter (on a grid of half decades, with the other smoothing parameters re-estimated when
  that may lower the criterion), and moves a smoothing parameter along which the criterion
  still decreases, however slowly, to the bound of the search. In simulations of a smooth with
  no effect (``y ~ s(time) + s(z)``, 2,000 data sets of 300 observations), the *p*-values of
  ``s(z)`` differed by more than 0.01 in 7.6 % of data sets and by more than 0.1 in 0.5 %
  under REML (at most 0.58: a straight line with *p* = 0.84 in Phonometrica, EDF 3.7 and
  *p* = 0.27 in ``mgcv``), and in 9.9 % and 5.5 % under GCV. Wherever the two programs
  differed, Phonometrica's criterion was the lower one (to :math:`4 \times 10^{-12}` of its
  value), except under GCV in 16 of the 2,000 data sets, where ``mgcv`` put the smoothing
  parameter of the null smooth beyond :math:`10^{12}` and reported a GCV lower by up to
  :math:`1.3 \times 10^{-4}` of its value. That gain is rounding error in ``mgcv``: in all 16 (and in
  13 such fits among 500 data sets with two null smooths), Phonometrica's GCV equals that of the
  model with the null smooth replaced by a straight line, to :math:`10^{-10}`, and so does ``mgcv``'s
  own fit with the smoothing parameter capped at :math:`10^{12}`, whereas with larger values
  ``mgcv``'s GCV and the EDF of the other smooth change although the null smooth is a straight line
  throughout. Phonometrica stops at :math:`10^{12}`, where the smooth is already a straight line to
  the precision of the criterion.
- The AIC of REML fits omits ``mgcv``'s correction for smoothing-parameter uncertainty.
- ML fits reproduce ``gam(..., method = "ML")``. ``bam(..., method = "ML")`` maximizes a
  different approximation of the same likelihood (on the data reduced by its QR
  decomposition), whose score differs from ``gam()``'s by an amount that depends on the model
  and on the smoothing parameters (unlike its REML score, which differs by a constant): Phonometrica follows
  ``gam()``, and adds to its criterion ``bam()``'s correction for AR(1) residuals (which
  ``gam()`` does not have), so that ``compareML`` on ``bam()`` fits can give a slightly different
  statistic.
- The default criterion is REML in Phonometrica and GCV in ``mgcv``: compare with
  ``gam(..., method = "REML")``, or ask Phonometrica for GCV.
- A Gaussian GAM fitted by REML with a random term tests its parametric terms on Satterthwaite's
  degrees of freedom (see :ref:`Tests of the parametric terms of a GAM <gam-parametric-tests>`), ``mgcv`` on :math:`n -` EDF:
  the estimates and standard errors are the same, the *p*-values and intervals are not.

Difference smooths (``g + s(x) + s(x, by=g)``) correspond to ``mgcv``'s ``by`` smooths of an
ordered factor (see :ref:`Difference smooths <difference-smooths>`), and numeric ``by`` variables to ``mgcv``'s (see
:ref:`Numeric by-variables <numeric-by>`); at the same smoothing parameters, the two programs agree on them to
rounding. ``mgcv`` also fits some formulas that Phonometrica refuses as aliased
(``x + s(x)``, ``g + s(x) + s(x, by=g)`` with an unordered factor), by dropping columns.

Random smooths ``s(x, g, bs=fs)`` are ``mgcv``'s ``s(x, g, bs = "fs", m = 1)``, and ``s(x, g, bs=fs, xt=cr)``
``mgcv``'s ``s(x, g, bs = "fs", xt = "cr")`` (see :ref:`Random smooths <random-smooths>`): at the same smoothing parameters,
coefficients, fitted values, EDF, tests, log-likelihood and the standard errors of predictions agree to
rounding (relative differences of :math:`10^{-6}` or less, see the validation tests). With
more than 2,000 distinct values of *x*, ``mgcv`` builds the thin plate basis on a random subset of them,
Phonometrica on a fixed one, which **Export to R…** passes to ``gam()`` as ``knots``; a model written by hand
in R without these knots is close to Phonometrica's but not the same. ``mgcv``'s own bare
``s(x, g, bs = "fs")`` (thin plate with ``m = 2``) is not available, because its fit depends on the order of
the rows (see :ref:`Random smooths <random-smooths>`): a bare ``bs=fs`` is ``m = 1`` in Phonometrica, and **Export to R…** writes
``m = 1``.
