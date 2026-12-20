.. _stat-bayesian-models:

Bayesian models
===============

Phonometrica supports approximate Bayesian inference as an alternative to frequentist
maximum-likelihood estimation. In Bayesian mode, the model reports posterior summaries
(posterior mean, credible intervals, probability of direction) rather than frequentist
*p*-values, and uses WAIC, LOO-IC and Bayes factors for model comparison instead of AIC/BIC.

To switch to Bayesian estimation, select **Bayesian** in the **Estimation** dropdown in the
model builder before clicking **Fit**. The model label in the Models panel will be marked with
**(B)** to distinguish Bayesian from frequentist fits.

.. screenshot:: stat-bayesian
   :alt: The headline numbers and the fixed effects of a Bayesian mixed model

   The report of a Bayesian mixed model.

.. _bayesian-range:

What to expect of the approximation
-----------------------------------

Bayesian fits are approximate Bayesian inference in the manner of INLA (Rue, Martino & Chopin,
2009): the coefficients and random effects are integrated out by a Laplace approximation, and the
variance and dispersion parameters are integrated over numerically (see :ref:`Bayesian estimation method <stat-bayesian-estimation-method>`). There
is no Markov chain Monte Carlo (MCMC). What this offers:

- **Speed.** Most models are fitted in seconds, and mixed models with several correlated random
  effects or tens of thousands of rows typically in under a minute (large GAMs with random smooths
  take longer), where a sampler needs minutes or hours. Building a model step by step, comparing
  models and checking how much the results depend on the priors (see :ref:`Priors <stat-priors>`) become practical.
- **No chains.** There is nothing to tune and no chains to diagnose, and a model fitted twice gives
  the same results to the last digit. No MCMC does not mean no random numbers: with three or more
  variance and dispersion parameters, and in GAMs, the integration and some intervals use draws
  with a fixed seed, which makes them reproducible but leaves a small sampling error.
- **One interface.** The same formula, tables, post hoc tests, effect plots and diagnostics as a
  frequentist fit; the **Estimation** setting switches between the two, and the default priors adapt
  to the scale of the data.

The approximation has been compared with exact posteriors, computed by quadrature where that is
possible, and with Stan (through brms). It is a complement to samplers such as brms, not a
replacement for them: reliable and fast for the designs most common in phonetics, and a first pass
for the rest. The results fall into three tiers.

**Results that can be reported as they are.** The models that were compared with Stan or with
exact posteriors: one random term with up to three correlated effects, such as
``(1 + task | speaker)`` with a three-level ``task``, and crossed random terms up to
``(1 + x | speaker) + (1 | word)`` (Gaussian, binomial and Poisson models; for the negative
binomial, beta and Student-*t* families, up to two correlated effects per term), and GAMs with
smooths and random intercepts ``s(g, bs=re)``, in all six families. There, posterior means of the coefficients agree with Stan's or with the exact ones to
within a small fraction of a posterior standard deviation, and posterior SDs to within a few
percent; for a Gaussian model with one or two hyperparameters, they agree with the exact posterior
to within a tenth of a percent. One small bias remains: with a binary response, ``(1 | g)`` and very
few rows per level, the SDs of the coefficients are up to a few percent too small and the bounds of
a skewed coefficient's interval slightly off; the same intercept written ``s(g, bs=re)`` is closer.
A frequentist fit of the same model is a quick check: with weak priors and enough data, the two tell
the same story.

**Results to use with care**, and to confirm with a sampler when a conclusion hinges on them:

- *Model comparison* (see :ref:`Comparison of Bayesian models <stat-comparison-of-bayesian-models>`). WAIC and LOO-IC of non-Gaussian
  models with crossed or several random terms carry an approximation error and can differ from
  brms's by several units or more, so a difference of that size between two such models is not evidence;
  in any mixed model they are conditional on the speakers and words in the data. Bayes factors
  between non-Gaussian models that differ in crossed or several random terms keep the error of the
  Laplace approximation; with three or more correlated effects per group, a log marginal likelihood
  can come out too high when the SD of a slope is close to zero, and its Monte Carlo error is then
  printed as unknown: do not use it in a Bayes factor.
- *Variance and dispersion parameters.* In non-Gaussian models with crossed random terms, the SDs
  of the random effects (and ν of a Student *t* with a random slope) can be off by up to about one
  posterior SD, much more than the coefficients. With three or more hyperparameters, the bounds
  of their intervals carry a sampling error of a few tenths of their posterior SD.
- *Posteriors far from normal.* Student-*t* models with ν close to 2, whose intervals of σ and ν
  (and somewhat those of the coefficients) are too narrow; and binary data that a predictor
  separates, whose interval is rough (the fit warns).
- *What has not been compared with a sampler:* random terms beyond those of the first tier,
  Bayesian GAMs with random smooths or difference smooths (see :ref:`Random smooths <random-smooths>` and
  :ref:`Difference smooths <difference-smooths>`), and Bayesian post hoc tables, which were checked against the fit, not
  against draws of Stan. A random term with :math:`q` correlated effects has :math:`q` variances and
  :math:`q(q-1)/2` correlations; with 10 or more of these parameters in all the random terms (one
  term of four correlated effects, or two crossed terms of three), the fit warns (see below). Between
  the first tier and that threshold, for instance three correlated effects per speaker and an
  intercept per word (7 parameters), or slopes in both crossed terms,
  ``(1 + x | speaker) + (1 + x | word)`` (6), the fit was not compared with a sampler either and
  gives no warning of its own: there, the effective sample size of the integration (printed under
  the hyperparameters) is the guide, and the lower its share of the points, the less accurate the
  intervals.
  For a random slope on a numeric predictor, centre the predictor: the posterior of the slope's SD
  can depend slightly on where its zero lies.

**Out of reach: many correlated random effects per group.** Their variances and correlations grow
with the square of their number (55 hyperparameters for ten effects), and the integration over
them with it: on simulated data, four correlated effects per speaker were fitted in under a minute,
and ten did not finish in nine minutes. The maximal random structures of some published brms
analyses are therefore beyond this method, as they are for INLA-style methods in general. Simplify
the random structure (drop the slopes the design does not call for, or their correlations), or fit
the model with a sampler.

**What the fit tells you.** Read the warnings under the summary: 10 or more variance and
correlation parameters in the random terms (the warning gives the total, names each term with its
variances, correlations and effects, says that such results have not been compared with a sampler,
and how to write uncorrelated effects), points of the integration that could not be evaluated, an effective sample
size below 15% of the points (the number of points and the effective sample size are printed under
the hyperparameters, see :ref:`Bayesian estimation method <stat-bayesian-estimation-method>`), a posterior of the hyperparameters that does not
decay, separation, and the advisory warning about priors (see :ref:`Priors <stat-priors>`). A fit that is likely to
take two minutes or more (a non-Gaussian family with many correlated effects per group; Gaussian
models stay fast, but their integration degrades in the same way) says so before it starts, with
the number of variance and correlation parameters and the expected order of the time: in the
analysis view you can then cancel it, since a fit cannot be interrupted once started; a script
prints the note and goes on. In the Comparison tab, look at the reliability of LOO-IC (Pareto *k*,
or flagged observations), the observations with a large contribution to :math:`p_{\text{WAIC}}`,
and the notes on the Monte Carlo error of Bayes factors. Apart from the number of variance and
correlation parameters, these warnings concern a given fit and do not say which tier a model is in: a model of the
second tier can carry none of them. **Export to R…** does not write Bayesian models (see
:ref:`Exporting an analysis to R <stat-exporting-an-analysis-to-r>`): to confirm a result with brms, export the frequentist fit of the
same model, which writes the data and the formula, and give ``brm()`` the priors listed in the
summary.

.. _stat-when-to-use-bayesian-estimation:

When to use Bayesian estimation
-------------------------------

Bayesian estimation can be useful in several situations:

- When you want to make probability statements about the parameters directly ("the
  probability that the effect of vowel height on F1 is positive is 0.997") rather than
  reasoning about hypothetical repeated sampling (*p*-values).
- When you have small samples or sparse grouping factors, where the regularization provided
  by priors can stabilize estimation and reduce overfitting.
- When *p*-values hover near conventional thresholds and you want a continuous measure of
  evidence (the probability of direction).
- When you want to compare non-nested models on a common information-theoretic scale (WAIC).

For most phonetics and sociophonetics applications with reasonably sized corpora, frequentist
and Bayesian estimates will agree closely. The Bayesian mode is most informative when the
data are limited or when you want to avoid the dichotomous logic of null-hypothesis
significance testing.

.. _stat-priors:

Priors
------

Bayesian estimation requires prior distributions for the model parameters. Phonometrica uses
**data-dependent weakly informative defaults** of its own. They do not depend on the units of the
response, nor on the origin and units of the predictors: a duration in seconds or in milliseconds,
a year of birth or its distance to 1970, give the same fit. This is the rule of Gelman, Jakulin,
Pittau & Su (2008), who rescale and centre the predictors before giving them a common prior; for a
Gaussian response it is also the documented default of rstanarm (Goodrich et al., 2024). They are
not brms's defaults. With

.. math::

   s = 2.5 \cdot \mathrm{sd}(y) \quad \text{(Gaussian, Student } t\text{)}, \qquad
   s = \max\!\bigl(2.5,\; 2.5 \cdot \mathrm{sd}(y_{\text{link}})\bigr) \quad \text{(binomial, beta, Poisson, negative binomial)},

computed on the rows the model uses, the defaults are:

- **Intercept**: :math:`\mathcal{N}(m, s)` on the value of the linear predictor at the means of the
  predictors (the means of the columns of the design), not at zero. :math:`m` is the mean of the
  response, the logit of the proportion of ones (or of the mean proportion) for binomial and beta
  responses, the log of the mean count for counts. In a model without an intercept whose first
  factor gives the means of its levels (``y ~ 0 + vowel``), each level mean gets this prior, at
  the means of the other predictors.
- **Slopes**: :math:`\mathcal{N}(0, s / d)`, where :math:`d` is the standard deviation of the
  predictor for a numeric predictor, the product of the standard deviations of its numeric
  predictors for an interaction, and 1 for the levels of a factor (their coefficients are
  differences between levels, already on the scale of the response). A coefficient whose term is
  part of an interaction with a numeric predictor is taken at the mean of that predictor: in
  ``f2 ~ year * vowel``, the prior of ``vowel[i]`` is on the difference between the vowels in a
  speaker born in the mean year, not in year 0, and in ``y ~ x * z`` the prior of ``x`` is on its
  slope at the mean of ``z``. (A function of a predictor entered as a column of its own, such as a
  squared predictor in a column ``x2``, is not recognised as such: the prior of ``x`` is then its
  slope at ``x = 0``; centre the variable if that matters.)
- **Variance components** (random-effect SDs, and the standard deviation of each smooth term
  of a GAM): Penalized complexity prior :math:`\mathrm{PC}(s, 0.05)`, meaning
  :math:`P(\sigma > s) = 0.05` (Simpson et al., 2017); :math:`\mathrm{PC}(s / d, 0.05)` for a random
  slope of a numeric predictor, with :math:`d` as for the slopes. In a term with a random
  intercept and a random slope of a numeric predictor, these priors, like the LKJ prior below, are
  on the effects with the predictor at its mean: the prior of the random intercept is on the
  speaker's deviation at the mean of the predictor, not at zero (and, with two numeric slopes and
  their product, as for the slopes above). The posterior then no longer depends on the origin of
  the predictor, but its approximation does somewhat, because it is computed on the speakers'
  deviations at zero: with ``x`` a year of birth, the standard deviation of the slope can be half as
  large again as in the fit with ``x`` centred. Centre the predictor if zero is far from the data. For the
  smooths of a **binomial GAM**, the prior is :math:`\mathrm{PC}(2.5, 0.05)` whatever the data. The standard deviation of a smooth is on the scale of the response whatever
  the unit of its covariate, so it needs no :math:`d`.
- **Correlations of random effects**: LKJ(1), uniform over correlation matrices.
- **Residual SD** (Gaussian family) and **scale** :math:`\sigma` (Student *t*): :math:`\mathrm{PC}(s, 0.05)`.
- **Dispersion parameters**: :math:`\mathrm{Gamma}(1, 0.01)` for negative binomial :math:`\theta`
  and beta :math:`\varphi`, in every model of these families (``set_negbin_theta``,
  ``set_beta_phi``).
- **Student** *t* **degrees of freedom**: :math:`\mathrm{Gamma}(2, 0.1)` for :math:`\nu` (mean 20; the
  default of brms, from Juárez & Steel, 2010),
  restricted to the interval [2, 1000], within which the posterior of :math:`\nu` is computed (the
  mean of the prior restricted to the interval is 20.3).

Here :math:`y_{\text{link}}` denotes the response on the link scale (logit for binomial/beta, with
zeros and ones replaced by 0.001 and 0.999, and :math:`\log(y + 0.5)` for counts). For an identity
link the scale has no floor, so that the fit is the same in Hz and in kHz; for the logit and log
links 2.5 is a meaningful scale and is kept as a floor. The priors are broad enough that they have
minimal influence on the posterior when the data are informative, but they prevent the
optimizer from wandering into implausible regions of the parameter space when the data are
sparse.

In a binomial GAM, the default prior on the standard deviation of every smooth is :math:`\mathrm{PC}(2.5, 0.05)`, because a
binary response has no scale of its own: see :ref:`Default priors of binomial GAMs <binomial-gam-priors>`.

**Customizing priors.** When you select Bayesian estimation, a **Priors** heading appears below the top bar; click
it to open the panel of priors (and again to close it). Each prior has an **Auto** checkbox (checked by default).
Uncheck it to enter custom values:

- *Slopes*: set the mean and standard deviation of the Normal prior applied to every
  slope, as given, in the units of the coefficients (it is not divided by the standard deviation
  of the predictor). The intercept keeps its automatic prior, at the means of the predictors; a
  script can set a prior on the intercept itself with ``set_fixed(prior, "Intercept", mean, sd)``.

  Priors attach to the columns of the design matrix (:ref:`How a formula is read <how-a-formula-is-read>` says what they
  are). In a model without an intercept, such as ``y ~ 0 + vowel``, the coefficients of the
  first factor are the means of its levels, not differences: they play the part of the
  intercept, and their automatic prior is that of the intercept, :math:`\mathcal{N}(m, s)`, on
  the mean of each level at the means of the other predictors. The *Slopes* prior does not
  apply to them; a script can give them a prior of their own with
  ``set_fixed(prior, "vowel[a]", mean, sd)``.
- *Variance components*: choose among PC (penalized complexity), Half-Cauchy, or
  Half-Normal priors for the random-effect standard deviations, and set the scale parameter.
  The same prior applies, as given, to the standard deviation of each random effect and of each
  smooth term of a GAM.
- *Residual SD*: same choices as variance components, for the residual SD of the Gaussian family
  and the scale of the Student *t*.

The priors of the correlations of random effects, of :math:`\theta`, :math:`\varphi` and :math:`\nu` are
set in scripts (``set_lkj``, ``set_negbin_theta``, ``set_beta_phi``, ``set_student_nu``). A prior set for
the variance components or the correlations puts both on the random effects as they are in the
model (the random intercept at zero on each predictor), not at the means of the predictors.

The text next to the Priors heading says which priors are automatic; the **Priors** card of the
summary gives the priors the fit used.

**Choosing a prior family.** Each of the three prior families puts its mode at zero and lives
on [0, ∞), so the relevant difference between them is tail behaviour — how aggressively they
shrink the random-effect SD toward zero and how much probability mass they assign to large
variances. The figure below plots all three priors with their scales calibrated so that the
median of each is σ = 1, making the differences in tail weight visible directly.

.. figure:: ../img/prior_comparison.png
   :alt: The densities of the priors compared
   :align: center
   :width: 85%

   Half-Normal, Half-Cauchy and PC (exponential) priors on a standard deviation σ, each
   calibrated so that the median equals 1.

**Half-Normal(s)** priors are truncated Gaussians, with density

.. math::

   p(\sigma) \propto \exp\!\left(-\frac{\sigma^{2}}{2 s^{2}}\right) \quad \text{for } \sigma \geq 0.

The Gaussian tail decays very fast, so values much larger than :math:`s` are
effectively ruled out a priori. This makes the prior informative: a misspecified :math:`s` can
bias the posterior SD downward. Use Half-Normal when you have genuine prior information
about a plausible upper bound on :math:`\sigma` — for example, when :math:`\sigma` is on a
log-odds scale and values above 5 are implausible on substantive grounds. Chung et al. (2013)
recommend Half-Normal specifically to avoid the degenerate :math:`\sigma = 0` estimates produced
by penalized-likelihood fits when the number of random-effect groups is small.

**Half-Cauchy(γ)** priors are truncated Cauchy distributions, with density

.. math::

   p(\sigma) \propto \frac{1}{\sigma^{2} + \gamma^{2}}.

The Cauchy tail decays only polynomially, so even with a small scale :math:`\gamma` the
prior keeps non-trivial mass at large :math:`\sigma`. This is the classical "weakly informative" default
recommended by Gelman (2006) for variance components in hierarchical models, and for many
years the default in tools such as Stan, rstanarm and brms. The Half-Cauchy is the most
permissive of the three: the data can override the prior even when the true SD is large.
Its weakness is the flip side of its strength — the tail is so heavy that with few
random-effect levels (say, 2–5 groups) the posterior can drift into implausibly large
variances and degrade the stability of the INLA grid integration. Use Half-Cauchy when you
have many random-effect levels and genuinely want the data to speak for themselves.

**PC(U, α)** priors (Simpson et al., 2017) reduce to an *exponential* distribution on the
standard deviation,

.. math::

   p(\sigma) = \lambda \, \exp(-\lambda \sigma).

The functional form is unsurprising; what makes
PC priors distinctive is their construction. They are derived from the Kullback–Leibler
divergence between the richer model (random effect with SD = :math:`\sigma`) and a simpler
*base model* (:math:`\sigma = 0`, i.e. no random effect at that level). Deviating from the base
model is penalized linearly in its natural Riemannian distance, and this penalty translates into
an exponential prior on the SD. The rate :math:`\lambda` is set through the interpretable
tail-probability statement :math:`P(\sigma > U) = \alpha`: you specify a plausible upper bound
:math:`U` and a small probability :math:`\alpha` of exceeding it, and the software solves

.. math::

   \lambda = -\frac{\ln(\alpha)}{U}.

PC priors combine the interpretability that Half-Normal lacks (you state a probability rather
than an abstract scale parameter) with the robustness that Half-Cauchy can over-supply
(exponential tails are lighter than Cauchy, so posterior mass cannot drift arbitrarily far from
the null). By construction they shrink the model toward the simpler structure, which is the
right behaviour when the random-effect structure is richer than the data can support. For these
reasons, PC priors are the default in R-INLA and in Phonometrica.

For routine analyses, keep the PC default. Switch to Half-Cauchy when you have substantive
reasons to expect large between-group variability and enough random-effect levels (roughly
10–15 or more) to identify it. Switch to Half-Normal only when you can justify a specific
scale on substantive grounds — otherwise its short tail can hide real variance components.
When you are unsure, the PC default is the most forgiving choice. It is always good practice
to refit with a different prior family as a sensitivity check: posterior summaries that
change substantially across priors indicate that the data are too sparse to pin down the
variance component, and results should be reported accordingly.


.. _prior-scale-mismatch:

**A prior on the wrong scale.** In a Gaussian or Student *t* model, the coefficients are in the unit of the response: hertz for
formants, milliseconds for durations. A prior such as :math:`\mathcal{N}(0, 10)`, reasonable on a standardized scale, is then
so tight that it pulls the coefficients towards zero, and the estimates reflect the prior rather than the data.

Phonometrica warns you when it sees a symptom of this: :math:`\sigma` larger than 1.5 times the standard deviation of the
response, or, for a Student *t* model, :math:`\nu` at its upper bound. The fit is kept either way. The remedy is usually to go
back to the default priors, which adapt to the scale of the data.


.. _bayesian-smooths:

Smooth terms in Bayesian models
-------------------------------

In a frequentist GAM, the smoothing parameter of each smooth is selected (by GCV, UBRE or
REML) and then treated as known. A Bayesian GAM treats it as one more unknown: each smooth
has a **standard deviation**, with a prior, and the results are averaged over its posterior,
as they are over the variance components of a mixed model. Credible intervals
of the coefficients, the bands around the curves in the **Effects** tab and the predictions
therefore include the uncertainty about how wiggly each smooth is, which a fit at fixed
smoothing parameters leaves out. The residual SD and the dispersion parameters (θ, φ, or σ
and ν) are integrated over in the same way.

The averaging is numerical. Starting from the REML fit, Phonometrica finds the posterior mode
of the hyperparameters, measures the shape of their posterior along each direction around it,
and combines the fits obtained at a few hundred hyperparameter values drawn from that shape
(importance sampling on a Latin hypercube; the values are always the same, so a model fitted
twice gives the same results). Mixed models with three or more hyperparameters use the same
rule, with a heavy-tailed component added (see :ref:`Bayesian estimation method <stat-bayesian-estimation-method>`). Compared with Stan sampling exactly the same model, posterior means agree to
within a tenth of a posterior standard deviation and posterior standard deviations to within
5%, for Gaussian, binomial, Poisson, negative binomial and Student *t* models.

For small binary samples, the approximation is corrected by importance sampling: see :ref:`Bayesian GAMs on small binary samples
<technical-gam-importance>`.

The standard deviation of a smooth is reported with the hyperparameters, as ``sd(s(x))``
(one row per level for a by-factor smooth, e.g. ``sd(s(x:a))``, and one per variable for a
tensor product smooth, e.g. ``sd(te(x*z))[x]``). It measures the part of the smooth that its
penalty controls, on the scale of the linear predictor: roughly, how far the curve departs
from a straight line, in the units of the response for a Gaussian model. A value close to
zero means a straight line; this is the model the default (penalized complexity) prior
shrinks towards. For a random-effect smooth ``s(g, bs=re)``, the row is the standard deviation
of the random effect, named as in a mixed model (``sd(Intercept|g)``).

The prior is the one set for **variance components** (see :ref:`Priors <stat-priors>`). Internally, the
standard deviation is the smoothing parameter λ under another name: it equals
*c*·σ/√λ for a Gaussian model and *c*/√λ otherwise, where the constant *c* (Sørbye & Rue,
2014) puts every smooth on the same scale, whatever its basis and number of knots, so that
one prior means the same thing for all of them.

.. note::

   The EDF and the test of a smooth describe the fit at the posterior mode. There, a smooth is never exactly a straight line:
   a term whose EDF is 1 in a frequentist fit typically has an EDF around 2. A smooth that is
   not needed has a standard deviation whose credible interval reaches down to almost zero.


.. _stat-summary-of-a-bayesian-model:

Summary of a Bayesian model
---------------------------

When a Bayesian model is selected, the Summary tab displays posterior summaries instead of
frequentist test statistics:

**Coefficient table columns:**

- **Estimate**: the posterior mean of each coefficient.
- **Est.Error**: the posterior standard deviation.
- **l-95% CrI** / **u-95% CrI**: bounds of the 95% credible interval. Unlike frequentist
  confidence intervals, a credible interval has a direct probabilistic interpretation: given
  the data and the priors, there is a 95% probability that the parameter lies in this range.
  For mixed-effects models, Gaussian models without random effects and negative binomial,
  beta and Student *t* models without random effects, these are quantiles of the mixture
  posterior (accounting for the uncertainty of the variance and dispersion parameters), not
  of a single Gaussian. For binomial and Poisson models without random effects, and for GAMs
  outside the Gaussian family, they are quantiles of weighted draws from the posterior (see
  :ref:`Bayesian estimation method <stat-bayesian-estimation-method>` and :ref:`Smooth terms in Bayesian models <bayesian-smooths>`).
- **pd**: the probability of direction, defined as
  :math:`\max\!\bigl(P(\beta > 0),\, P(\beta < 0)\bigr)`. This is the
  Bayesian counterpart to the frequentist *p*-value. A pd of 0.975 means there is a 97.5%
  posterior probability that the effect has the same sign as the estimate. pd comes from the same
  posterior distribution as the credible interval (for mixed models, the CDF of the mixture at 0;
  where the interval comes from weighted draws, the weight of the draws on either side of 0),
  so that it is at least 0.975 exactly when the 95% credible interval excludes 0. Significance codes
  are based on pd thresholds: \*\*\* (:math:`\mathrm{pd} \geq 0.999`),
  \*\* (:math:`\mathrm{pd} \geq 0.99`), \* (:math:`\mathrm{pd} \geq 0.975`),
  . (:math:`\mathrm{pd} \geq 0.95`).

**Goodness of fit:**

- **WAIC** (Watanabe–Akaike information criterion): a Bayesian analogue of AIC that
  estimates the out-of-sample predictive accuracy of the model (Watanabe, 2010; Gelman,
  Hwang & Vehtari, 2014). Lower WAIC indicates better expected predictive performance.
  WAIC is reported with its standard error (SE) and the effective number of parameters
  (:math:`p_{\text{WAIC}}`), which measures model complexity on the posterior-predictive scale.
  For mixed models, GAMs, and models without random effects in the negative binomial, beta and Student-*t* families,
  WAIC is computed without draws, as LOO-IC below; for Gaussian, binomial and Poisson models without random effects,
  from 1000 posterior draws at fit time. It is unreliable when the
  contribution of some observations to :math:`p_{\text{WAIC}}` is above 0.4; Phonometrica then says how many there
  are.
- **LPPD** (log pointwise predictive density): the sum of the log-predictive densities
  at each observation, averaged over the posterior.
  :math:`\mathrm{WAIC} = -2 \cdot \mathrm{LPPD} + 2 \cdot p_{\text{WAIC}}`.
- **LOO-IC** (leave-one-out information criterion): an alternative to WAIC based on Pareto
  Smoothed Importance Sampling (PSIS-LOO; Vehtari, Gelman & Gabry, 2017), computed as the R package
  loo does. Like WAIC, lower
  LOO-IC indicates better predictive performance. LOO-IC is reported with its standard error
  (SE) and the effective number of parameters (:math:`p_{\text{LOO}}`). LOO-IC is generally
  preferred over WAIC because it provides per-observation diagnostics (see
  below) that warn when the approximation is unreliable.

  Mixed models, GAMs, and models without random effects in the negative binomial, beta and Student-*t* families compute
  LOO-IC and WAIC without draws (except GAMs whose coefficients are far from normal, small binary samples with little
  smoothing above all, which keep draws from the corrected posterior and their Pareto :math:`k`), at each value of the
  hyperparameters of the integration (see :ref:`Bayesian estimation method <stat-bayesian-estimation-method>`):
  each observation is removed from the normal approximation of the posterior (Laplace leave-one-out: Vehtari, Mononen,
  Tolvanen, Sivula & Winther, 2016), which is exact for a Gaussian response. In the Student-*t* family an observation in
  the tails of the distribution contributes negative information; removing it then narrows the approximation instead of
  widening it, which is well defined, and the observations far from their leave-one-out prediction are flagged (below).
  With one random term in the binomial, Poisson and negative binomial families, written ``(1|speaker)``, ``(1 + x|speaker)``
  or, in a GAM whose only smooth it is, ``s(speaker, bs=re)``, the random effects of the observation's speaker (or word)
  are integrated over numerically, with and without the observation, by adaptive Gauss–Hermite quadrature, so that the
  two writings give the same values. The result has no Monte Carlo error and needs no seed, and it stays accurate with
  two or three observations per speaker, where draws from the normal approximation are not.
- **Pareto k diagnostics**: for each observation, a Pareto :math:`k` value measures the
  influence of that observation on the posterior: how much the posterior would change if it were left out.
  LOO-IC is reliable when every :math:`k` is below :math:`\min(1 - 1/\log_{10} S,\, 0.7)`, where *S* is the number of
  posterior draws: 0.67 for 1000 draws (Vehtari et al., 2024). Phonometrica reports how many observations are above this
  threshold, and the largest :math:`k`. For these observations LOO-IC may be unreliable, and so may WAIC, which
  fails in the same cases without saying so. Look at them: they may be errors of measurement or outliers (the robust
  family may then be a better choice), or come from speakers or words with very few observations.
- **Flagged observations**: a model whose LOO-IC is computed without draws has no Pareto :math:`k`. Phonometrica flags
  instead the observations whose leave-one-out value may be unreliable: those whose removal moves the posterior of the
  hyperparameters beyond the values the integration covers, those whose leave-one-out value changes too much with the
  coefficients for the rule that averages over them, and, where the random effects are not integrated over (more than
  one random term, other smooths, the beta and Student-*t* families), those far from their leave-one-out prediction. It reports how many
  there are; the same advice applies. With an outlier, the error of LOO-IC is usually in the flagged observations.
- **Log-marginal likelihood**: :math:`\log p(y \mid M)`, which can be used for Bayes factor
  computation between models. For a Gaussian model without random effects it is computed by quadrature. For the other
  models it is the integral over the hyperparameters (the standard deviations and correlations of the random effects
  and of the smooths, the dispersion parameters) that the fit computes anyway to average over them (see :ref:`Bayesian estimation method <stat-bayesian-estimation-method>`). With one or two hyperparameters this integral is a quadrature, whose error is negligible. With three or
  more, and in GAMs, it is computed by sampling: its Monte Carlo error is printed with it (``Monte Carlo SE``), and it is
  said to be unknown when the sampling was too uneven for it to be estimated. In mixed models with three or more
  hyperparameters, half as many points again are drawn for this integral alone, from a distribution with heavier tails
  that follows the spread of the first ones, so that a posterior with a long ridge (the correlation of a random slope
  under an LKJ(1) or LKJ(2) prior, with few speakers) is neither missed nor overweighted. For a Gaussian response this is the whole
  error. For the other families the coefficients and the random effects are integrated out by the Laplace
  approximation. With one random term (binomial, Poisson and negative binomial families), Phonometrica corrects it:
  given the coefficients, the random effects of different speakers are independent, so that the exact integral is a
  product of small integrals, one per speaker, computed by adaptive Gauss–Hermite quadrature (as lme4's ``nAGQ``), and the
  coefficients are integrated over by a quadrature rule around their normal approximation (moved to the mode of the
  exact integrand when the two differ). This removes nearly all of the error; with binary data, very few observations
  per speaker and a large speaker SD, where the Laplace approximation can be many units too low, a few tenths may
  remain. The cost grows with the number of rows (deterministic, with thousands of speakers). With
  more than one random term (crossed speakers and words, or an intercept and a slope written as two terms), or the beta
  and Student-*t* families, the Laplace
  approximation remains: it is accurate with enough observations per speaker, but with binary data, or counts, and few
  observations per speaker, the log marginal likelihood comes out a few tenths too low. A Bayesian GAM corrects the
  approximation with its importance sampler, so that random intercepts written ``s(speaker, bs=re) + s(word, bs=re)``
  then give the more accurate value. Models without random effects are hardly affected. The log marginal likelihood includes the
  normalising constants of all the priors (the LKJ prior of the correlations, and the prior of :math:`\nu`, which is
  restricted to [2, 1000], among them), so
  that under the default priors it does not depend on the origin or the unit of a predictor,
  and a response multiplied by :math:`c` lowers it by exactly :math:`n \log c` when every
  coefficient has a proper prior. In a GAM the unpenalized part of a smooth (its straight line,
  the null space of its penalty) has a flat prior, which is improper: each such direction raises
  the log marginal likelihood by :math:`\log c`, so that it moves by :math:`-(n - M) \log c`, *M*
  the number of these directions. A Bayes factor between models whose smooths have different
  unpenalized parts (``y ~ s(x)`` against ``y ~ x``, for instance) would therefore depend on the unit of the response:
  Phonometrica does not give it.

**Hyperparameter posteriors:**

For mixed-effects models, the random-effects table reports posterior means and 95% credible
intervals for each variance component SD and correlation (e.g. sd(Intercept|speaker),
cor(Intercept,x|speaker), sd(residual)), obtained from the integration over the
hyperparameters (see :ref:`Bayesian estimation method <stat-bayesian-estimation-method>`); for a Gaussian model without random effects,
sd(residual) has the mean and the equal-tailed interval of its posterior. For families with dispersion parameters, the table also
includes the posterior of :math:`\theta_{\text{NB}}`, :math:`\varphi_{\text{beta}}`, or
:math:`\sigma` and :math:`\nu` for Student *t*. For GAMs, it has one row for the standard
deviation of each smooth (see :ref:`Smooth terms in Bayesian models <bayesian-smooths>`).

.. note::

   The table reports the posterior mean, as ``brms`` does. The mode and the median, which can differ from it in small samples,
   are available from scripts.


.. _stat-post-hoc-tests-of-a-bayesian-model:

Post-hoc tests of a Bayesian model
----------------------------------

When a Bayesian model is selected, the Post-hoc tab reports estimated marginal means and
pairwise contrasts using posterior-based inference:

- **CrI** (credible intervals) replace confidence intervals in the marginal means.
- **pd** (probability of direction) replaces adjusted *p*-values in the contrasts; a contrast counts as credible
  when its pd is at least 97.5%.
- Intervals and pd come from the same posterior as the coefficient table: each mean, contrast or slope is a linear
  function :math:`l'\beta` of the coefficients, and its posterior is that of the coefficient table applied to it.
  For a model whose posterior is a mixture over its hyperparameters (mixed models, models with smooth terms), that
  is the mixture :math:`\sum_k w_k\, \mathcal{N}(l'm_k, l'S_k l)`: the credible interval is equal-tailed, from the
  quantiles of the mixture, and pd is the posterior probability that :math:`l'\beta` has the sign of its estimate,
  from the CDF of the mixture at 0 (with the same correction of the mixture as the coefficient table for models
  with smooth terms). For
  a fixed-effects model the posterior is Gaussian: the interval is the posterior mean plus or minus a normal
  quantile times the posterior SD, and :math:`\mathrm{pd} = \Phi\!\bigl(|\hat{\delta}/\mathrm{SD}|\bigr)`.
  The contrast of a level with the reference level therefore has exactly the credible interval and pd of that
  level's coefficient. The posterior is saved with the analysis, but for the covariances between two levels of a
  random smooth (two speakers), which no table uses and which would make the file very large. A model saved by an
  earlier version, without its posterior, falls back to the normal approximation, and the tab says so.
- **No multiplicity adjustment** is applied, because pd is not a *p*-value and the
  family-wise error rate framework does not apply in the Bayesian context. The Adjustment
  dropdown is grayed out.

The script functions ``emmeans()`` and ``emtrends()`` return the same quantities (the contrasts of a Bayesian model
have a column ``pd`` with ``Lower`` and ``Upper``); printed with ``print = true``, their tables of a Bayesian model
have the columns ``SD``, ``lower.CrI``, ``upper.CrI`` and ``pd``, and say that no adjustment applies to pd.

.. _stat-diagnostics-of-a-bayesian-model:

Diagnostics of a Bayesian model
-------------------------------

The four plot types described in the main :ref:`Diagnostics <stat-diagnostics>` section work the same
way for Bayesian models: the simulation-based scaled residuals and their three tests use the
same procedure regardless of how the model was fit. For a Bayesian model the responses are
simulated at the posterior mean of the parameters, so the residuals do not reflect the
uncertainty of the posterior. The residual tests below the plot report frequentist
*p*-values from the simulated data sets; their interpretation is the same as in the
frequentist case.

For Bayesian models, two extra plot types appear in the drop-down:

- **Posterior Predictive Check**: a visual check of whether the response family you
  picked is appropriate for your data.
- **Posterior Densities**: density curves for each fixed-effect coefficient, showing
  the shape of the posterior distribution rather than just its mean and credible
  interval.


.. _stat-posterior-predictive-check:

Posterior predictive check
~~~~~~~~~~~~~~~~~~~~~~~~~~

Where the scaled-residual plots ask "are the model's residuals well-behaved?",
the posterior predictive check (PPC) asks the more direct question:

   *If I draw new datasets from the fitted model, do they look like my data?*

Whenever the answer is no, the response family or some other modelling choice is
missing a feature of the data. PPC is particularly useful for choosing between
likelihood families: it makes problems like heavy tails, an excess of zeros, or
boundary effects immediately visible.

The procedure is straightforward. Phonometrica draws 200 samples from the posterior
of the model parameters and, for each sample, simulates a complete new response
vector — a *replicate dataset* — from the model's likelihood. A sample is a value of
all the parameters together: the coefficients, including those of the smooths of a GAM,
the dispersion (σ, θ, φ, ν) and the standard deviations and correlations of the random
effects. The random effects themselves are drawn afresh for each replicate (unconditional
simulation, exactly as for scaled residuals), whether they are written ``(1 | speaker)``,
``s(speaker, bs=re)`` or ``s(x, speaker, bs=fs)``: a replicate is what the model predicts
for new speakers. (In ``brms``, ``pp_check()`` keeps the speakers of the data instead, so that its
replicates vary less; the equivalent is ``posterior_predict()`` with new levels.) The plot then
compares the distribution of the observed response with the distribution of the replicates,
using a presentation tailored to the response family.

**Continuous outcomes (Gaussian, Student t, Beta) — density overlay**

The dark curve shows the smoothed density of your observed *y*; the cloud of light
curves shows densities for 30 of the 200 replicates. If the dark curve sits
comfortably inside the cloud, the family captures the shape of your data well.
The plot covers all the observed values, but not the most extreme values of the
replicates: a Student *t* model with few degrees of freedom sometimes predicts values
very far away, which would flatten the curves.

.. screenshot:: stat-ppc
   :alt: The density of the observed F2 and those of 30 replicates

   The observed F2 of two vowels is more peaked and more skewed than the replicates of a Gaussian model.

What to look for when the dark curve does *not* match the cloud:

- **Heavier tails** than the cloud — the dark curve has more mass in the extremes
  than the replicates produce. Common with Gaussian models on data with outliers
  or tracking errors. Try the **Continuous (robust)** outcome (Student *t*).
- **Asymmetry / skew** that the cloud cannot reproduce. Common with strictly
  positive measurements like duration or amplitude. Try a log-transform of the
  response, or — for values bounded in (0, 1) — switch to the **Proportion**
  outcome (Beta).
- **Bimodality** in the dark curve that is absent from the replicates. This often
  signals an unmodelled grouping factor (speaker, dialect, condition) — check
  whether a missing fixed or random effect would split the data into the two modes.

**Binary outcomes (Bernoulli binomial) — bar plot**

Two bars show the observed proportions of 0 and 1 in your data; vertical intervals
at each bar span the 5th to 95th percentile of those proportions across the
replicates. The bars should fall comfortably inside the intervals. A bar outside
its interval means the model is systematically over- or under-predicting the rate
of that outcome, which usually indicates a missing predictor.

**Counts (Poisson, negative binomial) — rootogram**

For each integer count value (0, 1, 2, …), a bar shows the square root of how many
observations took that value, and a marker with a 5–95% interval shows what the
model expects under the same √-transform. Square roots are used so that small
expected counts in the tails remain visible alongside large counts near the mode.

A bar protruding well above its interval means the model under-predicts observations
at that value; a bar falling well below the interval means the model over-predicts.
Poisson models typically struggle when there are too many zeros (the bar at *y* = 0
sticks far above its interval); switching to the **Overdispersed count** outcome
(negative binomial) usually fixes this.

When some counts are above 50, neighbouring values are grouped so that there are at most 50
bars (the label of the horizontal axis gives the size of the groups), and a last bar gathers
the largest counts.

**Reading the check**

PPC is purely visual: there is no formal *p*-value, and that is by design. Posterior
predictive *p*-values are notoriously over-conservative — they concentrate around
0.5 even when the model is wrong (Gelman, Meng & Stern, 1996) — so reading the
overlay by eye is the practical approach. A model that produces replicate datasets
that look like your observed data is usable; a model whose replicates miss obvious
features of the data needs reconsideration.

.. note::

   The replicates are simulated when the plot is first displayed, and kept until you refit the model or select another one. A
   saved analysis may lack what the simulation needs: you are then asked to refit the model.

.. note::

   The draws come from Phonometrica's approximation of the posterior, not from a sampler such as Stan. For most models the plot
   looks the same as that of ``brms`` for new speakers.


.. _stat-posterior-densities:

Posterior densities
~~~~~~~~~~~~~~~~~~~

The **Posterior Densities** plot shows the marginal posterior distribution of each
fixed-effect coefficient as a smooth density curve. Each curve summarises *all* the
information about that coefficient that the data and prior together provide —
including its mean, its credible interval, and any asymmetry — in a single picture.
The curves are drawn from the distribution that the coefficient table summarises: the mean,
the SD, the credible interval and pd of the table are those of the curve. For binomial and Poisson
models without random effects and for GAMs outside the Gaussian family, whose interval and pd
come from weighted draws (see :ref:`Summary of a Bayesian model <stat-summary-of-a-bayesian-model>`), the curve has the table's mean and
SD but the shape of the approximation the post hoc functions use, and its quantiles can differ from
the table's by a few hundredths of an SD.

The **Predictors** check-list above the plot lets you toggle individual coefficients
on and off. With several coefficients displayed, the relative widths of the curves
show which estimates are most precise; the relative locations show the size of each
effect; and any visible asymmetry warns that the credible interval reported in the
summary table is not a symmetric interval around the mean.

This view is most useful early in the model-checking workflow, where it complements
the coefficient table by giving an immediate sense of whether the posterior of a
key effect is concentrated away from zero or straddles it.

.. _stat-comparison-of-bayesian-models:

Comparison of Bayesian models
-----------------------------

When comparing Bayesian models, the **Compare** button produces:

- **Information criteria table**: each model's number of parameters, log-likelihood, WAIC and :math:`p_{\text{WAIC}}`,
  LOO-IC and :math:`p_{\text{LOO}}`, and, when there are Bayes factors, its log-marginal likelihood, sorted from best
  (lowest WAIC) to worst.
- **ΔWAIC** and **ΔLOO-IC**: the difference in the information criterion
  between two models, with its standard error computed from the pointwise
  contributions. A model whose ΔIC is within approximately 2 SE of zero is not meaningfully
  worse than the other.
- **Reliability of LOO-IC**: whether the LOO-IC of each model is reliable (the Pareto :math:`k` diagnostics, or the
  flagged observations of a model computed without draws; see above), and the number of observations with a large
  contribution to :math:`p_{\text{WAIC}}`.
- **Log Bayes factors**: for each pair of models, the difference of the log-marginal likelihoods. A log BF > 3
  (BF > 20) is conventionally considered strong evidence in favor of the better model. No Bayes factor is given between
  models whose smooths have different unpenalized parts, a GAM and a linear model for instance: compare them with LOO-IC.
  When the log marginal likelihoods were computed by sampling, a note says so if their Monte Carlo error could change
  the reading of a Bayes factor (its sign, or the class of evidence).

As for frequentist models, nothing is compared when the models were not fitted to the same observations.

These criteria are as accurate as the fits they come from. For non-Gaussian models with crossed or several random
terms, WAIC, LOO-IC and Bayes factors carry an error of the approximation, and a small difference between two such
models should be confirmed with a sampler before it is reported (see :ref:`What to expect of the approximation <bayesian-range>` and the paragraphs below).

Frequentist and Bayesian models cannot be compared in the same operation — if you select a
mix, Phonometrica will ask you to select only one type.

.. note::

   Prefer LOO-IC to WAIC: its diagnostics tell you when not to trust it. Unlike AIC, both take the priors and the uncertainty of
   the parameters into account. For large samples with weak priors and no random effects, the three agree.

**Predictors that vary only between speakers.** In a model with random effects, LOO-IC and WAIC estimate how well the model
predicts a new observation *of a speaker who is already in the data*, as in ``brms`` and ``loo``. A predictor such as gender,
age or dialect therefore hardly changes them, even when its effect is large: "no clear winner" does not mean that it has no
effect. Look at its estimate and its credible interval instead. A note reminds you of this. The same holds for the AIC of a GAM
with random smooths, but not for the AIC of a mixed model.

**Accuracy of Bayes factors.** Most Bayes factors are accurate up to a small sampling error. The exception is a comparison of
non-Gaussian models with several random terms that differ in these terms: with binary data or counts and few observations per
speaker, the factor for a random effect can be a few tenths too low. Writing the random intercepts ``s(speaker, bs=re)`` and
``s(word, bs=re)`` makes it accurate.

**Bayes factors depend on the priors.** The wider the prior of a coefficient, the more the Bayes factor favors the model
without it, even when the estimates hardly change. The default priors are wide: they are meant for estimation. Before you
report a Bayes factor, choose the prior of the effect in question, say which one you used, and check the result with a
narrower and a wider prior.
