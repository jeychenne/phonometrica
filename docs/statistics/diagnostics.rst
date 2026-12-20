.. _stat-diagnostics:

Diagnostics
===========

The Diagnostics tab helps you check whether the model's assumptions are met. Its bar has the **Plot** menu on the
left, and on the right **Save as** (the plot as a PNG image, a PDF or an SVG file, or **Copy as script**: a script
that draws it with :func:`plot`) and **Detach** (the plot in a resizable window). The **Plot** menu offers four plots
for every model, a fifth for frequentist GAMs and two more for Bayesian models:

- **Residuals vs Fitted**: plots raw residuals against fitted values. Look for random scatter
  around zero; patterns (e.g. a funnel shape) suggest violated assumptions.
- **Normal Q-Q**: compares residual quantiles to theoretical normal quantiles. Points close
  to the diagonal indicate normally distributed residuals.
- **Scaled Residuals vs Predicted**: uses simulation-based scaled residuals (see below), which
  should be uniformly distributed between 0 and 1 regardless of the model family. They are
  plotted against the *ranks* of the predictions, scaled to (0, 1) (the x-axis is labelled
  "rank transformed"), so that the points are spread evenly along it. For a mixed model, or a
  model with random-effect smooths ``s(g, bs = "re")``, the predictions are the
  *fixed-effects predictions*, without the random effects, as in DHARMa: the residuals are
  computed with the random effects drawn afresh (see below), and against predictions that
  contain the estimated random effects they would rise from left to right even for a
  correct model. Three solid lines join the 0.25, 0.5 and 0.75 quantiles of the residuals
  in bins of equal count along the x-axis (from 3 bins of 10 residuals at *n* = 30 to
  20 bins from *n* = 1,600 on; no lines below 30 residuals); under a correct model they
  stay close to the dashed lines at 0.25, 0.5 and 0.75. A curved or tilted median line
  suggests a wrong mean structure (a missing term or interaction, a wrong link), which the
  tests below do not detect.
- **Scaled Residuals Q-Q**: a Q-Q plot of the scaled residuals against the uniform distribution.
- **Residual ACF** (frequentist GAMs): the autocorrelation function of the residuals in the
  order they were fitted, at lags 0 to 10 log\ :sub:`10`\ (*n*), with the ±1.96/√\ *n* bounds
  expected for white noise. For a model with AR(1) residuals it shows the normalized
  residuals, which should stay within the bounds; for a model without, a large value at
  lag 1 suggests refitting with AR(1) residuals (see :ref:`Autocorrelated residuals: AR(1) <ar1-residuals>`).

.. screenshot:: stat-diagnostics
   :alt: A quantile plot of the scaled residuals, above the tests of uniformity, dispersion and outliers

   Scaled residuals: the points leave the diagonal, so this model does not fit the data well.

When a Bayesian model is selected, two additional plot types, *Posterior Predictive Check*
and *Posterior Densities*, appear in the menu. Both are described in
:ref:`Diagnostics of a Bayesian model <stat-diagnostics-of-a-bayesian-model>`.

As in the Explore tab, the points in the four residual / Q-Q plots are linked to the source
dataset or concordance the model was fitted on. **Left-clicking** a residual or quantile
point opens the source data table and selects the corresponding observation, which is
useful for identifying which rows produce unusually large residuals or sit at the extremes
of a Q-Q plot. Click-to-source is unavailable for analyses loaded from ``.phon-analysis``
files saved before this feature was introduced; in that case the cursor stays as a normal
arrow.

.. _stat-scaled-residuals:

Scaled residuals
----------------

Traditional residuals (e.g. Pearson or deviance residuals) are difficult to interpret for
non-Gaussian models: their expected distribution depends on the response family and the
fitted values, so it is hard to tell whether an unusual pattern reflects a genuine model
problem or is simply an artefact of the distributional shape. Simulation-based *scaled
residuals* solve this problem by comparing each observed value to a set of values simulated
from the fitted model. Under a correctly specified model, each scaled residual is
approximately uniformly distributed between 0 and 1 regardless of the family, which makes
them easy to interpret visually and with formal tests.

Phonometrica computes scaled residuals with code partly adapted from the R package DHARMa,
version 0.4.7 (Hartig, 2024), distributed under the GNU General Public License version 3 or
later, like Phonometrica: the residuals and the dispersion test follow DHARMa, while the
samplers and the Monte Carlo tests of uniformity and outliers are Phonometrica's own (see
:doc:`../about/acknowledgements`). The steps are as follows:

1. 1000 response vectors are simulated from the fitted model, at its estimates (for a
   Bayesian model, at the posterior mean). For mixed-effects models, the simulation is
   *unconditional* (marginal): fresh random effects are drawn from
   :math:`\mathcal{N}(\mathbf{0}, \hat{\boldsymbol{\Sigma}})` for each simulated vector,
   rather than holding the estimated random effects fixed. A random-effect smooth ``s(g, bs = "re")``
   is simulated in the same way, its coefficients drawn from the normal distribution with the
   variance its smoothing parameter implies (the residual variance divided by the smoothing
   parameter for a Gaussian model, the inverse of the smoothing parameter for the other
   families), so that ``s(g, bs = "re")`` and ``(1 | g)`` give the same kind of residuals.
   Each residual thus places the observation in its distribution over all speakers (or
   other groups), not within its own group, and the residuals of one group share that
   group's random effect and are correlated; the tests below take this into account.
   If the random-effects design is missing (a model saved by an earlier version), the
   residuals are not computed and you are asked to refit the model.
   For a GAM with AR(1) residuals, the simulated responses follow the fitted AR(1) process, and
   the observed and simulated responses are both decorrelated, series by series, with the
   transform of the fit (the first row of a series as it is, then
   :math:`(v_t - \rho v_{t-1})/\sqrt{1 - \rho^2}`): the residuals are those of the
   normalized residuals, which are independent within a series if the model is right. The
   plot against the predictions and the dispersion test use the same quantities. Residuals
   drawn from independent simulations would keep the correlation of the series (about 0.63 at
   lag 1 for ρ = 0.7), which makes the tests reject correct models too often.
2. For each observation, the residual is the proportion of its 1000 simulated values that lie
   below the observed value. An observation that falls in the middle of the simulated range
   receives a residual near 0.5; one that falls near the edge receives a residual close to 0
   or 1. For a continuous response the residuals are therefore multiples of 1/1000.
3. When some simulated values are *equal* to the observed value, which happens for counts and
   0/1 responses (practically never for a continuous response, however it was rounded), the
   residual is drawn at random between the proportion of simulated values below the observed
   value and the proportion below or equal to it, following the *randomized quantile
   residuals* of Dunn & Smyth (1996). This interval is the whole probability the model gives
   to the observed value: for a 0/1 response, most of the interval from 0 to 1. The
   residuals of a correct model are then uniformly distributed even for discrete data.

The simulations use a fixed seed (42): the same model always gives the same residuals and the
same tests. The seed and the number of simulations can be changed in scripts (see
:func:`dharma` and the ``"seed"`` and ``"nsim"`` options of :func:`plot`), which shows how much
a borderline result owes to the draw. The random numbers come from samplers written in
Phonometrica (not from the C++ standard library), so that the same seed gives the same draws on
every platform; the results may still differ in rare cases between platforms, because the
fitted parameters and some mathematical functions can differ in their last digits. For large
data sets the residuals are computed in the background, on several processor cores: the tab
says so while they are being computed and stays responsive.

When a scaled residual plot is shown, three cards below the plot give the results of three formal tests: each
shows the test's statistic, its *p*-value, and a short verdict, marked in green when the test finds nothing wrong
and in amber when it is significant (*p* < .05). Hover over a card for a reminder of what the test checks. When the
fit carries a warning (it did not converge, or it is not well identified: separated data, a boundary fit, a
parameter on a bound), the warning is shown above the cards, as in the Post-hoc tab. When the model fits the data
exactly (a residual standard deviation of zero), the scaled residuals are not defined, and a message replaces the
plot and the cards.

- **Uniformity** (Kolmogorov–Smirnov distance): the largest distance between the
  distribution of the scaled residuals and the uniform distribution, evaluated at the
  points 0, 1/1000, ..., 1 (for a continuous response, whose residuals lie on those points,
  this is the usual Kolmogorov–Smirnov statistic). A significant result (small *p*-value)
  suggests that the model does not adequately describe the data.
- **Dispersion**: DHARMa's dispersion test. It compares the variance of the raw residuals
  (the observed response minus the fixed-effects predictions) with the same variance in the
  simulated data sets; the statistic is the ratio of the observed variance to their mean
  variance, and the *p*-value is two-sided, from their distribution. A ratio above 1 suggests
  overdispersion (more variability than the model predicts), below 1 underdispersion. The
  test is informative for Poisson models only, whose variance is fixed by their mean. For
  Gaussian, Student *t*, beta and negative binomial models the scale parameter
  (:math:`\sigma`, :math:`\varphi`, :math:`\theta`) is estimated from the same residuals and
  absorbs any excess or lack of spread, so the ratio stays close to its expected value whatever
  the data (in a Gaussian linear model it is the same number for every data set of a given
  size). For 0/1 responses the variance is fixed by the mean, and the spread of the raw
  residuals says nothing about dispersion: in simulations, a logistic model that leaves out a
  large speaker effect is flagged no more often than the correct model (never). For these
  families the card shows the ratio without a verdict, and says why. For Poisson models the
  observed variance is corrected for the coefficients estimated from the same data, which
  make the residuals less variable than the simulated responses. For a model without random
  effects or smooth terms it is multiplied by
  :math:`\sum_i \hat\mu_i / (\sum_i \hat\mu_i - \sum_i \hat\mu_i h_{ii})`, where
  :math:`h_{ii}` are the hat values of the fit (the expected sum of squared raw residuals is
  about :math:`\sum_i \hat\mu_i (1 - h_{ii})`). For a GAM without random-effect smooths or random
  smooths the same is done with the hat values of the penalized fit: the factor is
  :math:`\sum_i \hat\mu_i / \sum_i \hat\mu_i (1 - 2 h_i + g_i)`, with
  :math:`h_i = \hat\mu_i \mathbf{x}_i' \mathbf{V} \mathbf{x}_i` and
  :math:`g_i = \hat\mu_i \mathbf{x}_i' \mathbf{V} \mathbf{X}'\mathbf{W}\mathbf{X} \mathbf{V} \mathbf{x}_i`
  (:math:`\mathbf{V}` the covariance of the coefficients, :math:`\mathbf{W}` the diagonal of the
  :math:`\hat\mu_i`; without a penalty :math:`g_i = h_i`). In simulations of correct Poisson GAMs
  (1,000 data sets of 200 observations, three smooths), the mean corrected ratio is 1.00 and the test rejects
  6.4 % at the 5 % level; with the cruder :math:`(n - 1)/(n - p)` used before, the ratio was 0.93 and the
  test rejected 8.9 %, mostly as underdispersion. For a mixed model or a GAM with random-effect smooths the
  factor is :math:`(n - 1)/(n - p)`, where :math:`p` is the number of estimated coefficients that the
  simulations do not redraw (see below). The card says that the ratio is corrected; ``dharma()``
  also gives the uncorrected one, which is DHARMa's. Without the correction, a correct Poisson
  model with a factor of 200 levels and 1,000 observations was reported as underdispersed in
  96 % of simulated data sets.
- **Outliers**: counts how many residuals fall in the extreme tails (below 1/1001 or
  above 1000/1001 for 1000 simulations). For a continuous response these are the observations
  that lie below or above all their simulated values, and the expected number is
  :math:`n \cdot 2/1001`, where :math:`n` is the number of observations. For counts and 0/1
  responses an "outlier" is a randomized residual (step 3) that happens to fall in those tails,
  without the observation leaving the range of its simulations, and the expected number is
  somewhat higher. The test is two-sided: the verdict says *More than expected* (which may
  indicate influential observations or model misfit) or *Fewer than expected* (the model
  predicts a wider spread than the data show).

The *p*-values of the uniformity and outlier tests are *Monte Carlo* *p*-values (Davison &
Hinkley 1997, ch. 4): each simulated
response vector is scored exactly as the observed one (its residuals are its ranks among the
other simulated vectors and the observed one, and its distance and outlier count are computed
from them), and the *p*-value is the proportion of the 1000 simulated vectors whose statistic
is at least as extreme as the observed one, counting the observed vector itself
(:math:`(1 + k)/1001`): a distance at least as large, or a number of outliers at least as rare among the
simulated data sets as the observed number (the two-sided rule of R's ``binom.test``). The
tests therefore take into account what Kolmogorov's distribution and the binomial distribution
would ignore: the correlation of the residuals of one group under unconditional simulation
(with large groups, those tests reject a correct mixed model in a third to a half of data
sets), the discreteness of counts, and the grid of the residuals. They do not account for the
estimation of the parameters from the observed data, which makes the observed residuals fit the
model better than simulated ones: both tests are usually *conservative*, often very much so
(well under 5 % of correct models are flagged). A significant result is good evidence of misfit;
a non-significant one is weak evidence that the model is right.

**Too many estimated coefficients.** The observed residuals come from a fit that has absorbed the
:math:`p` coefficients estimated from the data (a factor with many levels, many covariates); the
simulated responses are not refitted, so their residuals do not show that. With many coefficients
for the number of observations the observed residuals are then too concentrated around 0.5, and
correct models are rejected too often. In simulations of correct models the false rejections of
the uniformity and outlier tests grew with :math:`p/\sqrt{n}`, not with the number of
observations per coefficient: at most 3 % of correct models with :math:`p/\sqrt{n} \le 3`, for
:math:`p` from 26 to 501, but 16 % to 89 % for Gaussian and Poisson models with
:math:`p/\sqrt{n}` above 5.8 (a Poisson model with a factor of 200 levels and 5 observations per
level: 37 %; with 500 levels and 20 observations per level, :math:`p/\sqrt{n} = 5`: 21 %). The corrected dispersion test of a Poisson model needs at least 5 observations per
coefficient. :math:`p` counts the estimated coefficients that the simulations do not redraw: the
fixed effects (those of a mixed model; its random effects are redrawn), and for a model with smooth
terms the parametric coefficients plus the effective degrees of freedom of the smooths other than
random-effect smooths. When :math:`p/\sqrt{n} > 3`, the uniformity and outlier cards, and when
:math:`n/p < 5` the dispersion card, show their statistic and *p*-value with the note "Too many
estimated coefficients (*p*) for the number of observations (*n*) for this test to be reliable"
instead of a verdict. Logistic models were not affected in the simulations, but the same rule
applies to them, for simplicity. A refit of the model for each simulated data set would give valid
*p*-values in these cases; it is not done.

**Interpreting the tests.** With another seed, a borderline *p*-value may fall on the other side of .05, so look at the overall
picture. Do the tests agree? Does the Q-Q plot show a clear pattern? Do the quantile lines stay flat in the plot against the
predictions? Tests that are not significant do not prove that the model is right: they are conservative, they do not look at
the mean structure, and the dispersion test cannot detect anything in a Gaussian, Student *t*, beta or negative binomial
model.

To compare with the R package DHARMa, see :ref:`Scaled residuals and DHARMa <validation-dharma>`.

The **Save as** button saves the current diagnostic plot to a file (PNG, PDF, or SVG).
