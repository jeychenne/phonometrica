.. _stat-effects-plots:

Effects plots
=============

Once a model has been fit, the **Effects** tab in the analysis view shows the model's
implied effect of each predictor on the response, together with a confidence or credible
interval. Effects plots are typically the most intuitive way to interpret what a model says:
rather than reading off coefficient estimates from a table, you see the predicted response
at each value of a predictor of interest, with an error band around it.

Each plot answers a question of the form: *"Holding the other predictors fixed at typical
values, how does the response change as predictor X varies?"*

To see an effects plot, click the **Effects** tab on the right side of the analysis view
after fitting a model.

.. screenshot:: stat-effects
   :alt: The predicted F1 of each vowel with its confidence interval

   The effect of the vowel on F1.

The tab's bar has the display options on the left (the **Intervals** and **Legend** check boxes), and on the right
**Save as** (the plot as a PNG image, a PDF or an SVG file) and **Detach** (the plot in a resizable window). Below it,
the choices read like a sentence: **Effect of** [predictor] **and** [second axis] **by** [factor] **per** [random
group] [levels]. They are described in the sections below.

.. _stat-choosing-a-predictor:

Choosing a predictor
--------------------

The **Effect of** drop-down lists all the predictors in the model:
categorical predictors (such as ``vowel`` or ``gender``), numeric predictors (such as
``duration`` or ``age``), and any smooth covariates (terms entered as ``s(...)``). Pick one
and the plot updates immediately.

For a **categorical predictor**, the plot shows one point per level with a vertical error
bar at each. For a **numeric predictor** (or a smooth), it shows a curve with a translucent
band around it. The curve is evaluated at 100 evenly-spaced values across the observed
range of the predictor.

.. _stat-units-and-transformed-variables:

Units and transformed variables
-------------------------------

The axes show the :ref:`units <units>` of the variables ("Predicted F1 (Hz)", "Rate (syll/s)"). When the response or
the plotted predictor was transformed, for instance log durations computed with the Transform dialog, a **Scale of
transformed variables** switch appears under the controls: **Model** shows the variables as in the model (``log(ms)``),
and **Original** converts the predictions, their intervals and the values of the predictor back to the original
variable (Duration, in ms). Back-transformed predictions of a log-transformed response are geometric means, close to
medians rather than to arithmetic means; the caption says so. See :ref:`units`.

.. _stat-what-the-others-held-fixed-means:

What "the others held fixed" means
----------------------------------

Computing the effect of one predictor requires a choice for every other predictor in the
model. A small italic caption under the plot title spells out what that choice is:

- **Numeric predictors** are held at their *observed mean* in your data.
- The **offset**, if the model has one, is held at its mean over the rows of the fit, as in the marginal means; the
  caption gives its value.
- **Categorical predictors** are held at their *reference level* — the level that the model's
  intercept is built around (the first level in the order of the character codes, uppercase before lowercase, unless
  you chose another one as reference). This matches what
  R's ``ggpredict`` does by default.

These choices are deterministic from the model and the data: if you re-fit on the same data
and click the same predictor, you get the same plot.

.. _stat-comparing-levels-of-another-factor-the-by-option:

Comparing levels of another factor: the **by** option
-----------------------------------------------------

The **by** drop-down lets you split the plot by the levels of a
second categorical predictor. Instead of holding that predictor fixed, you get one curve
per level, drawn in different colours.

This is the most useful way to **visualize an interaction**. For a model like
``F2 ~ Position * Sexe``:

- Show the effect of ``Position`` by ``Sexe``.
- The plot shows two lines — one for each level of ``Sexe`` — across the levels of
  ``Position``.
- If the lines are *parallel* (same slope), there is essentially no interaction between
  ``Position`` and ``Sexe``: the difference between the sexes is the same at every position.
- If the lines *diverge or cross*, there is an interaction: how ``Position`` affects ``F2``
  depends on which sex you look at.

The **by** option is useful even when the model is purely additive (no ``*`` or ``:`` in the
formula): it produces parallel curves, which is itself an informative sanity check.

.. _stat-how-to-read-the-error-band:

How to read the error band
--------------------------

The shaded band (numeric predictor) or the vertical bar (categorical predictor) shows a
95% interval around the predicted value. By default this is a 95% interval; the underlying
``predict()`` function lets you change the coverage (see the scripting documentation).

The interpretation of the interval depends on the model:

- For **Frequentist** models, the interval is a 95% **confidence interval** for the mean
  response at that predictor value: under repeated sampling, an interval computed this way
  would contain the true mean about 95% of the time.
- For **Bayesian** models, the interval is a 95% **credible interval**: there is a 95%
  posterior probability that the true mean lies in this range, given the data and the
  priors.

The caption under the title flags which interpretation applies.

The interval is the estimate plus or minus a quantile times its standard error, computed on the link scale and
back-transformed for a model with a non-identity link. The quantile is that of the estimated marginal means (see
:ref:`Post-hoc tests <stat-post-hoc-tests>`), point by point: Student's *t* with :math:`n - p` degrees of freedom for a Gaussian model without
random effects, with Satterthwaite's degrees of freedom of that point's prediction for a Gaussian mixed model, with
:math:`n -` EDF degrees of freedom for a Gaussian model with smooth terms, and the standard normal distribution for the
other families and for Bayesian models. With few speakers, the *t* quantile of a Gaussian mixed model can be much
larger than 1.96: with 6 speakers in two groups, the interval of a group mean is 1.4 times as wide as with the
normal quantile.

.. _stat-mixed-effects-models:

Mixed-effects models
--------------------

For models with random effects (terms like ``(1|speaker)``), the default plot shows what is
called a **population-level prediction**: the predicted response for an "average" speaker,
in the sense that the random effects are set to zero. This represents what the model
expects on average across the population sampled, and is the right summary for a question
like *"How does F1 vary with vowel, in general?"*.

It is *not* the predicted value for any specific speaker. To see per-speaker predictions,
use the **per** control and its levels, described below.

The caption under the plot title says *"Population-level (random effects = 0)"* whenever
the population-level prediction is shown.

.. _stat-conditional-prediction-per-group-curves:

Conditional prediction: per-group curves
----------------------------------------

The **per** drop-down lets you switch from population-level prediction to a
**conditional prediction**, where each curve corresponds to a specific level of a
random-effects grouping factor (for example, one curve per speaker). This is the right
mode for answering questions like *"How much do speakers differ from each other?"* or
*"Does the effect of position go in the same direction for every speaker?"*.

To use it: pick a grouping factor from the **per** drop-down (e.g. ``speaker``). The
levels checklist next to it then shows every level of that factor — every speaker, in
the running example. By default all levels are checked. Uncheck individual levels to
declutter the plot, for example to compare half a dozen specific speakers in detail.

When **per** is set to a grouping factor:

- The **by** drop-down is disabled. Stratifying the plot by a fixed-effect category and
  by random-effect levels at the same time produces a 2D grid of curves that doesn't fit
  on a single set of axes — that's a planned future feature ("subplots per level"), not a
  v1.0 capability.
- **Intervals** is unchecked by default, because overlapping confidence ribbons
  for many speakers quickly become visually unreadable. Re-check it when you want to see
  each curve's uncertainty (typically with a small number of selected levels).
- **Legend** is checked by default when the group has eight or fewer
  selected levels, and unchecked when there are more (a long legend would consume too much
  of the plot). You can override either default.

The plot title flips to ``Effect of <focal> by <group> (conditional)``, and the caption
under it reads ``Conditional on <group> (N levels) — predicted/posterior mean; …``,
reminding you which interpretation applies.

.. _stat-what-conditional-prediction-means-precisely:

What conditional prediction means precisely
-------------------------------------------

For each level of the random-effects grouping factor (each speaker, say), Phonometrica
computes the predicted value as ``X·β + Z·u``, where ``Z·u`` is the speaker's contribution
from the fitted BLUPs (Best Linear Unbiased Predictors — the model's estimate of how this
particular speaker deviates from the population mean). This is the same calculation that
``lme4``'s ``predict.merMod`` and ``glmmTMB``'s ``predict(re.form = NULL)`` perform by
default.

*What is predicted.* The curve of a speaker estimates that speaker's mean: :math:`x'\beta + z'u` with the speaker's
own random effects. When the model has other grouping factors that the curve does not use (items, say, when the
curve is per speaker), their effects are set to 0: the curve is the mean of that speaker for a *typical* item, one
whose effect is 0, not the average over items drawn at random (whose variance would then widen the interval).

*The interval.* The uncertainty of a speaker's curve is that of its error as an estimate of the speaker's mean,
:math:`x'(\hat\beta - \beta) + z'(\hat u - u)`, whose variance is :math:`[x\ z]\, C^{-1} [x\ z]'`, with
:math:`C` the matrix of Henderson's mixed-model equations (Henderson, 1975) of the whole fit (fixed effects and every random effect)
at the estimated variance parameters. It combines the uncertainty of the fixed effects with that of the speaker's
own random effect: a speaker with many observations has a narrow interval (the speaker's data determine the
speaker's mean), a speaker with few has a wide one (the between-speaker variance then dominates). For a model with
one grouping factor this is the standard error of ``lme4``'s ``predict(se.fit = TRUE)``. For a Gaussian model the
interval uses Student's *t* with Satterthwaite's degrees of freedom of that variance (the uncertainty of the variance
parameters enters through them, as for a contrast of fixed effects); for the other families, the standard normal,
with :math:`C` the Hessian of the penalised log-likelihood in the fixed and random effects at the fit (the matrix
whose inverse glmmTMB uses for its random effects), and the covariance of the fixed effects of the coefficient table.
That Hessian uses the observed information of the family, as the Laplace approximation of the fit does, also when
some of its weights are negative (the Student *t*'s, for observations far in the tails).

What the interval does not include: the uncertainty of the variance parameters is not carried into the speaker's
random effect itself (as in ``lme4``, unlike ``glmmTMB``'s ``predict(se.fit = TRUE)``, which adds it: on the
binomial, Poisson, negative binomial and beta random-intercept models checked, glmmTMB's standard errors of
conditional predictions were up to 5 % larger, and up to 1 % on a Student-*t* model). The interval is
therefore somewhat too narrow when the grouping factor has few levels or few observations per level. In simulations
of a speaker's true mean (95 % intervals, REML), the interval covered it in 94.0 % of 2,000 replicates with 40
speakers of 2 observations each, 94.3 % with 10 speakers of 30, 95.1 % (95.1 % with the item left out) with 20
speakers crossed with 15 items; the normal quantile gave 93.0 %, 94.3 % and 94.9 %. When a speaker's variance is
estimated close to zero from very few observations per speaker, Satterthwaite's degrees of freedom can be very small
and the interval very wide (in 0.2 % of the replicates with 2 observations per speaker the degrees of freedom were
below 2), which reflects how poorly such a variance is known. For a Bayesian model the interval is the normal
approximation, the posterior mean plus or minus a normal quantile times the square root of that variance at the
posterior estimates.

For a model with a **random intercept only** (e.g. ``f1 ~ vowel + (1|speaker)``), the
per-speaker curves are vertically translated copies of each other — they have the same
shape, just shifted up or down by each speaker's intercept BLUP. Speakers with positive
BLUPs sit above the population-level curve; speakers with negative BLUPs sit below.

For a model with **random slopes** (e.g. ``f2 ~ position + (1+position|speaker)``), the
per-speaker curves are no longer parallel — they fan out, because each speaker has both
their own intercept *and* their own slope on the focal predictor. This is exactly the
visualization to use to answer *"Do all speakers shift their F2 in the same way across
positions, or does the magnitude of the effect vary by speaker?"*.

.. _stat-exporting:

Exporting
---------

Click **Save as** to save the current plot as a PNG image, a PDF document, or an SVG
vector graphic. PDF and SVG produce sharp output suitable for publication; PNG is convenient
for slides and web pages. **Copy as script**, in the same menu, puts on the clipboard a script that fits the model
again and draws the plot with :func:`plot`, to make the same figure in a script (see :ref:`plotting`).

.. _effects-gam:

Generalized additive models
---------------------------

For a GAM, the tab opens on the covariate of the first smooth term, drawn as a curve over
the range of the data.

.. screenshot:: stat-gam
   :alt: The predicted F1 over time for three vowels, with confidence bands

   The formant tracks predicted by a GAM, one curve per vowel.

- **By-factor smooths.** For a model like ``F2 ~ vowel + s(time, by=vowel)``, there is one
  curve per vowel: showing the effect of ``time`` selects ``vowel`` for **by**
  automatically, since each vowel has a trajectory of its own and a single curve would only
  show the reference vowel's.
- **Random-effect smooths.** Terms like ``s(speaker, bs=re)`` and
  ``s(speaker, by=time, bs=re)`` behave like ``(1|speaker)`` and ``(0+time|speaker)``
  above: the default plot is the population-level prediction (random effects = 0), and
  choosing ``speaker`` in **per** draws one curve per speaker, including each speaker's
  random intercept and slope. Unlike for mixed models, these per-speaker intervals include
  the uncertainty of the random effects, as in mgcv.
- **Tensor product smooths.** For a model with ``te(time, duration)`` or
  ``ti(time, duration)``, the tab opens on a *surface*: ``time`` on the horizontal axis,
  ``duration`` on the vertical axis (the **and** option), and the prediction as a
  colour map with contour lines and a colour bar. Small dots mark the observed data, so you
  can see where the surface rests on data and where it extrapolates. With **by**, there is
  one panel per level, all on the same colour scale. Set **and** to ``(None)`` to go
  back to curves, or pick any other numeric predictor to see a surface for it, whether or
  not the model has a tensor term (for an additive model, the surface is then simply the sum
  of the two effects, with no interaction).
  A surface shows the population-level prediction only, without its interval;
  **Colour bar** replaces **Legend**.

.. _stat-when-the-tab-is-unavailable:

When the tab is unavailable
---------------------------

The Effects tab shows a short explanatory message instead of a plot when it cannot build
one, for example when the source data cannot be found or when the model has no predictor
that can be used as a focal variable.

For use cases not covered by the GUI, see the :func:`predict`
function in the scripting reference, which exposes the same machinery with finer-grained
control (custom reference grids, link-scale output, joining the predictions back into a
dataset, and so on).
