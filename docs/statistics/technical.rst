.. _stat-technical:

Technical notes
===============

This page describes the methods used by Phonometrica to estimate models and to compute tests. It is intended for readers who want to
report these methods in detail or to compare the results with those of another program. You do not need it to use the application.

.. _technical-estimation:

Estimation of models without random effects
-------------------------------------------

**Gaussian models** are estimated by least squares, with a QR factorization of the design matrix, whose columns are first scaled to
unit length. **Binomial and Poisson models** are estimated by iteratively reweighted least squares, with the same factorization
at each step. As a result, the fit does not depend on the unit of the predictors: the fitted values are the same, and the
coefficients are expressed in the new unit. The iteration stops when the relative change in the deviance is below :math:`10^{-8}`
and the last step is below :math:`10^{-8}` relative to the coefficients and their standard errors, or has reached the limit set by
rounding errors. As in R, a column of the design matrix is considered a combination of the preceding ones if its norm, once these
columns have been projected out, is less than :math:`10^{-7}` times its original norm.

**Negative binomial, beta and Student** *t* **models** are estimated by maximum likelihood in all their parameters, with the method
used for mixed models. The log-likelihoods of models with and without random effects can therefore be compared, as in ``glmmTMB``.

**Deviance.** In scripts, ``deviance`` is :math:`-2` times the log-likelihood, whereas ``residual_deviance`` and ``null_deviance``
correspond to the values reported by R. The beta and Student *t* families have no residual deviance.

**R².** :math:`R^2 = 1 - \mathrm{RSS}/\mathrm{TSS}`, where the total sum of squares is always centered, even if the formula has no
intercept, so that ``y ~ 0 + a`` and ``y ~ a`` have the same R². The offset of a model is subtracted from the response first,
in GAMs as well: a model of ``y`` with ``offset(z)`` has the same R² as a model of the difference between ``y`` and ``z``. In
mgcv, on the other hand, the R² of a GAM includes the variance of the offset. For mixed models, the marginal and conditional R² are those of
Nakagawa & Schielzeth (2013), extended to random slopes by Johnson (2014) and to the other families by Nakagawa, Johnson &
Schielzeth (2017). For these families, the variances are those of the scale of the link. For a Student *t* model, the residual
component is :math:`\sigma^2`, the square of the scale, and not the variance :math:`\sigma^2\nu/(\nu - 2)` of the residuals.

**Separation** is detected after the fit, from the observations whose fitted value is equal to the response (to within
:math:`10^{-8}`) and from the design matrix. The estimates of the other coefficients are those of a model without these
observations (Albert & Anderson, 1984).

.. _laplace-approximation:

The Laplace approximation
-------------------------

The likelihood of a mixed model is an integral over the random effects. For a Gaussian model, this integral is known exactly. For the
other families, it is replaced with a Gaussian integral centered on the most likely values of the random effects, whose
curvature is that of the log-likelihood at this point. Phonometrica uses the *observed* information, like ``glmmTMB``; for the negative
binomial family, ``glmer.nb`` uses the expected information, which yields slightly different estimates. If the observed
information is not positive definite, which may happen in a Student *t* model, the expected information is used instead.

The approximation is accurate if there are many observations per group. It is less so for binary responses with few observations per
speaker and a large variance between speakers. In simulations of a logistic model with a random intercept (standard deviation of
1.5), this standard deviation was underestimated by about 5.5% with 4 observations per speaker, and by 2.5% with 20. The effect on
the fixed effects was much smaller (about 1%). ``glmer`` and ``glmmTMB`` have the same property. Adaptive quadrature, which is
described in the next section, removes this error for models with a single random effect per group.

.. _technical-adaptive-quadrature:

Adaptive Gauss–Hermite quadrature
---------------------------------

In a model with one random term and a single effect per group, the contribution of group :math:`j` to the likelihood is an
integral in one dimension,

.. math::

   L_j = \int \exp\{\ell_j(u)\}\, \frac{1}{\sigma\sqrt{2\pi}} \exp\left(-\frac{u^2}{2\sigma^2}\right) du,

where :math:`\ell_j(u)` is the log-likelihood of the observations of the group if its random effect is equal to :math:`u`, and
:math:`\sigma` is the standard deviation of the random effects. Let :math:`h_j(u) = \ell_j(u) - u^2 / (2\sigma^2)`, let
:math:`\hat{u}_j` be the value that maximizes this function, and let :math:`s_j = \{-h_j''(\hat{u}_j)\}^{-1/2}`. Adaptive
Gauss–Hermite quadrature with :math:`m` nodes (Liu & Pierce, 1994; Pinheiro & Bates, 1995) approximates the integral as

.. math::

   L_j \approx \frac{s_j}{\sigma} \sum_{k=1}^{m} w_k \exp\left\{h_j(\hat{u}_j + s_j x_k) + \frac{x_k^2}{2}\right\},

where :math:`x_k` and :math:`w_k` are the nodes and the weights of the Gauss–Hermite rule for the standard normal density. With
a single node (:math:`x_1 = 0` and :math:`w_1 = 1`), this expression is the Laplace approximation. The nodes are the eigenvalues
of the Jacobi matrix of the rule (Golub & Welsch, 1969), refined by Newton's method. The weights are computed from the
recurrence of the orthonormal Hermite polynomials rather than from the eigenvectors of this matrix, since the latter lose their
relative accuracy for the outer nodes of a large rule, to which the adaptive rule gives as much importance as to the others.

The coefficients and the variance parameters maximize the resulting likelihood jointly. The standard errors are computed from
its Hessian, and the log-likelihood, the AIC and the BIC are those of the rule. Phonometrica finds the values
:math:`\hat{u}_j` to rounding error at each evaluation of the likelihood, whereas ``glmer`` uses a looser criterion: the two
programs agree to five digits or more if the number of nodes is sufficient, and may differ in the fourth digit otherwise. For
count models, the log-likelihood reported by ``glmer`` with ``nAGQ`` greater than 1 omits the terms that do not depend on the
parameters, whereas Phonometrica reports the complete log-likelihood. For the negative binomial family, the results were compared
with maximum likelihood estimates obtained by direct numerical integration.

After the fit, the rule is verified at the estimates against a finer rule, which has 101 nodes (or :math:`2m + 1` if this is
larger). Two quantities are computed, which are available in scripts as ``model.quadrature_error`` and
``model.quadrature_shift``. The first one is the change of the log-likelihood. The second one is the distance between the
estimates and those of the finer rule, in standard errors. Let :math:`g` be the gradient of the negative log-likelihood of the
finer rule at the estimates and :math:`H` the Hessian from which the standard errors are computed. A step of Newton's method,
:math:`H^{-1} g`, leads towards the estimates of the finer rule; the negative log-likelihood of the finer rule is evaluated
along this step, and if :math:`\Delta` is its largest decrease, the distance is :math:`\sqrt{2\Delta}`. If the log-likelihood
is quadratic, this quantity is equal to :math:`\sqrt{g^\top H^{-1} g}`, which is the largest change of a parameter, or of a
combination of parameters, in units of its standard error. Otherwise, it is a lower bound of the distance to the maximum of
the finer rule in the sense of a likelihood ratio. A warning is raised if the first quantity exceeds 0.01 or the second one 0.1.
Both criteria are necessary, since the error of the log-likelihood may be small at the estimates even though its slope
displaces them: in a test with rare events and 7 nodes, the log-likelihood was accurate to 0.008, yet the standard deviation of
the speakers was 3.54 instead of 3.87.

The Laplace approximation is the rule with a single node, and a model fitted with it is verified in the same way if quadrature
is available for this model. Since its log-likelihood always differs from the integral, only the second quantity is used: a
warning is raised if the distance exceeds 0.5. In order to limit the cost of this verification in large data sets, it is first
carried out with 25 nodes, and repeated with 101 nodes if the distance exceeds 0.25. The two rules give the same distance to
three digits unless the speakers differ considerably from each other. In the examples that we examined, the distance was 0.3
for 40 speakers with four binary observations each (the standard deviation of the speakers was 8% too low), and 3.2 for 3,000
speakers with three observations each (12% too low). For 40 speakers with two observations each, it was between 0.5 and 2.2:
the standard deviation was 22% too low in one data set, and two and a half to three times too large in two others, in which
most speakers gave the same response in both observations.

.. _technical-optimization:

Optimization
------------

The variance parameters are the logarithms of the standard deviations of the random effects and a transformation of their
correlations. Each phase of the optimization uses Newton's method if it has at most two parameters, and L-BFGS (Liu & Nocedal,
1989) otherwise, or its bounded variant L-BFGS-B if a parameter is restricted to an interval, as :math:`\nu` is in a Student *t*
model. The method and the number of iterations are displayed in the summary and available in scripts as ``model.optimizer``.

**Gaussian models.** The fixed effects are eliminated from the likelihood, which is computed from the Cholesky factor of the covariance
matrices, as in ``lme4``. It remains accurate when the matrix is close to singular. The factorization is sparse, so that the
time increases with the number of random effects and not with its cube: a model with 50,000 observations and a random intercept for
10,000 words takes less than a second. The exception is a model with two crossed factors that both have thousands of levels.

**Other families.** The optimization has two phases. The first one estimates the variance parameters, and the second one all the
parameters jointly. At each step, the random effects are found by penalized iteratively reweighted least squares or by Newton's method.

**Convergence.** The optimizer stops when the gradient is below :math:`10^{-8}` or when the log-likelihood no longer changes. It is then
restarted until a restart improves the log-likelihood by less than :math:`10^{-7}`. If an estimate is close to the boundary (a
variance of zero or a correlation of ±1), it is moved to the boundary when this does not lower the likelihood.

**Units.** The columns of the random effects are centered and scaled before the fit and the estimates are converted back, so that the
result does not depend on the units of the predictors. Student *t* models are likewise estimated relative to the scale of the response.

.. _technical-standard-errors:

Standard errors and degrees of freedom
--------------------------------------

The standard errors are derived from the inverse of an information matrix. The type of information is a convention that differs
between programs, and it only matters for small samples:

.. list-table::
   :header-rows: 1
   :widths: 26 52 22

   * - Model
     - Covariance of the coefficients
     - Equivalent in R
   * - Gaussian
     - :math:`\hat\sigma^2(\mathbf{X}^{\top}\mathbf{X})^{-1}`, with :math:`\hat\sigma^2 = \mathrm{RSS}/(n - p)`
     - ``lm``
   * - Binomial, Poisson
     - :math:`(\mathbf{X}^{\top}\hat{\mathbf{W}}\mathbf{X})^{-1}`
     - ``glm``
   * - Negative binomial
     - Expected information, given :math:`\hat\theta`
     - ``MASS::glm.nb``
   * - Beta
     - Expected information of the coefficients and :math:`\varphi`
     - ``betareg``
   * - Student *t*
     - Observed information, given :math:`\hat\sigma` and :math:`\hat\nu`
     - (none)
   * - Gaussian mixed model
     - Covariance of the estimates, given the variance parameters
     - ``lme4``, ``lmerTest``
   * - Other mixed models
     - Observed information of all the parameters
     - ``glmmTMB``

In the last case, the Hessian is computed by finite differences. Parameters on the boundary are held constant. If the Hessian is not
positive definite, the covariance given the variance parameters is used instead and a warning is displayed, since the standard
errors are then too small.

**Satterthwaite's degrees of freedom** are computed as in ``lmerTest`` (Kuznetsova, Brockhoff & Christensen, 2017), from which
the code is adapted (see :ref:`Adapted code <adapted-code>`). For a linear function :math:`\mathbf{l}^{\top}\boldsymbol{\beta}` of the
coefficients (a coefficient, a marginal mean, a contrast or a prediction),

.. math::

   \mathrm{df} = \frac{2\,(\mathbf{l}^{\top}\mathbf{C}\,\mathbf{l})^2}{\mathbf{g}^{\top}\mathbf{A}\,\mathbf{g}},
   \qquad g_k = \mathbf{l}^{\top}\,\frac{\partial \mathbf{C}}{\partial \vartheta_k}\,\mathbf{l},

where :math:`\mathbf{C}(\boldsymbol{\vartheta})` is the covariance of the coefficients as a function of the variance parameters
:math:`\boldsymbol{\vartheta}`, and :math:`\mathbf{A}` is the covariance of :math:`\hat{\boldsymbol{\vartheta}}`. If the Hessian has
eigenvalues that are not clearly positive, only the others are used and a warning indicates that the degrees of freedom may be too
large. In scripts, the degrees of freedom of each coefficient are given by ``coef_df``.

**AIC and BIC of REML fits** are based on the REML criterion, and the fixed effects are included in the number of parameters, as in
``lme4``.

.. _stat-mathematical-background:
.. _technical-marginal-means:

Marginal means
--------------

An estimated marginal mean (Searle, Speed & Milliken, 1980; Lenth, 2016) is a linear function :math:`\mathbf{L}\boldsymbol{\beta}` of
the coefficients, where each row of :math:`\mathbf{L}` is the average of the rows of a reference grid. Its standard error is

.. math::

   \mathrm{SE} = \sqrt{\mathrm{diag}(\mathbf{L}\,\mathbf{V}\,\mathbf{L}^{\top})},

where :math:`\mathbf{V}` is the covariance of the coefficients. The reference distribution is that of the :ref:`fixed effects
<stat-tests-of-the-fixed-effects>`, with specific degrees of freedom for each mean, contrast or slope. On the scale of the response,
the standard errors are computed with the delta method, and the limits of the intervals are converted from the scale of the link.

In a Bayesian model, the mean on the scale of the response is the posterior mean of the probability or count, i.e. the average of
:math:`g^{-1}(\mathbf{L}\boldsymbol{\beta})` over the posterior distribution, and its SD is that of the same distribution. It differs from
the inverse link of the mean of :math:`\mathbf{L}\boldsymbol{\beta}`, which was reported in version 1.0.0: with a log link, it is higher by a
factor of about :math:`\exp(\mathrm{SD}^2/2)`, i.e. 4.6% if the SD is 0.3 on the log scale. ``emmeans`` displays the posterior median by default.

The results may differ from those of ``emmeans`` for the following reasons:

- The default method of ``emmeans`` for ``lmer`` models is that of Kenward and Roger. Use ``lmer.df = "satterthwaite"``.
- A numeric predictor with two values is set to its mean, whereas ``emmeans`` averages over the two values. Use ``cov.keep = 0``.
- In ``y ~ a + a:b``, ``emmeans`` considers that *b* is nested in *a*. Use ``nesting = NULL``.
- The levels are sorted by character code, and not according to the rules of the language. A contrast may therefore have the
  opposite sign.
- ``emtrends`` calculates slopes of smooths with a finite difference. Use a small value of ``delta.var``.

In a mixed model, the means on the scale of the response are those of a typical speaker, not the average over speakers. There is no
equivalent of the option ``bias.adjust``.

.. _technical-joint-tests:

Tests of the terms
------------------

The :ref:`test of a term <stat-tests-of-the-terms>` follows the method of ``joint_tests()`` in ``emmeans``. The contrasts of the term
are taken on the reference grid of the marginal means: contrasts between the levels of a factor, the difference between two
values of a numeric predictor placed one unit below and above its mean, and the products of these contrasts for an interaction. The
variables that are not in the term are averaged as for a marginal mean. If :math:`\mathbf{L}` contains the :math:`q` independent
contrasts of the term, the statistic is

.. math::

   F = \frac{(\mathbf{L}\hat{\boldsymbol{\beta}})^{\top}(\mathbf{L}\,\mathbf{V}\,\mathbf{L}^{\top})^{-1}(\mathbf{L}\hat{\boldsymbol{\beta}})}{q},

which is compared with an *F* distribution with :math:`q` and :math:`\nu` degrees of freedom. For a linear model, :math:`\nu`
is the residual degrees of freedom. For the models whose coefficients are tested with a *z* statistic, :math:`\nu` is infinite, and
the table reports the Wald statistic :math:`qF`, which follows a :math:`\chi^2` distribution with :math:`q` degrees of freedom.

For a Gaussian mixed model, :math:`\nu` is computed with the method of Fai & Cornelius (1996), as in ``lmerTest``. The matrix
:math:`\mathbf{L}\,\mathbf{V}\,\mathbf{L}^{\top}` is decomposed into its eigenvectors, which define :math:`q` uncorrelated
contrasts. Satterthwaite's degrees of freedom :math:`\nu_m` of each of them are then combined as follows:

.. math::

   \nu = \frac{2E}{E - q}, \qquad E = \sum_{m=1}^{q} \frac{\nu_m}{\nu_m - 2}.

If :math:`q > 1`, the result of this method depends on the rows chosen for :math:`\mathbf{L}`, although the *F* ratio does not.
Phonometrica uses an orthonormal basis of the contrasts between the marginal means of the term, so that :math:`\nu` depends
neither on the choice of the contrasts nor on the coding of the factors.

The results may differ from those of R for the following reasons:

- For a term with several contrasts in a Gaussian mixed model, ``joint_tests()`` and ``anova()`` in ``lmerTest`` use other rows for
  :math:`\mathbf{L}`. Their denominator degrees of freedom differ slightly from each other and from those of Phonometrica (e.g.
  22.8, 23.5 and 22.9 for the same test), and those of ``emmeans`` vary with the coding of the factors. The *F* ratios are identical.
  ``contestMD()`` in ``lmerTest`` returns the degrees of freedom of Phonometrica if it is given the same contrasts.
- The default method of ``emmeans`` for ``lmer`` models is that of Kenward and Roger. Use ``lmer.df = "satterthwaite"``.
- In ``y ~ a + a:b``, ``emmeans`` tests *b* within *a*, whereas Phonometrica tests *a*, *b* and their interaction.
- ``anova()`` and ``car::Anova(type = 3)`` test a factor when the numeric predictors that interact with it are equal to zero, and
  not at their mean. Moreover, ``car::Anova`` only provides such tests if the factors have sum contrasts.

.. _technical-collinearity:

Variance inflation factors
--------------------------

The :ref:`variance inflation factors <stat-collinearity>` are the generalized factors (GVIF) of Fox & Monette (1992). They are
calculated from the covariance matrix of the estimates, as in ``vif()`` in the R package ``car``, so that they take into account the
weights of a generalized linear model and the random effects of a mixed model. They are not calculated from the coefficients,
however, but from the contrasts :math:`\mathbf{L}` of all the terms, which are those of the :ref:`tests of the terms
<technical-joint-tests>`. Let :math:`\mathbf{R}` be the correlation matrix that corresponds to
:math:`\mathbf{L}\,\mathbf{V}\,\mathbf{L}^{\top}`, :math:`\mathbf{R}_{jj}` its block for the term :math:`j`, and
:math:`\mathbf{R}_{-j}` the block of the other terms. The factor is

.. math::

   \mathrm{GVIF}_j = \frac{\det(\mathbf{R}_{jj}) \det(\mathbf{R}_{-j})}{\det(\mathbf{R})}.

For a term with :math:`q` contrasts, the **VIF** that is displayed is :math:`\mathrm{GVIF}^{1/q}`, which can be compared with the VIF of
a single coefficient, and the **SE factor** is its square root, :math:`\mathrm{GVIF}^{1/(2q)}`. The GVIF does not depend on the choice
of the contrasts within a term. As a result, these values depend neither on the coding of the factors nor on the unit
and the origin of the numeric predictors. They are equal to the values of ``car::vif()`` for the same model fitted with centered
predictors and sum contrasts. The column **As coded** contains the values of ``car::vif()`` for the model as it was fitted.

The option ``type = "predictor"`` of ``car::vif()`` also addresses the case of interactions, but in a different way: it groups a
predictor with all the predictors with which it interacts. It is therefore equal to 1 in ``y ~ a * b``, even if *a* and *b* are
strongly correlated.

If the formula is not hierarchical, the terms that it implies are included when they are independent of the other ones. In
``y ~ a + a:b``, where *a* and *b* are factors, *b* has a VIF. In ``y ~ x + x:b``, where *x* is numeric, it does not. For linear models,
the main source of a high VIF is the term without which the GVIF would be lowest. In the other models, it is an
approximation, since the weights and the variances of the random effects are kept.

.. _technical-predictions:

Predictions
-----------

The predictions displayed in the :ref:`Effects <stat-effects-plots>` tab are computed on the scale of the link, for 100 values of a numeric
predictor, and converted to the scale of the response. The intervals are based on the same reference distributions as the
marginal means. In a Bayesian model, the curve is likewise the posterior mean of the probability or count, as in ``fitted()`` in ``brms``.

The prediction for a speaker is :math:`\mathbf{x}^{\top}\hat{\boldsymbol{\beta}} + \mathbf{z}^{\top}\hat{\mathbf{u}}`, as in
``predict()`` in ``lme4``; the effects of the other grouping factors are set to 0. Its variance is
:math:`[\mathbf{x}\ \mathbf{z}]\,\mathbf{C}^{-1}[\mathbf{x}\ \mathbf{z}]^{\top}`, where :math:`\mathbf{C}` is the matrix of the
mixed-model equations (Henderson, 1975). It includes the uncertainty of the fixed effects and that of the random effects of the
speaker, but not that of the variance parameters. ``glmmTMB`` includes the latter, and its standard errors are up to 5% larger.

.. _technical-gam:

Generalized additive models
---------------------------

The methods are those of ``mgcv`` (Wood, 2011, 2017).

**Bases.** ``s(x)`` is a cubic regression spline with ``k`` knots, placed at the quantiles of the distinct values of *x*. Its penalty is
the integral of the squared second derivative, which does not affect straight lines. The smooth is centered over the data, unless it
is multiplied by a numeric variable. Outside the range of the data, it continues as a straight line. ``te()`` is the product of such
splines, with one penalty for each variable, and the marginal bases of ``ti()`` are centered. ``s(x, g, bs=fs)`` uses thin plate
regression splines (Wood, 2003) with a penalty on the first derivative and a separate one on the intercepts. If there are more than
2,000 distinct values, the knots are 2,000 of these values at regular intervals.

**Smoothing parameters.** A grid search over the interval from :math:`10^{-5}` to :math:`10^{12}` is followed by Newton's method, and the
other local minima of the criterion are then explored. At the upper limit, a smooth is a straight line and a random effect has a
variance of zero. At the lower limit, a warning is displayed if the fit could still change. For Student *t* models, the response is divided
by a robust estimate of its scale before the fit.

**Tests.** The tests of the smooths are those of Wood (2013a) for splines, and of Wood (2013b) for random effects and random smooths, with
an *F* statistic for Gaussian models and :math:`\chi^2` otherwise. The parametric terms of a Gaussian model are tested with
:math:`n - \mathrm{EDF}` degrees of freedom, or with those of Satterthwaite if the model contains a random term and is estimated by
REML: a smooth is then considered as a random effect with a variance of :math:`\sigma^2/\lambda`.

**AIC and BIC.** The number of parameters is the total EDF, plus one for the residual variance or for each parameter of the family.
For a REML or ML fit, the EDF is corrected for the uncertainty of the smoothing parameters (Wood, Pya & Säfken, 2016), as in ``gam()``:
it is :math:`\mathrm{tr}(\mathbf{V}'\mathbf{X}^\top\mathbf{W}\mathbf{X})/\phi`, where :math:`\mathbf{V}'` is the covariance of the
coefficients when the smoothing parameters are not known exactly. With AR(1) residuals, the result is slightly higher than that of ``bam()``, which
leaves out one of the terms of :math:`\mathbf{V}'`.

**AR(1) residuals.** The residuals within a series are :math:`e_t = \rho e_{t-1} + \varepsilon_t`. As in ``bam()``, the first
row of each series is kept, and each of the others is replaced with :math:`(z_t - \rho z_{t-1})/\sqrt{1 - \rho^2}`, in both the
response and the design matrix. If :math:`\rho` is estimated, it maximizes the REML criterion (or the ML criterion for a model
estimated by ML), which ``mgcv`` does not do. The degrees of freedom consider :math:`\rho` as known.

.. _stat-bayesian-estimation-method:

Bayesian estimation method
--------------------------

This section gives the details of the method; :ref:`bayesian-mcmc-and-inla` provides an introduction and a comparison with MCMC.
The method is similar to INLA (Rue, Martino & Chopin, 2009). The *hyperparameters* :math:`\boldsymbol{\theta}` (the standard deviations
and correlations of the random effects, the residual standard deviation and the other parameters of the family) are distinguished
from the coefficients, whose posterior distribution is close to a normal distribution. The estimation has three steps:

1. **Posterior of the hyperparameters.** The coefficients and the random effects are integrated out, exactly for a Gaussian model and
   with the Laplace approximation for the other families. For binomial, Poisson and negative binomial models with one random
   term, the approximation is then corrected with the integral for each speaker, calculated by adaptive Gauss–Hermite quadrature.
   If such a model has several random terms, the correction applies to one of them, namely the term for which it is the
   largest (usually the term with the fewest observations per level, such as the words of a corpus): its random effects are
   integrated by quadrature, level by level, and the Laplace approximation is kept for the coefficients and the other terms. The error
   that remains is then estimated from weighted draws of the coefficients and of the random effects of the other terms, and removed.
2. **Posterior of the coefficients, given the hyperparameters.** It is a normal distribution, which is exact for a Gaussian model. For the
   other families, its mean is adjusted to take skewness into account (the *simplified Laplace* correction).
3. **Integration.** The distributions of the second step are averaged over a set of values of the hyperparameters, weighted by their
   posterior density. The means, the intervals and pd are those of this mixture.

The values used in the third step depend on the number :math:`d` of hyperparameters:

.. list-table::
   :header-rows: 1
   :widths: 14 86

   * - :math:`d`
     - Integration rule
   * - 1
     - Regular grid, with steps of a quarter of a standard deviation
   * - 2
     - Two-dimensional grid, with steps of half a standard deviation
   * - 3 to 9
     - Importance sampling with :math:`256 + 128\,d` points (at most 1024): 70% from the densities along each axis, and 30% from a
       multivariate *t* distribution with 5 degrees of freedom. The largest weights are truncated (Ionides, 2008)
   * - 10 or more
     - 1024 points taken from a sample that is adapted to the shape of the posterior distribution (see below)

With three to nine hyperparameters, these points are sufficient for the coefficients, but not for the hyperparameters themselves. In
particular, if a grouping factor has only a few levels (e.g. five vowels), the posterior distribution of its standard deviations has a
long right tail, in which very few points fall. The posterior density alone is therefore evaluated at additional values, drawn from
Student *t* distributions with 5 degrees of freedom centered on the first points, in proportion to their weights, and later on the
values obtained so far. All the values are weighted against the distributions from which they were drawn (multiple importance sampling;
Veach & Guibas, 1995), with the largest weights truncated as above, and the means, the standard deviations and the intervals of the
hyperparameters are calculated from them. Their number is doubled until the estimated standard error of the bounds of each standard
deviation (and of the other parameters of the family) is below 5% of its posterior standard deviation, up to a limit of 32 times the
number of points in the table, or less for a large model. The weights of the first points, over which the coefficients are averaged,
are then adjusted so that the means of the variances and covariances of the random effects, on which the standard deviations of the
coefficients depend, agree with the additional values.

With ten or more hyperparameters, e.g. with four correlated effects per speaker, a distribution centered on the mode is not efficient:
nearly all the weight goes to a few points. The posterior density alone is therefore evaluated first, in successive rounds of :math:`256 +
32\,d` values (3 to 15 rounds). Each round is drawn from a multivariate *t* distribution with 20 degrees of freedom, whose coordinates are
transformed so that each hyperparameter has the same marginal distribution as in the values obtained so far (adaptive importance sampling;
Cappé et al., 2004; Cornuet et al., 2012). In particular, the logarithm of a standard deviation that is close to zero has a long left
tail. A new sample is then drawn from the last distribution: the means, the standard deviations and the intervals of the hyperparameters,
as well as the marginal likelihood, are calculated from it. Finally, 1024 points are taken from this sample in proportion to their
weights, and the coefficients are averaged over them. The results were compared with those of Stan for models with up to nine correlated
effects per speaker (52 hyperparameters): the means of the standard deviations and of the correlations of the random effects differ by
0.02 to 0.03 posterior standard deviations on average.

Since the random numbers have a fixed seed, the results are reproducible. With three or more hyperparameters, however, they contain a
sampling error: typically 1% to 3% for the standard deviations of the coefficients, and less than a tenth of a posterior standard
deviation for the limits of the intervals of the hyperparameters (somewhat more for a large or non-Gaussian model, for which fewer
additional values are drawn). The number of points in the table above and their effective sample size are displayed below the
hyperparameters. A warning is displayed if the latter is below 15% of the number of points.

**Generalized additive models** have a rule of their own, since the conditional distribution of the coefficients of a smooth changes
considerably over the posterior of its standard deviation. The coefficients are averaged over :math:`128 + 64\,d` values of the
hyperparameters (at most 512, or 1024 if a limit of a hyperparameter truncates its distribution), drawn as a Latin hypercube from the densities along each axis and weighted by the ratio of the posterior
density to the product of these densities. With two or more hyperparameters, the posterior density alone is then evaluated at eight
times as many values: half of them are drawn in the same way, and the other half from Student *t* distributions with 5 degrees of
freedom centered on the first values, in proportion to their weights. This second half covers the regions in which the densities along
the axes have too little mass, such as the right tail of the standard deviation of a smooth (see :ref:`bayesian-smooth-sd-limit`). All
the values are weighted against the distributions from which they were drawn (multiple importance sampling; Veach & Guibas, 1995), and
the means, the standard deviations and the intervals of the hyperparameters are calculated from them. In a non-Gaussian model, the
correction described :ref:`below <technical-gam-importance>` is known for the first values only: it is extended to the others as a
quadratic function of the logarithms of the hyperparameters. The number of points displayed below the hyperparameters is that of the
first set.

For a random term with numeric slopes and default priors, the posterior mode and the points are determined for the covariance of the
random effects at the means of the predictors, on which these priors are placed. Each point is then converted to the scale of the
predictors in the data. The estimation therefore does not depend on the origin of a predictor, such as a year of birth.

If the priors of the random effects are set by the user, they are placed on the covariance of the effects at zero. When a predictor with a
random slope is far from zero (mean greater than its standard deviation), the posterior mode is searched twice, for this covariance and
for the covariance at the means. The points are then drawn in both parametrizations, and in three additional stages from the points
already obtained (adaptive multiple importance sampling; Cornuet et al., 2012). They are weighted by the ratio of the posterior density
to the mixture of all the distributions from which they were drawn. There are at most five times as many points as in the table above.
Besides the warning about these priors, another one is displayed if the two searches find different modes and the points do not cover
the posterior reliably.

**Models without hyperparameters** (binomial and Poisson models without random effects) are approximated at the mode of the posterior
(Tierney & Kadane, 1986), and the standard deviations, the intervals and pd are then corrected by importance sampling.

**Default priors.** The scale :math:`s` of the :ref:`default priors <stat-priors>` is

.. math::

   s = 2.5 \cdot \mathrm{sd}(y) \quad \text{(Gaussian, Student } t\text{)}, \qquad
   s = \max\!\bigl(2.5,\; 2.5 \cdot \mathrm{sd}(y_{\text{link}})\bigr) \quad \text{(other families)},

where :math:`y_{\text{link}}` is the response on the scale of the link, with 0 and 1 replaced with 0.001 and 0.999 for the logit, and
:math:`\log(y + 0.5)` for counts. The factor of 2.5 is also the default of ``rstanarm`` for Gaussian models (Goodrich et al.,
2024). The predictors are taken at their mean, as recommended by Gelman, Jakulin, Pittau & Su (2008),
so that the prior of the intercept applies to the mean of the predictors, and that of a main effect to the mean of the variables with
which it interacts. If the formula has no intercept, the prior of the intercept applies to the mean of each level of the first
factor. Priors that you set yourself are used as given. The prior :math:`\mathrm{PC}(U, \alpha)` is an exponential distribution with
a rate of :math:`-\ln(\alpha)/U`, so that :math:`P(\sigma > U) = \alpha`.

**Smooths.** The standard deviation of a smooth is :math:`c\sigma/\sqrt{\lambda}` for a Gaussian model and :math:`c/\sqrt{\lambda}`
otherwise, where the constant :math:`c` makes it comparable between bases (Sørbye & Rue, 2014).

.. _technical-gam-importance:

Bayesian GAMs on small binary samples
-------------------------------------

In a non-Gaussian GAM, the normal approximation of the coefficients is corrected by importance sampling: values are drawn from the
approximation and weighted by the exact posterior. The correction is negligible for large samples, but not for small binary ones. In a
test with 83 binary observations and three smooths, it changed the posterior standard deviations by up to 19%, after which they were
within 5% of those of Stan. As a result, the credible intervals may be asymmetric. A sample of the weighted values (8,000 at most) is
kept with the model. It is used for the coefficients, the curves, the predictions and the post-hoc tests, whose intervals therefore
agree with each other. In the same test, the bounds of the curves were on average within 0.05 posterior standard deviations of those
of Stan.

If the posterior is too far from the approximation, the correction rests on a small number of values. A warning is displayed if their
effective sample size is below 1,000, and the correction is not applied at all if it is below 10. This happens in particular if a small
binary sample has to support several smooths with a wide prior on their standard deviations. The estimates and the intervals are then
unreliable: simplify the model, choose a narrower prior, or confirm the results :ref:`with Stan <stat-verification-with-stan>`. The same
rule applies to binomial and Poisson models without random effects, in particular if the data are separated. If such a model has so
many coefficients that the draws cannot be used, although its posterior is not close to a normal distribution, a warning indicates that
the standard deviations and the intervals are those of the normal approximation. Another warning is displayed if the approximation is
much wider than the posterior, which can happen when an offset is not on the scale of the link, such as a duration instead of its
logarithm in a model of counts: the intervals of the curves and predictions are then less accurate.

.. _binomial-gam-priors:

Default priors of binomial GAMs
-------------------------------

The scale :math:`s` of a binary response is large on the logit scale, since its values are 0 and 1: about 17 if the two outcomes
are equally frequent, and about 14 if one of them represents 20% of the observations (it is smaller if an outcome is rare: 3.4 at
1%). A prior such as :math:`\mathrm{PC}(14, 0.05)` would hardly constrain a smooth: in a small sample, a curve that separates the two
outcomes would be preferred. The default prior of the smooths of a binomial GAM is therefore :math:`\mathrm{PC}(2.5, 0.05)`,
whatever the proportion of each outcome. It still allows large effects: a smooth with a standard deviation of 2.5, a value that
the prior exceeds with a probability of 5%, moves a probability of 50% to 8% or 92% within one standard deviation on either side.

This prior also applies to random intercepts written ``s(Speaker, bs=re)``, but not to ``(1 | Speaker)`` in a mixed model, whose prior
remains :math:`\mathrm{PC}(s, 0.05)`. The difference is usually small: with 20 speakers, the posterior mean of the standard deviation
was 0.69 with the first prior and 0.71 with the second. To obtain the same prior, set the scale of the **Variance components** yourself.

.. _technical-bayesian-comparison:

WAIC, LOO-IC and marginal likelihood
------------------------------------

**WAIC** (Watanabe, 2010; Gelman, Hwang & Vehtari, 2014) is :math:`-2\,\mathrm{LPPD} + 2\,p_{\text{WAIC}}`, where LPPD is the log pointwise
predictive density and :math:`p_{\text{WAIC}}` the effective number of parameters. It is not reliable if some observations
contribute more than 0.4 to :math:`p_{\text{WAIC}}`; their number is displayed.

**LOO-IC** is computed with one of three methods:

- For Gaussian models without random effects or smooth terms, LOO-IC and WAIC are exact. If the residual standard deviation is known, the
  density of an observation given the others has a closed form. It is then integrated over the residual standard deviation, as the
  coefficients are. The result is the same as if the model were fitted again without each observation, even if the observation is an outlier.
- For binomial and Poisson models without random effects, it is computed from draws with Pareto-smoothed
  importance sampling, as in the R package ``loo`` (Vehtari, Gelman & Gabry, 2017). It is reliable if the Pareto :math:`k` of all the
  observations is below 0.7, or 0.67 if only 1000 draws are used (Vehtari et al., 2024). Some GAMs that are far from normal also use
  this method.

  In binomial and Poisson models, the draws (up to 64,000) come from a multivariate *t* distribution, and each of them is weighted by the
  ratio of the posterior density to the density of the *t* (Magnusson, Andersen, Jonasson & Vehtari, 2019). As a result, they represent
  the posterior itself and not its normal approximation, whose LOO-IC is too low if an outcome is rare (by 3 with one success in ten
  observations). If the Pareto :math:`k` of an observation is too high, as for the only success of a level, the posterior without this
  observation is sampled in turn (for 20 observations at most). The priors remain those of the model.

  These draws are always used in data sets of up to 5,000 observations. In larger ones, they are only used if the normal approximation
  of the coefficients is not accurate enough. Its error is predicted at the mode from the third and fourth derivatives of the
  log-likelihood (a Cornish–Fisher expansion of the quantiles), for each coefficient and for the fitted values of the 16 observations
  that rest on the least information. The draws are used if a bound of a 95% credible interval is predicted to be off by more than
  0.05 posterior standard deviations. This is the case, for instance, if a level of a factor contains fewer than about 110 events in a
  Poisson model, or fewer than 23 observations in a binomial model whose two outcomes are equally frequent (more if one of them is
  rare). Otherwise, the normal approximation is kept for the coefficients, and WAIC and LOO-IC are computed from 1000 draws from it. In
  tests against exact posteriors, the bounds of the models for which the approximation was kept were within 0.05 posterior standard
  deviations of the exact ones, and the standard deviations within 2%.

  The means, the standard deviations and the credible intervals of the coefficients of these models also come from the weighted draws.
  If the posterior is far from the normal approximation, as is the case with separated data unless the prior is narrow, the draws are
  first adapted to the posterior. If the normal approximation is kept, its mean is adjusted for skewness. A sample of the draws (8,000 at
  most) is kept with the model for the predictions and the post-hoc tests, whose bounds may therefore differ slightly from those of the
  coefficients: by about 0.03 posterior standard deviations, and 0.12 at most, in tests with 21 to 45 observations.
- For the other models, each observation is removed analytically from the approximation of the posterior (Vehtari, Mononen, Tolvanen, Sivula
  & Winther, 2016). There is no Pareto :math:`k`; instead, the observations for which the approximation may fail are flagged.

  In linear mixed models and Gaussian GAMs, the distribution of an observation given the others is exact if the hyperparameters are known, and
  the values of the hyperparameters are weighted again to remove the observation. This is not enough for an outlier: the residual standard
  deviation would be much smaller without it, and LOO-IC would be too low. In this case, the posterior of the hyperparameters is integrated
  again without the outlier, and the density of the latter is the ratio of the two marginal likelihoods. The result is the same as if the
  model were fitted again without this observation, with the same priors. If this would take too long, because there are many outliers in a
  large data set, the remaining ones are flagged. Very large Gaussian GAMs (e.g. more than 50,000 observations and 150 coefficients) use 1000 draws
  instead.

  Outliers are treated in the same way in negative binomial, beta and Student *t* models, with or without random effects or smooth terms, since they
  also have a strong influence on the dispersion parameters (:math:`\theta`, :math:`\phi`, :math:`\sigma` and :math:`\nu`). If LOO-IC is computed from
  draws, the observations whose Pareto :math:`k` is too high are removed in turn, and their :math:`k` is then set to 0.

Binomial, Poisson and negative binomial models with one random term, including GAMs with a single smooth of the form ``s(Speaker, bs=re)``,
combine the last two methods. The random effects are integrated by quadrature. If the model predicts all the observations well, the coefficients
are also integrated by quadrature, and the observations are flagged as above. If the probability of some observations depends strongly on the
coefficients, as is often the case with several predictors and a few hundred observations, WAIC and LOO-IC are instead computed from 1,000 to
8,000 draws of the coefficients and the standard deviation of the random effects, weighted as above. The Pareto :math:`k` of each
observation is then given. In the models with which this method was validated, the error of LOO-IC was less than 0.3, except for an extreme
outlier in a binomial or Poisson model, which is reported by its :math:`k`. In data sets with more than 16,000 observations, the quadrature is always used.

If these models have several random terms, as in ``(1 | Speaker) + (1 | Word)``, WAIC and LOO-IC are always computed from weighted draws
(1,000 to 8,000, depending on the size of the data), and the Pareto :math:`k` of each observation is given. The random effects of one term
are integrated by quadrature; the coefficients, the other random effects and the standard deviations are drawn. In comparison with Stan,
the error of LOO-IC was 0.3 on average and 1.6 at most on 24 data sets of up to 7,787 observations. The largest one occurred in a Poisson
model with five observations per level in both terms, where some values of :math:`k` were too high. If there are more than 64,000
observations, or more than 1,500 coefficients and random effects besides those of the integrated term, the analytical approximation is
used instead. It is less accurate (its LOO-IC was 17 higher than that of the draws with 20,000 observations), and models with different
random terms should then be compared with caution.

If the integrated term has four or more correlated effects, a grid would have too many nodes, or too few per effect. The integrals are
therefore estimated with random nodes, which are different for each speaker in each draw, so that their errors do not accumulate (Andrieu
& Roberts, 2009). Models with a single term of this size are treated in the same way.

**Monte Carlo error of LOO-IC.** If LOO-IC is computed from draws, or from sampled values of the hyperparameters, its value contains a
Monte Carlo error, which the standard error of a difference between models does not include. It is estimated from 32 batches of draws,
displayed next to LOO-IC from 0.5, and mentioned in a comparison of models if it is not negligible.

**Accuracy of LOO-IC with outliers.** In negative binomial, beta and Student *t* models, LOO-IC was compared with independent calculations on 222
data sets of 40 to 600 observations, without an outlier or with one of them. The error was 0.6 at most without an outlier and 0.8 with a mild one.
With an extreme outlier (e.g. a count of 500 where 5 is expected), a larger error may remain, and it is *not* flagged: up to 1.3 in negative
binomial models, and up to 1.6 in Student *t* models with 40 observations or two random terms. The largest error, 3.4, occurred in
a Student *t* model with 40 observations whose :math:`\nu` was at its lower bound (2). This error does not come from the outlier itself but from the
other observations, since the posterior of the coefficients is approximated by a normal distribution. A difference of this size between two models
should not be interpreted if the data contain such an outlier.

**Log marginal likelihood.** It is the integral over the hyperparameters that is computed for the estimation. With three or more
hyperparameters, and in GAMs, it contains a Monte Carlo error, which is displayed. For binomial, Poisson and negative binomial models,
the Laplace approximation is corrected by quadrature for one random term and, if there are several terms, by weighted draws for the others
(see :ref:`stat-bayesian-estimation-method`). These draws add a small Monte Carlo error. The approximation is not corrected in the beta and
Student *t* families: if several terms have few observations per level, the value may be too low.

The straight-line component of a smooth has a flat prior. The marginal likelihoods of models with different components of this type are
thus not comparable, which is why no Bayes factor is given.

.. _technical-scaled-residuals:

Scaled residuals and their tests
--------------------------------

The :ref:`scaled residuals <stat-scaled-residuals>` and the dispersion test follow the R package DHARMa (Hartig, 2024). Part
of the code is adapted from version 0.4.7. The samplers, the Monte Carlo tests of uniformity and outliers, and the
treatment of random effects in the dispersion test are Phonometrica's own.

**Simulation.** 1,000 response vectors are simulated from the fitted model at its estimates, or at the posterior
mean for a Bayesian model. The simulation is *conditional*: the random effects are kept at their estimated values, and the
responses are simulated around the fitted values. This also applies to random-effect smooths ``s(g, bs = "re")`` and to random
smooths (``bs=fs``).

With the option ``random_effects = "unconditional"`` of :func:`dharma`, each vector has fresh random effects instead, drawn from
:math:`\mathcal{N}(\mathbf{0}, \hat{\boldsymbol{\Sigma}})`. The coefficients of a random-effect smooth or of a random smooth
are drawn in the same way, with the variance that its smoothing parameters imply. The tests then assess the whole model,
including the distribution of the random effects, but the variability between the levels hides most problems with the
distribution of the response (see :ref:`validation-dharma`).

**Residuals.** The residual of an observation is the proportion of its simulated values that lie below the observed value.
When some simulated values are equal to it, as happens with counts and 0/1 responses, the residual is drawn at random
between the proportion below and the proportion below or equal (*randomized quantile residuals*, Dunn & Smyth, 1996), so
that the residuals of a correct model are uniform even for discrete data. If the model fits the data exactly (a residual
standard deviation of zero), they are not defined.

**AR(1) residuals.** The simulated responses follow the fitted AR(1) process, and the observed and simulated responses
are both decorrelated within each series with the transform of the fit: the first row of a series is kept, and each later
one becomes :math:`(v_t - \rho v_{t-1})/\sqrt{1 - \rho^2}`. The plot against the predictions and the dispersion test use the
same quantities.

**Plot against the predictions.** The x-axis shows the ranks of the predictions, scaled to (0, 1), so that the points are
spread evenly. For a model with random effects, the predictions are those of the fixed effects alone: against predictions that
contain the estimated random effects, the residuals of an unconditional simulation would rise from left to right, even if the
model is correct. The quartile lines
join the quartiles of bins of equal count, from 3 bins at *n* = 30 to 20 bins from *n* = 1,600 on.

**Uniformity.** The statistic is the largest distance between the distribution of the residuals and the uniform
distribution at the points 0, 1/1000, ..., 1. For a continuous response, whose residuals lie on those points, it is the
Kolmogorov–Smirnov statistic.

**Outliers.** The statistic is the number of residuals below 1/1001 or above 1000/1001. For a continuous response these are the
observations outside the range of all their simulated values, and their expected number is
:math:`n \cdot 2/1001`. For counts and 0/1 responses they are randomized residuals that fall in those tails, and their
expected number is somewhat higher.

**p-values of these two tests.** They are Monte Carlo *p*-values (Davison & Hinkley, 1997, ch. 4). Each simulated vector is
scored as the observed one is, and the *p*-value is :math:`(1 + k)/1001`, where :math:`k` is the number of simulated
vectors whose statistic is at least as extreme: a distance at least as large, or a number of outliers at least as rare
(the two-sided rule of R's ``binom.test``). The *p*-values therefore take into account the correlation of the residuals
within a group and the discreteness of counts. They do not account for the estimation of the parameters, which brings the
observed residuals closer to the model than the simulated ones: both tests are conservative in the usual case. This is not
guaranteed, however, since they reject too often if the number of coefficients is large relative to the number of observations
(see :ref:`validation-dharma`).

**Dispersion.** The statistic is the variance of the raw residuals (the response minus the fitted values) divided by its mean
in the simulated data sets, with a two-sided *p*-value from their distribution. In an unconditional simulation, the fitted values
are replaced with the fixed-effects predictions. The test is
informative for Poisson models only. The scale parameter of Gaussian, Student *t*, beta and negative binomial models is
estimated from the same residuals and absorbs any excess of spread, and the variance of a 0/1 response is fixed by its mean.

For Poisson models the observed variance is corrected for the estimated coefficients, which make the residuals less
variable than the simulated responses. The factor is:

- without random effects or smooths, :math:`\sum_i \hat\mu_i / \sum_i \hat\mu_i (1 - h_{ii})`, where :math:`h_{ii}` are the
  hat values of the fit;
- for a mixed model, the same formula, where :math:`h_{ii}` are the hat values of the joint fit of the fixed and random
  effects, given the estimated variances;
- for a frequentist GAM without random-effect smooths or random smooths, :math:`\sum_i \hat\mu_i / \sum_i \hat\mu_i (1 - 2 h_i + g_i)`, with
  :math:`h_i = \hat\mu_i \mathbf{x}_i' \mathbf{V} \mathbf{x}_i` and
  :math:`g_i = \hat\mu_i \mathbf{x}_i' \mathbf{V} \mathbf{X}'\mathbf{W}\mathbf{X} \mathbf{V} \mathbf{x}_i`
  (:math:`\mathbf{V}` is the covariance of the coefficients and :math:`\mathbf{W}` the diagonal matrix of the
  :math:`\hat\mu_i`). If the GAM contains random-effect smooths or random smooths, their penalty is added to
  :math:`\mathbf{X}'\mathbf{W}\mathbf{X}` in :math:`g_i`, and the formula is also used for Bayesian GAMs;
- for the other Bayesian GAMs, and for unconditional simulations, :math:`(n - 1)/(n - p)`, with :math:`p` as defined below.

:func:`dharma` also gives the uncorrected ratio.

**Too many coefficients.** The simulated responses are not refitted, so their residuals do not show that the observed ones
come from a fit that has absorbed :math:`p` coefficients. When :math:`p` is large, the observed residuals are too
concentrated around 0.5 and correct models are rejected too often. The uniformity and outlier tests therefore give no verdict when
:math:`p/\sqrt{n} > 3`, and the dispersion test when :math:`n/p < 5`. Here :math:`p` is the number of fixed effects, plus
the effective degrees of freedom of the smooths. In a model with random effects, the effective degrees of freedom of the
random effects (the sum of their hat values) are added to :math:`p`, and the limit of the uniformity and outlier tests is lower:
2.5, or 1.5 for a 0/1 response. In an unconditional simulation, the random effects are not counted, and the limit is 3.

**Reproducibility.** The simulations use a fixed seed (42) and random number generators written for Phonometrica, so that
the same model gives the same results each time. Between operating systems, the last digits of the estimates can differ,
which can change a result in rare cases.
