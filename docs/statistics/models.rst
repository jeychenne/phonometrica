.. _stat-models:

Regression and mixed models
===========================

This page lists the kinds of models that Phonometrica can fit, and explains how the fixed effects are tested and when to use
REML.

.. _stat-model-families:

Model families
--------------

Phonometrica's statistical engine supports the following model families:

- **Gaussian** (identity link): linear regression and linear mixed models (LMM).
- **Binomial** (logit link): logistic regression and logistic mixed models. The response is
  binary: a numeric variable whose values are 0 and 1, or a text variable with two values (the
  first in alphabetical order, or the reference level you choose, is coded 0). Any other value
  stops the fit with an error that names the column, the number of offending rows and the first
  of them: proportions and aggregated counts (a number of successes out of several trials) are
  not supported; give one row per trial instead. The log-likelihood and the quantities the
  fitting algorithms use are computed from the linear predictor :math:`\eta` in forms that are
  accurate for every :math:`\eta` (:math:`\log \mu = -\log(1 + e^{-\eta})`, and so on), so
  that a fitted probability that is numerically 0 or 1 still counts with its exact
  log-likelihood, whichever way the response is coded.
- **Poisson** (log link): Poisson regression and Poisson mixed models. The response is a count:
  a non-negative integer. A negative or non-integer value stops the fit with an error (R refuses
  negative values and only warns for non-integer ones; the stricter rule is deliberate: a
  non-integer response is not a count). A value within :math:`10^{-7}` of an integer, R's
  tolerance, is taken as that integer.
- **Negative binomial** (log link, NB2 parameterization): for overdispersed count data. The
  response is a count, as for the Poisson family. The variance is :math:`\mu + \mu^2/\theta`, so
  that the model tends to the Poisson model as the dispersion parameter :math:`\theta` grows.
  When the counts are not overdispersed (Poisson or underdispersed data), the likelihood keeps
  increasing with :math:`\theta` and has no finite maximum; :math:`\theta` is therefore
  bounded above by :math:`10^6` in frequentist fits (with or without random effects or smooths).
  Near the bound the likelihood is so flat in :math:`\theta` that an optimizer can stop anywhere
  from about :math:`10^4` to :math:`10^6`, so the decision is made by one rule, the same for
  models with and without random effects and for GAMs: when the fit stops at
  :math:`\hat\theta < 10^6`, the log-likelihood (for a GAM, its REML criterion) is evaluated at
  :math:`\theta = 10^6` with the other parameters held at their estimates; if it is not lower
  there, :math:`\theta` is set to :math:`10^6` and the other parameters are estimated again with
  :math:`\theta` held there (for a GAM, at the same smoothing parameters). A genuine maximum at a
  large but finite :math:`\theta` (mild overdispersion) is kept as it is. A fit on the bound is a
  valid fit of the Poisson limit: it is reported as converged, with the negative binomial
  log-likelihood at :math:`\theta = 10^6`, and marked as not well identified (:math:`\theta` is
  not estimated); its warning says that the counts show no evidence of overdispersion, that
  :math:`\theta` is at its upper limit, and by what factor, :math:`1 + \mu/\theta` at the largest
  fitted mean, the variance then still exceeds the Poisson variance. For counts of a few units the
  fit is the Poisson fit to about :math:`10^{-5}` and its log-likelihood is below the Poisson one
  by about :math:`10^{-4}` (AIC about 2 higher, for the extra parameter); with means in the
  thousands the difference is visible (0.017 log-likelihood units for means up to 2400). The
  Poisson model is the natural alternative. Bayesian fits are not bounded: the prior on :math:`\theta` keeps it
  finite. The negative binomial density is evaluated accurately for every :math:`\theta` (with
  Loader's saddle-point terms, as R's ``dnbinom``), so the log-likelihoods of fits with a large
  :math:`\theta` are exact as well.
- **Beta** (logit link): for response variables that are proportions strictly between 0 and 1,
  such as voicing ratios, vowel-to-vowel coarticulation indices, or any measure expressed as a
  rate or proportion. The precision parameter φ is estimated jointly with the regression
  coefficients; higher φ indicates less variability around the mean proportion. A response of
  exactly 0 or 1 has no density under the beta distribution and stops the fit with an error (the
  usual remedy is to compress the data, :math:`(y(n - 1) + 0.5)/n` for :math:`n` observations;
  Smithson & Verkuilen 2006). Every value strictly between 0 and 1 is used as it is, through
  :math:`\log y` and :math:`\log(1 - y)`, as ``betareg`` and glmmTMB do. Values very close to a
  bound make these logarithms large, and a few such observations can then dominate the
  likelihood and the estimates: when some responses are within :math:`10^{-8}` of 0 or 1, the
  fit says how many in its warning. Check that they are not zeros or ones recorded with
  rounding.
- **Student t** (identity link): robust regression and robust mixed models for continuous
  outcomes with heavy-tailed residuals. Useful when more observations are in the tails than would be expected
  under a Gaussian model. The model estimates two additional parameters: a scale parameter :math:`\sigma`
  and a degrees-of-freedom parameter :math:`\nu` that controls the tail heaviness. Observations with large
  residuals receive lower weight, so the fixed-effects estimates are robust to outliers. As
  :math:`\nu \to \infty` the model reduces to Gaussian regression; in practice, :math:`\nu < 10` indicates
  meaningful departure from normality.
  The engine fits Student-t models from multiple starting values for :math:`\nu` (covering the
  heavy-tailed-to-near-Gaussian range) and keeps the best converged fit, so users do not need to specify
  initial values for :math:`\nu` or :math:`\sigma`. :math:`\nu` is restricted to the interval
  [2, 1000]. The lower bound is a modelling choice: it keeps the residual variance,
  :math:`\sigma^2 \nu / (\nu - 2)`, finite. The likelihood itself is defined for every
  :math:`\nu > 0` (glmmTMB's ``t_family`` allows any :math:`\nu > 0`, brms's ``student`` any
  :math:`\nu > 1`), so on data with heavier tails than a Student t with 2 degrees of freedom the
  estimates are the maximum of the likelihood under the restriction, not the unrestricted
  maximum. The upper bound is a numerical
  convenience, since a Student-t with :math:`\nu` in the hundreds is already indistinguishable
  from a Gaussian. A :math:`\nu` reported at or very near 1000 is therefore a
  clamp rather than an estimate, and means the data carry essentially no information about tail
  weight; fitting the same model with the **Continuous** (Gaussian) outcome is the more honest
  choice in that case. Whenever :math:`\nu` ends on either bound, the fitted model says so in its
  warning and is marked as not well identified: :math:`\nu` is then not estimated. At the lower
  bound the residuals have heavier tails than the model allows, and :math:`\sigma` is inflated to
  compensate.
  Select **Continuous (robust)** in the Outcome dropdown to use this family, or pass ``"student"`` to
  the ``fit()`` scripting function.
- **GAM**: generalized additive models with penalized regression splines, including by-variable
  smooths, per-smooth significance tests, and random intercepts and random slopes via ``bs=re``
  to account for speaker/item grouping.

All model types support random intercepts and random slopes (mixed-effects models).
GAM models support grouping structure through ``s(group, bs=re)`` smooth terms (random
intercepts) and ``s(group, by=x, bs=re)`` terms (random slopes).

For models with random effects that are not Gaussian, the likelihood is approximated (by Laplace's method, as ``glmer`` and
``glmmTMB`` do by default). With binary responses, few observations per speaker and large differences between speakers, the
standard deviation of the random effects is then slightly too small: see :ref:`The Laplace approximation
<laplace-approximation>`.


.. _stat-tests-of-the-fixed-effects:

Tests of the fixed effects
--------------------------

Each fixed-effect coefficient is tested with a Wald statistic, its estimate divided by its standard error. What that
statistic is compared with depends on the model:

- **Linear models** (Gaussian, no random effects): a :math:`t` distribution with :math:`n - p` degrees of freedom,
  as R's ``lm``. Gaussian GAMs: :math:`n -` EDF degrees of freedom, as mgcv; with a random term
  (``s(g, bs=re)``, ``s(x, g, bs=fs)``) and REML, Satterthwaite's degrees of freedom, as for the mixed models below
  (see :ref:`Tests of the parametric terms of a GAM <gam-parametric-tests>`).
- **Gaussian mixed models**: a :math:`t` distribution with **Satterthwaite's degrees of freedom**, one per
  coefficient, computed as lmerTest does (Kuznetsova, Brockhoff & Christensen 2017; the code is adapted from
  lmerTest's, see :doc:`../about/acknowledgements`). For a linear function
  :math:`\mathbf{l}^{\top}\boldsymbol{\beta}` (a coefficient, a marginal mean, a contrast, a trend),

  .. math::

     \mathrm{df} = \frac{2\,(\mathbf{l}^{\top}\mathbf{C}\,\mathbf{l})^2}{\mathbf{g}^{\top}\mathbf{A}\,\mathbf{g}},
     \qquad g_k = \mathbf{l}^{\top}\,\frac{\partial \mathbf{C}}{\partial \vartheta_k}\,\mathbf{l},

  where :math:`\mathbf{C}(\boldsymbol{\vartheta})` is the covariance of :math:`\hat{\boldsymbol{\beta}}` as a
  function of the variance parameters :math:`\boldsymbol{\vartheta}` (the relative Cholesky factors of the
  random-effects covariance matrices and the residual SD) and :math:`\mathbf{A}` is the asymptotic covariance of
  :math:`\hat{\boldsymbol{\vartheta}}`, twice the inverse of the Hessian of the deviance (of the REML criterion for a
  REML fit). The derivatives are taken by finite differences with Richardson extrapolation, on the columns the fit
  works on (centred and scaled), so that the result is the same whatever the units of the predictors; they agree with
  lmerTest's to about five significant digits. With few speakers or items the reference matters: with 12 speakers
  and a predictor that varies between them, a *z* test of a true null hypothesis rejects it in 7 to 10 % of datasets
  at the 5 % level, Satterthwaite's *t* test in 5 %.

  **Boundary (singular) fits.** At a variance of zero or a correlation of ±1, lmerTest's coordinates (the entries
  of the Cholesky factor) make the deviance an even function of the entry that is zero, which then drops out of the
  computation; Phonometrica puts its estimate exactly on the boundary for the computation and does the same, so that
  its degrees of freedom are lmerTest's there too. When the Hessian in :math:`\boldsymbol{\vartheta}` has
  eigenvalues that are not clearly positive (below :math:`10^{-8}`), lmerTest inverts it through its positive
  eigenvalues alone and warns; Phonometrica does the same and puts the warning in the model's ``warning``: the
  uncertainty of the variance parameters along those directions is then ignored, and the degrees of freedom may be
  too large. When the degrees of freedom cannot be computed at all, the *p*-value is not given (NaN), and the
  warning says so.
- **Every other model** (the binomial, Poisson, negative binomial, beta and Student *t* families, with or without
  random effects): the standard normal distribution (a Wald *z* test), as R's ``glm``, ``glm.nb``, ``betareg``,
  glmmTMB and ``glmer``. This holds for the Student *t* family too: its location is estimated with the scale
  :math:`\sigma` and the degrees of freedom :math:`\nu`, and the statistic is referred to the normal distribution,
  as in glmmTMB. Degrees of freedom for these models are not defined in the same way; with few observations or few
  groups, the *z* test is somewhat anti-conservative.

The degrees of freedom of each coefficient are in the model's ``coef_df`` (scripting): the values above, and
:math:`+\infty` for a *z* test. The *p*-values are computed from the upper tail of the reference distribution, so
that a very small *p*-value keeps its accuracy down to about :math:`10^{-300}` (the summary shows "< 0.001"; the
value itself is in the model's ``p``).

**Standard errors of non-Gaussian mixed models.** The covariance of the fixed effects is the
:math:`\boldsymbol{\beta}` block of the inverse of the Hessian of the Laplace log-likelihood in all the parameters
(fixed effects, variance parameters and the family's dispersion parameters), which is what glmmTMB reports and
``glmer`` by default. It takes into account the uncertainty of the variance parameters, which in a GLMM are
correlated with the fixed effects: the covariance given the variance parameters (``glmer``'s
``use.hessian = FALSE``) is up to 15 % smaller for a random-intercept logistic model with few observations per
speaker. At a boundary fit (a variance of zero or a correlation of ±1), the parameters on the boundary are held
where they are, and the covariance is that of the other parameters: it agrees with glmmTMB's and with the inverse
Hessian of ``glmer``'s deviance with the boundary entry held at zero (``glmer``'s own ``vcov()`` is then its
conditional covariance, which is smaller), and it is the same whatever the units of the predictors. If that Hessian is not positive definite, the covariance given the variance parameters is used
instead, which is too small; the model is then marked as not well identified and its ``warning`` says so (and
says that separation is the cause when the data are separated, see :ref:`Separation in mixed models <separation-mixed>`). For
Gaussian mixed models the covariance of the GLS estimate given the variance parameters is the one lme4 and lmerTest
report.

The Hessian is computed by finite differences of the Laplace log-likelihood, which must therefore be computed to
full precision at every point. The random effects at each point are found by Newton's method on the observed
information of the family (the matrix of the Laplace approximation), which converges to rounding in a few steps.
For the Student *t*, the negative binomial and the beta families this replaces the iteration on the working weights
of the fit, which converges slowly for the Student *t* with few degrees of freedom: it used to stop with an error of
a few :math:`10^{-7}` in the log-likelihood, enough to make the standard errors of a Student-*t* mixed model up to
40 % too large. The step along each fixed effect is 1 % of its standard error given the other parameters, so that the
result does not depend on the units of the response; the other parameters (logarithms of standard deviations and
dispersions, correlations; for the Student *t*, the logarithms of :math:`\sigma` and of the standard deviations are
taken relative to the scale of the response, see "Optimizer dispatch") are moved by :math:`10^{-3}` of their value (at least
:math:`10^{-3}`). For Student-*t* mixed models with :math:`\hat\nu` from 2.2 to 28, with a random intercept or a
random slope, the standard errors agree with glmmTMB's within :math:`2 \cdot 10^{-5}` (relative). The observed
information of the Student *t* is negative for an observation far in the tail; where that makes the matrix of a
speaker's random effects indefinite, the Laplace approximation uses the working weights of the fit for it instead.
If the approximation changes from one form to the other between the points at which the Hessian is computed, the
log-likelihood is not smooth there, and the model's ``warning`` says that the standard errors may be inaccurate.

.. _stat-maximum-likelihood-and-reml:

Maximum likelihood and REML
---------------------------

For frequentist Gaussian linear mixed models, Phonometrica offers a choice between
**maximum likelihood (ML)** and **restricted maximum likelihood (REML)**. **REML is the
default for Gaussian mixed models**, as in lme4 and lmerTest; ML is the method of every other
model without smooth terms. A request for REML for one of those (non-Gaussian families,
fixed-effects-only Gaussian models) is coerced to ML, and a note is attached to the model.

GAMs are the exception: for a model with smooth terms, the method is the criterion that selects
the smoothing parameters, REML by default whatever the family, or GCV/UBRE on request (see
:ref:`Smoothing parameters <stat-smoothing-parameters>`). Negative binomial, beta and Student *t* GAMs always use REML. Bayesian
GAMs start from the REML fit and then integrate over the smoothing parameters (see :ref:`Smooth terms
in Bayesian models <bayesian-smooths>`).

To choose the method, open the **Fitting options** popup (|settings|) next to the
**Fit** button and use the **Method** dropdown. The dropdown is enabled when the current
family is Gaussian and the formula contains a random-effects term, where it starts on
**Restricted maximum likelihood**, and for any formula with smooth terms, where its choices
read **GCV / UBRE** and **REML** and it starts on REML. For negative
binomial, beta and Student *t* GAMs it shows REML, greyed out, since these always use it. In
any other configuration it is greyed out with a tooltip explaining why.

.. _stat-when-to-use-reml:

When to use REML
~~~~~~~~~~~~~~~~

The two methods differ in how the variance components are estimated. ML treats the
fixed-effects parameters as known when estimating the variance components, which biases
the variance estimates downward in small samples. REML estimates the variance components
from a likelihood that has the fixed effects projected out, removing this bias. The
practical implications:

- **Fixed-effects estimates** :math:`\hat{\beta}`: under REML they are those of generalized
  least squares at the REML variance estimates; they equal the ML ones only for balanced data,
  and usually differ in the third or fourth digit (on the unbalanced speaker × word data of the
  validation, the coefficient of duration is 452.035 under ML and 452.674 under REML, in lme4
  and in Phonometrica). The difference lives mostly in the variance components and, through
  them, the standard errors of the fixed effects.
- **Standard errors and confidence intervals for fixed effects** are larger under REML,
  reflecting the corrected variance estimates. This matters most when the number of
  random-effects groups (e.g. speakers) is small: with 12 speakers and a predictor that varies
  between them, the ML variance of the speaker means is too small by a factor of about
  12/10. This is why REML is the default, and why the Satterthwaite *t* tests (see :ref:`Tests of
  the fixed effects <stat-tests-of-the-fixed-effects>`) are computed on the REML fit, as lmerTest's are.
- REML is the **default in lme4 and nlme** (and in lmerTest, which fits through lme4);
  glmmTMB's default is ML (``REML = FALSE``). Phonometrica's REML fits match lme4's
  numerically.
- ML is needed to **compare models with different fixed effects** by likelihood ratio tests,
  AIC or BIC: REML criteria from models with different fixed effects are not on the same
  scale. **Compare** refits REML fits by ML for such comparisons, as lme4's ``anova()``
  does (see :ref:`Model comparison <stat-model-comparison>`).

**AIC and BIC of a REML fit** are computed from the REML criterion, with the fixed effects
counted among the parameters (lme4's convention: the number of parameters is that of the
fixed effects, plus the covariance parameters, plus the residual SD, under ML and REML
alike). They are comparable only between REML fits with the same fixed effects; to compare
fixed effects by AIC or BIC, use ML fits (or let **Compare** refit them).

.. _stat-output-and-reproducibility:

Output and reproducibility
~~~~~~~~~~~~~~~~~~~~~~~~~~

REML fits are identified on the **Estimation** line of the model summary ("restricted maximum
likelihood", or "smoothing parameters by REML" for GAMs), and the choice is
saved with the model. The **Refit** button on the model panel preserves the original
method, so a REML model stays REML after a refit, and an ML model stays ML.

In scripting, the method is selected via the ``fit_method`` option in the third argument
of ``fit()``:

.. code:: phon

   var m_reml = fit("f1 ~ gender + (1|speaker)", ds)                      # REML, the default
   var m_ml = fit("f1 ~ gender + (1|speaker)", ds, { "fit_method": "ML" })

The option key is ``fit_method`` rather than the more natural ``method`` because the
latter is a reserved keyword in the scripting engine. See the scripting API documentation
for full details.

.. _stat-models-without-random-effects:

Models without random effects
-----------------------------

This section describes how models without random effects or smooth terms are fitted and what they report; see
:ref:`Tests of the fixed effects <stat-tests-of-the-fixed-effects>` for their tests.

**Fitting.** A Gaussian model is fitted by least squares through a QR factorization of the design matrix whose columns
are first scaled to unit length, and the covariance of the coefficients, :math:`\hat\sigma^2 (\mathbf{X}^{\top}
\mathbf{X})^{-1}`, is taken from the same factorization. Binomial (logit link) and Poisson (log link) models are
fitted by iteratively reweighted least squares (IRLS, Fisher scoring), started as R starts them; each step is a
weighted least-squares problem solved in the same way, without forming :math:`\mathbf{X}^{\top}\mathbf{W}
\mathbf{X}`, and a step that would increase the deviance is halved. Scaling the columns makes the results
independent of the units of the predictors (a duration in seconds or in milliseconds, a year of birth that is not
centred, two predictors whose scales differ by :math:`10^{24}`), and the QR factorization loses about half as many
digits as the normal equations when predictors are correlated: estimates and standard errors are as accurate as R's
up to a condition number of the (scaled) design matrix of about :math:`10^{7}`, beyond which the columns are taken as
linearly dependent and the model is refused (see *How a formula is read*). IRLS stops when, after a full step, the
residual deviance has changed by less than :math:`10^{-8}` of its magnitude (R's ``glm`` rule) and no coefficient has
moved by more than :math:`10^{-8}` times the sum of its magnitude and its standard error (or, once the steps no longer
shrink because of rounding, :math:`10^{-6}`); both are independent of the units of the predictors. After 200
iterations the fit is returned as not converged, with a warning that says why. For a binomial model, the
log-likelihood, the working weights and residuals are computed from the linear predictor :math:`\eta` (see
:ref:`Model families <stat-model-families>`), and an observation whose weight :math:`\mu(1 - \mu)` falls below :math:`10^{-15}`
(:math:`|\eta| > 34.5`) keeps its contribution to the score with its weight floored there, so that a misclassified
observation far from the decision boundary still pulls on the estimates; the other engines (mixed models, GAMs) floor
the weight in the same way, at :math:`10^{-10}`, and none of them clamps :math:`\eta` or :math:`\mu`. The negative
binomial, beta and Student *t* families are fitted by maximum likelihood in all their parameters (see the note on the
Laplace approximation under :ref:`Model families <stat-model-families>`).

.. _separation:

**Separation.** When a combination of predictors separates the two outcomes of a binomial response (complete or
quasi-complete separation: for instance every response is 1 in one level of a factor), the maximum-likelihood estimate
does not exist: some coefficients keep growing, towards :math:`\pm\infty`, while the likelihood keeps increasing
towards a finite limit (Albert & Anderson 1984). The same happens in a Poisson or negative binomial model when every
count is 0 in a level, or in a cell of an interaction, that some coefficient describes on its own. Phonometrica
detects this after the fit, from the observations whose fitted value equals their response (to within
:math:`10^{-8}`) and from the design: the model is returned with a warning, "the data are separated", that names every
coefficient that cannot be estimated (their estimates, of the order of 30 on the scale of the link, their huge
standard errors and their *p*-values near 1 are meaningless), says that the other coefficients are valid (they are
those of the fit without the separated observations), and marks the model as not well identified. A Bayesian fit
of such data has a proper posterior and finite estimates: the warning then says that, for the coefficients named, the
posterior rests on the prior on one side and is skewed, so that its normal approximation is rough (see :ref:`Bayesian estimation method <stat-bayesian-estimation-method>`). A response that is constant (a binomial response with a single outcome, counts that are all 0) has no estimate at all and stops the fit
with an error. R fits these models too, with a warning ("fitted probabilities numerically 0 or 1 occurred") for a
binomial response only, and sometimes without one. Mixed models are checked too (see :ref:`Separation in mixed
models <separation-mixed>`).

**Degrees of freedom and deviance.** The residual degrees of freedom (``df`` in scripts) are :math:`n - p` for every
family. The field ``deviance`` is :math:`-2` times the log-likelihood, for every model: it is what model comparison
uses, and it is R's ``deviance()`` only for a binary response. The residual deviance and the deviance of the null
model, as R reports them, are in ``residual_deviance`` and ``null_deviance`` (with ``df_null``) for Gaussian (the
residual sum of squares), binomial, Poisson and negative binomial models (at the estimated :math:`\theta`, as
``MASS::glm.nb``). The null model has the intercept alone, with the offset if there is one, or, when the formula has no
intercept, the offset alone (:math:`\eta = 0` without offset), as in R. The beta and Student *t* families have no
deviance in this sense (no saturated model), and their fields are NaN.

**R².** For a Gaussian model, R² = 1 − RSS/TSS and adjusted R² = 1 − [RSS/(n − p)] / [TSS/(n − 1)], with both sums
of squares computed on the response minus the offset, if there is one (as R does). The total sum of squares TSS is
always centred, :math:`\sum (y_i - o_i - \overline{y - o})^2`, also for a formula without intercept, so that
``y ~ 0 + vowel`` and ``y ~ vowel``, which are the same model, have the same R²; R uses the uncentred sum
:math:`\sum (y_i - o_i)^2` for a formula without intercept, which gives a larger value that cannot be compared with
that of a model with an intercept. A model that has neither an intercept nor a factor that can stand for it can
therefore have a negative R²: it fits worse than a constant.

**Standard errors and reference distributions, family by family.** The standard errors of the coefficients come from
the inverse of an information matrix; which one is a convention that differs between programs, and matters in small
samples (the two conventions below cover the true value equally often in simulations, about 92–94 % for a nominal
95 % at n = 40, as Wald intervals with a normal quantile do).

.. list-table::
   :header-rows: 1
   :widths: 22 58 20

   * - Family (no random effects)
     - Covariance of the coefficients
     - Test (reference)
   * - Gaussian
     - :math:`\hat\sigma^2(\mathbf{X}^{\top}\mathbf{X})^{-1}`, with :math:`\hat\sigma^2` = RSS/(n − p) (R's ``lm``)
     - *t* on :math:`n - p` df (``lm``)
   * - Binomial (logit), Poisson (log)
     - :math:`(\mathbf{X}^{\top}\hat{\mathbf{W}}\mathbf{X})^{-1}` at the estimate: the expected information, equal to
       the observed one for these links (R's ``glm``, which uses the weights of its last iteration, agrees to about
       :math:`10^{-8}`)
     - *z* (``glm``)
   * - Negative binomial (NB2, log)
     - expected information of :math:`\boldsymbol\beta` given :math:`\hat\theta`, with weights
       :math:`\mu\theta/(\mu + \theta)`: ``MASS::glm.nb``'s; glmmTMB uses the joint observed information, which
       differs by up to 5 % at n = 40
     - *z* (``glm.nb``)
   * - Beta (logit, mean–precision)
     - joint expected information in :math:`(\boldsymbol\beta, \phi)` (Ferrari & Cribari-Neto 2004): ``betareg``'s;
       glmmTMB's joint observed information gives values up to 19 % larger at n = 40
     - *z* (``betareg``)
   * - Student *t* (identity)
     - observed information of :math:`\boldsymbol\beta` given :math:`(\hat\sigma, \hat\nu)`; glmmTMB uses the joint
       observed information
     - *z* (glmmTMB)

No standard error is reported for :math:`\theta`, :math:`\phi`, :math:`\sigma` or :math:`\nu`, and no overall
*F* test for Gaussian models. For mixed models, see :ref:`Tests of the fixed effects <stat-tests-of-the-fixed-effects>`.


.. |settings| image:: ../../icons/settings.svg
   :width: 16px
   :height: 16px
