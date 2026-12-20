.. _stat-technical:

Technical notes
===============

This page describes how Phonometrica computes its results. You do not need it to use the application.

.. _laplace-approximation:

The Laplace approximation
-------------------------

Phonometrica uses the Laplace
approximation as a unified estimation framework for all models with random effects or
dispersion parameters. In mixed-effects models, the random effects (speaker adjustments,
item adjustments, etc.) are high-dimensional latent variables that must be integrated out
of the likelihood. The Laplace approximation finds the most likely configuration of these
latent variables and approximates the integral with a Gaussian centered at that peak, whose
curvature is that of the log-likelihood at the peak (the *observed* information, as in
glmmTMB; lme4's ``glmer.nb`` uses the expected one for the negative binomial). For
Gaussian models, this approximation is exact; for non-Gaussian families it is accurate when
groups have many observations, and weaker for binary responses with few observations per
group and a large variance between groups. In simulations of a logistic model with a random
intercept by speaker (true SD 1.5) and a predictor within speakers, the estimated SD was on
average about 5.5 % too small with 4 observations per speaker and about 2.5 % with 20. The
fixed effects are attenuated with it (pulled towards zero on the logit scale), though less:
in the same simulations the slope was about 1 % smaller than with adaptive quadrature, within
the noise of the simulation. This is a property of the Laplace approximation, shared by
``glmer`` and glmmTMB; ``glmer`` with ``nAGQ`` > 1 (adaptive quadrature) reduces it for a
single random intercept.

Families with an additional dispersion parameter — negative binomial (θ), beta (φ),
and Student *t* (σ, ν) — are always fitted through this unified engine, even without
random effects. This ensures
that the log-likelihoods of models with and without random effects are computed via the
same optimization path, making AIC, BIC, and likelihood-ratio tests directly comparable.
This follows the approach of `glmmTMB <https://CRAN.R-project.org/package=glmmTMB>`_ in R,
where all models are fitted through the Template Model Builder regardless of whether
random effects are present.

When fitting a Bayesian Student-t regression model, Phonometrica reports a posterior distribution
for the degrees-of-freedom parameter ν, which controls how heavy-tailed the residual distribution is.
This posterior is computed using a numerical approximation (INLA) rather than full Markov chain Monte Carlo sampling.
Because the posterior of ν is skewed to the right, particularly when the residuals are close to Gaussian and the
data carry little information about tail weight, Phonometrica does not summarize it with a symmetric approximation:
ν is one of the hyperparameters integrated over (see :ref:`Bayesian estimation method <stat-bayesian-estimation-method>`), and its mean and interval come from the
weighted points of that integration, on the scale of log ν. On models with random slopes and crossed random
effects, ν can come out somewhat higher than Stan's estimate, because the Laplace approximation of the posterior of
the hyperparameters is less accurate there. Given σ, ν and the random-effect standard deviations, the
regression coefficients of a mixed model are approximated by a normal distribution whose covariance comes from the
observed information (see :ref:`Bayesian estimation method <stat-bayesian-estimation-method>`). When ν is close to 2 their exact posterior has heavier tails than
that approximation, and their credible intervals are then somewhat too narrow; a random intercept written
``s(g, bs=re)`` is corrected for it by importance sampling; in a mixed model the intervals of σ and ν themselves
are then too narrow as well. Users who need precise uncertainty quantification for ν, or for the coefficients of a model with a
very heavy-tailed response, are advised to verify the result with a sampler such as brms (see :ref:`What to expect of
the approximation <bayesian-range>`).

.. _technical-optimization:

Optimization
------------

The outer optimization over variance parameters
uses Newton's method with a finite-difference Hessian (Levenberg–Marquardt
damping applied when the Hessian becomes indefinite) for small-dimensional
problems, and limited-memory BFGS (Liu & Nocedal 1989; L-BFGS-B, with
bounds) for everything else. Newton is used up to outer dimension 2 (for
instance a Gaussian model with one random intercept: its standard
deviation and the residual one); anything larger, which includes every
model with random slopes or with crossed random intercepts and the joint
phase of non-Gaussian models (frequentist fits only: a Bayesian fit has
no joint phase), uses L-BFGS-B.

The variance parameters are the logarithms of the standard deviations and,
for correlated effects, an unconstrained transform of the correlations.
Frequentist fits are computed on transformed random-effect columns: in a
term with an intercept, the other columns are centred and divided by
their standard deviation; in a term without one, they are divided by
their root mean square. This is an exact reparameterisation of the
random effects of the term (the covariance matrix and the conditional
modes are carried back before they are reported), and it makes the fit
independent of the units of a slope predictor and of where its zero
lies. Bayesian fits, whose priors are stated on the covariance of the
user's columns, are only rescaled, which leaves their posterior
unchanged. In the joint phase of non-Gaussian models, the optimizer's
coordinates for the fixed effects are those of the centred and scaled
columns of the design matrix (the design matrix itself is unchanged).
Starting values, finite-difference steps and the path of the optimizer
are then the same whatever the units of the predictors.

The Student *t* is a model of location and scale, like the Gaussian
model, and its fit is also the same whatever the unit of the response.
The optimizer measures the fixed effects in units of the scale of the
response (1.4826 times the median absolute deviation of the residuals of
the least-squares fit), and the logarithms of the standard deviations of
the random effects and of :math:`\sigma` from the logarithm of that
scale; the starting values and their lower limits are set relative to it,
and the test of whether the matrix of the Laplace approximation is
positive definite is relative to the size of that matrix. A response
multiplied by :math:`c` then gives the same fit: the log-likelihood lower
by :math:`n \log c`, :math:`\hat\nu` unchanged, and the estimates and
their standard errors multiplied by :math:`c`, to within
:math:`10^{-11}` in the log-likelihood and :math:`10^{-7}` standard
errors in the estimates on the models checked, with and without random
effects. 

The likelihood of a Gaussian mixed model is computed as lme4 computes it:
through the Cholesky factor of each covariance matrix rather than its
inverse, which keeps it accurate when a covariance matrix is close to
singular, as it is at a boundary fit, and with the fixed effects
eliminated through the system of the random effects (lme4's
:math:`\mathbf{L}`, :math:`\mathbf{R}_{ZX}` and :math:`\mathbf{R}_X`).
The cross-products of the data are accumulated once per fit, and the
matrix of the random effects, which is sparse (block diagonal for one
grouping factor; for crossed factors, only the pairs of levels that share
observations are coupled), is factorized sparsely at each evaluation, the
grouping factor with the most levels first. For one grouping factor, or
for a large factor crossed with a smaller one (words with speakers), the
cost of an evaluation grows with the number of random effects, not with
its cube: a fit with a random intercept for 10,000 words (50,000
observations) takes under a second, and 200,000 observations of 500
speakers crossed with 400 items, with a random slope, about 20 seconds.
The covariance of the fixed effects comes from the same factorization.
What stays expensive is two grouping factors that both have thousands of
levels and are crossed at random (every word heard by a different set of
listeners): once the larger is eliminated, the levels of the other are
all coupled to each other, and the cost of an evaluation grows with the
cube of their number. With 5,000 words crossed with 4,500 listeners
(40,000 observations) one fit takes about 20 minutes (lme4: about 30),
and needs 0.2 GB for the coupled levels; the time is multiplied by about
8 each time the smaller factor doubles. Phonometrica chooses between a
dense and a sparse factorization of the coupled levels from the
predicted cost of each, so that a second factor whose levels stay
loosely coupled (each word in one or two phrases) remains fast. Only the residuals are recomputed from the data at each
evaluation, as in lme4: computing their sum of squares from the
cross-products would lose its digits when the residual variance is small.
When the residual standard deviation is extremely small relative to the
standard deviations of the random effects (below about :math:`10^{-5}` of
them with a few observations per level), the information about the fixed
effects is the difference of two nearly equal quantities and loses its
digits in double precision (lme4 computes it in the same way): when fewer
than four significant digits remain, the fit is reported as not converged
and its warning says why. A response that the random effects of one
grouping factor reproduce exactly (constant within its levels, or constant)
has no residual variance, and the likelihood no maximum: ``fit()`` stops
with an error that says so.

The parameters are kept in
a wide box (standard deviations between :math:`2 \times 10^{-9}` and
:math:`3 \times 10^{6}` times their starting value, correlations within
:math:`\pm (1 - 3 \times 10^{-8})`, and the correlation matrix of a
grouping factor with a determinant of at least :math:`10^{-8}` in
non-Gaussian models, whose likelihood is computed through the inverse of
the covariance matrix and loses its accuracy closer to a singular one).
Points at which the objective cannot be evaluated are rejected by the
line search.

Both optimizers minimize the same Laplace-approximated marginal negative
log-likelihood (for a Bayesian fit, the negative log posterior of the
hyperparameters with the coefficients integrated out; a Student *t* fit
whose :math:`\nu` ends on a bound is optimized once more with
:math:`\nu` held there). Newton stops when the gradient (by finite differences, in
the optimizer's coordinates) is below :math:`10^{-8}` (:math:`10^{-7}` in
the joint phase of Student-t models), or when the objective has changed
by less than :math:`10^{-10}` in each of five iterations; L-BFGS when the
gradient is below the same tolerance times the larger of 1 and the norm
of the coordinates, or when the objective has decreased by less than
:math:`10^{-8}` over three iterations. These changes of the objective
are in log-likelihood units, whatever the size of the data, except that
they are never asked to be smaller than the rounding level of the
log-likelihood, :math:`10^{-12}` times its magnitude. For non-Gaussian models, each
evaluation of the objective first finds the conditional modes of the
random effects (and, in the first phase, the fixed effects) by penalized
iteratively reweighted least squares, with step halving (when the fixed
effects are held, as in the second phase, the steps for the random
effects of Student-*t*, negative binomial and beta models are Newton's,
on the observed information, wherever it is positive definite: the
working weights of these families are not the curvature of the
log-likelihood, and the iteration they define converges only linearly);
this inner iteration stops when its Newton step is below
:math:`10^{-8}` standard errors in every coefficient (:math:`10^{-10}`
for the random effects alone), measured by the Newton decrement, which
does not depend on the units of the predictors or of the response, or
when that step has stopped shrinking below :math:`10^{-6}` (rounding),
and after 100 iterations at most. Whatever their own stopping rule, the fit is then checked:
the optimizer is restarted from its stopping point until a restart gains
no more than :math:`10^{-7}` in log-likelihood (or the rounding level);
a standard deviation that collapsed far
below its start is restarted from it; near the boundary, the fit is
polished in Cholesky coordinates, with an escape along directions of
negative curvature, and boundary estimates are moved onto the boundary
when that does not lower the likelihood. In the validation, the
log-likelihoods reached were within about :math:`10^{-7}` of the maximum
(lme4, glmmTMB, closed forms), from a few hundred to 200,000
observations. The optimizer used for each fit
is reported in the model summary (**Converged in N iterations (Newton)**
or **(L-BFGS)**) and is accessible from scripts as ``model.optimizer``.

.. _stat-bayesian-estimation-method:

Bayesian estimation method
--------------------------

Phonometrica uses INLA-style approximate Bayesian inference (Rue, Martino & Chopin, 2009),
not Markov chain Monte Carlo (MCMC). This section describes how each kind of model is approximated;
what this means for the results you can report is summarized in :ref:`What to expect of the
approximation <bayesian-range>`. The approximation has limits of its own, which differ from those of MCMC: it is
most accurate when the posterior of the coefficients is close to normal, and least for binary
responses with few observations per group or with outcomes that a predictor separates completely,
for Student *t* responses with ν close to 2, for the variance parameters of non-Gaussian models
with crossed random terms, and for many correlated random effects per group; a fit can report
convergence and still be a poor approximation there. Comparing with the frequentist fit, or with
a sampler such as brms on the same priors, is the check.

The estimation proceeds differently depending on the model structure:

**Gaussian models without random effects**: given the residual standard deviation
:math:`\sigma`, the posterior of the coefficients is exactly normal. :math:`\sigma` has its
prior (``set_residual``) and is integrated out by quadrature over :math:`\log\sigma`, so the
posterior of the coefficients is a mixture of normals over :math:`\sigma`, with heavier tails
than a normal when the sample is small (with 10 observations and 3 coefficients the posterior
SDs are 12% wider than with :math:`\sigma` fixed at its estimate). Up to quadrature error, which is far
below the digits printed, the coefficients, ``sd(residual)`` and the log marginal likelihood are
exact.

**Binomial and Poisson models without random effects**: the posterior mode is found by
Newton's method on the log posterior (likelihood × prior), and the posterior is approximated by
a normal distribution at the mode, whose mean is moved by the simplified Laplace correction
(Tierney & Kadane, 1986; Rue, Martino & Chopin, 2009), which accounts for the skewness of the
posterior. The SD, the interval and pd are those of the exact posterior, up to a small sampling error: coefficient
values are drawn around the mode (from a Student *t* distribution with the shape of the normal approximation, moved
and widened where the posterior turns out to be much wider than it) and weighted by the posterior, and the
differences between the weighted draws and the normal approximation correct it. On a small binary sample the
normal approximation alone made the SDs a few percent too small and put a bound of the interval up to a third of an
SD off. The post hoc functions take the normal distribution with the reported mean and SD. The mode exists also
when the data are separated (see :ref:`Separation <separation>`): the likelihood then rules out one side, and the
prior the other. The correction of the mean is a first-order term, which grows without limit there as the prior gets
wider; it is therefore limited to 2.5 SDs of the normal approximation (on separated data with a prior
:math:`\mathcal{N}(0, 1000)`, the mean is then within 0.7 SD of the exact one, where the unbounded correction put it 11 to 50
SDs away). Such a posterior is skewed, and its normal approximation is rough: in a
completely separated sample of 24 observations the slope's posterior mean is 21.8 for an exact
19.1 (SD 7.2 for 8.6, interval [7.7, 36.0] for [5.7, 38.6]). The fit then carries a warning that
says so. With more data, the approximation is close: for 200 binary observations, the mean is
within 0.001 SD of the exact one and the SD within 1%.

**Mixed-effects models and dispersion families** (NB, beta, Student *t*): the hyperparameters
:math:`\boldsymbol{\theta}` (the standard deviations and correlations of the random effects,
the residual SD, and :math:`\theta`, :math:`\varphi`, or :math:`\sigma` and :math:`\nu`, with
their priors on the logarithm of each, Jacobian included) are located at the mode of their own
posterior, :math:`p(\boldsymbol{\theta} \mid y)`, in which the coefficients
:math:`\boldsymbol{\beta}` and the random effects are integrated out: exactly for a Gaussian
model, and otherwise by the Laplace approximation in the coefficients and the random effects
jointly, the approximation of INLA. For binomial, Poisson and negative binomial models with one random term, that
approximation is then corrected at each value of the hyperparameters by the exact integrals over the random effects of
each speaker (see the log-marginal likelihood in :ref:`Summary of a Bayesian model <stat-summary-of-a-bayesian-model>`), and the posterior of the
hyperparameters, with everything averaged over it, is the corrected one: with binary data, few observations per
speaker and a large speaker SD, the uncorrected approximation puts the speaker SD and the spread of the coefficients
too low. Given the hyperparameters, the posterior of the coefficients is
approximated by a normal distribution: its covariance is the inverse of the curvature of the log
posterior in the coefficients and the random effects at their conditional mode (the observed
information, the same matrix as in the Laplace approximation of :math:`p(\boldsymbol{\theta} \mid y)`),
and its mean is the conditional mode moved by the simplified Laplace correction, as for models
without random effects. For a Gaussian response this distribution is exact. For the binomial, Poisson and negative
binomial models with one random term, the mean and covariance are taken from the quadrature over the coefficients
that the correction uses (its error for the part of the integrand that is quadratic in the coefficients removed), so
that with binary data and two or three observations per speaker the posterior SDs of the coefficients are not too
small either. The covariance of the normal approximation is
computed from the matrix of the random effects, sparse as in the frequentist fit, so that a model
with thousands of groups costs about as much at each value of the hyperparameters as one evaluation
of its posterior. The coefficients are then averaged over the hyperparameters
(the integration described below), and ``posterior_mode`` gives their conditional mode at
the mode of :math:`\boldsymbol{\theta}`. A random intercept written ``(1|g)`` and the same
written ``s(g, bs=re)`` therefore have the same posterior of the hyperparameters and, for a Gaussian response, the
same log marginal likelihood (so do the binomial, Poisson and negative binomial families with one random term; for
the other models, the GAM's is the more accurate: see :ref:`Summary of a Bayesian model <stat-summary-of-a-bayesian-model>`). Earlier versions located the hyperparameters at the joint mode of
:math:`\boldsymbol{\beta}` and :math:`\boldsymbol{\theta}`, the posterior that goes with
maximum likelihood rather than REML, which made the variances of the random effects too small
and the intervals too narrow when there were few groups; and they took the covariance of the
coefficients given the hyperparameters from the expected information (negative binomial, beta) or
from the weights of the fitting algorithm (Student *t*) rather than the observed information, which
made the intervals of the coefficients too narrow for these families. What remains is the error of
the integration over the hyperparameters described below and, for the other families than the
Gaussian, that of the normal approximation given the hyperparameters, which can make the intervals
of the coefficients somewhat too narrow where the response is far from normal given the random effects:
binary responses with few observations per group, and Student *t* responses with :math:`\nu`
close to 2. A random intercept written ``s(g, bs=re)`` is corrected for it by importance sampling
(see :ref:`Smooth terms in Bayesian models <bayesian-smooths>`).

The algorithm that finds the maximum, its stopping rules and its cost on large data sets are described in
:ref:`Optimization <technical-optimization>`.

For mixed-effects models, and for negative binomial, beta and Student *t* models without random
effects, the coefficients are then averaged over the posterior of the hyperparameters
:math:`\boldsymbol{\theta}` (the standard deviations and correlations of the random effects, the
residual SD and the dispersion parameters) by numerical integration:

1. The curvature of the log posterior of :math:`\boldsymbol{\theta}` at its mode (a finite-difference
   Hessian) defines standardized coordinates, in which the Gaussian approximation of that posterior
   is a standard normal distribution (a direction that the data and the prior hardly constrain is
   given a standard deviation of at most 5 on the scale of the logarithm).
2. Points :math:`\boldsymbol{\theta}_k` are placed in these coordinates, by a rule that depends on the
   number *d* of hyperparameters:

   - *d* = 1 (for instance a binomial or Poisson model with one random intercept, or a negative binomial
     model without random effects): the log posterior is tabulated along its axis, in steps of a
     quarter of its approximate standard deviation, until it has fallen to :math:`e^{-10}` of its
     maximum (at most 15 standard deviations away), and the nodes are the points, weighted by the
     posterior density (the trapezoid rule).
   - *d* = 2 (for instance a Gaussian, negative binomial or beta model with one random intercept, a
     binomial model with crossed random intercepts, or a Student *t* model without random effects): a lattice of step half a standard deviation, explored outwards from the mode
     while the posterior density stays above :math:`e^{-8}` of its maximum, each point weighted by
     the posterior density: the "grid" strategy of INLA, with a finer step. If more than 1500
     points qualify, the step is 0.75 (then 1).
   - *d* ≥ 3 (random slopes; crossed random intercepts with a residual SD or a dispersion parameter;
     a Student *t* model with a random intercept):
     256 + 128 *d* points (at most 1024) by importance sampling, 70% of them drawn from the product of
     the posterior densities tabulated along each axis (a Latin hypercube, as in Bayesian GAMs) and
     30% from a multivariate *t* distribution with 5 degrees of freedom, whose heavier tails cover a
     posterior that bends away from the axes (a correlation close to ±1); each point is weighted by
     the ratio of the posterior density to the density it was drawn from, and the largest weights
     are truncated at their mean times the square root of the number of points (Ionides 2008).

   The rules of one and two hyperparameters use no random numbers, and that of three or more a
   fixed seed: a model fitted twice gives the same results.
3. At each point, the posterior of the coefficients given :math:`\boldsymbol{\theta}_k` is the normal distribution described at the start of this section.
4. The posterior of the coefficients is the mixture of these normal distributions with the weights
   of the points: its mean and SD, its quantiles (the credible interval and the median) and its
   probability of direction. The hyperparameters are summarized from the same weighted points: the
   mean and SD of each are those of the parameter itself (the standard deviation, the correlation,
   :math:`\sigma`, :math:`\theta`, :math:`\varphi` or :math:`\nu`), and the bounds of its interval
   are quantiles of its weighted distribution on the scale of the logarithm (or of the Fisher
   transform of a correlation), transformed back. With one hyperparameter the tabulated density is
   interpolated between the nodes, and on the lattice each point is spread over its cell, so that
   the mean, the SD and the interval describe one and the same distribution.

The approach is that of INLA (Rue, Martino & Chopin 2009): the Laplace approximation of the posterior
of the hyperparameters, normal distributions of the coefficients given them with the simplified
Laplace correction of their means, and numerical integration over the hyperparameters; the rule for
three or more hyperparameters is that of Bayesian GAMs (see :ref:`Smooth terms in Bayesian models <bayesian-smooths>`)
with the heavy-tailed component added. For a Gaussian response the posterior of the hyperparameters
and the conditional posteriors of the coefficients are exact, and so the error is that of the
integration alone: negligible with one or two hyperparameters, and with three or more the sampling
error of a few hundred points, which the fixed seed makes reproducible but not smaller (of the order
of a few percent on posterior SDs). For the other families two approximations remain that no rule
over the hyperparameters removes: the Laplace approximation of their posterior and the normal
approximation of the coefficients given them. Both are at their weakest with binary responses and
few observations per group, where the posterior SDs of the coefficients come out somewhat too small
and the posterior of a group SD shifted towards zero, and with a Student *t* response whose
:math:`\nu` is close to 2. A random intercept written ``s(g, bs=re)`` adds an importance-sampling
correction for both (see :ref:`Smooth terms in Bayesian models <bayesian-smooths>`). The bounds of the interval of a
hyperparameter rest on the tails of its posterior and are less accurate than its mean, especially
for a standard deviation close to zero. With three or more hyperparameters, and in GAMs, the
points are drawn at random (with a fixed seed), and the bounds of a hyperparameter's interval rest
on the few points in its tails: they carry a sampling error of a few tenths of the hyperparameter's
posterior SD, much larger than that of its mean or of the coefficients.

The number of points and, for the sampling rule, the effective sample size of their weights are
printed under the hyperparameters and available from scripts (``integration_points`` and
``integration_ess``). The fit warns when points near the mode could not be evaluated, when a few
points carry most of the weight of the sampling rule (an effective sample size below 15% of the
number of points), when the posterior of the hyperparameters still holds a noticeable part of its
mass 15 standard deviations from the mode (it may then not be integrable: a variance that neither the
data nor its prior constrain), and when the fixed effects separate a binary response (or describe on
their own a part of the data where every count is 0): the posterior of those coefficients then rests
on their prior on one side.

.. _technical-gam-importance:

Bayesian GAMs on small binary samples
-------------------------------------

For non-Gaussian models, each of these fits is summarized by a Gaussian approximation,
which is at its weakest on **small binary samples** (a few dozen binary observations per
smooth). Phonometrica corrects for this by importance sampling: it draws coefficient
values from the approximation and reweights them by the exact posterior. With plenty of
data the correction is negligible and costs little; on a small sample it takes up to a
second and matters. On a test case with 83 binary observations and three smooths, it
changes posterior standard deviations by up to 19%, after which they are within 5% of
Stan's, and WAIC and LOO within half a unit. The same draws give the credible intervals
and pd of the coefficients, which can then be asymmetric around the mean; the post hoc
functions and ``predict()`` take the mixture of Gaussian approximations moved and rescaled
to the corrected mean and SD. The correction itself has a small sampling error: fitting
the same model with its levels in another order, which changes the draws, can move a
posterior SD by a few tenths of a percent and a bound by a few hundredths of an SD.

.. _binomial-gam-priors:

Default priors of binomial GAMs
-------------------------------

A binary response has no scale of its own: on the logit scale, zeros and
ones are replaced by ±6.9 to compute :math:`\mathrm{sd}(y_{\text{link}})`, which makes
:math:`s` about 14 when a fifth of the responses are ones. As a prior on the standard
deviation of a smooth, :math:`\mathrm{PC}(14, 0.05)` constrains almost nothing (a smooth
with a standard deviation of 14 on the logit scale takes probabilities from one in a
million to near certainty), and a small binary sample cannot make up for it, because a
wiggly curve that separates zeros from ones keeps improving the likelihood. The smooths of a
binomial GAM therefore get :math:`\mathrm{PC}(2.5, 0.05)`, the smallest default scale of the other models,
which still lets a smooth move a probability from 8% to 92% within one standard deviation
on either side. Uncheck **Auto** under *Variance components* to set another value. The priors
of the fixed effects are not affected.

This applies to every smooth of a binomial GAM, including random-effect smooths, but not to
binomial mixed models. The same random intercept therefore has two default priors on its
standard deviation: :math:`\mathrm{PC}(2.5, 0.05)` when written ``s(speaker, bs=re)``, and
the data-scaled :math:`\mathrm{PC}(s, 0.05)`, with :math:`s` about 14, when written
``(1|speaker)``. The difference is deliberate. A random-effect standard deviation is
estimated from many groups, so the looser prior does no harm in a mixed model, whereas the
tighter one would pull the estimate down when there are few groups. In practice the two
give close results: on a dataset with 20 speakers, the posterior mean of the standard
deviation was 0.71 under the looser prior and 0.69 under the tighter one, with the same
slopes to three decimals; with only 5 speakers, 0.25 and 0.21, the upper bound of the
interval going from 0.94 to 0.75. To give both forms the same prior, uncheck **Auto** under
*Variance components* and enter the scale you want (or call ``set_variance()`` in a
script).
