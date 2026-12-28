.. _stat-validation:

Validation
==========

The statistical engine of Phonometrica is tested against reference implementations in R. This page presents the programs used for the
comparisons, their results, and the simulations on which some of the default settings are based. For the replication of four published
studies in phonetics, see :ref:`benchmarks-statistics`.

.. _validation-scope:

Scope of the comparisons
------------------------

.. list-table::
   :header-rows: 1
   :widths: 22 30 48

   * - Models
     - Reference
     - Agreement
   * - Regression and mixed models, all families
     - ``lm``, ``glm``, ``MASS``, ``lme4``, ``lmerTest``, ``glmmTMB``
     - Many digits for linear and logistic regression; three or four significant digits or more for models that require
       numerical optimization
   * - Mixed models fitted by :ref:`adaptive quadrature <adaptive-quadrature>`
     - ``lme4`` (``nAGQ``), direct numerical integration
     - Four significant digits or more for the same number of nodes
   * - GAMs, all families
     - ``mgcv``
     - Identical to rounding for the same smoothing parameters
   * - Marginal means and contrasts
     - ``emmeans``
     - Same as that of the model
   * - Residual diagnostics
     - DHARMa
     - Same statistics for the same simulations; different *p*-values for two of the tests (see below)
   * - Bayesian models
     - Exact posteriors, R-INLA, ``brms`` (Stan)
     - Posterior means within a small fraction of a standard deviation, and standard deviations within a few percent, for the
       models listed in :ref:`bayesian-range`

Optimizers and convergence criteria differ between programs, so that results are never identical to the last digit. To compare the two
programs on your own data, use :ref:`Export to R <stat-exporting-an-analysis-to-r>`. For Bayesian
models, see :ref:`stat-verification-with-stan`.

.. _validation-gam:

Simulations with GAMs
---------------------

The following simulations measure the proportion of significant results when there is no effect. With a test at the 5% level, it should be
close to 5%. These proportions have a sampling error: for a true rate of 5%, the standard error is about 0.5 percentage points with
2,000 data sets, 0.6 with 1,200 and 0.9 with 600.

**REML and GCV.** In 2,000 data sets per design, the test of a smooth without an effect was significant in 5.1% to 5.9% of cases with REML,
and in 5.7% to 7.5% with GCV or UBRE. The 95% confidence bands covered the true curve in 95.5% to 96.4% of cases with
REML, and in 93.6% to 94.8% with GCV. This is consistent with the literature (Reiss & Ogden, 2009; Wood, 2011), and is the reason why
REML is the default.

**Differences between speakers.** If a predictor varies between speakers, such as dialect, a test with :math:`n - \mathrm{EDF}` degrees of
freedom (as in ``mgcv``) was significant in 11.4% of cases with 6 speakers, and in 6.4% with 16. With Satterthwaite's degrees of
freedom, these values were 5.8% and 5.2% (1,200 data sets).

**Random smooths.** In the same situation, a model with ``s(Time, Speaker, bs=fs)`` found a significant effect in 5.3% of cases with
12 speakers, and in 4.3% with 30 (600 data sets). With cubic splines (``xt=cr``), these values were 18% and 16%, because the standard error was
too small by about 30%. The default version of ``mgcv`` (``m=2``) has the same problem (12% and 15%). For a difference smooth between two
groups of speakers, the proportion was 3.0% with random smooths, and 53% with random intercepts only.

.. _validation-compare-gams:

Comparison of GAMs
------------------

GAMs are compared on the basis of their ML scores because the alternatives are not reliable. With an ordinary likelihood-ratio test,
at least a third of the comparisons were significant in the absence of an effect. Tests on REML scores are also much too
liberal (Sóskuthy, 2021). With ML scores, the proportion was close to 5% for parametric terms, and lower for difference smooths
and random intercepts, since the null hypothesis is then on the boundary of the parameter space.

The degrees of freedom are those of ``compareML()``. Contrary to this function, however, Phonometrica does not test models that are not
nested, and only displays their criteria.

.. _validation-dharma:

Scaled residuals and DHARMa
---------------------------

Phonometrica's residuals are those of DHARMa's
``simulateResiduals()`` with ``n = 1000`` (DHARMa's default is 250) and ``refit = FALSE``. Like DHARMa 0.5.0 and later,
Phonometrica simulates *conditionally* by default, i.e. it holds the estimated random effects fixed. DHARMa 0.4.7 and earlier
simulate unconditionally the models fitted with lme4 (``lmer``/``glmer``) and glmmTMB; for a model fitted with lme4,
``re.form = NULL`` gives a conditional simulation. The option ``random_effects = "unconditional"`` of
:func:`dharma` corresponds to ``simulateREs = "unconditional"``.

The residuals, the Kolmogorov–Smirnov statistic (for a continuous response) and the number of outliers (as
``testOutliers()`` with ``type = "binomial"`` counts them) are those DHARMa 0.4.7 computes from
the same simulations. This is also the case of the dispersion test (``testDispersion()``, its default ``type = "DHARMa"``), with
two differences. First, the ratio and the *p*-value displayed for a Poisson model are corrected for the estimated coefficients (see
:ref:`Scaled residuals and their tests <technical-scaled-residuals>`). Second, for a model with random effects, the raw residuals
are calculated from the fitted values, whereas DHARMa 0.5 uses the fixed-effects predictions. With a conditional
simulation, the latter overestimate the dispersion of a correct model, because the estimated random effects vary less than
the true ones. The *p*-values of the uniformity and outlier tests are not DHARMa's:
DHARMa refers the statistic to Kolmogorov's distribution and the count of outliers to a
binomial distribution (or, by default for counts with up to 500 observations, to a
bootstrap), which assume independent residuals, where Phonometrica uses the simulated data sets (see :ref:`Scaled residuals and their tests <technical-scaled-residuals>`). For a mixed model with large groups DHARMa's two tests may therefore be
significant where Phonometrica's are not. Phonometrica's x-axis of the plot against the
predictions is DHARMa's (the fixed-effects predictions, ranked). The random number generators
differ, so individual residuals and statistics are not expected to match between Phonometrica
and R; they agree on average over seeds.

The kind of simulation makes a large difference in mixed models. With overdispersed counts fitted as Poisson (6 speakers, 100
observations per speaker), the dispersion test detects the problem in all of 40 data sets if the random effects are kept, but in
only one of them if they are drawn again.

The tests were also run on simulated data sets for which the model is correct, where a test at the 5% level should reject
at most 5% of the models:

- **Correlated residuals.** In an unconditional simulation with large groups, Kolmogorov's distribution and the binomial
  distribution reject a correct mixed model in a third to a half of the data sets. Phonometrica's Monte Carlo tests usually
  reject well under 5%.
- **Mixed models** (six families, 200 to 3,000 observations, one or two grouping factors): the uniformity and outlier tests
  reject at most about 6.5% of the correct models, provided that :math:`p/\sqrt{n}` does not exceed 2.5 (1.5 for a 0/1 response),
  where :math:`p` includes the effective degrees of freedom of the random effects. Above these limits, the tests give no
  verdict. The effective degrees of freedom agree with those calculated from the same models fitted with lme4.
- **Dispersion of Poisson mixed models**: the mean corrected ratio lies between 1.00 and 1.02, and the test rejects 1% to 9.5% of
  the correct models.
- **Dispersion of Poisson GAMs** (1,000 data sets of 200 observations, three smooths): the mean corrected ratio is 1.00, and
  the test rejects 6.4% of the models.
- **Poisson models with many coefficients**: without the correction for the estimated coefficients, a model with a factor of
  200 levels and 1,000 observations is reported as underdispersed in 96% of the data sets.
- **Uniformity and outliers with** :math:`p` **estimated coefficients**: at most 3% of the models are rejected when
  :math:`p/\sqrt{n} \le 3` (:math:`p` from 26 to 501), but 16% to 89% of the Gaussian and Poisson models when
  :math:`p/\sqrt{n}` is above 5.8. This is why the tests give no verdict above 3. Logistic models are not affected, but
  the same rule applies to them.

.. _stat-gams-and-mgcv:

GAMs and mgcv
-------------

If you write the R code of a GAM yourself, use the following equivalents:

.. list-table::
   :header-rows: 1
   :widths: 42 58

   * - Phonometrica
     - ``mgcv``
   * - ``s(x)``
     - ``s(x, bs = "cr")``
   * - ``te(x, z)``, ``ti(x, z)``
     - ``te(x, z, bs = "cr")``, ``ti(x, z, bs = "cr")``
   * - ``s(g, bs=re)``
     - ``s(g, bs = "re")``
   * - ``s(x, g, bs=fs)``
     - ``s(x, g, bs = "fs", m = 1)``
   * - ``s(x, g, bs=fs, xt=cr)``
     - ``s(x, g, bs = "fs", xt = "cr")``
   * - ``f + s(x) + s(x, by=f)``
     - ``f + s(x, bs = "cr") + s(x, by = f.ord, bs = "cr")``, where ``f.ord`` is an ordered factor
   * - Default method
     - ``method = "REML"``

The remaining differences are the following:

- **Smooths without an effect.** The criterion used to select the smoothing parameter is then almost flat and may have two minima, a
  straight line and a curve. The two programs sometimes choose a different one: in 2,000 simulations with REML, the *p*-values of such a smooth
  differed by more than 0.1 in 0.5% of cases. Wherever they differed, the criterion of Phonometrica was the better one.
- **Parametric terms.** For Gaussian models with random effects, Phonometrica uses Satterthwaite's degrees of freedom, and ``mgcv``
  :math:`n - \mathrm{EDF}`. The estimates and the standard errors are the same, but the *p*-values are not.
- **AIC of models with AR(1) residuals.** The correction for the uncertainty of the smoothing parameters is that of ``gam()``, which is
  slightly more complete than that of ``bam()``. Without AR(1) residuals, AIC and BIC are the same as in ``mgcv``.
- **R² with an offset.** Phonometrica subtracts the offset from the response, whereas ``mgcv`` includes it in the explained variance.
- **ML fits** are equivalent to those of ``gam()``. The ML score of ``bam()`` is defined differently.
- **Redundant terms.** ``mgcv`` accepts formulas such as ``x + s(x)`` and removes the redundant columns, whereas Phonometrica displays an
  error.
- **Order of the rows.** The results of ``s(x, g, bs = "fs")`` with the default settings of ``mgcv`` depend on the order of the rows, because the
  decomposition of its penalty is not unique. This version is therefore not available in Phonometrica.
