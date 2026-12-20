.. _stat-generalized-additive-models:

Generalized additive models
===========================

Phonometrica's GAMs reimplement the methods of R's ``mgcv`` package, by Simon N. Wood (Wood 2011, 2017), and agree
with it closely (see :ref:`GAMs and mgcv <stat-gams-and-mgcv>` and :ref:`the acknowledgements <ack-methods>`). When you report GAM results,
please cite Wood (2017) as well as Phonometrica.

Smooth terms fit penalized regression splines, which capture nonlinear relationships without
requiring you to specify the shape of the curve in advance. They are useful when a predictor's
effect on the response is not a straight line — for instance, formant values that change
nonlinearly over the course of a vowel.

Basic syntax:

- ``y ~ s(x)``: penalized regression spline of the numeric variable *x* (default: 10 knots, cubic regression spline basis)
- ``y ~ s(x, k=15)``: spline with 15 knots (increase *k* if you expect a highly wiggly pattern)
- ``y ~ group + s(x, by=group)``: a separate smooth for each level of the factor *group*. Each
  level's smooth is centred (it describes the shape of the curve, not its height), so the
  factor should also be in the formula as a fixed effect, which gives each level its own mean;
  adding a by-variable smooth from the variable list's **Add as smooth** menu adds the factor
  for you when it is missing.
- ``y ~ group + s(x) + s(x, by=group)``: a curve for the reference level of *group* and, for
  each other level, the difference between its curve and that of the reference level (see
  :ref:`Difference smooths <difference-smooths>`).
- ``y ~ s(x) + s(x, by=z)`` with a numeric *z*: the term *z*·*f*\ (*x*); with *z* coded 0/1, a
  *binary difference smooth* (see :ref:`Numeric by-variables <numeric-by>`).
- ``y ~ s(x) + s(x, speaker, bs=fs)``: a curve of *x* for each speaker, as a random effect (see
  :ref:`Random smooths <random-smooths>`)
- ``y ~ te(x, z)``: a smooth surface of two (or more) numeric variables (see :ref:`Tensor product smooths <tensor-smooths>`)
- ``y ~ s(x) + s(z) + ti(x, z)``: the same surface split into main effects and their interaction

.. _difference-smooths:

Difference smooths
------------------

GAM tutorials for phoneticians (Wieling 2018; Sóskuthy 2017, 2021) model a contrast between the
levels of a factor with *difference smooths*: one curve for the reference level, and for each other
level a smooth of the difference between its curve and that of the reference level. Its test says
whether the two curves differ in shape. In Phonometrica, write the smooth without ``by`` and the same
smooth with ``by``:

.. code:: text

   F2 ~ vowel + s(time) + s(time, by=vowel)

When a formula contains both, the ``by`` smooth is built for every level of the factor except its
reference level (the reference level of the factor's coefficients: the first in alphabetical order,
or the one chosen with the ``reference_levels`` option). The terms then mean:

- ``vowel``: the difference in mean height between each level and the reference level;
- ``s(time)``: the curve of the reference level (say *a*);
- ``s(time):vowel[i-a]``: the curve of level *i* minus that of level *a*, one smooth per level other
  than *a*, each with its own smoothing parameter and its own test in the summary.

More generally, among the smooths of the same variable (with the same basis) that have no ``by`` or a
factor ``by``, one is complete — the smooth without ``by`` if there is one, otherwise the first
``by``-factor smooth of the formula — and every other ``by``-factor smooth is a set of difference
smooths that leaves out the reference level of its own factor. Wieling's (2018) model with a curve per
language and the effect of a condition within each language is written

.. code:: text

   Pos ~ Lang + ENTenth + NLTenth + s(Time, by=Lang) + s(Time, by=ENTenth) + s(Time, by=NLTenth, k=20)

where ``ENTenth`` and ``NLTenth`` are two-level factors: ``s(Time, by=Lang)`` gives one complete curve
per language, ``s(Time):ENTenth[yes-no]`` and ``s(Time):NLTenth[yes-no]`` the differences due to the
condition. The order matters when there are only ``by``-factor smooths: ``s(x, by=g) + s(x, by=h)``
gives a curve per level of *g* and the differences between the levels of *h*, ``s(x, by=h) + s(x,
by=g)`` the reverse. The two cover the same curves but penalize their wiggliness differently, so their
fits differ, as they do in ``mgcv``.

The summary, ``smooth_names``, the coefficient names (``s(time):vowel[i-a].1``, ...) and the plots
label these terms as differences, and the summary adds a line that says which level is the
reference. ``predict()``, marginal means and the effect plots give each level its own curve: for the
reference level the complete smooth alone, for another level the complete smooth plus its
difference smooth.

This is ``mgcv``'s model with the factors of the difference smooths *ordered*, which is how the
tutorials write it: ``vowel + s(time, bs = "cr") + s(time, by = vowel.ord, bs = "cr")``, where
``vowel.ord`` is an ordered copy of ``vowel`` with the reference level first (``mgcv`` builds no ``by``
smooth for the first level of an ordered factor); with treatment contrasts, the coefficients of
``vowel`` are the same. **Export to R…** writes the ordered copies for you. Like every smooth, each
difference smooth is centred over the data, so the heights of the levels come from the term
``vowel``: without it, the levels are given the same mean height and their curves differ only in
shape, which is rarely what is meant, and the fit carries a note that says so. The same rule applies
to ``te()`` and ``ti()`` terms: ``te(time, duration) + te(time, duration, by=vowel)``.

Formulas whose smooths overlap in any other way are refused before the fit, with a message that
names the terms, because their unpenalized parts (the straight line of a ``bs=cr`` smooth) are
linearly dependent and the model cannot be estimated: ``x + s(x)`` (*x* is already part of
``s(x)``: remove the linear term), ``x + s(x, by=group)``, and any other combination that a test of
the rank of the unpenalized part of the design finds. (Such fits used to return meaningless numbers
without a warning.)

.. _numeric-by:

Numeric by-variables
--------------------

With a numeric ``by`` variable *z*, ``s(x, by=z)`` is the term *z*·*f*\ (*x*) (``mgcv``'s
*varying-coefficient* term): the effect of *z* changes smoothly with *x*. Unless *z* is constant, the
smooth is not centred (it has *k* coefficients), since *z*·*f*\ (*x*) is not confounded with the
intercept; its unpenalized part is *z* and *z*·*x*. With *z* coded 0/1 (1 in one group, 0 in the
other), this is the *binary difference smooth* of the tutorials (Wieling 2018; Sóskuthy 2021):

.. code:: text

   Pos ~ s(Time) + s(Time, by=IsTenth)

``s(Time)`` is the curve of the group with ``IsTenth = 0``, and ``s(Time):IsTenth`` the difference
between the two groups, in height and in shape together; its test asks whether the two curves differ
at all. It is the model ``Tenth + s(Time) + s(Time, by=Tenth)`` with the difference in height inside
the smooth: the same fit, and an EDF larger by about one (Wieling 2018). Several binary smooths can be
combined, with complete curves by a factor: ``Lang + s(Time, by=Lang) + s(Time, by=IsENTenth) +
s(Time, by=IsNLTenth)``.

Because the smooth is not centred, it already contains *z* times a constant: *z* cannot be a
parametric term too (``IsTenth + s(Time, by=IsTenth)`` is refused), nor the ``by`` variable of a
second smooth (``s(Time, by=IsTenth) + s(Trial, by=IsTenth)`` is refused). ``predict()`` needs *z* in
the new data; marginal means and the effect plots hold *z* at its mean, as they hold every numeric
covariate (to see the curves of the two groups of a 0/1 variable, use ``predict()`` with *z* = 0 and
1). The term is labelled ``s(x):z`` (coefficients ``s(x):z.1``, ...), as in ``mgcv``. A numeric ``by``
is not available for ``te()`` and ``ti()`` terms.

.. _stat-basis-types:

Basis types
-----------

Phonometrica supports two basis types, selected with the ``bs`` argument:

**Cubic regression splines** (``bs=cr``, the default). A ``bs=cr`` smooth models a nonlinear
relationship between a numeric covariate and the response. The basis consists of natural
cubic spline functions evaluated at *k* knots placed at quantiles of the distinct values of the covariate
(ties are removed first, as in ``mgcv``'s ``place.knots``: with normalised time measured at 11 points, the
knots fall on those 11 values whatever the number of rows). The
penalty is the integrated squared second derivative of the curve, which measures
*wiggliness*: higher smoothing parameters produce smoother curves, and in the limit the
smooth reduces to a straight line. The penalty has rank *k* − 2, because the penalty null
space — the set of functions with zero second derivative — is the family of straight lines
(intercept + slope), which are left unpenalized. An identifiability constraint (sum-to-zero
across the data) is absorbed into the basis, reducing the effective dimension from *k* to
*k* − 1. This ensures the smooth is identifiable in the presence of a model intercept.
Beyond the outermost knots (i.e. outside the range of the data), predictions continue the
curve as a straight line, as for any natural spline.

For example:

.. code:: text

   F1 ~ vowel + s(duration)
   F1 ~ vowel + s(duration, k=20)

**Random effects** (``bs=re``). A ``bs=re`` smooth models group-level deviations for a
categorical factor. The basis is an indicator matrix (one column per level), and the
penalty is the identity matrix, which shrinks all group adjustments toward zero. This is
mathematically equivalent to a random effect with variance σ²_u = σ²_ε / λ, where λ is
the smoothing parameter, estimated by default by GCV (Generalized Cross-Validation, an
efficient approximation to leave-one-out cross-validation that selects the degree of
smoothing by minimizing prediction error). For Poisson and binomial models, whose scale is
known, the closely related UBRE criterion (Mallows' C\ :sub:`p`) is used instead, as in
``mgcv``; with REML, λ is estimated by restricted maximum likelihood, as a variance
component would be in a mixed model. The key difference from ``bs=cr`` is that
``bs=re`` does not model a smooth curve — it models a set of discrete group-level
adjustments.

.. _stat-random-intercepts-and-slopes:

Random intercepts and slopes
----------------------------

The ``bs=re`` basis supports two kinds of random effects:

**Random intercepts**: ``s(speaker, bs=re)`` gives each speaker a constant adjustment to the
response. This is the GAM equivalent of ``(1|speaker)`` in a mixed model.

**Random slopes**: ``s(speaker, by=duration, bs=re)`` gives each speaker a different slope
for the numeric variable *duration*. This is the GAM equivalent of ``(0 + duration | speaker)``
in a mixed model. Note that the ``by`` argument has a different meaning here than for
``bs=cr``: for ``bs=cr``, ``by=factor`` fits a separate smooth per factor level; for
``bs=re``, ``by=numeric`` scales the group indicators by the covariate value.

To model both random intercepts and random slopes for the same grouping variable, include
two separate ``bs=re`` terms. This gives **uncorrelated** random effects (each with its own
smoothing parameter):

.. code:: text

   F1 ~ vowel + s(duration) + s(speaker, bs=re) + s(speaker, by=duration, bs=re)

The intercept and the slope are two terms because each smooth has its own smoothing parameter, and therefore its own
variance. Choosing *Remove from formula* on *duration* removes the slope and keeps the random intercept.

You can also cross grouping factors:

.. code:: text

   F1 ~ vowel + s(duration) + s(speaker, bs=re) + s(item, bs=re)

.. _re-or-bar:

``s(speaker, bs=re)`` **or** ``(1|speaker)``\ **?** Both are random intercepts. Use ``bs=re`` when the model has smooth terms
such as ``s(duration)``, and ``(1|speaker)`` when it has none: a formula cannot combine ``s()`` and ``(1|group)``.

Do not compare the AIC of the two forms, even on the same data. The log-likelihood of a GAM is *conditional* on the random
effects, as in ``mgcv``, and that of a mixed model is *marginal* (the random effects are integrated out). The comparison gives
a warning and no verdict. In Bayesian binomial models, the two forms also have different default priors (see
:ref:`Default priors of binomial GAMs <binomial-gam-priors>`).

.. note::

   With two ``bs=re`` terms, the intercepts and slopes of the speakers are assumed to be uncorrelated, as in
   ``(1 | speaker) + (0 + x | speaker)``. If you need the correlation, use ``(1 + x | speaker)`` in a model without smooth
   terms.

.. note::

   The default, *k* = 10, suits most curves. If the EDF in the summary is close to *k* − 1, increase *k* to 15 or 20. A value
   that is too high only costs time, since the penalty prevents overfitting; a value that is too low can hide a real pattern.


.. _random-smooths:

Random smooths
--------------

A random intercept lets the curve of each speaker lie above or below the population curve, and a
random slope lets it tilt, but in dynamic data (formant and f0 trajectories, articulatory movements)
speakers also differ in the *shape* of their curves. A *random smooth* gives each level of a grouping
factor a curve of its own, shrunk towards zero as a random effect is:

.. code:: text

   F2 ~ vowel + s(time) + s(time, by=vowel) + s(time, speaker, bs=fs)

A random smooth is ``mgcv``'s *factor-smooth interaction* (Wood 2017; Wieling 2018; Sóskuthy 2021): one
curve of *time* per speaker, each with *k* coefficients and no centring constraint, and variance
components shared by the speakers, each with its own smoothing parameter. Phonometrica has two versions
of it, which differ in what the variance components describe:

- ``s(time, speaker, bs=fs)`` (or ``m=1``), the random smooth of the GAM tutorials (Wieling 2018;
  Sóskuthy 2021), ``mgcv``'s ``s(time, speaker, bs = "fs", m = 1)``: the curves are thin plate regression
  splines (Wood 2003) whose penalty is on the first derivative. It has two variance components: the
  wiggliness of the curves, which includes their slopes, and a **random intercept**, the constant that
  the penalty leaves free.
- ``s(time, speaker, bs=fs, xt=cr)``, the cubic version, ``mgcv``'s ``s(time, speaker, bs = "fs", xt = "cr")``:
  the curves are cubic regression splines (the basis of ``s(time)``) whose penalty is on the second
  derivative. It has three variance components: the wiggliness, and a ridge on each of two straight
  lines, which the penalty leaves free. These two lines are fixed by the basis, and neither of them is
  a constant (see *Labels and smoothing parameters* below; with a time from 0 to 1, about
  :math:`-1.9 + 2.6\,t` and :math:`0.05 - 1.8\,t`): each speaker's straight line is a combination of the
  two, with independent variances.

**A bare** ``bs=fs`` **is not mgcv's default.** In ``mgcv``, a bare ``s(time, speaker, bs = "fs")`` is the
thin plate version with a penalty on the second derivative (``m = 2``), with two ridges on straight lines
like the cubic version. The orientation of these two ridges is not determined by the data: ``mgcv`` takes
it from an eigen-decomposition with a double zero eigenvalue, whose eigenvectors are decided by rounding
errors. The fit then changes with the order of the rows: in one simulated data set (16 speakers, 1,056
observations), ``y ~ grp + s(t) + s(t, speaker, bs="fs", k=5)`` had a REML criterion between 940.28 and
945.43 over twelve orders of the same rows, a standard error of ``grp`` between 0.43 and 0.62 and a
*p*-value between 0.38 and 0.57; changing the values of *t* in their last bit (0.3 read from a file against
0.30000000000000004 from ``seq()``) also changed it, while ``m = 1`` and ``xt = "cr"`` gave the same fit
in every case. Phonometrica does not offer that term: its bare ``s(time, speaker, bs=fs)`` is the
tutorials' ``m=1`` version. This differs from ordinary smooths, where a bare ``s(x)`` is a cubic
regression spline in Phonometrica and a thin plate spline in ``mgcv`` (see :ref:`GAMs and mgcv <stat-gams-and-mgcv>`):
**Export to R…** spells out the basis in both cases.

**Which one to use.** When the model has a term that varies *between* speakers (a group of speakers, a
dialect, a condition whose speakers are not the same), use the thin plate version, the default. Such a term is estimated from the
speakers' mean levels, and its standard error depends on how the model describes the variance of these
means: the thin plate version has a random intercept for it, the cubic version has not, and assumes
instead that each speaker's straight line has two independent components along the two fixed lines,
which real speakers have no reason to follow. In simulations with no effect of the group (half of the
speakers in each group, three trajectories of 11 points per speaker, random intercepts and random
wiggles, 600 data sets per design), the model ``y ~ grp + s(t) + s(t, speaker, bs=fs, k=5)``
rejected the null hypothesis for ``grp`` in 5.3 % of data sets at the 5 % level with 12 speakers and
4.3 % with 30 (1.5 % and 1.2 % at the 1 % level), with a standard error of 0.95 and 0.99 of
the true one, exactly as ``y ~ grp + s(t) + s(speaker, bs=re)``; with the cubic version, 18 % and 16 %,
with a standard error of 0.68 and 0.71 of the true one. Satterthwaite's degrees of freedom cannot
correct the cubic version, since the standard error itself is too small. If you use the cubic version
in such a model, add ``s(speaker, bs=re)`` next to it (which gives the term a standard error of the right
size), or check the term in a model where ``s(speaker, bs=re)`` is the only speaker term; a fit with a
cubic random smooth and a between-speaker term but no ``s(speaker, bs=re)`` carries a note that says so.
The two versions give similar tests of the smooth terms: in the 30-speaker design, a difference smooth
between the two groups (``s(t, by=grp)``, no true difference) was significant in 3.0 % of data sets with
``m=1``, 1.2 % with the cubic version, and 53 % with random intercepts only (Sóskuthy 2021 found such
rates with random intercepts only, see below). ``mgcv``'s own default random smooth (thin plate,
``m = 2``) has the same weakness as the cubic version on the same data sets: 12 % and 15 % rejections,
standard errors 0.82 and 0.74 of the true ones.

The term has no unpenalized part, so it can be combined with ``s(time)``, ``time``, ``speaker`` or a
``te()`` of *time*: the rank test of aliased designs accepts these. Its test in the summary is the
random-effect test of Wood (2013b), ``mgcv``'s ``reTest``, as for ``s(speaker, bs=re)``.

Random smooths matter for inference. Sóskuthy (2021) showed in simulations of dynamic speech data
that models with random intercepts and slopes only, without random smooths, have type I error rates
between 26 % and 92 % for the smooth terms that compare groups of trajectories: a difference smooth
then reports a difference between conditions that is in fact a difference between speakers.

**Spelling.** ``s(time, speaker, bs=fs)``, ``bs="fs"``, ``m=1`` or ``xt=tp`` give the thin plate version,
``xt=cr`` the cubic one, with the numeric variable and the factor in either order. ``k=`` sets the
dimension of each curve; the default is ``mgcv``'s, 9 for the thin plate version and 10 for the cubic
one (the tutorials often use fewer). The thin plate version needs at least *k* distinct values of
*time*. ``by=`` a factor gives one random smooth per level of the factor, each with its own smoothing
parameters; a numeric ``by`` is refused. With ``xt=cr``, ``m=`` has no effect (as in ``mgcv``: the cubic
basis has a fixed penalty order), and the fit says so. ``m=2`` on the thin plate basis (``mgcv``'s
default) is refused, for the reason given above. **Export to R…** always writes the version out:
``s(time, speaker, bs = "fs", m = 1, k = 9)`` or ``s(time, speaker, bs = "fs", xt = "cr", k = 10)``.

The thin plate basis is built on the distinct values of *time* (its *knots*). When there are more than
2,000 of them, both programs build it on 2,000 values: ``mgcv`` draws them at random, Phonometrica takes
them at regular ranks among the distinct values (the smallest and the largest included), so that the fit
does not change from one run to the next. **Export to R…** passes Phonometrica's values to ``gam()`` as
knots, so that ``mgcv`` builds the same basis. The fit of the thin plate version does not change when
the time axis is reversed, shifted or rescaled, nor with the order of the rows (nor does ``mgcv``'s); that
of the cubic version does not change with the order of the rows either.

**Random reference and difference smooths.** As for other smooths (see :ref:`Difference smooths <difference-smooths>`), a
random smooth without ``by`` followed by the same random smooth with a factor ``by`` makes the second a
set of difference smooths, which leaves out the reference level of its factor:

.. code:: text

   F2 ~ vowel + s(time) + s(time, by=vowel) + s(time, speaker, bs=fs) + s(time, speaker, by=vowel, bs=fs)

gives each speaker a curve for the reference vowel (``s(time, speaker, bs=fs)``) and, for each other
vowel, a curve of the difference (``s(time, speaker, bs=fs):vowel[i-a]``), Sóskuthy's (2021) random
reference/difference smooths. This is ``mgcv``'s model with ``vowel`` ordered. A random difference
smooth is not centred, so it does not need the main effect of its factor.

Two random smooths of different grouping factors, such as speakers and words, are written side by
side: ``s(time, speaker, bs=fs) + s(time, word, bs=fs)``. ``s(speaker, bs=re)`` next to
``s(time, speaker, bs=fs)`` duplicates the random intercept that the random smooth contains: the
model is fitted as written, as ``mgcv`` does, with a note saying so. Next to the cubic version it is not a
duplicate (the cubic curves have no random intercept of their own), and the fit carries a note that
explains what it adds.

**Labels and smoothing parameters.** The term is labelled ``s(time, speaker, bs=fs)`` (thin plate) or
``s(time, speaker, bs=fs, xt=cr)`` (cubic) in the summary and ``smooth_names`` (with ``:vowel[i-a]`` for a difference,
``:vowel[i]`` for the level of an ordinary ``by``), its coefficients ``s(time,speaker).1``, ...
(``mgcv``'s names), the *k* coefficients of each speaker in turn. ``smooth_log_lambda`` has two entries for
the thin plate version (the wiggliness, then the random intercept) and three for the cubic one (the
wiggliness, then the two straight-line ridges); Bayesian fits report as many standard deviations,
``sd(s(time|speaker))[1]``, ``[2]`` (and ``[3]``), in the same order. The two straight-line directions of
the cubic version are those of ``mgcv`` (for the record: the least-squares line through the first basis
function, that of the lowest knot, over the data, and the line orthogonal to it), so that at the same
smoothing parameters the two programs give the same fit to rounding. ``mgcv`` may list the two ridges in
the other order (its order depends on the rounding of two zero eigenvalues); the fit does not depend on
it.

**Prediction, marginal means, residuals.** ``predict()`` includes the curve of the row's speaker by
default, as ``mgcv``'s ``predict.gam`` does; ``re_smooths = "none"`` leaves the random smooths out (the
population curve), and ``re_smooths = "speaker"`` keeps those of that grouping factor only. A speaker
not seen in the fit gets the population curve (``mgcv`` returns ``NA`` for it), and so does a speaker
not seen in the fit of ``s(speaker, bs=re)`` (a random effect of zero): the interval of such a row is
that of the population curve, which does not include the between-speaker variance, not an interval
for a new speaker. Marginal means,
contrasts and trends leave the random smooths out: they describe a typical speaker. The effect plots
show the population curves; choosing the grouping factor under **Random** shows the curves of the
chosen speakers (the population curve plus each speaker's random curve). The scaled residuals redraw
the random smooths in each simulation, each variance component from its own smoothing parameter. When
all the smoothing parameters of a random smooth are on the upper bound of the search, its variance is
estimated as zero, and the fit carries the note of random-effect smooths (see :ref:`stat-smoothing-parameters`). Saved analyses
keep everything that prediction needs.

Random smooths are available for every family, with GCV/UBRE or REML, with AR(1) residuals, and in
Bayesian GAMs. They add many coefficients (*k* per speaker) and two or three smoothing parameters per
term. The smoothing parameters are selected by Newton's method on the derivatives of the criterion, as in
``mgcv``, within a search that explores the whole range of each smoothing parameter, and the computations
use the structure of the random smooths (each row involves the coefficients of one speaker only), so that
the models of the tutorials remain practical: on one processor, a Gaussian model with 12,600 observations
and 440 coefficients takes about 1 second (``mgcv``'s ``gam()``: 95 seconds), with 860 coefficients and 8
smoothing parameters about 3 seconds (``gam()``: 8 minutes), and with 31,000 observations, 1,240
coefficients and 16 smoothing parameters, the size of Wieling's (2018) final model, about a minute and a
half and 0.8 GB of memory (``gam()``: more than half an hour; ``bam()``: 1 minute), and with the thin
plate version, which has one smoothing parameter fewer per term, about a minute (on other data of that
size: 58 seconds with ``m=1`` against 114 seconds with the cubic version); a binomial
model with 6,000 observations and 220 coefficients takes about 15 seconds (``gam()``: 10 seconds). Bayesian
GAMs take longer.

.. _tensor-smooths:

Tensor product smooths
----------------------

A ``te()`` term models a smooth function of several numeric variables at once, such as an
interaction between time and duration in a formant trajectory, or between F1 and F2. It is
the tensor product of one cubic regression spline per variable (its *margins*), as
``mgcv``'s ``te(..., bs = "cr")``:

.. code:: text

   F2 ~ vowel + te(time, duration)
   F2 ~ vowel + te(time, duration, k=c(8, 5))
   F2 ~ vowel + te(time, duration, by=vowel)

Each margin has its own basis dimension: ``k=6`` sets it for every margin and ``k=c(8, 5)``
one per margin (default: 5 per margin, as in ``mgcv``). The term then has
*k*\ :sub:`1` × *k*\ :sub:`2` − 1 coefficients, so dimensions grow quickly: keep *k* small,
especially with three or more variables. ``by=`` works as for ``s()``.

The term has one smoothing parameter per margin, each penalizing wiggliness along its own
variable. This makes ``te()`` insensitive to the units of the variables: time in seconds
and duration in milliseconds need no rescaling. In the limit of heavy smoothing, the surface
reduces to products of straight lines in each variable (the penalty null space has
dimension 2 per margin, so 4 for two variables). Smoothing parameters are reported margin by
margin (``smooth_log_lambda`` then has more entries than there are smooths).

A ``te()`` term includes the main effects of its variables, so a formula cannot also contain
``s(x)`` (or another ``te()``) for one of them: the two terms would overlap, and Phonometrica
reports an error. (``mgcv`` instead removes the overlap automatically.)

You can also build these terms from the variable list: right-click a numeric variable, open
**Add as smooth**, and choose **Tensor product te(…) with**, **Main effects and interaction
s() + ti() with**, or **Interaction only ti(…) with**, then the second variable. Each has a
**with by variable** submenu for one term per level of a factor; with main effects, every term
gets the same by-variable, as in ``vowel + s(time, by=vowel) + s(duration, by=vowel) +
ti(time, duration, by=vowel)`` (the factor itself is added too if missing, as for ``s()``). Terms the new one would overlap with (for example ``s(time)``
when adding ``te(time, duration)``) are removed from the formula.

**Interactions only** (``ti()``). To ask whether two variables *interact* — whether the effect
of time differs with duration, rather than whether either matters — use ``ti()``, as in
``mgcv``. A ``ti()`` term is a tensor product whose margins are each centred before the product,
so it excludes the main effects (and, with three or more variables, the lower-order
interactions). Combine it with ``s()`` terms for the main effects:

.. code:: text

   F2 ~ vowel + s(time) + s(duration) + ti(time, duration)
   y ~ s(x1) + s(x2) + s(x3) + ti(x1, x2) + ti(x1, x3) + ti(x2, x3) + ti(x1, x2, x3)

The summary then tests the interaction on its own row. ``ti()`` takes the same arguments as
``te()`` (default *k* = 5 per margin); with *k*\ :sub:`i` per margin it has
Π (*k*\ :sub:`i` − 1) coefficients. A ``ti()`` may share variables with ``s()`` terms and with
other ``ti()`` terms, but not be contained in a ``te()`` of the same variables.

.. _stat-smoothing-parameters:

Smoothing parameters
--------------------

Each smooth has its own smoothing parameter λ (one per margin for ``te()``), which sets how
wiggly its curve can be. By default, λ is selected by **REML** (restricted maximum likelihood;
for the families other than the Gaussian, its Laplace approximation), as with ``mgcv``'s
``method = "REML"``. Choose **GCV / UBRE** in the **Method** option of the fitting options, or
pass ``{"fit_method": "GCV"}`` to ``fit()``, to select it by generalized cross-validation
(Gaussian models) or by UBRE, Mallows' :math:`C_p` (Poisson and binomial models), as with
``mgcv``'s ``method = "GCV.Cp"``; ``"UBRE"`` is accepted as another name for ``"GCV"``. Negative
binomial, beta and Student *t* GAMs have no GCV or UBRE: they use REML (or ML), which also estimates
their extra parameter (θ, φ, or σ and ν) together with the smoothing parameters, as ``mgcv`` does,
and GCV asked for them is ignored, with a note. Bayesian GAMs do not select λ: they give each smooth
a prior on how wiggly it is and average over the result (see :ref:`Smooth terms in Bayesian models <bayesian-smooths>`).

**ML** (``{"fit_method": "ML"}``, or **ML** in the **Method** option) selects λ by maximum
likelihood, as ``mgcv``'s ``method = "ML"``: the marginal likelihood of the data with the penalized
part of the smooths integrated out (its Laplace approximation for the families other than the
Gaussian), and the unpenalized coefficients (the parametric terms and the straight line of each
``s(x)``) estimated as ordinary parameters (Wood 2011). Unlike REML, its value can be compared
between models whose parametric terms differ, which is what :ref:`Model comparison <stat-model-comparison>` does with it (as
``itsadug``'s ``compareML``); it is available for every family, with AR(1) residuals and with every
kind of smooth. For estimates, tests and intervals, prefer REML: ML tends to oversmooth a little,
its scale is not corrected for the coefficients it estimates, and Satterthwaite's degrees of
freedom (:ref:`Tests of the parametric terms of a GAM <gam-parametric-tests>`) are computed for REML fits only. The summary's
**Estimation** line names the criterion, and ``smoothing_score`` is then the ML score (``mgcv``'s
``gcv.ubre``: the negative log marginal likelihood, lower is better).

**Why REML is the default.** GCV and UBRE aim at prediction error, and their criterion is often
very flat on the side of small smoothing parameters: in a fraction of data sets they undersmooth,
sometimes severely, and the tests and bands, which take λ as known, are then too optimistic
(Reiss & Ogden 2009; Wood 2011). In Phonometrica's own simulations (2,000 data sets per design,
the same results with ``mgcv``), the test of a smooth with no effect rejected it at the 5 % level
in 6.2 % of data sets by GCV and 5.6 % by REML (Gaussian, n = 300), 7.5 % and 5.6 % (two smooths
per condition, n = 120), 6.9 % and 5.9 % (Poisson, UBRE against REML), 5.7 % and 5.1 % (binomial);
the 95 % bands of the estimated curve covered the true curve 93.6 to 94.8 % of the time by GCV/UBRE
and 95.5 to 96.4 % by REML. REML is also unit-free, and it is what the profile of an AR(1)
coefficient, the Satterthwaite degrees of freedom of models with random terms (see :ref:`Tests of the
parametric terms of a GAM <gam-parametric-tests>`) and the Bayesian GAMs rest on. Saved
analyses keep the criterion they were fitted with, and **Refit** keeps it too. ``mgcv``'s own
default is still ``method = "GCV.Cp"``: to compare a fit with ``mgcv``, write ``method = "REML"``
in ``gam()`` (Export to R does).

For each smooth, the summary reports its effective degrees of freedom (EDF) and the
significance test of ``mgcv``'s ``summary.gam``: Wood's (2013a) test for splines and Wood's
(2013b) test for random-effect smooths and random smooths (``bs=re``, ``bs=fs``), with an *F* statistic for Gaussian models and χ² for
the other families. For a random-effect smooth the reference degrees of freedom (``Ref.df``, the divisor of
*F*) are the number of non-zero eigenvalues of the covariance of its coefficients, counting those above
:math:`10^{-9}` of the largest: with an intercept in the model, the effects of 12 speakers sum to zero and
count 11. (``mgcv``'s threshold, about :math:`3 \times 10^{-13}`, lies within the rounding error of the
eigenvalue that is zero, so it reports 11 or 12 depending on the computation; the *p*-value does not
depend on this count.) The *p*-values come from a numerical integration that is accurate to about
:math:`10^{-11}`; values below :math:`10^{-10}` are reported as 0, as ``mgcv`` reports values below the
accuracy of its own routine (about :math:`2 \times 10^{-5}`). The summaries show "< 0.001" in either case.

The smoothing parameters are searched for between :math:`10^{-5}` and :math:`10^{12}` (on
``mgcv``'s scale). A smoothing parameter on the upper bound is a legitimate estimate: the smooth is
then a straight line (its unpenalized part), or for a random-effect smooth ``s(g, bs=re)`` its
variance is estimated as zero, which the fit reports in a note, "Boundary (singular) fit: the
standard deviation of the random-effect smooth s(g, bs=re) is estimated as zero", as for a mixed
model (the fit remains well identified: the model without the term fits the data as well); a random
smooth ``s(x, g, bs=fs)`` gets the same note when its smoothing parameters are all on the upper
bound. On the
lower bound the smooth is in effect unpenalized; this is common for a response with very little
noise (synthetic or resynthesized curves), whose criterion keeps improving in its last digits below
the bound while the fit no longer changes, and is then reported as an ordinary fit. Only if the fit
would still change beyond the bound (the criterion lower and the fitted values moving by more than
:math:`10^{-5}` of their spread a quarter of a decade further) was the search cut short: the fit then
carries a warning and is marked as not well identified. A Bayesian GAM gets the same check at the
posterior mode of its hyperparameters, on their posterior density (beyond the bound, the smoothing
parameter would be held at its value on the bound and the posterior of the smooth's standard deviation
would be its prior); it gets no note about a variance estimated as zero.

The Student-*t* family has a scale σ of its own, so its smoothing parameters change with the unit of
the response (multiplying the response by *c* divides them by :math:`c^2`). Phonometrica fits a
Student-*t* GAM on the response divided by a robust scale of the response (1.4826 times the median
absolute deviation of the residuals of the parametric part) and carries the result back, so that the
fit is the same model in every unit: the same EDF and ν, σ and the coefficients proportional to the
unit, the log-likelihood shifted by :math:`-n \log c`, and the smoothing parameters reported on
``mgcv``'s scale for the response as given. A Bayesian Student-*t* GAM is fitted on the rescaled
response too, with its priors carried to that scale: the priors are stated in the units of the
response, the default ones as well as those set by the user, and their scales (and the mean of the
prior of a coefficient) are divided by the same constant. The posterior is then the same in every
unit: ν unchanged; the coefficients, σ, the standard deviations of the smooths, the fitted values and
the predictions proportional to the unit; WAIC and LOO-IC shifted by :math:`2n \log c`.

Smooths work with the rest of the engine: Bayesian priors, posterior predictive checks,
WAIC/LOO comparison, estimated marginal means, their contrasts and slopes (the smooths evaluated at the means of
their covariates, see :ref:`Estimated marginal means <stat-estimated-marginal-means>`) and prediction at new x-values. They cannot yet
be combined with ``(1|group)`` random effects in the same formula (see :ref:`Random intercepts and slopes <re-or-bar>`).

The responses that have no finite maximum-likelihood estimate are handled as in models without
smooths (see :ref:`Separation <separation>`): a binomial response with a single outcome, or counts that are all 0,
are refused, and so is a Gaussian or Student-*t* GAM whose response is constant; a binomial
response that the predictors separate (fitted probabilities numerically 0 or 1, equal to the
response), or counts that are all 0 in a part of the data that some terms describe on their own,
are fitted with the warning "the data are separated", which names the terms that cannot be
estimated, and the model is marked as not well identified. Binomial GAMs on near-saturated data
(small n, with *k* × the number of smooths approaching n) can be separated in this way: reduce *k*
or the number of smooth terms.

.. _gam-parametric-tests:

Tests of the parametric terms of a GAM
--------------------------------------

The parametric coefficients of a Gaussian GAM (a condition, a vowel, a covariate entered linearly)
are tested with a *t* statistic, their estimate divided by their standard error, and the same
reference distribution gives the intervals of ``predict()``, the marginal means, their contrasts and
trends. Without a random term, as in ``mgcv``'s ``summary.gam``, the reference is Student's *t* on
:math:`n -` EDF degrees of freedom. The other families use the standard normal.

**With a random term** (``s(speaker, bs=re)``, ``s(speaker, by=x, bs=re)``,
``s(time, speaker, bs=fs)``) this is not enough. A term that varies *between* speakers (a condition
whose speakers are not the same, the gender or the dialect of the speakers) is estimated from the
speaker means, so the information about it rests on the number of speakers, not on the number of
observations: with 6 speakers and a balanced design, the exact test of such a term is *t* on 4
degrees of freedom (critical value 2.78), where :math:`n -` EDF gives about 290 (critical value
1.97). In simulations with 6 speakers of 50 tokens and no effect of the condition, the *t* test on
:math:`n -` EDF rejected it in 11.4 % of data sets at the 5 % level and 6.2 % at the 1 % level, and
the band of the population curve covered 89.5 % of the time; with 16 speakers of 20 tokens, 6.4 %
and 2.4 %, and 93 %. ``mgcv`` gives the same rates.

A Gaussian GAM fitted by **REML** (the default) with a random term is therefore tested as a
Gaussian mixed model is, with **Satterthwaite's degrees of freedom** (see :ref:`Tests of the fixed
effects <stat-tests-of-the-fixed-effects>`): a GAM is a mixed model whose variance parameters are the smoothing parameters and the
residual variance (the penalized part of each smooth is a random effect of variance
:math:`\sigma^2/\lambda`), and REML is its restricted likelihood. For a linear function
:math:`\mathbf{l}^{\top}\boldsymbol{\beta}` (a coefficient, a prediction, a marginal mean, a
contrast), with :math:`\mathbf{V} = \sigma^2(\mathbf{X}^{\top}\mathbf{X} + \sum_k \lambda_k
\mathbf{S}_k)^{-1}` the covariance of the coefficients,

.. math::

   \mathrm{df} = \frac{2\,(\mathbf{l}^{\top}\mathbf{V}\mathbf{l})^2}{\mathbf{g}^{\top}\mathbf{A}\,\mathbf{g}},
   \qquad g_k = -\frac{\lambda_k}{\sigma^2}\,(\mathbf{V}\mathbf{l})^{\top}\mathbf{S}_k(\mathbf{V}\mathbf{l}),
   \qquad g_{\sigma} = \mathbf{l}^{\top}\mathbf{V}\mathbf{l},

the derivatives of :math:`\mathbf{l}^{\top}\mathbf{V}\mathbf{l}` in :math:`\log\lambda_k` and
:math:`\log\sigma^2`, with :math:`\mathbf{A}` the inverse of the Hessian of the REML criterion in
these parameters, which Phonometrica computes exactly from the derivatives its search for the
smoothing parameters uses. A smoothing parameter on a bound of the search (a variance estimated as
zero, or a smooth left unpenalized) is left out, as lmerTest leaves out a variance of zero. For
``y ~ cond + x + s(speaker, bs=re)`` and ``s(speaker, by=x, bs=re)``, models that lme4 also fits
(``(1 | speaker)``, ``(0 + x | speaker)``), the degrees of freedom are lmerTest's (to the precision of
lmerTest's numerical derivatives, about :math:`10^{-6}`) and those of Phonometrica's own mixed
model; with 6 balanced speakers, 4.00 for the condition. Terms that vary within speakers keep about
:math:`n -` EDF. With a smooth of time or a random smooth, the degrees of freedom lie between the
between-speaker and the residual values, and do not depend on the unit of the response or on the
order of the rows. In the simulations above (1,200 data sets each), the rejection rates become
5.8 % (6 speakers) and 5.2 % (16 speakers) at the 5 % level, 1.1 % and 0.8 % at the 1 % level, and
the band of the population curve covers 94.2 % and 95.5 % of the time. The tests of the smooth
terms themselves (Wood's tests) are unchanged. With the thin plate random smooth
``s(time, speaker, bs=fs)`` instead of ``s(speaker, bs=re)``, a between-speaker term is tested as
well (in simulations, 5.3 % and 4.3 % at the 5 % level with 12 and 30 speakers); with the cubic
random smooth ``s(time, speaker, bs=fs, xt=cr)`` alone it needs more care, for a reason that degrees of freedom
cannot fix (see :ref:`Random smooths <random-smooths>`). The degrees of freedom of each coefficient are
in ``coef_df``, and the summary names the reference distribution.

These degrees of freedom are not ``mgcv``'s: its ``summary.gam`` and ``predict.gam`` use
:math:`n -` EDF for these models too, so its *p*-values of between-speaker terms are smaller.

**Where they are not available**: GAMs fitted by GCV, and the families other than the Gaussian
(the mixed models of those families have no such correction either: they use the standard normal).
A GAM with a random term whose grouping factor has fewer than 30 levels then carries a note saying
that the tests and intervals of terms that vary between the levels of that factor are liberal, and
what to do: for a Gaussian model, fit it by REML; otherwise, interpret these tests with care. The
model stays well identified. AR(1) fits are covered: with ρ given, the model is Gaussian on the
transformed data; with ρ estimated (``"auto"``), the degrees of freedom treat ρ as known.

.. _ar1-residuals:

Autocorrelated residuals: AR(1)
-------------------------------

Measurements taken along a trajectory — formants or f0 every few milliseconds in a vowel —
are not independent: a residual above the curve at one point is usually followed by another
above the curve at the next. A GAM that ignores this treats each point as new information,
so its standard errors are too small and its smooth-term *p*-values far too optimistic
(Wieling 2018; Sóskuthy 2021). The usual remedy, as in ``mgcv``'s ``bam()``, is to let the
residuals within each trajectory follow a first-order autoregressive process, AR(1):

.. math::

   e_t = \rho \, e_{t-1} + \varepsilon_t, \qquad \varepsilon_t \sim N(0, \sigma^2 (1 - \rho^2)),

where ρ is the correlation between consecutive residuals in the same series. Each
trajectory is a **series**; the process restarts at the first row of every series.

The fit is ``mgcv``'s: within each series, the first row is kept and every later row of the
response and of the design matrix becomes :math:`(z_t - \rho z_{t-1}) / \sqrt{1 - \rho^2}`.
The penalized regression (GCV or REML) then runs on these transformed data, whose residuals
are independent. The log-likelihood, and the REML score, include the log-determinant of the
transform, :math:`(n - \text{number of series}) \cdot (-\tfrac12 \log(1 - \rho^2))`.
Fitted values, predictions, EMMs and effects plots are on the original scale. The model keeps
both the raw residuals and the **normalized residuals** (the residuals passed through the same
transform: ``mgcv``'s ``std.rsd``, as ``AR.resid()`` computes them; ``itsadug``'s ``resid_gam()``
differs by a factor :math:`\sqrt{1 - \rho^2}` and drops the first observation of each series),
which should show no autocorrelation if ρ is right.

**Setting it up.** When the formula has a smooth term, the family is Gaussian and the
estimation frequentist, an **AR(1) residuals** header appears under the formula bar, like the
**Priors** header of Bayesian fits. Beside it, a short summary shows the current setting (for
instance *rho = 0.600, series: token*). Click the header to show the settings. **Residuals**
offers *None*, *Fixed rho* (enter ρ, between −1 and 1, in **Rho**) and *Estimate rho*. Then say
where the series are:

- **Series column**: a column that identifies each trajectory (a token or match id). A new
  series starts wherever its value changes from one row to the next, in data order. If a value
  comes back after its rows have ended (rows sorted by time point rather than by token, or a
  table merged from several files), the fit warns that the rows of that series are not
  contiguous, and the summary gives the number of distinct values next to the number of series:
  sort the data, or give a time column.
  Check **Column marks series starts** if the column is instead a logical one, TRUE on the
  first row of each series (``mgcv``'s ``AR.start``).
- **Time column** (optional, with a series column): sort the rows by series, in order of
  first appearance, and by this column within each series before fitting. Without it, the
  rows are taken in data order, as ``mgcv`` does, so they must already be sorted. The time
  column orders the rows; it is not used as a distance: two rows on either side of a gap (a
  missing measurement) are treated as consecutive, with correlation ρ, as in ``mgcv``.
- With no series column (*(none)*), a concordance in long format (for instance a formant query measured
  **Every (ms)**) uses **one series per match**, which is what you want for trajectories:
  ``mgcv`` needs ``AR.start`` built by hand for this. For other data, all the rows then form
  a single series.

In a script, pass the same choices to ``fit()``:

.. code:: phon

   var m1 = fit("F1 ~ vowel + s(time, by=vowel) + s(speaker, bs=re)", conc, "gaussian",
                {"rho": 0.6, "series": "token", "time": "time", "fit_method": "REML"})
   var m2 = fit("F1 ~ vowel + s(time, by=vowel)", data, "gaussian",
                {"rho": 0.6, "ar_start": "start"})
   var m3 = fit("F1 ~ vowel + s(time, by=vowel)", conc, "gaussian", {"rho": "auto"})
   print(m3.rho)                    # ρ used (here estimated)
   var r = m3.normalized_residuals  # residuals with the AR(1) correction

``"series"`` and ``"ar_start"`` are alternatives; ``"time"`` requires ``"series"``. The model's
``rho`` field gives ρ (0 without AR(1)), ``ar_series`` the number of series and
``smoothing_score`` the criterion at the optimum (``mgcv``'s ``gcv.ubre``: the REML, ML or GCV score; it is
NaN for UBRE fits, the Poisson and binomial GAMs fitted with ``fit_method = "GCV"``).

**Choosing ρ.** ``mgcv`` takes ρ from the user. A common choice is the lag-1 autocorrelation of
the residuals of the same model fitted without AR(1): select the **Residual ACF** plot in the
Diagnostics tab and read the value at lag 1. Refit with that ρ and check the plot again — it
now shows the normalized residuals, whose autocorrelation should be close to zero. Phonometrica
can also choose ρ itself (*Estimate rho*, or ``{"rho": "auto"}``): it takes the ρ that
maximizes the restricted likelihood (REML) of the GAM, or its likelihood for a model fitted by
ML, re-selecting the smoothing parameters at each ρ, and then fits the model at that ρ with the
criterion you chose. This profile
estimate is not part of ``mgcv``; the fitted ρ appears in the summary, as the line
``AR(1) residuals: rho = …``.

**Scope.** AR(1) residuals are available for frequentist Gaussian GAMs (models with at least
one ``s()`` term). Non-Gaussian families are refused (``mgcv`` also ignores ρ for them), and
so are Bayesian fits, whose WAIC and LOO would need the conditional likelihood of each point.
Models without smooth terms are not covered either.

Validated against ``mgcv::bam(..., rho, AR.start, discrete = FALSE)`` with GCV and REML, on
formant-like trajectories (``test/statistics/frequentist/test_gam_ar.phon``): coefficients and
scale agree to about :math:`10^{-6}`, log-likelihoods to :math:`2 \times 10^{-5}`, standard
errors, EDF and smooth-term statistics to :math:`5 \times 10^{-4}`. Two differences in
``mgcv``'s reporting are known: ``bam()``'s REML score omits a constant per smooth (which
changes neither the fit nor the choice of ρ), and when there is no ``AR.start``, its
``logLik()`` counts the log-determinant over *n* rows rather than *n* − 1, which makes it
higher than Phonometrica's by :math:`-\tfrac12 \log(1 - \rho^2)`.
