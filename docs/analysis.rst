.. _analysis-view:

Statistical analysis
====================

Phonometrica provides a dedicated environment for fitting and comparing statistical models.
To open an analysis, create one from a concordance or dataset using the **Analyze** command,
or open an existing ``.phon-analysis`` file. The analysis view is divided into four areas:
a **toolbar** for the analysis as a whole, a **model builder** for entering formulas, a **left panel** with column and
model lists, and a **right panel** with tabs for results, model comparisons, post-hoc tests, diagnostics, effects and
exploratory plots.

.. admonition:: Validation and cross-checking
   :class: important

   Phonometrica's statistical engine is validated continuously against reference
   implementations in R:

   * **Regression models** of every supported family (Gaussian, binomial, Poisson, negative
     binomial, beta, Student *t*), with fixed effects, random intercepts and slopes, and
     crossed and nested grouping factors, under ML and REML, are compared with ``lm``,
     ``lme4``, ``glmmTMB`` and ``MASS``: coefficients, standard errors, variance components,
     estimated marginal means, residual diagnostics and information criteria. They are ready
     for use in published work.
   * **Generalized additive models** are compared with ``mgcv`` in the same way, for every
     family. They cover a subset of what ``mgcv`` offers (see `Smooth terms (GAM)`_) and are
     newer than the regression models, so you are encouraged to cross-check them in R before publishing.
   * **Bayesian models** are fitted with deterministic approximations in the spirit of INLA
     — Laplace approximations and numerical integration over the variance parameters (see
     `Estimation method`_) — rather than by MCMC sampling, and results come in seconds. They
     are validated against exact posteriors where these can be computed, against R-INLA, and
     against ``brms`` (Stan): for models with one or two random terms and two or three correlated
     effects per grouping factor, in every family and in GAMs, posterior means agree with
     ``brms`` to within a small fraction of a posterior standard deviation and posterior SDs to
     within a few percent, and the results can be reported as they are. Model comparison between
     non-Gaussian models with crossed random terms, Student *t* models with ν close to 2,
     separated data and a few other cases call for confirmation with ``brms`` when a conclusion
     hinges on them, and models with many correlated random effects per group are out of reach
     (see `What to expect of the approximation`_).

   For frequentist models, GAMs included, checking a result in R takes one click: **Export to
   R…** in the toolbar (see `Exporting an analysis to R`_) writes the data and a
   ready-to-run script that refits every model and prints both sets of estimates side by
   side. Optimizers and convergence criteria differ between implementations, so expect
   agreement to several digits rather than to machine precision. Please report any
   discrepancy, with a dataset and a model formula if you can.

Support for statistical modeling was introduced in version 0.9. The core estimation engines
(fixed-effects linear, binomial and Poisson regression) were implemented by the lead author.
The more specialized modules — negative binomial regression, mixed-effects models, Bayesian
inference, post-hoc tests and residual diagnostics — were developed with the assistance of
Claude Opus 4.6 (as of April 2026) to 5.5 (as of November 2026), following the statistical literature and reference
implementations in R, and are continuously validated against Phonometrica's test suite.


Toolbar
-------

The toolbar at the top of the view applies to the whole analysis:

- |save| **Save analysis**: save the analysis (``Ctrl+S``).
- **Export to R…**: write the data and an R script that refits all the models in R. See
  `Exporting an analysis to R`_ below.
- **Help** (|help|): opens this documentation page.

The commands that concern one result (copying or saving a summary or a comparison) are in the bar of the corresponding
tab, and those that concern one model are in the menu of the Models panel.


Model builder
-------------

The model builder, under the toolbar, contains the following elements:

- **Formula**: an editable text field where you enter your model formula using R-style syntax
  (e.g. ``F1 ~ vowel + context``). Press Enter or click **Fit** to fit the model.
- **Outcome**: a drop-down menu to select the type of response variable: Continuous (for
  measurements such as formant frequencies or durations), Continuous (robust) (for continuous
  measurements that may contain outliers, such as formant values with tracking errors),
  Binary (for binary outcomes such as
  present/absent), Count (for count data), Overdispersed count (for count data with extra
  variability), or Proportion (for values strictly between 0 and 1). Hover over each option
  to see the corresponding statistical family and link function.
- **Fit**: fits the model described by the current formula and outcome type. The fitted model is
  added to the model list.
- **Estimation**: a switch between **Frequentist** (maximum likelihood with Wald-based *p*-values,
  the default) and **Bayesian** (approximate Bayesian inference with weakly informative priors,
  reporting posterior means, credible intervals, and probability of direction). See
  `Bayesian estimation`_ below.
- **Fitting options** (|settings|): a gear-icon popup with additional controls — default
  estimation type, maximum number of optimizer iterations, and (for Gaussian linear mixed
  models) the choice between **ML** and **REML**. See `Frequentist estimation method (ML/REML)`_
  below.


Formula syntax
--------------

Phonometrica uses R-style formula syntax. The left-hand side is the response variable, and
the right-hand side lists the predictors separated by ``+``.

Fixed effects
~~~~~~~~~~~~~

- ``y ~ a + b``: additive effects of *a* and *b*
- ``y ~ a * b``: equivalent to ``y ~ a + b + a:b`` (main effects plus their interaction)
- ``y ~ 0 + a`` or ``y ~ a - 1``: no intercept; for a factor *a*, one mean per level (the
  cell-means model)
- ``y ~ 0 + a:b``: one mean per cell of *a* × *b*
- ``y ~ a + a:x``: a separate slope of the covariate *x* in each level of *a* (``y ~ a + x:a``
  is the same model)
- ``y ~ a + a:b``: the effect of *b* within each level of *a* (*b* nested in *a*)
- ``y ~ x + offset(z)``: the column *z* is added to the linear predictor with a coefficient
  fixed to 1

These are the models R fits for the same formulas: see `How a formula is read`_ below for the
rules, which follow R's.

.. _how-a-formula-is-read:

How a formula is read
~~~~~~~~~~~~~~~~~~~~~

**The formula algebra.** The operators are those of R (Wilkinson & Rogers, 1973; Chambers &
Hastie, 1992), on terms that are sets of variables:

- ``+`` adds a term, ``:`` forms an interaction, and ``a * b`` is ``a + b + a:b``;
  ``a * b * c`` gives all seven terms.
- ``:`` binds more tightly than ``*``: ``x * z:s`` is ``x + z:s + x:z:s``.
- ``a:b`` and ``b:a`` are the same term, ``x:x`` is ``x``, and a term written twice is
  counted once.
- ``0 +``, ``+ 0`` and ``- 1`` remove the intercept; ``1 +``, ``+ 1`` and ``- 0`` put it
  back; when there are several, the last one wins (``y ~ 0 + x + 1`` has an intercept).
- The response cannot also appear on the right-hand side.

What is not supported is refused with a message: other numbers (``y ~ 2 + x``),
parentheses other than those of a random term (``(a + b) * c``: write ``a*c + b*c``),
``^``, ``/`` in the fixed part (write ``a + a:b`` for ``a/b``), ``%in%``, ``.``, functions
such as ``log(x)`` or ``I(x^2)`` (create the transformed variable as a new column, for
instance with **Transform**), the removal of a term with ``-``, and lme4's ``||``
(uncorrelated random effects: write ``(1 | g) + (0 + x | g)``).

**Numeric or categorical.** A column is a numeric predictor (a *covariate*) if every
non-missing cell, in the rows the model uses, is a number, and a categorical one (a
*factor*) otherwise. The type shown in the table header does not decide. A categorical
variable coded with numbers only (speakers 1, 2, 3...) is therefore a covariate: give such a
column non-numeric labels (``s1``, ``s2``...) to use it as a factor. A column that would be
categorical only because a few of its cells are not numbers (at most 10% of the non-missing
cells) is refused with a message that lists those cells: they are usually a missing-value
code the table does not know (``n/a``, ``-``, ``null``), a typing error, or numbers written
with a decimal comma. If such a column is meant to be categorical, set a reference level for
it (**Set reference level...**, or the ``reference_levels`` option of ``fit()``), and it is
used as a factor. The levels of a factor are the distinct values among the rows used, in the
order of their character codes (uppercase before lowercase, ``10`` before ``2``); the first
one, or the one you chose as reference, is the reference level.

**Missing values.** A row in which a variable of the model is missing is left out of that
model (and only that model). The missing values are an empty cell and the tokens ``NA``,
``nan``, ``NaN``, ``undefined`` and ``--undefined--`` (what Praat writes when a measure
cannot be made). A non-finite number (``inf``, ``-inf``, a number too large to represent) is
neither a value a model can use nor a missing value: it stops the fit with a message that
names the column and the number of rows.

**Coding of factors.** A factor enters a term either by treatment contrasts (one column per
level except the reference level, each comparing a level with the reference) or by one
indicator column per level. Phonometrica decides as R does (the *margin rule*): a factor *f*
in a term is coded by contrasts if the term without *f* is in the model (for a main effect,
that term is the intercept), and by indicator columns otherwise. In a hierarchical model with
an intercept every factor is therefore coded by contrasts. Without an intercept, the first
factor gets one column per level: in ``y ~ 0 + vowel``, the coefficients ``vowel[a]``,
``vowel[i]``... are the means of the vowels, not differences from a reference vowel; in
``y ~ 0 + vowel + gender``, ``vowel`` gets one column per level and ``gender`` contrasts. In
``y ~ vowel + vowel:duration`` there is no ``duration`` main effect, so ``duration`` gets one
slope per vowel (``vowel[a]:duration``, ``vowel[i]:duration``...). The columns are named as
usual: ``vowel[i]`` for a level, ``vowel[i]:gender[M]`` for an interaction. The model, and
hence its fitted values, likelihood and tests, then does not depend on which level is the
reference.

**Rank deficiency.** Every coefficient must be determined by the data. Before fitting, the
design matrix of the fixed effects is checked (its columns scaled to unit length, with R's
tolerance of 10⁻⁷). If some columns are linear combinations of others, the model is not
fitted: the message names those columns, shows how each depends on the others, and gives the
likely cause. Common causes are an empty cell of an interaction (a vowel that never occurs
in one context in ``vowel * context``), a factor nested in another (speakers within a
dialect, both as fixed effects: the speakers are then usually a random effect), a predictor
that is constant or that duplicates another, and a formula that is not hierarchical. For
instance ``y ~ vowel:gender`` has an indicator column for every cell of vowel × gender, and
these add up to the intercept; the message suggests ``y ~ 0 + vowel:gender`` (one mean per
cell) or ``y ~ vowel * gender``. R would fit such a model and report the redundant
coefficients as ``NA``; Phonometrica asks you to write the model so that every coefficient
is estimable. The same check applies to the columns of each random-effects term.

Smooth terms (GAM)
~~~~~~~~~~~~~~~~~~

Phonometrica's GAMs reimplement the methods of R's ``mgcv`` package, by Simon N. Wood (Wood 2011, 2017), and agree
with it closely (see `Comparison with mgcv`_ and :ref:`the acknowledgements <ack-methods>`). When you report GAM results,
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
  `Difference smooths`_).
- ``y ~ s(x) + s(x, by=z)`` with a numeric *z*: the term *z*·*f*\ (*x*); with *z* coded 0/1, a
  *binary difference smooth* (see `Numeric by-variables`_).
- ``y ~ s(x) + s(x, speaker, bs=fs)``: a curve of *x* for each speaker, as a random effect (see
  `Random smooths`_)
- ``y ~ te(x, z)``: a smooth surface of two (or more) numeric variables (see `Tensor product smooths`_)
- ``y ~ s(x) + s(z) + ti(x, z)``: the same surface split into main effects and their interaction

.. _difference-smooths:

Difference smooths
^^^^^^^^^^^^^^^^^^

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
^^^^^^^^^^^^^^^^^^^^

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

Basis types
^^^^^^^^^^^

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

Random intercepts and random slopes
^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^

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

.. note::

   **Why two terms instead of one?** Unlike the mixed-model syntax where
   ``(1 + duration | speaker)`` bundles intercept and slope into a single term, the GAM
   framework requires separate smooth terms because each one has its own smoothing parameter
   (and therefore its own variance component), estimated separately. The formula
   ``s(speaker, bs=re) + s(speaker, by=duration, bs=re)`` is the standard way to express
   this in mgcv and in Phonometrica. Removing the slope variable from the formula (e.g.
   right-clicking *duration* and choosing *Remove from formula*) will remove the slope term
   while leaving the random intercept in place.

You can also cross grouping factors:

.. code:: text

   F1 ~ vowel + s(duration) + s(speaker, bs=re) + s(item, bs=re)

.. note::

   **When to use** ``bs=re`` **vs** ``(1|group)``. Both express random intercepts, but they
   go through different estimation paths:

   - ``s(speaker, bs=re)`` is estimated in the **penalized regression** (GAM) framework, with
     its variance selected by GCV/UBRE or REML like any other smoothing parameter.
     Use this when your model already includes smooth terms like ``s(duration)``.
   - ``(1|speaker)`` is estimated in the **mixed model** framework via Laplace approximation.
     Use this when your model has only parametric fixed effects (no smooth terms).

   Combining ``s()`` smooth terms with ``(1|group)`` random effects in the same formula is not
   currently supported. If you need both a nonlinear smooth and grouping structure, use
   ``bs=re`` for the grouping.

   The two forms do not report the same log-likelihood. That of a GAM with ``s(speaker, bs=re)``
   is *conditional* on the random effects (the likelihood of the data given the estimated
   effect of each speaker, whose EDF are counted as parameters in its AIC), as ``mgcv``'s;
   that of the mixed model ``(1|speaker)`` is *marginal* (the random effects integrated out,
   one variance parameter counted). The same model on the same data can have an AIC of 2179.5
   as a GAM and 2266.5 as a mixed model: compare AIC only between models of the same kind. The
   comparison of the two forms gives a warning, and the report gives no verdict.

   In Bayesian **binomial** models, the two forms also differ in their default prior on the
   standard deviation of the random effect: see `Priors`_.

.. note::

   **Correlated vs uncorrelated random effects.** Two separate ``bs=re`` terms for the same
   group (one for intercepts, one for slopes) produce uncorrelated random effects — the
   correlation between a speaker's intercept adjustment and slope adjustment is assumed to be
   zero. This is analogous to fitting two separate ``(0 + ... | group)`` terms in lme4. If
   you need correlated random intercepts and slopes, use the mixed-model syntax
   ``(1 + x | group)`` with parametric fixed effects instead of smooth terms.

.. note::

   **Choosing** *k* **for spline smooths.** The default of *k* = 10 works well in most
   situations. If you suspect the relationship is very wiggly (e.g. a formant contour with
   multiple turning points), increase *k* to 15 or 20. Setting *k* too high is not harmful —
   the penalty will prevent overfitting — but it makes computation slower. Setting *k* too low
   can prevent the model from capturing genuine patterns. A useful rule of thumb: if the EDF
   reported in the summary is close to *k* − 1, consider increasing *k*.

.. _random-smooths:

Random smooths
^^^^^^^^^^^^^^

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
regression spline in Phonometrica and a thin plate spline in ``mgcv`` (see `Comparison with mgcv`_):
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
Analyses saved before version 1.0, where a bare ``bs=fs`` meant the cubic version, keep it: their formula
reads ``xt=cr`` when they are opened, and they predict, refit and export as before.

The thin plate basis is built on the distinct values of *time* (its *knots*). When there are more than
2,000 of them, both programs build it on 2,000 values: ``mgcv`` draws them at random, Phonometrica takes
them at regular ranks among the distinct values (the smallest and the largest included), so that the fit
does not change from one run to the next. **Export to R…** passes Phonometrica's values to ``gam()`` as
knots, so that ``mgcv`` builds the same basis. The fit of the thin plate version does not change when
the time axis is reversed, shifted or rescaled, nor with the order of the rows (nor does ``mgcv``'s); that
of the cubic version does not change with the order of the rows either.

**Random reference and difference smooths.** As for other smooths (see `Difference smooths`_), a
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
estimated as zero, and the fit carries the note of random-effect smooths (see below). Saved analyses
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
^^^^^^^^^^^^^^^^^^^^^^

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

Smoothing parameters
^^^^^^^^^^^^^^^^^^^^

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
a prior on how wiggly it is and average over the result (see `Smooth terms in Bayesian models`_).

**ML** (``{"fit_method": "ML"}``, or **ML** in the **Method** option) selects λ by maximum
likelihood, as ``mgcv``'s ``method = "ML"``: the marginal likelihood of the data with the penalized
part of the smooths integrated out (its Laplace approximation for the families other than the
Gaussian), and the unpenalized coefficients (the parametric terms and the straight line of each
``s(x)``) estimated as ordinary parameters (Wood 2011). Unlike REML, its value can be compared
between models whose parametric terms differ, which is what `Model comparison`_ does with it (as
``itsadug``'s ``compareML``); it is available for every family, with AR(1) residuals and with every
kind of smooth. For estimates, tests and intervals, prefer REML: ML tends to oversmooth a little,
its scale is not corrected for the coefficients it estimates, and Satterthwaite's degrees of
freedom (`Tests of the parametric terms of a GAM`_) are computed for REML fits only. The summary's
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
coefficient, the Satterthwaite degrees of freedom of models with random terms (see `Tests of the
parametric terms of a GAM`_) and the Bayesian GAMs rest on. **Analyses made with versions of
Phonometrica before 1.0** used GCV/UBRE by default: refitting such a model now gives slightly
different smoothing parameters, EDF, standard errors and *p*-values, unless GCV is chosen. Saved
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
``mgcv``'s scale for the response as given. (A response in large units, such as a spectral moment in
Hz, used to be oversmoothed without warning.) A Bayesian Student-*t* GAM is fitted on the rescaled
response too, with its priors carried to that scale: the priors are stated in the units of the
response, the default ones as well as those set by the user, and their scales (and the mean of the
prior of a coefficient) are divided by the same constant. The posterior is then the same in every
unit: ν unchanged; the coefficients, σ, the standard deviations of the smooths, the fitted values and
the predictions proportional to the unit; WAIC and LOO-IC shifted by :math:`2n \log c`.

Smooths work with the rest of the engine: Bayesian priors, posterior predictive checks,
WAIC/LOO comparison, estimated marginal means, their contrasts and slopes (the smooths evaluated at the means of
their covariates, see `Estimated marginal means`_) and prediction at new x-values. They cannot yet
be combined with ``(1|group)`` random effects in the same formula (see the note above on
``bs=re``).

The responses that have no finite maximum-likelihood estimate are handled as in models without
smooths (see `Separation`_): a binomial response with a single outcome, or counts that are all 0,
are refused, and so is a Gaussian or Student-*t* GAM whose response is constant; a binomial
response that the predictors separate (fitted probabilities numerically 0 or 1, equal to the
response), or counts that are all 0 in a part of the data that some terms describe on their own,
are fitted with the warning "the data are separated", which names the terms that cannot be
estimated, and the model is marked as not well identified. Binomial GAMs on near-saturated data
(small n, with *k* × the number of smooths approaching n) can be separated in this way: reduce *k*
or the number of smooth terms.

.. _gam-parametric-tests:

Tests of the parametric terms of a GAM
^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^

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
Gaussian mixed model is, with **Satterthwaite's degrees of freedom** (see `Tests of the fixed
effects`_): a GAM is a mixed model whose variance parameters are the smoothing parameters and the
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
cannot fix (see `Random smooths`_). The degrees of freedom of each coefficient are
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
^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^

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

Comparison with mgcv
^^^^^^^^^^^^^^^^^^^^

Phonometrica's ``s(duration, k=8)`` is ``mgcv``'s ``s(duration, bs = "cr", k = 8)``: the two
programs build the same basis, identifiability constraint and penalty, so smoothing
parameters are on the same scale and fits agree to several digits. If you write the R code
yourself, spell out the basis, because a bare ``s(duration)`` in ``mgcv`` is a thin plate
spline; **Export to R…** (see `Exporting an analysis to R`_) does this for you. Two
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
  degrees of freedom (see `Tests of the parametric terms of a GAM`_), ``mgcv`` on :math:`n -` EDF:
  the estimates and standard errors are the same, the *p*-values and intervals are not.

Difference smooths (``g + s(x) + s(x, by=g)``) correspond to ``mgcv``'s ``by`` smooths of an
ordered factor (see `Difference smooths`_), and numeric ``by`` variables to ``mgcv``'s (see
`Numeric by-variables`_); at the same smoothing parameters, the two programs agree on them to
rounding. ``mgcv`` also fits some formulas that Phonometrica refuses as aliased
(``x + s(x)``, ``g + s(x) + s(x, by=g)`` with an unordered factor), by dropping columns.

Random smooths ``s(x, g, bs=fs)`` are ``mgcv``'s ``s(x, g, bs = "fs", m = 1)``, and ``s(x, g, bs=fs, xt=cr)``
``mgcv``'s ``s(x, g, bs = "fs", xt = "cr")`` (see `Random smooths`_): at the same smoothing parameters,
coefficients, fitted values, EDF, tests, log-likelihood and the standard errors of predictions agree to
rounding (relative differences of :math:`10^{-6}` or less, see the validation tests). With
more than 2,000 distinct values of *x*, ``mgcv`` builds the thin plate basis on a random subset of them,
Phonometrica on a fixed one, which **Export to R…** passes to ``gam()`` as ``knots``; a model written by hand
in R without these knots is close to Phonometrica's but not the same. ``mgcv``'s own bare
``s(x, g, bs = "fs")`` (thin plate with ``m = 2``) is not available, because its fit depends on the order of
the rows (see `Random smooths`_): a bare ``bs=fs`` is ``m = 1`` in Phonometrica, and **Export to R…** writes
``m = 1``.

Random effects
~~~~~~~~~~~~~~

- ``y ~ a + (1 | speaker)``: random intercept for *speaker*
- ``y ~ a + (1 + a | speaker)``: random intercept and correlated random slope for *a*
- ``y ~ a + (0 + a | speaker)``: random slope only (no random intercept)

Nested random effects are also supported, in either of the two forms used by lme4:

- ``y ~ a + (1 | school/classroom)``: slash sugar — expands at parse time to
  ``(1 | school) + (1 | classroom:school)``. The chain follows the lme4 convention
  with the inner factor on the left of the synthetic name. Multi-level chains
  work the same way: ``(1 | g1/g2/g3)`` expands to ``(1 | g1) + (1 | g2:g1) + (1 | g3:g2:g1)``.
- ``y ~ a + (1 | school) + (1 | school:classroom)``: explicit form. The bare-colon
  ``(1 | g1:g2)`` term creates a synthetic grouping factor over the observed pairs
  of values; the order of names is preserved as written.

Either form fits the same model; they differ only in how the random-effect SD is
labelled in the summary table — slash sugar produces ``sd(Intercept|classroom:school)``
(matching ``glmmTMB``'s ``VarCorr()`` output), while the explicit form preserves whatever
order you typed.

.. note::

   **Implicit nesting via unique labels.** If your inner factor is already
   coded with globally unique levels (e.g. classroom IDs that are unique
   across schools), then ``(1 | school) + (1 | classroom)`` is also a valid
   nested specification — the synthetic group form is not needed. If the
   inner labels collide across outer levels (e.g. *Class 1* exists in every
   school), you must use the synthetic or slash form so that Phonometrica
   knows to disambiguate the grouping by the outer factor.

You can combine fixed effects with smooth terms, or fixed effects with random effects.
To combine smooth terms with grouping structure, use ``s(group, bs=re)`` (see above).

**Units of a random-slope predictor.** A random slope can be fitted on a predictor in any unit:
duration in seconds or in milliseconds, frequency in Hz or kHz, centred or not. The fit is the same
model in every unit: the log-likelihood is the same (for REML, up to the constant that the unit of
a fixed-effect column adds to the criterion, as in lme4), and the slope, its standard error and the
standard deviation of the random slope scale with the unit. Internally, a frequentist fit is
computed on centred and scaled random-effect columns and carried back exactly; a Bayesian fit, whose
priors are stated on the user's columns, is only rescaled, which leaves its posterior unchanged.

**Boundary (singular) fits.** With few speakers or items, the maximum of the likelihood is often
on the boundary of the parameter space: a random-effect standard deviation estimated as zero, or a
correlation between random effects of :math:`\pm 1`. The fit is then still a maximum of the
likelihood, but a simpler random-effects structure describes the data as well, and the parameters
of the effects concerned (for instance the correlation of a slope whose variance is zero) are not
determined. As in lme4 ("boundary (singular) fit"), Phonometrica fits the model and attaches a
warning that names the effects concerned; the model is marked as not well identified
(``well_identified`` in scripts). A random-effect standard deviation counts as zero when its effect
is below :math:`10^{-4}` of the residual standard deviation (Gaussian and Student *t* models) or of
1 on the scale of the linear predictor (other families); unlike lme4's test, this does not depend
on the unit of a slope predictor. Removing the effect named in the warning (or the correlation, by
writing the slope in a separate term: ``(1 | speaker) + (0 + x | speaker)``) gives a model with the
same likelihood. The check is made for frequentist fits.

.. _Separation in mixed models:

**Separation.** Separation (see `Separation`_) is a property of the response and of the fixed effects, and random
effects do not remove it: when every response is the same in a level of a factor, in a cell of an interaction, or
beyond some value of a predictor (or every count is 0 in a level), the likelihood keeps increasing as the coefficients
concerned go to infinity, whatever the random effects. lme4 and glmmTMB return such a fit with huge estimates and
standard errors, and at most a warning about convergence or the Hessian. Phonometrica detects separation on a fit of
the fixed effects alone, by the rule of the models without random effects (completed by an exact check of the
observations closest to the separating boundary, which that fit does not carry all the way to their response), and
returns the mixed model with a warning
that comes first, "The data are separated by the fixed effects" (for counts, "The response is 0 in every observation
of a part of the data that some fixed effects describe on their own"), which names every coefficient that cannot be
estimated: their estimates, standard errors, tests and intervals are meaningless, in the coefficient table and in the
post hoc tables, which carry the warning. The model is marked as not well identified. The other coefficients and the
standard deviations of the random effects are valid: at the limit, the fitted value of a separated observation is its
response whatever the random effects, so that it tells nothing about the other coefficients or about the random
effects, and the estimates are those of the fit without the separated observations (the warning says so when the
optimizer stopped before reaching that limit). Under complete separation no coefficient and no variance can be
estimated. A warning about convergence or about the Hessian that the separation causes says that it is the cause.
A speaker whose responses are all the same is not separation: the grouping factor is not a fixed effect, and its
random effect is shrunk towards 0 and finite; nor is a large standard deviation of a random effect. A level of a
between-speaker factor whose speakers all gave the same response is separation, since that factor is a fixed effect.
To estimate the model, merge the level (or cell) with another one, drop the term, or fit the model by Bayesian
estimation, whose prior keeps the coefficient finite (its warning then says that the posterior of that coefficient
rests on the prior on one side). The check is made for frequentist binomial, Poisson and negative binomial models;
separation cannot occur with a Gaussian, beta or Student *t* response, whose fitted mean never reaches a bound that
the responses themselves take.

**Convergence.** A mixed model is reported as converged when restarting the optimizer from the
point where it stopped no longer improves the log-likelihood (by more than :math:`10^{-8}` times its
magnitude); near the boundary of the parameter space the fit is also polished in the
parameterisation lme4 uses (the Cholesky factor of each covariance matrix), where the boundary can
be reached. A fit that did not converge is returned with a warning that says why. Every warning of
a fit is shown in the summary, in the report and in scripts (``model.warning``).


Columns panel
-------------

The left panel lists all the columns available in the source data; their number is shown beside the heading. Each
column shows its type (**#** for numeric columns, **Aa** for categorical ones) and, on the right, its
:ref:`unit <units>` or its number of levels. When the data has more than eight columns, a **Filter columns** field
above the list shows only the columns whose name contains what you type.

- **Double-click** a column to add it as a fixed-effects predictor.
- **Right-click** a column to open a context menu with the following options:

  - *Set as response*: place this column on the left-hand side of the formula.
  - *Remove from formula*: remove this variable from the formula.
  - *Add as predictor*: add as a fixed-effects term.
  - *Add with main effects and interaction*: create an ``a * b`` term with another variable already in the formula.
  - *Add interaction only with...*: create an ``a:b`` interaction term without adding main effects.
    Without its main effects, a factor in the interaction gets one column per level (see
    `How a formula is read`_): with a covariate this gives one slope per level (``x:a``); with
    two factors and an intercept the columns overlap with the intercept, and the fit asks
    you to remove the intercept (``0 + a:b``) or to add the main effects.
  - *Add as smooth*: (numeric columns only) add a smooth term ``s(x)`` with preset or custom *k*.
    A submenu offers *with by variable* to create ``s(x, by=factor)`` terms.
  - *Add as grouping factor*: add a random intercept ``(1 | group)`` for mixed-effects models.
  - *Add as nested grouping factor in...*: (submenu) for an inner factor like ``classroom``,
    nest it inside an existing grouping factor like ``school``. Appends a term
    ``(1 | school:classroom)`` to the formula, leaving any existing ``(1 | school)`` term
    in place. The combined model is equivalent to lme4's ``(1 | school/classroom)``.
    The submenu lists existing top-level grouping factors; synthetic groups already
    nested are not offered (edit the formula directly to extend such a chain).
    If the outer term carries random slopes, e.g. ``(1 + time | school)``, the slopes
    are *not* propagated onto the synthetic group — to do that, edit the formula by
    hand to use the slash form.
  - *Add smooth for grouping*: (categorical columns only) add a penalized random intercept
    ``s(group, bs=re)`` for use in GAM models.
  - *Add smooth for random slope in...*: (categorical columns only) add a penalized random
    slope ``s(group, by=numeric, bs=re)`` for use in GAM models. A submenu lists the
    available numeric columns as slope variables.
  - *Add correlated slope in...*: add this variable as a random slope inside an existing random term
    (e.g. ``(1 + a | speaker)``).
  - *Add independent slope in...*: add this variable as a random slope in a new random term
    for the same group (e.g. ``(0 + a | speaker)``).
  - *Set reference level...*: (categorical columns only) choose which level is used as the
    reference for treatment contrasts. By default, the first level in the order of the
    character codes is used (uppercase before lowercase). Setting a reference level also
    makes a column that is mostly numbers a factor (see `How a formula is read`_).

The columns that are currently used in the formula have their name in bold and a check mark on the right.


Models panel
------------

Below the columns panel, the **Models** list shows all fitted models (their number is shown beside the heading), as
cards: the model's name, the terms it adds
to the previous model, its formula, and a summary line (family, estimation method, AIC). Clicking a model displays its
summary, diagnostics and effects. You can select multiple models using Ctrl+click or Shift+click.

- **Compare…**: compare the selected models (or all models if fewer than two are selected). See `Model comparison`_
  below.
- **⋯**: a menu with **Rename…**, **Delete** and **Add to data…** (append fitted values or residuals of the selected
  model to the source data).

Right-clicking a model gives further commands: **Refit**, **Rename…**, **Add to data…** and
**Delete**.


Summary tab
-----------

The Summary tab displays detailed results for the selected model. It can show them in two ways, with the switch on the
right of the tab's bar:

- **Report** (the default): a formatted summary. At the top, the model's name and kind (linear model, linear mixed
  model...), its formula, whether it converged, and the main facts: response (with its :ref:`unit <units>`), outcome,
  estimation method, number of observations and of levels of each grouping factor. Then:

  - **Headline numbers**: R² (marginal and conditional for mixed models), the typical error (residual standard
    deviation), AIC with BIC, and the log-likelihood; for Bayesian models, LOO-IC, WAIC and the log marginal likelihood.
  - **Fixed effects**: a table with readable term names (``vowel  i vs a`` rather than ``vowel[i]``, with the
    reference levels given once in the caption), the estimate, its 95% interval, an **effect plot** that shows each
    estimate and its interval on a common axis (the vertical line is zero, i.e. no effect), the standard error, the
    test statistic (*t* or *z*, see `Tests of the fixed effects`_), for Gaussian mixed models the degrees of freedom of
    the *t* test, and the *p*-value as a colored chip (highlighted when *p* < .05). The intervals use the same
    reference as the test: the *t* quantile with the coefficient's degrees of freedom, or ±1.96 standard errors for a
    *z* test. Non-significant effects are shown in gray. Hover over a value for more detail.
  - **Smooth terms**, **random effects** (for random intercepts, the share of the variance due to each grouping
    factor and to the residual), and, for Bayesian models, **hyperparameters** and **priors**.
  - A warning banner with the warnings of the fit, whenever there are any: non-convergence (with its reason), a
    boundary (singular) fit, a random slope that the design does not identify, a Student *t* :math:`\nu` on a
    bound, a request for REML that was fitted by ML, the summary of a multistart fit.

- **R-style text**: the classic plain-text summary, similar to R's ``summary()``:

  - **Coefficient table**: estimated coefficients, standard errors, test statistics, and *p*-values with
    significance codes. The headings name the reference distribution of the tests (see `Tests of the fixed
    effects`_): ``t value`` and ``Pr(>|t|)`` for Gaussian models (linear models, Gaussian GAMs, and Gaussian mixed
    models, these with a ``df`` column), ``z value`` and ``Pr(>|z|)`` for every other family, the Student *t*
    included.
  - **Goodness of fit**: AIC, BIC, and log-likelihood.
  - **Gaussian models**: residual standard error, R², and adjusted R² (see `Models without random effects`_).
  - **Binomial, Poisson and negative binomial models without random effects**: the null deviance and the residual
    deviance with their degrees of freedom, as R's ``summary.glm``.
  - **Smooth terms** (GAM): a separate table showing effective degrees of freedom (EDF),
    reference degrees of freedom, test statistic (*F* for Gaussian models, χ² for the other
    families), and approximate *p*-value for each smooth, computed as in mgcv's ``summary.gam``
    (Wood 2013a for splines, Wood 2013b for ``bs=re`` terms).
  - **Random effects** (mixed models): variance and standard deviation for each random term,
    plus the covariance structure (correlations between random slopes).
  - **Pseudo R²** (mixed models): Nakagawa & Schielzeth (2013) marginal and conditional R², with random slopes
    as in Johnson (2014) and the distribution-specific variances of Nakagawa, Johnson & Schielzeth (2017).
    The marginal R² measures the proportion of variance explained by fixed effects alone;
    the conditional R² measures the proportion explained by both fixed and random effects.
    Computed for all families (Gaussian, Binomial, Poisson, Negative binomial, Student *t*)
    using the appropriate distribution-specific variance.

Both show the same numbers. The choice applies to the Summary and Comparison tabs of the view; to open new analyses
with the R-style text, change **Show model results as** in the :ref:`preferences <preferences>` (Statistics
page).

The bar of the tab also provides:

- **Copy**: copy the summary as text, or the report as an image.
- **Save as**: save the summary as text, as a LaTeX table (the coefficient table), or the report as a PNG image.
- **Show random effects**: (enabled only for mixed-effects models) when checked, the summary
  includes a table of conditional modes (BLUPs) for each grouping factor. Each row shows one
  level of the grouping variable (e.g. one speaker) and the estimated deviation from the
  population mean for each random term (intercept, slopes).

  Conditional modes are best linear unbiased predictors (BLUPs) of the random effects, also
  known as *ranef* in R's lme4 terminology. They represent each group's estimated deviation
  from the population-level fixed effects. For example, a positive random intercept for
  speaker *A* means that speaker *A*'s response is estimated to be higher than the population
  mean, after accounting for the fixed effects.

  .. note::

     Conditional modes are shrinkage estimates: they are pulled toward zero relative to
     simple group-level means, with more shrinkage for groups with fewer observations or
     higher residual variance. This is a desirable property — it reduces overfitting to
     small groups.


Post-hoc tab
------------

The Post-hoc tab provides estimated marginal means (EMMs) and pairwise contrasts for the
categorical factors in the selected model. This is the standard approach for post-hoc
analysis in linear and generalized linear models.

The bar at the top of the tab has **Copy** and **Save as** menus: copy the results as tab-separated text (to paste
into a spreadsheet), as LaTeX tables, or as an image of the report; save them as a text file, a LaTeX file, or a PNG
image.

Below it, the choices read like a sentence:

- **Compare**: the categorical variable whose levels are compared.
- **within**: a second factor, to compare the levels of the first one separately at each level of this one (e.g. the
  vowels within each gender). Leave as "(None)" to average over the other factors. The adjustment for multiple
  comparisons is then applied within each level of this factor: each level is a family of its own, as with a ``by``
  factor in emmeans (the **Pairs** tile counts the pairs of all the levels).
- **slopes of**: a numeric variable, to compare its slope at each level of the factor (emtrends mode, see below).
  Leave as "(None)" for estimated marginal means. With a **within** factor too, the slopes are compared at each level
  of the factor within each level of the **within** factor.
- **Adjustment**: the method used to correct *p*-values for multiple comparisons:

  - *Holm* (default): Holm's step-down procedure. Uniformly more powerful than Bonferroni
    while still controlling the family-wise error rate.
  - *Bonferroni*: multiply each *p*-value by the number of tests.
  - *None*: no adjustment (raw *p*-values).

- **Level**: the confidence level of the intervals (default: 0.95).

The results are shown as a report. Its heading names the comparison (e.g. *Comparisons of vowel*, with the model),
the corresponding ``emmeans`` specification, and how many pairs differ. Tiles below it give the number of levels, the
number of pairs, how many of them are significant, and the adjustment. If the fit carries a warning that makes its
standard errors doubtful (a model that is not well identified by the data, separated data, a fit that did not
converge, a standard error that could not be computed), the report repeats it above the tables; the tables are
computed all the same.

The levels come in the order Phonometrica gives them: the reference level first, then the others in the order of
their character codes (uppercase before lowercase, IPA characters after the Latin alphabet). A contrast "a − b" is
the mean of *a* minus the mean of *b*. R orders the levels of a factor by the rules of the language of the computer,
so R may print the same contrast as "b − a", with the opposite sign.

Estimated marginal means
~~~~~~~~~~~~~~~~~~~~~~~~~

EMMs are predictions of the model at each level of the target factor. Other categorical
factors in the model are balanced (equal weight across their levels), numeric covariates
are held at their means over the rows used in the fit, and the offset, if the model has one, is held at its mean
(as emmeans does; the caption gives its value). This ensures that the estimated means are not biased by
unequal sample sizes or covariate imbalances.

In a model with smooth terms the smooths are evaluated at the same point, as emmeans does on a ``gam``: the
covariate of ``s(x)`` at its mean (both covariates of ``te(x, z)`` or ``ti(x, z)`` at their means), a smooth
``s(x, by = f)`` with the curve of the level of *f* of the mean (averaged with equal weights over the levels of *f*
when the means average over *f*), and the random-effect smooths ``s(g, bs = "re")`` left out (a typical speaker, as
``predict()`` with ``re_smooths = "none"``). The mean of a level is then exactly ``predict()`` at that level and the
covariate means, and the contrasts of ``y ~ a + s(x, by = a)`` are the differences between the curves of the levels
at the mean of *x*. The slope of a covariate of a smooth (**slopes of**) is the derivative of the smooth at the mean
of the covariate. Against mgcv and emmeans fitted by REML, the means agree to about 2e-5 relative and the slopes to
3e-4, the difference between the smoothing parameters of the two programs; at the same smoothing parameters they
agree to rounding. (emmeans' ``emtrends()`` uses a forward difference whose error is of the order of its step: call
it with a small ``delta.var`` to compare.) The degrees of freedom are those of the coefficients, :math:`n -` EDF, for
a Gaussian model.

Some conventions differ from those of emmeans, and matter when comparing results:

- A numeric predictor with only two distinct values (a 0/1 code, say) is held at its mean, like any other numeric
  predictor. emmeans puts both values in the grid and averages over them, which amounts to its value halfway between
  the two. To compare with emmeans, call it with ``cov.keep = 0``, or code the predictor as a factor in both programs.
- In ``y ~ a + a:b`` the grid crosses every level of *a* with every level of *b*. emmeans treats *b* as nested in *a*
  and averages it within each level of *a*; ``nesting = NULL`` in emmeans gives Phonometrica's values.
- A polynomial in a covariate is fitted with a computed column, since functions are not allowed in formulas (for
  example a column ``x2`` holding the square of ``x``). The post hoc functions treat that column as a covariate of its
  own: they hold it at its own mean (the mean of the squares, not the square of the mean), and the slopes of ``x``
  are those of its linear term alone. Marginal means and slopes are therefore not meaningful for a covariate that
  also enters the model through a computed column.

The **Estimated marginal means** card lists, for each level of the factor (and of the **within** factor, if any):

- the **mean**: the estimated marginal mean on the response scale, with its unit if the response has one;
- its **confidence interval**, as numbers and as a bar on a common axis, so that the levels can be compared at a
  glance;
- its **standard error**.

For models with a non-identity link function (e.g. logistic or Poisson regression), the means are on the response
scale; hover over a mean to see its value on the link scale. The response-scale CIs are obtained by
back-transforming the link-scale CI endpoints through the inverse link function, which
produces asymmetric but more accurate intervals than the delta method.

Emtrends mode
~~~~~~~~~~~~~

When a numeric variable is selected in **slopes of**, the tab switches to
*emtrends* mode. Instead of estimated marginal means, it computes the slope (trend) of
the selected continuous variable at each level of the factor, and, with a **within** factor, at each level of the
factor within each level of that factor (``emtrends(~ a | b, var = "x")``).

This is useful for testing whether a continuous effect differs across groups. For example,
with the model ``F2 ~ frequency * group``, comparing "group" with slopes of "frequency"
will estimate the slope of frequency for each group. The pairwise contrasts then test
whether these slopes differ significantly.

Trends are reported on the link scale. For Gaussian models with identity link, these are
the response-scale slopes (e.g. Hz per unit of frequency). For models with a log or logit
link, they represent the change in the linear predictor per unit of the trend variable
(e.g. change in log-odds per unit of frequency for logistic regression); the caption says so.

If the model has no interaction of the factor with the variable (``F2 ~ frequency + group``), the slope is the same
at every level by construction: the contrasts are 0 and have no test (their *p*-value is shown as NA, with a note).

Pairwise contrasts
~~~~~~~~~~~~~~~~~~

The **Pairwise contrasts** card shows all pairwise differences between levels, with:

- **Contrast**: the pair being compared (e.g. "a − i").
- **Difference**: the difference between the two EMMs (or trends) on the link scale.
- a bar showing the difference and its (unadjusted) interval on a common axis; the vertical line is zero, i.e. no
  difference.
- **SE**: the standard error of the contrast, accounting for the covariance between EMMs.
- **t** or **z**: the Wald test statistic: *t* for Gaussian models, with the residual degrees of freedom for a model
  without random effects and Satterthwaite's degrees of freedom of each contrast for a mixed model (as ``emmeans``
  with ``lmer.df = "satterthwaite"``; emmeans' own default for ``lmer`` fits is Kenward and Roger's method, which gives
  other degrees of freedom and, for a fit by maximum likelihood, larger standard errors); *z* for GLMs and the other
  mixed models.
- **p**: the *p*-value after adjustment for multiple comparisons.

Significant contrasts (*p* < .05) are shown in bold, with a filled mark and their *p*-value highlighted. The text
and LaTeX exports keep the full precision and add the usual significance codes
(\*\*\* < 0.001, \*\* < 0.01, \* < 0.05, . < 0.1).

Mathematical background
~~~~~~~~~~~~~~~~~~~~~~~

EMMs are computed following Searle, Speed & Milliken (1980), using the terminology
of Lenth (2016). For a model with fixed-effects coefficient vector :math:`\boldsymbol{\beta}`
and covariance matrix :math:`\mathbf{V}`, the EMM for each level is a linear function
:math:`\mathbf{L}\boldsymbol{\beta}` where :math:`\mathbf{L}` is a prediction matrix (the
"reference grid"). Standard errors are obtained from

.. math::

   \mathrm{SE} = \sqrt{\mathrm{diag}(\mathbf{L}\,\mathbf{V}\,\mathbf{L}^{\top})},

and confidence intervals use the appropriate :math:`t` or :math:`z` quantiles: for a Gaussian mixed model, the
:math:`t` quantile with Satterthwaite's degrees of freedom of that row's linear function
:math:`\mathbf{l}^{\top}\boldsymbol{\beta}` (see `Tests of the fixed effects`_), so that each EMM, contrast and trend
has its own degrees of freedom; for a linear model, the residual degrees of freedom; :math:`z` otherwise.

For generalized linear models, response-scale standard errors are computed via the
delta method, and confidence intervals use endpoint back-transformation through the
inverse link function.

.. note::

   EMMs for mixed-effects models use the fixed-effects coefficients only: they are the predictions for a speaker
   (or item) whose random effects are zero. On the link scale this is also the average over the speakers. On the
   response scale of a model with a non-identity link (logistic, Poisson...) it is not: the back-transformed mean of
   the typical speaker differs from the average of the speakers' means, and Phonometrica has no counterpart of
   emmeans' ``bias.adjust``.
   The covariance matrix is that of the model's coefficients (see `Tests of the fixed effects`_):
   for a Gaussian mixed model, the covariance of the GLS estimate given the variance parameters
   (lme4's and lmerTest's); for the other mixed models, the :math:`\boldsymbol{\beta}` block of the
   inverse Hessian of the Laplace log-likelihood in all the parameters (glmmTMB's).


Tests of the fixed effects
--------------------------

Each fixed-effect coefficient is tested with a Wald statistic, its estimate divided by its standard error. What that
statistic is compared with depends on the model:

- **Linear models** (Gaussian, no random effects): a :math:`t` distribution with :math:`n - p` degrees of freedom,
  as R's ``lm``. Gaussian GAMs: :math:`n -` EDF degrees of freedom, as mgcv; with a random term
  (``s(g, bs=re)``, ``s(x, g, bs=fs)``) and REML, Satterthwaite's degrees of freedom, as for the mixed models below
  (see `Tests of the parametric terms of a GAM`_).
- **Gaussian mixed models**: a :math:`t` distribution with **Satterthwaite's degrees of freedom**, one per
  coefficient, computed as lmerTest does (Kuznetsova, Brockhoff & Christensen 2017; the code is adapted from
  lmerTest's, see :doc:`about/acknowledgements`). For a linear function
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
says that separation is the cause when the data are separated, see `Separation in mixed models`_). For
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


Models without random effects
-----------------------------

This section describes how models without random effects or smooth terms are fitted and what they report; see
`Tests of the fixed effects`_ for their tests.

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
`Supported model types`_), and an observation whose weight :math:`\mu(1 - \mu)` falls below :math:`10^{-15}`
(:math:`|\eta| > 34.5`) keeps its contribution to the score with its weight floored there, so that a misclassified
observation far from the decision boundary still pulls on the estimates; the other engines (mixed models, GAMs) floor
the weight in the same way, at :math:`10^{-10}`, and none of them clamps :math:`\eta` or :math:`\mu`. The negative
binomial, beta and Student *t* families are fitted by maximum likelihood in all their parameters (see the note on the
Laplace approximation under `Supported model types`_).

.. _Separation:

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
posterior rests on the prior on one side and is skewed, so that its normal approximation is rough (see `Estimation
method`_). A response that is constant (a binomial response with a single outcome, counts that are all 0) has no estimate at all and stops the fit
with an error. R fits these models too, with a warning ("fitted probabilities numerically 0 or 1 occurred") for a
binomial response only, and sometimes without one. Mixed models are checked too (see `Separation in mixed
models`_).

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
*F* test for Gaussian models. For mixed models, see `Tests of the fixed effects`_.


Model comparison
----------------

Click **Compare…** with two or more models selected (or with fewer than two selected to compare
all models). The comparison is shown in the **Comparison** tab. Like the Summary tab, it shows either a report or
R-style text, and its bar has **Copy** and **Save as** menus.

The report opens with a verdict. A model is named **preferred** when it has the lowest AIC and the lowest BIC and the
next model is more than 2 AIC units away; otherwise the report says that there is no clear winner, or that AIC and BIC
disagree (AIC tends to favor richer models, BIC simpler ones). Cards show each model's formula with the terms it adds
highlighted, a table gives the information criteria with ΔAIC, Akaike weights (the relative support for each model among
those compared: they sum to 1, and say nothing about models that are not in the list) and ΔBIC, and the likelihood ratio
tests are listed as steps from a simpler to a more complex model ("M1 → M2, + context, χ²(2) = 84.4, p < .001: improves
the fit").

Models can be compared only if they predict the same response and were fitted to the same observations. A row with a
missing value in any variable of a model is left out of its fit, so that a model with one more predictor may be fitted to
fewer rows: its AIC is then lower for that reason alone. When the observations are not the same, Phonometrica says how
they differ and shows the criteria of each model without differences, tests or a verdict (the script function
``compare()`` stops with an error). To compare such models, refit them on the rows that are complete for the variables of
all of them.

The R-style text has two parts:

**Information criteria table**

A table showing each model's formula, number of parameters, AIC, BIC, and log-likelihood,
sorted from simplest to most complex. Lower AIC and BIC indicate a better balance between
fit and parsimony. These criteria can be used for any pair of models, whether nested or not.
The number of parameters is the one that AIC and BIC count: for a GAM, the total effective degrees of
freedom plus the parameters of the family (the residual variance, for a Gaussian model).

**Pairwise likelihood ratio tests**

For models with smooth terms, the table also gives the **ML score** and its degrees of freedom, and the tests below
are those of the ML scores (see the first note). For every other pair of models that allows it, a likelihood ratio
test (LRT) is computed:

- **Df**: difference in number of parameters between the two models.
- **Chisq**: the chi-squared test statistic, :math:`-2 \cdot (\log L_{\text{simple}} - \log L_{\text{complex}})`.
- **Pr(>Chisq)**: the *p*-value from the chi-squared distribution.

The LRT is only valid when the simpler model is **nested** within the more complex one, that is, when it is a special
case of it. Phonometrica checks the fixed effects on the design matrices, so that it does not matter how the models are
written (``y ~ a`` is nested in ``y ~ 0 + a + x``). No test is given, and a message says why, when:

- the models are not nested, or are the same model;
- they have different offsets or different families;
- one of them contains smooth terms and the other random effects ``(1 | g)`` (see below);
- the larger model has the lower log-likelihood, which means that one of the fits did not reach its maximum, or a model
  has no log-likelihood.

AIC remains available in the first three cases. The random effects are compared by their terms only: when those of the
simpler model do not appear in the larger one, the test is given with a warning. A model that did not converge also gives
a warning.

.. note::

   **Models with smooth terms** are compared by their **ML scores**, as ``itsadug``'s ``compareML`` does (Wieling 2018;
   Sóskuthy 2021), and not by a likelihood ratio test: the log-likelihood of a penalized fit does not follow the
   chi-squared distribution (a test on it, with the parametric coefficients as degrees of freedom, rejected a true null
   hypothesis in a third of the cases or more). The ML score is the criterion of the smoothing parameters under ML (see
   `Smoothing parameters`_): the negative log marginal likelihood, lower is better. The test is

   .. math::

      \chi^2 = 2\,(\text{score}_{\text{simpler}} - \text{score}_{\text{larger}})

   on as many degrees of freedom as the larger model has more smoothing parameters and unpenalized coefficients (the
   parametric coefficients and the dimensions that the penalties of the smooths leave free, such as the straight line
   of ``s(x)``): ``compareML``'s count, shown next to the scores in the table. A model without smooth terms (and without
   random effects) takes part with its ordinary log-likelihood, its ML score. It applies to every family.

   - Models whose smoothing parameters were selected by REML (the default) or GCV are **refitted by ML** for the
     comparison, and a note says so; the models themselves are not changed. Never compare REML scores: they are not
     comparable between models whose parametric terms differ, and a test on them rejected a true null hypothesis far too
     often in the simulations of Sóskuthy (2021). A model loaded from a saved analysis does not keep the penalties
     of its smooths, so it cannot be refitted: the comparison then stops with a message asking to fit it with ML (a
     model fitted by ML keeps its score when it is saved).
   - As ``compareML``, no test when the two models have the same degrees of freedom (the lower score is the better
     model), or when the larger model has the higher (worse) score (the simpler model is preferred).
   - Unlike ``compareML``, no test when the models are not nested (Phonometrica checks the column spaces of their
     whole designs, smooths included), when their AR(1) residuals have different coefficients ρ (fit both with the same
     ρ), or when they were fitted to different observations.
   - The test is approximate. When a smooth term or a random effect of the larger model is not needed, the null
     hypothesis lies on the edge of the possible values (a smooth penalized to its straight line, a variance of zero),
     and the test is conservative; in simulations with no effect it rejected at the 5 % level about as often as it
     should for a parametric term or a covariate, and less often for an absent difference smooth or random intercept.
     A significant test favours the larger model; to describe the effect, look at the tests of the smooth terms in its
     summary and at its plots, on a fit by REML.

.. note::

   **Tests of variance components.** A variance cannot be negative, so the hypothesis that it is zero lies on the edge of
   the possible values, and the chi-squared distribution gives *p*-values that are too large (Self & Liang, 1987; Stram &
   Lee, 1994). Phonometrica keeps these *p*-values, as lme4 does, and says in a note that the test is conservative. For a
   single variance, as in ``(1|speaker)`` against no random effect, half the *p*-value is a better one.

.. note::

   **REML fits** (REML is the default for Gaussian mixed models). The REML criteria of two
   models are comparable only when the models have the same **fixed effects**: with
   different fixed effects they are likelihoods of different transformed data, and an ML
   log-likelihood is on another scale again. So:

   - REML fits whose fixed effects are the same (models that differ in their random effects
     only) are compared by their REML criteria, and the comparison says so.
   - When the fixed effects differ, or when REML and ML fits are compared together, every
     REML fit is **refitted by maximum likelihood** for the comparison, as lme4's
     ``anova()`` does ("refitting model(s) with ML (instead of REML)"). The table then shows
     the ML fits, and a note names the models that were refitted; the models themselves are
     not changed.
   - A model loaded from a saved analysis does not keep the data it was fitted on, so it
     cannot be refitted there: the comparison then stops with a message asking to refit it
     with maximum likelihood.

   GAMs are compared by their ML scores instead, after a refit by ML of those fitted by REML or
   GCV (see above).


Effects plots
-------------

Once a model has been fit, the **Effects** tab in the analysis view shows the model's
implied effect of each predictor on the response, together with a confidence or credible
interval. Effects plots are typically the most intuitive way to interpret what a model says:
rather than reading off coefficient estimates from a table, you see the predicted response
at each value of a predictor of interest, with an error band around it.

Each plot answers a question of the form: *"Holding the other predictors fixed at typical
values, how does the response change as predictor X varies?"*

To see an effects plot, click the **Effects** tab on the right side of the analysis view
after fitting a model.

The tab's bar has the display options on the left (the **Intervals** and **Legend** check boxes), and on the right
**Save as** (the plot as a PNG image, a PDF or an SVG file) and **Detach** (the plot in a resizable window). Below it,
the choices read like a sentence: **Effect of** [predictor] **and** [second axis] **by** [factor] **per** [random
group] [levels]. They are described in the sections below.

Choosing a predictor
~~~~~~~~~~~~~~~~~~~~

The **Effect of** drop-down lists all the predictors in the model:
categorical predictors (such as ``vowel`` or ``gender``), numeric predictors (such as
``duration`` or ``age``), and any smooth covariates (terms entered as ``s(...)``). Pick one
and the plot updates immediately.

For a **categorical predictor**, the plot shows one point per level with a vertical error
bar at each. For a **numeric predictor** (or a smooth), it shows a curve with a translucent
band around it. The curve is evaluated at 100 evenly-spaced values across the observed
range of the predictor.

Units and transformed variables
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

The axes show the :ref:`units <units>` of the variables ("Predicted F1 (Hz)", "Rate (syll/s)"). When the response or
the plotted predictor was transformed, for instance log durations computed with the Transform dialog, a **Scale of
transformed variables** switch appears under the controls: **Model** shows the variables as in the model (``log(ms)``),
and **Original** converts the predictions, their intervals and the values of the predictor back to the original
variable (Duration, in ms). Back-transformed predictions of a log-transformed response are geometric means, close to
medians rather than to arithmetic means; the caption says so. See :ref:`units`.

What "the others held fixed" means
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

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

Comparing levels of another factor: the **by** option
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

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

How to read the error band
~~~~~~~~~~~~~~~~~~~~~~~~~~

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
`Post-hoc tab`_), point by point: Student's *t* with :math:`n - p` degrees of freedom for a Gaussian model without
random effects, with Satterthwaite's degrees of freedom of that point's prediction for a Gaussian mixed model, with
:math:`n -` EDF degrees of freedom for a Gaussian model with smooth terms, and the standard normal distribution for the
other families and for Bayesian models. With few speakers, the *t* quantile of a Gaussian mixed model can be much
larger than 1.96: with 6 speakers in two groups, the interval of a group mean is 1.4 times as wide as with the
normal quantile.

Mixed-effects models
~~~~~~~~~~~~~~~~~~~~

For models with random effects (terms like ``(1|speaker)``), the default plot shows what is
called a **population-level prediction**: the predicted response for an "average" speaker,
in the sense that the random effects are set to zero. This represents what the model
expects on average across the population sampled, and is the right summary for a question
like *"How does F1 vary with vowel, in general?"*.

It is *not* the predicted value for any specific speaker. To see per-speaker predictions,
use the **per** control and its levels, described below.

The caption under the plot title says *"Population-level (random effects = 0)"* whenever
the population-level prediction is shown.

Conditional prediction: per-group curves
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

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

What conditional prediction means precisely
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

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

Exporting
~~~~~~~~~

Click **Save as** to save the current plot as a PNG image, a PDF document, or an SVG
vector graphic. PDF and SVG produce sharp output suitable for publication; PNG is convenient
for slides and web pages. **Copy as script**, in the same menu, puts on the clipboard a script that fits the model
again and draws the plot with :func:`plot`, to make the same figure in a script (see :ref:`plotting`).

.. _effects-gam:

Generalized additive models
~~~~~~~~~~~~~~~~~~~~~~~~~~~

For a GAM, the tab opens on the covariate of the first smooth term, drawn as a curve over
the range of the data.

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

When the tab is unavailable
~~~~~~~~~~~~~~~~~~~~~~~~~~~

The Effects tab shows a short explanatory message instead of a plot when it cannot build
one, for example when the source data cannot be found or when the model has no predictor
that can be used as a focal variable.

For use cases not covered by the GUI, see the :func:`predict`
function in the scripting reference, which exposes the same machinery with finer-grained
control (custom reference grids, link-scale output, joining the predictions back into a
dataset, and so on).



Diagnostics tab
---------------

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
  lag 1 suggests refitting with AR(1) residuals (see `Autocorrelated residuals: AR(1)`_).

When a Bayesian model is selected, two additional plot types, *Posterior Predictive Check*
and *Posterior Densities*, appear in the menu. Both are described in
`Diagnostics tab (Bayesian mode)`_ below.

As in the Explore tab, the points in the four residual / Q-Q plots are linked to the source
dataset or concordance the model was fitted on. **Left-clicking** a residual or quantile
point opens the source data table and selects the corresponding observation, which is
useful for identifying which rows produce unusually large residuals or sit at the extremes
of a Q-Q plot. Click-to-source is unavailable for analyses loaded from ``.phon-analysis``
files saved before this feature was introduced; in that case the cursor stays as a normal
arrow.


Scaled residuals
~~~~~~~~~~~~~~~~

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
:doc:`about/acknowledgements`). The steps are as follows:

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

.. note::

   **Interpreting the tests.** The tests have limited precision, and with another seed a
   borderline *p*-value may fall on the other side of .05. A single borderline-significant
   result should not be cause for concern. Instead, look at the overall picture: do the
   tests agree? Does the Q-Q plot show a clear pattern? Do the quantile lines of the plot
   against the predictions stay flat? A model without random effects, or with small groups,
   will typically show non-significant tests and a Q-Q plot with points along the diagonal
   when it is well specified; the converse does not hold, since the tests are conservative and
   do not look at the mean structure, and the dispersion test of a Gaussian, Student *t*, beta or
   negative binomial model cannot detect anything.

.. note::

   **Comparison with R.** Phonometrica's residuals are those of DHARMa 0.4.7's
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
   bootstrap), which assume independent residuals, where Phonometrica uses the simulated data
   sets (see above). For a mixed model with large groups DHARMa's two tests may therefore be
   significant where Phonometrica's are not. Phonometrica's x-axis of the plot against the
   predictions is DHARMa's (the fixed-effects predictions, ranked). The random number generators
   differ, so individual residuals and statistics are not expected to match between Phonometrica
   and R; they agree on average over seeds.

The **Save as** button saves the current diagnostic plot to a file (PNG, PDF, or SVG).


Explore tab
-----------

The **Explore** tab (exploratory data analysis, formerly *EDA*) lets you visualize your data before fitting a model.
Axes show the :ref:`units <units>` of the variables. It is
organized around four roles you can fill: a **plot type**, the **variables** that map to it,
the **overlay options** that customize what's drawn, and a **Customize dialog** for cosmetic
adjustments.

The tab's bar has **Refresh** (read the data again, after editing it in its table) and **Customize…** on the left, and
**Save as** (the plot as a PNG image, a PDF or an SVG file, or the summary as a CSV file) and **Detach** on the right.
**Copy as script**, in the **Save as** menu, puts on the clipboard the script that draws the plot with :func:`plot`,
with every choice of the tab: run it to draw the same plot, or change it to draw the plot for each speaker of a corpus
(see :ref:`plotting`).
Below it, a strip holds the choices: the plot type and the variables on the first row, the options of the current
plot type (bins, overlays, ellipses…) on a second row when it has any. When the tab is too narrow for all of them,
the rows wrap onto more lines (a label always stays with its menu).

Choosing a plot type
~~~~~~~~~~~~~~~~~~~~

The **Plot** menu, first in the strip of choices, selects what kind of chart to build:

- **Auto** (default) infers the chart from the variables you select. The original inference
  rules apply: Numeric × Numeric → scatter, Numeric × (none) → histogram, Categorical × Numeric
  → boxplot, Categorical × (none) → bar chart.
- **Histogram**, **Bar chart**, **Boxplot**, **Scatter** force a specific chart. If the
  selected variables don't fit (e.g. Histogram with a categorical X), a short hint appears
  below the plot — for instance, *"Histogram needs a numeric X; "survey" is categorical."* —
  and the variable combos stay populated so you can fix the selection without losing context.
- **Bar chart** counts the rows of each level of a categorical X. With **Y** set to a
  numeric variable, it shows instead the mean of Y for each level of X, with error bars
  (for instance, mean vowel duration by stress, grouped by condition).
- **Means** shows the mean of a numeric Y for each level of a categorical X, with error
  bars, and joins the means of each **Group** level with a line: the interaction plot of,
  for instance, vowel duration by stress × condition, or VOT by place × voicing. Unlike a
  boxplot (medians), it shows means; unlike **Proportion**, Y can be any numeric variable.
  The groups are slightly offset sideways so that their error bars do not overlap.
- **Proportion** shows, for each level of a categorical X, the proportion of a binary Y
  (two numeric values, such as 0 and 1: the larger counts as a success), with 95% Wilson
  intervals, one line per Group level.
- **Heatmap** shows the counts of the combinations of two categorical variables.
- **Formant chart** is a Scatter with axes reversed by convention (high values at the
  bottom-left, as in F1 × F2 plots), and the redundant Formant checkbox is hidden. Its
  **Chart** choice selects the formants: **F1 × F2** (the vowel chart: F2 across, F1 up),
  **F2 × F3** (F2 across, F3 up, e.g. for front rounded vowels such as French /y/ and /ø/,
  which differ from /i/ and /e/ mainly in F3), or **F1 × F2 × F3 (3D)**. The slots are
  renamed after the formants, and columns named F1, F2 and F3 (as in formant concordances)
  fill them automatically. Its **Scale** choice converts the frequencies to **Bark**
  (Traunmüller 1990) or **ERB**-rate (Glasberg & Moore 1990) before plotting: means,
  ellipses and the summary table are then computed on the converted values, and the axes
  say which unit they show.

  The **3D** chart draws F2 across, F1 up (both reversed) and F3 in depth, in a box with
  ticks on its front edges. **Drag** it to rotate it, and **double-click** to go back to
  the initial view; the view is kept when you change the variables, and exported figures
  show it as it is on screen. Group, Label and Means work as in 2D (each mean is labelled
  with its group's name), and so does **Pool by** (one point per group and pool level, at
  the mean of its rows; pooled points cannot be clicked). **Ellipsoids** draws the
  confidence ellipsoid of each group with at least 4 points, at the chosen level (the
  ellipsoid of the three formants' covariance, scaled by the χ² quantile with 3 degrees of
  freedom): its outline as seen from the current angle, lightly filled, with its three
  principal rings. Style, Facet and the axis ranges of Customize do not apply. A click on
  a point (without dragging) opens its row.
- **Trajectory** draws a numeric Y over time: f0 contours, formant trajectories, or any
  measure taken at several points of each token. Each token is a thin line (a *track*), and
  the mean (or median) track of each group is drawn on top with a 95% confidence ribbon. The X slot is
  renamed **Time**; with a concordance in long layout, it is set to *Time (normalized)* when
  that column exists, and each match is a track.

Switching the plot type clears every variable slot (X, Y, Group, Facet, Pool, Style, Label)
so prior selections from a different chart don't carry over and produce surprising results.
Any customization you set via the Customize dialog (see below) is also reset on type change.

Variables
~~~~~~~~~

Variable slots adapt to the active plot type:

- **X** and **Y**: the primary axes. Required by all plot types except Histogram, which
  takes only X, and Bar chart, which counts X's levels without Y and shows means of Y with
  it. **Boxplot** also takes a single numeric variable, in X or
  in Y, and then draws one box of its values; otherwise it needs a categorical X and a
  numeric Y.
- A numeric column that contains only 0s and 1s is accepted as a categorical variable by the
  plot types that need one (the X of a bar chart, a boxplot or a proportion plot, and both
  variables of a heatmap). **Auto** treats it as numeric.
- **Group**: split the data within each panel into colored subseries. Works for every
  plot type:

  - In **Histogram**, groups appear as overlaid translucent fills with their own legend.
  - In **Bar chart**, groups appear as side-by-side (dodged) sub-bars.
  - In **Boxplot**, groups appear as side-by-side boxes clustered by primary X level (or
    side by side in the middle of the plot for a single variable).
  - In **Scatter** / **Formant chart**, groups encode color (and, with Style, marker shape).

- **Facet**: split the plot into one panel per level of a categorical variable (small
  multiples). All four chart types support it. Group and Facet combine: facet by speaker,
  group by condition → overlaid histograms per speaker. By default panels are laid out
  near-square with a cap of four columns per row so each panel stays readable; you can
  override the column count via Customize.
- **Pool by** *(Scatter / Formant chart with Group set)*: average X and Y values within
  each (group, pool) cell before plotting — e.g. pool by speaker to get one point per
  speaker per vowel.
- **Style** *(Scatter / Formant chart with Group set)*: differentiate marker shape (and
  ellipse line style) by a second categorical variable. Color continues to encode Group.
- **Label** *(Scatter)*: render the value of a variable as text at each data point.
- **Series** *(Trajectory)*: the column that identifies each track, such as a token id: the
  rows that share a value form one track. With a concordance in long layout, the default,
  *(each match)*, makes one track of each match. With *(None)* on other data, no tracks are
  drawn, only the mean, and each row counts as one observation.

Overlay options
~~~~~~~~~~~~~~~

Which overlays are visible depends on the active plot type and the variable selection.

Histogram:

- **Bins**: histogram bin count (0 = automatic, using Sturges' rule).
- **Show**: **Bars** (the default), **Bars + density** or **Density**. *Bars + density*
  overlays a kernel density estimate on the bars, scaled to them: when Group is set, one
  curve is drawn per group, colored to match its bars and scaled to that group's count so
  curve heights match the matching group's bars. *Density* draws the density curves alone,
  filled, as densities (each of area 1, like ggplot2's ``geom_density()``): groups of very
  different sizes then compare by their shapes, and the curves extend a little beyond the
  data, as kernel densities do. The Y axis is then labelled *Density*, and **Bins** is
  hidden. When Facet is set, each panel gets its own curve(s), on shared axes.
- **Smoothing**: bandwidth adjustment factor for the density curves (1.00 = Silverman's
  rule of thumb).

Bar chart:

- **Bars** *(counts, with Group set)*: **Side by side** (the default), **Stacked** (the
  groups of each level of X on top of each other, so the height is the level's total), or
  **100 %** (stacked and rescaled to 100, showing the share of each group within each level
  of X, for instance the share of each variant of a variable for each speaker). Shares are
  written in the bars when they fit.
- **Error bars** *(means, with Y set)*: **95% CI** (the default; a Student *t* confidence
  interval of the mean), **± 1 SE** (standard error), **± 1 SD** (standard deviation), or
  **None**. The caption under the title says what they show (in a faceted plot, the title
  does). Bars of means start at 0 and go below it for negative means.

The legend of the groups is drawn to the right of the plot, so that it never hides a bar.

Means:

- **Error bars**: as for bars of means (above).

Boxplot:

- **Means**: mark the mean of each box with a red diamond.
- **Points**: draw every value as a point, spread sideways at random (the same way each
  time) so that they do not overlap; they are fainter when there are many. Outliers are
  among them. Every point can be clicked to open its source row (see below).
- **Violins**: draw the distribution of each box as a violin, a kernel density of its
  values (Gaussian, with Silverman's bandwidth, as R's ``bw.nrd0``) mirrored on both sides
  and trimmed to the range of the values, with a narrower box inside. Each violin is as
  wide as its slot where its density is highest, so that the shapes compare; the number of
  values is in the summary table and, with Points, in the points, which then stay within
  the violin's outline.

Scatter and Formant chart:

- **Regression line** *(Scatter)*: overlay an OLS regression line. Hidden for Formant
  charts where a global regression isn't meaningful.
- **LOESS** *(Scatter)*: overlay a LOESS smoother, for relations that are not straight
  lines (F2 by age, f0 by position in the utterance…): a local quadratic regression with
  tricube weights, as R's ``loess`` and ggplot2's ``geom_smooth()``, drawn with its 95%
  confidence band. With Group, each group gets its own curve, over the range of its own
  values; with Pool by, the curve follows the pooled points. **Span** is the fraction of the
  points in each local fit (0.75 by default, as in R): smaller values follow the data more
  closely, larger values smooth more. The fit and its standard errors are those of
  ``loess(y ~ x, span = s, degree = 2, surface = "direct", statistics = "exact")``.
  Hidden for Formant charts.
- **Means**: show the mean of each group as a marker.
- **Ellipses**: draw confidence ellipses around each group with an adjustable confidence
  level (default 68% ≈ 1σ for plain Scatter; 95% for Formant chart).
- **Formant** *(Scatter only)*: reverse both axes. Equivalent to choosing the Formant
  chart plot type but lets you toggle the convention on top of a plain Scatter setup;
  hidden when the type is already Formant chart.

Trajectory:

- **Bins**: the time points over which the mean is computed. With *Auto*, each distinct
  time value is a point when there are at most 50 of them (as when measurements are taken at
  fixed percentages of the duration); otherwise, the time range is split into 20 equal bins.
  A number sets the count of bins.
- **Align** *(needs series)*: *As is* plots the time values unchanged; *From onset* plots
  the time since the first point of each track, so tokens of different durations start
  together; *Normalized* rescales each track from 0 to 1, so they also end together.
- **Tracks** *(needs series)*: draw each track. Tracks are fainter when there are many of
  them, so the overall shape stays readable. Hovering over a track highlights it, with its
  measured points, and shows where it comes from (the file and start time of the match, or
  its Series value) and its group.
- **Smooth** *(on by default)*: draw the tracks and the mean as smooth curves through the
  measured points instead of straight segments. The interpolation is shape-preserving
  (monotone piecewise cubic, as R's ``splinefun(method = "monoH.FC")``): the curve goes
  through every measured point and never overshoots, so its peaks and valleys are at
  measured points. It only changes how the lines are drawn, not the values in the summary.
- **Line**: the central track of each group, drawn with its 95% confidence interval:

  - **Mean** (default): the interval is a Student *t* interval. Where only one track has a
    value, the mean is drawn without an interval.
  - **Median**: robust to tracking errors, such as pitch halving or doubling, which pull the
    mean towards them. The interval is the distribution-free interval between two order
    statistics, whose coverage is at least 95%; it needs at least 6 tracks at a time point.
  - **None**: tracks only.

  Both are computed over tracks, not over rows: at each time point, the values of a track
  are first averaged, then the mean or median of those values is taken. A token measured
  more densely thus weighs no more than the others. The axes always cover every value, so
  that stray tracks stay visible; to zoom in on the central track, set the Y range in
  **Customize…**, or turn **Tracks** off.

Raw formant charts (clouds with no overlay) are useful too — Mean and Ellipse default to
OFF when you switch to the Formant chart type. Enable them after you see the cloud if the
centroids and confidence ellipses would help.

Customize dialog
~~~~~~~~~~~~~~~~

The **Customize…** button in the Explore toolbar opens a dialog that overrides cosmetic and
layout aspects of the current plot:

- **Title**: replace the auto-generated title (e.g. *"F2 by gender"*).
- **X label**, **Y label**: replace the auto-generated axis labels (typically the variable
  names).
- **X range**, **Y range**: override the auto-fit range with explicit min/max. Both bounds
  must be set for the override to take effect; leaving either blank falls back to auto-fit
  on both axes. Inverted min/max are silently swapped. Comma decimal separators (e.g.
  *"1,5"*) are accepted alongside dot separators.
- **Facet columns**: number of panels per row in faceted layouts. 0 means auto (capped at
  4 for readability); any positive value is used as-is.

A **Reset** button clears all customizations. Customizations persist across variable
changes — if you re-pick X or Group, your title and labels remain — but reset automatically
on plot type change, since the auto-generated labels would no longer match the new chart.

Summary table
~~~~~~~~~~~~~

Below the plot, the **Summary** table shows descriptive statistics for the plotted variables: count,
mean, standard deviation, minimum and maximum, plus the quartiles (Q1, median, Q3) for box plots
and histograms. The quartiles are computed as for the boxes of the plot, by linear interpolation
between the two nearest values (type 7 in R).

The table follows the plot's groupings: when **Facet** is set, the statistics are computed
separately for each panel, and when **Group** is set, separately for each group within a panel (each box of a box plot, each overlaid histogram, each set of
dodged bars, each coloured group of a scatter plot, each proportion curve). The facet and group
levels appear as the first columns of the table. Like the plot, the table leaves out rows that
have no value for the Facet or Group variable (or for the Label, Style or Pool variable of a
scatter plot). The **Missing** column counts the rows that do not appear in the plot: for a
histogram, it is given for each panel and group (rows without a value for X); for the other
plots, it is a single total shown on the first row.

For a **Bar chart**, the table gives the bars: for each panel, level of X and group, the count
and its percentage (of the panel without Group; of the level of X with Group, as in 100 %
bars), or, for bars of means, the count, mean, standard deviation, standard error and 95%
confidence interval of the mean. A **Means** plot has the same table as bars of means.

For a **Trajectory** plot, the table gives the central track instead: for each panel, group
and time point (or bin centre), the number of tracks with a value there, then their mean,
standard deviation and 95% confidence interval, or their median, quartiles and 95% confidence
interval of the median.

The **Copy** and **Save as CSV…** buttons above the table copy it as tab-separated values or save it to a file.

The Explore plot can be **detached** into a resizable floating window with **Detach** in the toolbar. It can be
exported to PNG, PDF, or SVG via the **Save as** menu.


Navigating from a plotted point to its source row
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

Each plotted observation in the Explore tab is linked back to the row of the source dataset or
concordance it was drawn from. Hovering over a clickable point changes the cursor to a hand,
and **left-clicking** the point opens the source data table — switching to its tab if it is
already open, or creating a new tab otherwise — and selects, scrolls to, and highlights the
corresponding row. This is useful for inspecting outliers, suspicious points, or any
observation whose context you want to verify before refining the analysis.

Which points are clickable depends on the plot type:

- **Scatter** and **grouped scatter**: every plotted point is clickable. In a faceted
  scatter, points remain clickable within each panel.
- **3D formant chart**: every point is clickable, as long as the mouse does not move
  between press and release (dragging rotates the chart).
- **Trajectory**: a track is clickable anywhere along its line, and opens the row of its
  measured point nearest to the click. This makes it easy to find the token behind a stray
  track (for instance, a pitch or formant tracking error). The mean track is not clickable.
- **Box plot**: the outlier dots are clickable, and with **Points**, every point. The box
  body itself summarises many observations and has no single source row.
- **Histogram** and **bar chart**: not clickable. Each bin or bar aggregates many rows.
- **Pooled grouped scatter** (when a *Pool by* variable is set): not clickable. Each plotted
  point is the mean of *N* source rows, so there is no single observation to highlight.

If the source data table is open with an active filter and the clicked observation is hidden
by that filter, Phonometrica displays a brief notice; clear the filter from the data view's
toolbar to inspect the row.


Supported model types
---------------------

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

.. note::

   **Unified estimation via the Laplace approximation.** Phonometrica uses the Laplace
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
   ν is one of the hyperparameters integrated over (see `Estimation method`_), and its mean and interval come from the
   weighted points of that integration, on the scale of log ν. On models with random slopes and crossed random
   effects, ν can come out somewhat higher than Stan's estimate, because the Laplace approximation of the posterior of
   the hyperparameters is less accurate there. Given σ, ν and the random-effect standard deviations, the
   regression coefficients of a mixed model are approximated by a normal distribution whose covariance comes from the
   observed information (see `Estimation method`_). When ν is close to 2 their exact posterior has heavier tails than
   that approximation, and their credible intervals are then somewhat too narrow; a random intercept written
   ``s(g, bs=re)`` is corrected for it by importance sampling; in a mixed model the intervals of σ and ν themselves
   are then too narrow as well. Users who need precise uncertainty quantification for ν, or for the coefficients of a model with a
   very heavy-tailed response, are advised to verify the result with a sampler such as brms (see `What to expect of
   the approximation`_).


.. note::

   **Cross-checking a Student-t model in R.** The note above recommends confirming
   anything you intend to publish in R. **Export to R…** (see `Exporting an analysis to R`_)
   generates a script that takes care of everything described in this note. If you write
   the R code yourself, note that Student *t* needs a little more care than the other
   families, for three reasons.

   First, ``lme4`` does not offer a Student-t response at all. The reference implementation is
   `glmmTMB <https://CRAN.R-project.org/package=glmmTMB>`_, with ``family = t_family()``.

   Second, the two parameters are reported in different places, and one of them is easy to
   misread:

   .. code:: r

      m <- glmmTMB(f1 ~ vowel + (1 | speaker), data = d, family = t_family(), REML = FALSE)
      sigma(m)                              # the SCALE, directly comparable to Phonometrica's sigma
      unname(glmmTMB::family_params(m))[1]  # nu

   ``sigma(m)`` is the scale :math:`\sigma`, *not* the standard deviation of the residuals
   (which would be :math:`\sigma\sqrt{\nu/(\nu-2)}`), so it is compared against Phonometrica's
   :math:`\sigma` as-is. And :math:`\nu` is an *extra family parameter*, reachable only through
   ``family_params()``: it is not a coefficient of the dispersion submodel, and
   ``summary(m)$coefficients$disp`` does not exist for ``t_family``.

   Third, and most important in practice: **glmmTMB's** ``t_family`` **does not converge when the
   response is on a Hertz scale.** Free estimation of :math:`\nu` is poorly conditioned, and on
   a response whose standard deviation is in the tens or hundreds the optimizer typically
   reports ``false convergence (8)`` with a non-positive-definite Hessian, a ``NA``
   log-likelihood, and :math:`\nu` running off to :math:`10^{10}` or beyond. This is a property
   of that optimizer, not a disagreement between the two implementations, and it affects
   exactly the measurements phoneticians work with — formant frequencies and durations.

   The fix is exact rather than approximate, because the Student *t* is a location-scale
   family: fit on a standardized response :math:`z = (y - m)/s` and transform back.

   .. code:: r

      .m <- mean(d$f1); .s <- sd(d$f1)
      d$.f1_z <- (d$f1 - .m) / .s
      m <- glmmTMB(.f1_z ~ vowel + (1 | speaker), data = d,
                   family = t_family(), REML = FALSE)

   ================================  ==========================================
   Quantity                          Back-transform to the response scale
   ================================  ==========================================
   slopes :math:`\beta`              :math:`\beta \cdot s`
   intercept                         :math:`\beta \cdot s + m`
   standard errors                   :math:`\mathrm{SE} \cdot s`
   scale :math:`\sigma`              :math:`\sigma \cdot s`
   random-effect SDs                 :math:`\mathrm{sd} \cdot s`
   :math:`\nu`                       unchanged (invariant)
   log-likelihood                    :math:`\log L - n \log s`
   ================================  ==========================================

   On a dataset where ``t_family`` converges on both scales, so that the two can be compared
   directly, the back-transformed quantities agree with the raw-scale fit to about
   :math:`10^{-6}` relative for the coefficients and :math:`10^{-9}` for the log-likelihood.
   Since :math:`\nu` is invariant, the parameter that is hardest to pin down is also the one
   that needs no correction.

   Phonometrica's own validation suite compares all five of its Student-t test models against
   ``glmmTMB`` on a corpus dataset whose response happens to be on a standardized scale, and
   every reported quantity — coefficients, standard errors, variance components,
   :math:`\sigma`, :math:`\nu` and the log-likelihood — agrees to within
   :math:`2 \times 10^{-3}` relative.


Frequentist estimation method (ML/REML)
---------------------------------------

For frequentist Gaussian linear mixed models, Phonometrica offers a choice between
**maximum likelihood (ML)** and **restricted maximum likelihood (REML)**. **REML is the
default for Gaussian mixed models**, as in lme4 and lmerTest; ML is the method of every other
model without smooth terms. A request for REML for one of those (non-Gaussian families,
fixed-effects-only Gaussian models) is coerced to ML, and a note is attached to the model.

GAMs are the exception: for a model with smooth terms, the method is the criterion that selects
the smoothing parameters, REML by default whatever the family, or GCV/UBRE on request (see
`Smoothing parameters`_). Negative binomial, beta and Student *t* GAMs always use REML. Bayesian
GAMs start from the REML fit and then integrate over the smoothing parameters (see `Smooth terms
in Bayesian models`_).

To choose the method, open the **Fitting options** popup (|settings|) next to the
**Fit** button and use the **Method** dropdown. The dropdown is enabled when the current
family is Gaussian and the formula contains a random-effects term, where it starts on
**Restricted maximum likelihood**, and for any formula with smooth terms, where its choices
read **GCV / UBRE** and **REML** and it starts on REML. For negative
binomial, beta and Student *t* GAMs it shows REML, greyed out, since these always use it. In
any other configuration it is greyed out with a tooltip explaining why.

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
  12/10. This is why REML is the default, and why the Satterthwaite *t* tests (see `Tests of
  the fixed effects`_) are computed on the REML fit, as lmerTest's are.
- REML is the **default in lme4 and nlme** (and in lmerTest, which fits through lme4);
  glmmTMB's default is ML (``REML = FALSE``). Phonometrica's REML fits match lme4's
  numerically.
- ML is needed to **compare models with different fixed effects** by likelihood ratio tests,
  AIC or BIC: REML criteria from models with different fixed effects are not on the same
  scale. **Compare** refits REML fits by ML for such comparisons, as lme4's ``anova()``
  does (see `Model comparison`_ below).

**AIC and BIC of a REML fit** are computed from the REML criterion, with the fixed effects
counted among the parameters (lme4's convention: the number of parameters is that of the
fixed effects, plus the covariance parameters, plus the residual SD, under ML and REML
alike). They are comparable only between REML fits with the same fixed effects; to compare
fixed effects by AIC or BIC, use ML fits (or let **Compare** refit them).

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


Exporting an analysis to R
--------------------------

The models of an analysis can be exported to R all at once: click **Export to R…** in the
toolbar. Phonometrica writes a folder, by default next to the ``.phon-analysis`` file,
containing:

``data.csv``
   The data the models were fitted on: every row used by at least one model, and every
   column used by at least one model.

``fit.R``
   A commented R script with one block per model, which fits the model and prints its
   summary. Each block can be copied and run on its own after the script's "Data" section.

``phonometrica_estimates.csv``
   Phonometrica's estimates. After each model, ``fit.R`` prints the two sets of estimates
   side by side, and it ends with a summary for all the models. Untick **Include comparison
   with Phonometrica's estimates** if you only want the script.

``README.txt``
   What the files are, how to run the script, and how to read the comparison.

Open ``fit.R`` in RStudio and click **Source**, or run ``Rscript fit.R`` from the folder.
The script must run with the folder as its working directory.

The export has two uses. The first is **verification**: you can check *your own* analysis
against R, rather than relying on Phonometrica's test suite. The second is **handoff**: if
you prefer to do your statistics in R, you can keep Phonometrica for corpus management,
queries and acoustic measurements, and continue from a script that already works.

Which models can be exported
~~~~~~~~~~~~~~~~~~~~~~~~~~~~

=============================  ================  ======================================
Phonometrica family            Random effects    R function
=============================  ================  ======================================
``gaussian``                   none              ``lm()``
``gaussian``                   yes               ``glmmTMB(family = gaussian())``
``binomial``                   none              ``glm(family = binomial)``
``binomial``                   yes               ``glmmTMB(family = binomial)``
``poisson``                    none              ``glm(family = poisson)``
``poisson``                    yes               ``glmmTMB(family = poisson)``
``negbin``                     either            ``glmmTMB(family = nbinom2)``
``beta``                       either            ``glmmTMB(family = beta_family)``
``student``                    either            ``glmmTMB(family = t_family)``
any, with smooth terms         none, ``bs=re``   ``mgcv::gam()``
=============================  ================  ======================================

``glmmTMB`` is used for the negative binomial, beta and Student-t families even without
random effects, because Phonometrica fits every family with a dispersion parameter by the
same method as its mixed models. For the estimates and the log-likelihood of these families
without random effects, ``glmmTMB``, ``MASS::glm.nb`` and ``betareg`` give the same
maximum-likelihood fit. Their standard errors differ by convention: Phonometrica's are those of
``glm.nb`` (negative binomial: the expected information given :math:`\theta`) and ``betareg``
(beta: the joint expected information), and for Student *t* the observed information given
:math:`\sigma` and :math:`\nu`, while glmmTMB's come from the joint observed information, and
differ from them by up to about 1 % (more in small samples, see the table under `Models without
random effects`_). For mixed models of these families, and for binomial and Poisson mixed models,
glmmTMB is the like-for-like comparison of the standard errors too (both take them from the
Hessian of the Laplace log-likelihood in all the parameters), and, for negative binomial mixed
models, of the criterion itself: both use the observed curvature of the log-likelihood in the
Laplace approximation, whereas ``lme4::glmer.nb`` uses the expected one (its estimates differ
noticeably when there are few observations per group and θ is small). The scripts need ``glmmTMB`` 1.1.8 or later.
Mixed models are always fitted with the method Phonometrica used (ML or REML), whatever R's
default. For a Gaussian mixed model the script also fits the model with ``lmerTest::lmer()``
(if lmerTest is installed), prints its coefficient table, whose *t* tests use Satterthwaite's
degrees of freedom as Phonometrica's do, and compares those degrees of freedom with
Phonometrica's (``df`` in the comparison table): glmmTMB's own summary uses *z* tests.

Models with smooth terms (GAMs) are fitted with ``mgcv::gam()`` (``mgcv`` 1.9 or later, which
comes with R), with the families ``gaussian()``, ``poisson()``, ``binomial()``, ``nb()``,
``betar()`` and ``scat()``. Each smooth is written with its basis spelled out
(``s(duration, bs = "cr", k = 8)``, ``s(speaker, bs = "re")``), so that both programs build
the same basis, constraint and penalty. The script selects the smoothing parameters as
Phonometrica did: ``method = "GCV.Cp"`` (GCV for Gaussian models, UBRE for Poisson and
binomial) by default, and ``method = "REML"`` for a model fitted with REML and always for the
negative binomial, beta and Student-t families, whose extra parameter both programs estimate
jointly with the smoothing parameters.

Gaussian GAMs with AR(1) residuals are fitted with ``mgcv::bam(..., rho, AR.start,
discrete = FALSE)``, which gives the same fit as ``gam()`` on the transformed data, with
Phonometrica's ρ (also when Phonometrica estimated it). The series columns are exported with
the model; the script sorts the rows by series and time when the model was fitted that way,
rebuilds ``AR.start`` from the series column (or, for one series per concordance match, from
the rows where each match starts), and checks that it finds the same number of series.

Models that cannot be exported are left out, and the export dialog lists them, with the
reason, before anything is written; so do ``fit.R`` and the README. (If none of the models
can be exported, the button is greyed out and its tooltip says why.) A model is left out
in the following cases:

* **Bayesian fits.** No R package fits the same approximation with the same priors, so any
  script would agree on some quantities and not on others. That partial disagreement would
  be easy to misread as an error.

What the script does to match Phonometrica
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

Most apparent disagreements between two statistics programs come from the data and the
model specification, not from the estimation. ``fit.R`` rules these out explicitly:

* It fits each model on exactly the rows Phonometrica used. Models need not use the same
  rows: a row with a missing value in one of a model's columns is left out of that model
  only. Each block of ``fit.R`` therefore selects its model's rows the same way (the rows
  with no missing value in its columns), checks that it finds as many as Phonometrica used,
  and drops factor levels that do not occur in them. Note that Phonometrica fits models on
  the whole table, ignoring any filter applied in the table view; to analyse part of a
  dataset, create a new one with **Subset**.
* It gives every categorical variable its levels explicitly, with the reference level you
  chose first, so that coefficients mean the same thing in both programs.
* It reads categorical columns as text, so that codes such as ``01`` or ``308`` are not
  turned into numbers.
* It resets R's contrasts to treatment contrasts, in case your ``.Rprofile`` changes them.
  Phonometrica codes factors as R's ``model.matrix`` does (see `How a formula is read`_), so
  a formula without an intercept or without its lower-order terms, such as ``y ~ 0 + vowel``
  or ``y ~ vowel + vowel:duration``, has the same coefficients in both programs and is
  exported like any other.
* It prints with ``print()``, so that output appears whether the script is run with
  ``Rscript``, ``source()`` or RStudio's **Source** button.
* It keeps column names that are not valid R names (e.g. ``F1 (Hz)``), writing them between
  backticks in the formula. ``glmmTMB`` cannot use such a name for a random slope, and
  ``mgcv`` cannot use one anywhere in a formula with smooth terms, so in those cases the
  script uses a copy of that column under a valid name and says why.
* For the Student-t family, it fits the model to a standardized response and transforms the
  estimates back, because ``glmmTMB`` does not converge on a response in Hz (see the note
  on cross-checking a Student-t model in R, under `Supported model types`_). This
  transformation is exact.

Reading the comparison
~~~~~~~~~~~~~~~~~~~~~~

For each model, the comparison lists each quantity, with Phonometrica's value, R's value, their difference,
and the difference relative to the larger of 1 and R's value. For a coefficient, it also gives
the difference in units of R's standard error (``diff.in.se``), which is the scale on which a
difference matters for inference. The **status** column reads ``ok`` when the two agree within
the tolerance expected for this kind of model, and ``CHECK`` when they do not (GAMs add
``flat``, see below). A coefficient
always counts as agreeing when the two estimates are within 0.02 standard errors of each other:
for a coefficient close to zero this can be a large *relative* difference, but it changes
nothing about the conclusions.

* Fixed-effects linear and generalized linear models (``lm``, ``glm``) should agree to many
  digits.
* Mixed models, and the negative binomial, beta and Student-t families, are fitted by
  numerical optimization in both programs, so small differences are normal. Coefficients
  and standard errors should agree to three or four significant digits (the standard errors
  of non-Gaussian mixed models come from a finite-difference Hessian in both programs), except
  the standard errors of the negative binomial, beta and Student-t families without random
  effects, which glmmTMB computes from another information matrix (they differ by up to about
  1 %; see above).
  Log-likelihoods for non-Gaussian mixed models agree to about :math:`10^{-4}`. Random-effect standard
  deviations are the most sensitive quantity.
* For a GAM, the comparison covers the parametric coefficients and their standard errors,
  the effective degrees of freedom (EDF) and log10(smoothing parameter) of each smooth (one
  per level of a by-factor smooth), the log-likelihood and the family's extra parameters
  (σ, θ, φ, or σ and ν). The coefficients of the smooths' bases are not compared one by one:
  the EDF and smoothing parameter summarize them, and the two programs name them differently
  (``s(duration):a.1`` in Phonometrica, ``s(duration):vowela.1`` in ``mgcv``). AIC and BIC
  are compared for GCV/UBRE fits only, because for a REML fit ``mgcv`` counts an EDF
  corrected for smoothing-parameter uncertainty, which Phonometrica does not compute.
  *p*-values and degrees of freedom of the parametric terms are not compared: for a Gaussian
  REML fit with a random term, Phonometrica's use Satterthwaite's degrees of freedom and
  ``mgcv``'s :math:`n -` EDF (the script says so in a comment).

  A smoothing parameter is marked ``flat`` rather than ``ok`` or ``CHECK`` when it is not
  identified: the smooth is a straight line (or, for ``bs=re``, has zero variance), and any
  large value gives the same fit; its EDF is still compared. More generally, when the
  selection criterion is nearly flat over a range of values, the two programs can stop at
  different smoothing parameters. This happens most often for one level of a by-factor
  smooth, which has its own smoothing parameter: the EDF and smoothing parameter of that
  level then differ although both fits are valid, and the other smooths still agree. To see
  which solution is better, refit in R with Phonometrica's smoothing parameters (``sp =``
  in ``gam()``) and compare the criterion, ``m$gcv.ubre``.
* If R reports that its own fit did not converge, the script says so for that model: the differences then
  reflect R's fit, not Phonometrica's. This typically happens when a random-effect standard
  deviation is at or near zero. If Phonometrica itself flagged the model as weakly identified,
  the script repeats that warning.

The final summary gives, for each model, the number of values that agree and whether R's fit
converged. All comparisons are kept in the R data frame ``cmp``, with one row per value and a
``model`` column. If you find a ``CHECK`` you cannot
explain, please report it with the exported folder, which contains everything needed to
reproduce it.

From a script, use :func:`export_r` (see the scripting documentation).


Bayesian estimation
-------------------

Phonometrica supports approximate Bayesian inference as an alternative to frequentist
maximum-likelihood estimation. In Bayesian mode, the model reports posterior summaries
(posterior mean, credible intervals, probability of direction) rather than frequentist
*p*-values, and uses WAIC, LOO-IC and Bayes factors for model comparison instead of AIC/BIC.

To switch to Bayesian estimation, select **Bayesian** in the **Estimation** dropdown in the
model builder before clicking **Fit**. The model label in the Models panel will be marked with
**(B)** to distinguish Bayesian from frequentist fits.

.. _bayesian-range:

What to expect of the approximation
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

Bayesian fits are approximate Bayesian inference in the manner of INLA (Rue, Martino & Chopin,
2009): the coefficients and random effects are integrated out by a Laplace approximation, and the
variance and dispersion parameters are integrated over numerically (see `Estimation method`_). There
is no Markov chain Monte Carlo (MCMC). What this offers:

- **Speed.** Most models are fitted in seconds, and mixed models with several correlated random
  effects or tens of thousands of rows typically in under a minute (large GAMs with random smooths
  take longer), where a sampler needs minutes or hours. Building a model step by step, comparing
  models and checking how much the results depend on the priors (see `Priors`_) become practical.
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

- *Model comparison* (see `Model comparison (Bayesian mode)`_). WAIC and LOO-IC of non-Gaussian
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
  Bayesian GAMs with random smooths or difference smooths (see `Random smooths`_ and
  `Difference smooths`_), and Bayesian post hoc tables, which were checked against the fit, not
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
the hyperparameters, see `Estimation method`_), a posterior of the hyperparameters that does not
decay, separation, and the advisory warning about priors (see `Priors`_). A fit that is likely to
take two minutes or more (a non-Gaussian family with many correlated effects per group; Gaussian
models stay fast, but their integration degrades in the same way) says so before it starts, with
the number of variance and correlation parameters and the expected order of the time: in the
analysis view you can then cancel it, since a fit cannot be interrupted once started; a script
prints the note and goes on. In the Comparison tab, look at the reliability of LOO-IC (Pareto *k*,
or flagged observations), the observations with a large contribution to :math:`p_{\text{WAIC}}`,
and the notes on the Monte Carlo error of Bayes factors. Apart from the number of variance and
correlation parameters, these warnings concern a given fit and do not say which tier a model is in: a model of the
second tier can carry none of them. **Export to R…** does not write Bayesian models (see
`Exporting an analysis to R`_): to confirm a result with brms, export the frequentist fit of the
same model, which writes the data and the formula, and give ``brm()`` the priors listed in the
summary.


When to use Bayesian estimation
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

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


Priors
~~~~~~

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
  smooths of a **binomial GAM**, the prior is :math:`\mathrm{PC}(2.5, 0.05)` whatever the data (see
  the note below). The standard deviation of a smooth is on the scale of the response whatever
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

.. note::

   **Binomial GAMs.** A binary response has no scale of its own: on the logit scale, zeros and
   ones are replaced by ±6.9 to compute :math:`\mathrm{sd}(y_{\text{link}})`, which makes
   :math:`s` about 14 when a fifth of the responses are ones. As a prior on the standard
   deviation of a smooth, :math:`\mathrm{PC}(14, 0.05)` constrains almost nothing (a smooth
   with a standard deviation of 14 on the logit scale takes probabilities from one in a
   million to near certainty), and a small binary sample cannot make up for it, because a
   wiggly curve that separates zeros from ones keeps improving the likelihood. The smooths of a
   binomial GAM therefore get :math:`\mathrm{PC}(2.5, 0.05)`, the smallest scale used above,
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

**Customizing priors.** When you select Bayesian estimation, a **Priors** heading appears below the top bar; click
it to open the panel of priors (and again to close it). Each prior has an **Auto** checkbox (checked by default).
Uncheck it to enter custom values:

- *Slopes*: set the mean and standard deviation of the Normal prior applied to every
  slope, as given, in the units of the coefficients (it is not divided by the standard deviation
  of the predictor). The intercept keeps its automatic prior, at the means of the predictors; a
  script can set a prior on the intercept itself with ``set_fixed(prior, "Intercept", mean, sd)``.

  Priors attach to the columns of the design matrix (`How a formula is read`_ says what they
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

.. figure:: img/prior_comparison.png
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


.. note::

   **Prior-scale mismatch warning.** For identity-link families (Gaussian and Student *t*),
   the coefficients are on the scale of the response — hertz for formant data, milliseconds
   for durations. A prior that is reasonable on a standardized scale, such as
   :math:`\mathcal{N}(0, 10)`, is therefore extremely tight against coefficients in the
   hundreds: it shrinks them toward zero while the optimizer compensates by inflating the
   residual scale. The fit converges and the posterior summaries print without complaint, but
   the estimates are driven by the prior rather than by the data.

   After every Bayesian identity-link fit, Phonometrica checks for the two symptoms of this
   and attaches an advisory warning to the model when it finds either:

   * :math:`\sigma > 1.5 \times \mathrm{sd}(y)`. A healthy fit has
     :math:`\sigma < \mathrm{sd}(y)` — the residual spread after subtracting
     :math:`\mathbf{X}\hat{\boldsymbol{\beta}}` should be smaller than the total spread of
     *y*. When it is larger, the fixed effects are explaining less variance than a
     constant-mean fit would, which is only plausible when the prior dominates.
   * For Student *t* only: :math:`\nu` has converged to its upper bound, which signals that
     the fit has collapsed into an effectively Gaussian regime (with the residuals shrunk
     toward zero, the likelihood is maximised as :math:`\nu \to \infty`).

   The warning is advisory: the fit is returned either way. The remedy is normally to drop an
   explicit fixed-effects prior so that the data-scaled defaults apply
   (:math:`\mathcal{N}(0, 2.5\,\mathrm{sd}(y) / \mathrm{sd}(x))` for the slope of a numeric
   predictor :math:`x`), or to set a prior SD of a comparable order. Refitting the same model with **Frequentist** estimation is a reliable
   sanity check: if the Bayesian estimates diverge substantially from the frequentist ones,
   the prior is driving the result.

   This check is Bayesian-only. Frequentist fits never produce it, and a large
   :math:`\nu` in a frequentist Student-t fit carries no such warning — see the Student *t*
   entry under `Supported model types`_ for what a clamped :math:`\nu` means there.


Estimation method
~~~~~~~~~~~~~~~~~

Phonometrica uses INLA-style approximate Bayesian inference (Rue, Martino & Chopin, 2009),
not Markov chain Monte Carlo (MCMC). This section describes how each kind of model is approximated;
what this means for the results you can report is summarized in `What to expect of the
approximation`_. The approximation has limits of its own, which differ from those of MCMC: it is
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
when the data are separated (see `Separation`_): the likelihood then rules out one side, and the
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
each speaker (see the log-marginal likelihood in `Summary tab (Bayesian mode)`_), and the posterior of the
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
the other models, the GAM's is the more accurate: see `Summary tab (Bayesian mode)`_). Earlier versions located the hyperparameters at the joint mode of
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
(see `Smooth terms in Bayesian models`_).

.. note::

   **Optimizer dispatch.** The outer optimization over variance parameters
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
   effects. The optimizer used to take its steps in the units of the
   response. Fitted in kHz rather than in Hz, a model stopped
   :math:`3 \times 10^{-4}` below the maximum of its log-likelihood; with
   the response multiplied by 1000 it stopped 0.03 below it, and a model
   with a random slope and the response multiplied by a million stopped 7
   below it (:math:`\hat\nu` = 6.1 instead of 4.0), all without a warning.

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
   log-likelihood, :math:`10^{-12}` times its magnitude. (They used to be
   relative to the magnitude of the log-likelihood, which grows with the
   number of observations: with 30,000 observations a fit could stop
   :math:`3 \times 10^{-5}` below the maximum.) For non-Gaussian models, each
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
3. At each point, the posterior of the coefficients given :math:`\boldsymbol{\theta}_k` is the normal
   distribution described above.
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
three or more hyperparameters is that of Bayesian GAMs (see `Smooth terms in Bayesian models`_)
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
correction for both (see `Smooth terms in Bayesian models`_). The bounds of the interval of a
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

Earlier versions placed every point of the integration three standard deviations from the mode (a
central composite design) and summarized the hyperparameters as lognormal (or, for a correlation, by
its Fisher transform) from a handful of points, which put the posterior SDs of the coefficients
noticeably off with few groups or a binary response and the summaries of the group SDs further off;
and they summarized the dispersion parameters of models without random effects by a normal
approximation of their logarithm, whose interval was too narrow in small samples.


.. _bayesian-smooths:

Smooth terms in Bayesian models
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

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
rule, with a heavy-tailed component added (see `Estimation method`_). Compared with Stan sampling exactly the same model, posterior means agree to
within a tenth of a posterior standard deviation and posterior standard deviations to within
5%, for Gaussian, binomial, Poisson, negative binomial and Student *t* models.

.. note::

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

The standard deviation of a smooth is reported with the hyperparameters, as ``sd(s(x))``
(one row per level for a by-factor smooth, e.g. ``sd(s(x:a))``, and one per variable for a
tensor product smooth, e.g. ``sd(te(x*z))[x]``). It measures the part of the smooth that its
penalty controls, on the scale of the linear predictor: roughly, how far the curve departs
from a straight line, in the units of the response for a Gaussian model. A value close to
zero means a straight line; this is the model the default (penalized complexity) prior
shrinks towards. For a random-effect smooth ``s(g, bs=re)``, the row is the standard deviation
of the random effect, named as in a mixed model (``sd(Intercept|g)``).

The prior is the one set for **variance components** (see `Priors`_). Internally, the
standard deviation is the smoothing parameter λ under another name: it equals
*c*·σ/√λ for a Gaussian model and *c*/√λ otherwise, where the constant *c* (Sørbye & Rue,
2014) puts every smooth on the same scale, whatever its basis and number of knots, so that
one prior means the same thing for all of them.

.. note::

   The smooth-terms table of a Bayesian GAM (EDF and test) describes the fit at the posterior
   mode of the hyperparameters, on the logarithmic scale on which they are integrated. On that
   scale a smooth is never exactly a straight line, so a term whose EDF is 1 in a frequentist
   fit typically shows an EDF around 2 here, with a credible interval for its standard
   deviation that reaches down to almost zero. Read the interval, not the EDF, to judge
   whether a smooth is needed.


Summary tab (Bayesian mode)
~~~~~~~~~~~~~~~~~~~~~~~~~~~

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
  `Estimation method`_ and `Smooth terms in Bayesian models`_).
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
  hyperparameters of the integration (see `Estimation method`_):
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
  and of the smooths, the dispersion parameters) that the fit computes anyway to average over them (see `Estimation
  method`_). With one or two hyperparameters this integral is a quadrature, whose error is negligible. With three or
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
hyperparameters (see `Estimation method`_); for a Gaussian model without random effects,
sd(residual) has the mean and the equal-tailed interval of its posterior. For families with dispersion parameters, the table also
includes the posterior of :math:`\theta_{\text{NB}}`, :math:`\varphi_{\text{beta}}`, or
:math:`\sigma` and :math:`\nu` for Student *t*. For GAMs, it has one row for the standard
deviation of each smooth (see `Smooth terms in Bayesian models`_).

.. note::

   **Posterior mode, mean, and median.** For symmetric posteriors (typical with large
   samples), these three coincide. For small samples or skewed posteriors, they may differ.
   Phonometrica reports the posterior mean in the coefficient table (as does brms), but all
   three are stored internally and available via the scripting API. The posterior mode
   corresponds to the MAP (maximum *a posteriori*) estimate: the mode of the posterior for
   binomial and Poisson models without random effects; for models whose variance or
   dispersion parameters are integrated out, the mode of the coefficients at the posterior
   mode of those parameters (for a Gaussian model without random effects, at the mode of
   :math:`\log\sigma`).


Post-hoc tab (Bayesian mode)
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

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


Diagnostics tab (Bayesian mode)
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

The four plot types described in the main `Diagnostics tab`_ section work the same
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

.. note::

   Earlier versions of Phonometrica reported posterior predictive *p*-values for the
   residual tests in Bayesian fits. That layer has been removed: the test statistic it
   used was based on conditional PIT residuals against the posterior-mean BLUP, which
   carried a built-in upward bias on the KS statistic (false-positive rate above
   nominal even when the marginal residuals were clean). The current diagnostics avoid
   this asymmetry by using the same unconditional reference distribution for both
   estimation methods. The visual Posterior Predictive Check below replaces what those
   *p*-values were trying to communicate.


Posterior predictive check
^^^^^^^^^^^^^^^^^^^^^^^^^^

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

   **Cost.** The replicates are simulated when the plot is first displayed, which takes a
   fraction of a second for most models. The result is cached for the current model, so
   switching between the diagnostic plots does not retrigger the simulation.
   Refitting or selecting a different model invalidates the cache. An analysis saved by an
   earlier version may not hold everything the simulation needs: you are then asked to refit
   the model.

.. note::

   **What "200 draws" means here.** Posterior draws come from Phonometrica's approximation
   of the posterior, the one that the coefficient table summarises (see `Bayesian
   estimation`_ above), rather than from Hamiltonian Monte Carlo as in Stan or brms. For
   most models the visual overlay is indistinguishable from what brms produces for new
   speakers; for models with strongly non-Gaussian posteriors or boundary effects, brms
   with HMC may show a slightly more informative spread, but the qualitative reading rarely differs.


Posterior densities
^^^^^^^^^^^^^^^^^^^

The **Posterior Densities** plot shows the marginal posterior distribution of each
fixed-effect coefficient as a smooth density curve. Each curve summarises *all* the
information about that coefficient that the data and prior together provide —
including its mean, its credible interval, and any asymmetry — in a single picture.
The curves are drawn from the distribution that the coefficient table summarises: the mean,
the SD, the credible interval and pd of the table are those of the curve. For binomial and Poisson
models without random effects and for GAMs outside the Gaussian family, whose interval and pd
come from weighted draws (see `Summary tab (Bayesian mode)`_), the curve has the table's mean and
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


Model comparison (Bayesian mode)
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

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
models should be confirmed with a sampler before it is reported (see `What to expect of the approximation`_ and the
notes below).

Frequentist and Bayesian models cannot be compared in the same operation — if you select a
mix, Phonometrica will ask you to select only one type.

.. note::

   **Interpreting WAIC vs LOO-IC vs AIC.** WAIC and LOO-IC are both Bayesian information
   criteria that estimate out-of-sample predictive accuracy by averaging over the posterior.
   LOO-IC is generally preferred because its diagnostics (Pareto *k*, or the flagged observations)
   are a better guide to when it can be trusted. AIC uses the maximum-likelihood
   point estimate and does not account for prior regularization or parameter uncertainty.
   For large samples with weak priors and no random effects, all three criteria converge. For small samples or
   informative priors, LOO-IC and WAIC are preferred.

.. note::

   **New observations of the same speakers.** In a model with random effects, LOO-IC and WAIC estimate how well the
   model predicts a new observation *of a speaker who is already in the data* (or a word, or any other group), as in brms
   and loo. The effect of that speaker is known from the other observations, and it absorbs whatever distinguishes one
   speaker from another. A predictor that varies only between speakers, such as gender, age or dialect, therefore hardly
   changes these criteria, even when its effect is large: "no clear winner" does not mean that it has no effect. For such
   a predictor, look at its estimate and its credible interval. ``compare()`` and the Comparison tab say so in a
   note when two models with random effects differ in their fixed effects. The same holds for the AIC of a GAM with random
   smooths, but not for the AIC of a mixed model.

.. note::

   **How accurate a Bayes factor is.** Between Gaussian models, a Bayes factor is accurate up to the Monte Carlo error of
   the two log marginal likelihoods (a few hundredths when they are computed by sampling; nothing otherwise). So is a Bayes
   factor between models of other families without random effects, between binomial, Poisson or negative binomial models
   with one random term (the error of the Laplace approximation is corrected), and one between two mixed models with
   the same random effects, whose errors largely cancel. Between models with several random terms that differ in them
   (or beta and Student-*t* mixed models that differ in their random effects), the error of the Laplace approximation (see the
   log-marginal likelihood above) does not cancel: with binary data, or counts, and few observations per speaker, the
   factor for a random effect can be a few tenths too low. Writing the random intercepts ``s(speaker, bs=re)`` and
   ``s(word, bs=re)`` makes it accurate.

.. note::

   **Bayes factors depend on the priors.** The estimates of a model hardly change when a weak prior is made weaker, but
   its marginal likelihood goes down each time, because the prior spreads its mass over values that the data exclude. A
   Bayes factor for a predictor therefore depends on the prior of its coefficient: the wider it is, the more the factor
   favors the model without the predictor. The same holds for the standard deviation of a random effect. The default
   priors, which are wide and adapt to the scale of the data, are meant for estimation. Before you report a Bayes factor,
   choose the prior of the effect in question, say which one you used, and check the result with a narrower and a wider
   prior.


Tips
----

- Use the **Outcome** dropdown to match your response variable: Continuous for measurements
  (e.g. formant frequencies, durations), Continuous (robust) for measurements that may contain
  outliers or tracking errors, Binary for binary outcomes (e.g. correct/incorrect),
  Count or Overdispersed count for count data, or Proportion for values between 0 and 1
  (e.g. voicing ratios, coarticulation indices, rates of realization). If your proportion
  data include exact 0s or 1s, consider a small adjustment (e.g. squeezing toward 0.5 by
  a tiny amount) before fitting, or use Binary as an alternative.
- Start with a simple model and build up complexity. Use **Compare** to test whether
  additional terms improve the fit.
- Check the **Diagnostics** tab after fitting. Poor residual patterns suggest the model
  may need a different outcome type, additional predictors, or data transformation.
  For Bayesian fits, the **Posterior Predictive Check** plot is a quick eye-ball test
  of whether the response family captures the shape of your data — useful before
  trusting the coefficient table.
- For vowel formant plots, choose **Formant chart** as the **Plot** in the Explore tab. This reverses
  both axes (F1 × F2 convention) and renames the X / Y slots to F2 / F1 as a reminder. The
  legacy *Formant* checkbox is still available when the plot type is plain Scatter, for the
  occasional case where you want a formant-style scatter with custom overlays.
- When fitting a GAM with speaker or item effects, use ``s(speaker, bs=re)`` rather than
  a fixed effect for the grouping variable. This estimates the between-group variance and
  shrinks group estimates toward the population mean, reducing overfitting — especially
  when some groups have few observations. If the effect of a covariate varies by speaker,
  add a random slope: ``s(speaker, by=duration, bs=re)``.
- After fitting a model with a categorical predictor, switch to the **Post-hoc** tab to
  see which levels differ from each other. The Holm adjustment (default) controls the
  family-wise error rate while being more powerful than Bonferroni.
- For interaction models (e.g. ``F2 ~ frequency * group``), use **slopes of** in
  the Post-hoc tab to test whether the slope of a continuous variable differs across groups.
- For mixed-effects models, check **Show random effects** in the Summary toolbar to inspect
  the conditional modes (BLUPs) for each speaker, item, or other grouping factor. Large
  deviations from zero may indicate influential groups worth investigating.


Worked example: formant analysis with a mixed model
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

Suppose you have a concordance with formant measurements (F1, F2) for several vowels produced
by multiple speakers, along with metadata columns for *vowel*, *gender*, and *speaker*.

1. **Prepare the data**: in the concordance view, use **Metric column** to compute z-scores
   on F1 grouped by speaker, then filter out rows where the absolute z-score exceeds 3 to
   remove outliers. Click **Subset** to create a clean dataset.

2. **Open the analysis**: click **Analyze** in the concordance or dataset toolbar. The analysis
   view opens with the formula bar at the top and the column list on the left.

3. **Build the formula**: right-click on *F1* and choose *Set as response*. Double-click on
   *vowel* and *gender* to add them as fixed effects. Right-click on *speaker* and choose
   *Add as grouping factor* to add a random intercept ``(1|speaker)``. The formula bar now
   reads ``F1 ~ vowel + gender + (1|speaker)``.

4. **Fit the model**: make sure the Outcome dropdown is set to **Continuous** and click **Fit**.
   The Summary tab displays the fixed-effects coefficients, the random-effects variance, and
   goodness-of-fit statistics.

5. **Check diagnostics**: switch to the **Diagnostics** tab and select *Scaled Residuals vs Predicted*.
   The points should be scattered uniformly between 0 and 1 with no pattern, and the three
   quantile lines should stay flat. Check the residual tests below the plot: the uniformity and
   outlier tests should be non-significant if the model is well specified (the dispersion card
   has no verdict for a Gaussian model).

6. **Post-hoc comparisons**: switch to the **Post-hoc** tab and compare *vowel*. The first card shows the
   estimated marginal mean of F1 for each vowel; the second shows all pairwise contrasts with Holm-adjusted
   *p*-values.

7. **Compare models**: fit a second model without *gender* (``F1 ~ vowel + (1|speaker)``), then
   select both models in the Models panel and click **Compare…** to run a likelihood ratio test.

This same workflow applies to other response types: select **Binary** for a logistic model
of categorical outcomes, **Overdispersed count** for count data with extra variability (e.g.
frequency of schwa deletion per speaker), or **Proportion** for voicing ratios or similar
bounded continuous measures.


References
----------

- Albert, A. & Anderson, J.A. (1984). On the existence of maximum likelihood estimates in
  logistic regression models. *Biometrika*, 71(1), 1–10.
- Bates, D., Mächler, M., Bolker, B. & Walker, S. (2015). Fitting linear mixed-effects
  models using lme4. *Journal of Statistical Software*, 67(1), 1–48.
- Brooks, M.E., Kristensen, K., van Benthem, K.J., Magnusson, A., Berg, C.W., Nielsen, A.,
  Skaug, H.J., Mächler, M. & Bolker, B.M. (2017). glmmTMB balances speed and flexibility
  among packages for zero-inflated generalized linear mixed modeling. *The R Journal*, 9(2),
  378–400.
- Bürkner, P.-C. (2017). brms: An R package for Bayesian multilevel models using Stan.
  *Journal of Statistical Software*, 80(1), 1–28.
- Chung, Y., Rabe-Hesketh, S., Dorie, V., Gelman, A. & Liu, J. (2013). A nondegenerate
  penalized likelihood estimator for variance parameters in multilevel models.
  *Psychometrika*, 78(4), 685–709.
- Davison, A.C. & Hinkley, D.V. (1997). *Bootstrap Methods and their Application*. Cambridge
  University Press.
- Dunn, P.K. & Smyth, G.K. (1996). Randomized quantile residuals. *Journal of
  Computational and Graphical Statistics*, 5(3), 236–244.
- Ferrari, S.L.P. & Cribari-Neto, F. (2004). Beta regression for modelling rates and
  proportions. *Journal of Applied Statistics*, 31(7), 799–815.
- Gelman, A. (2006). Prior distributions for variance parameters in hierarchical models.
  *Bayesian Analysis*, 1(3), 515–534.
- Gelman, A., Hwang, J. & Vehtari, A. (2014). Understanding predictive information criteria
  for Bayesian models. *Statistics and Computing*, 24(6), 997–1016.
- Gelman, A., Jakulin, A., Pittau, M.G. & Su, Y.-S. (2008). A weakly informative default prior
  distribution for logistic and other regression models. *The Annals of Applied Statistics*,
  2(4), 1360–1383.
- Gelman, A., Meng, X.-L. & Stern, H. (1996). Posterior predictive assessment of model
  fitness via realized discrepancies. *Statistica Sinica*, 6(4), 733–760.
- Goodrich, B., Gabry, J., Ali, I. & Brilleman, S. (2024). rstanarm: Bayesian applied regression
  modeling via Stan. R package version 2.32.1, https://mc-stan.org/rstanarm/ (vignette *Prior
  Distributions for rstanarm Models*).
- Hartig, F. (2024). DHARMa: Residual diagnostics for hierarchical (multi-level / mixed)
  regression models. R package version 0.4.7. https://CRAN.R-project.org/package=DHARMa
- Henderson, C.R. (1975). Best linear unbiased estimation and prediction under a selection
  model. *Biometrics*, 31(2), 423–447.
- Holm, S. (1979). A simple sequentially rejective multiple test procedure.
  *Scandinavian Journal of Statistics*, 6(2), 65–70.
- Hörmann, W. (1993). The transformed rejection method for generating Poisson random
  variables. *Insurance: Mathematics and Economics*, 12(1), 39–45.
- Ionides, E.L. (2008). Truncated importance sampling. *Journal of Computational and Graphical
  Statistics*, 17(2), 295–311.
- Johnson, P.C.D. (2014). Extension of Nakagawa & Schielzeth's R²GLMM to random slopes models.
  *Methods in Ecology and Evolution*, 5(9), 944–946.
- Juárez, M.A. & Steel, M.F.J. (2010). Model-based clustering of non-Gaussian panel data based
  on skew-*t* distributions. *Journal of Business & Economic Statistics*, 28(1), 52–66.
- Kristensen, K., Nielsen, A., Berg, C.W., Skaug, H. & Bell, B.M. (2016). TMB: Automatic
  differentiation and Laplace approximation. *Journal of Statistical Software*, 70(5), 1–21.
- Kuznetsova, A., Brockhoff, P.B. & Christensen, R.H.B. (2017). lmerTest package: tests in
  linear mixed effects models. *Journal of Statistical Software*, 82(13), 1–26.
- Lange, K.L., Little, R.J.A. & Taylor, J.M.G. (1989). Robust statistical modeling using
  the *t* distribution. *Journal of the American Statistical Association*, 84(408), 881–896.
- Loader, C. (2000). Fast and accurate computation of binomial probabilities. Technical report,
  Bell Laboratories.
- Lenth, R.V. (2016). Least-squares means: the R package lsmeans.
  *Journal of Statistical Software*, 69(1), 1–33.
- Lewandowski, D., Kurowicka, D. & Joe, H. (2009). Generating random correlation matrices based
  on vines and extended onion method. *Journal of Multivariate Analysis*, 100(9), 1989–2001.
- McCullagh, P. & Nelder, J.A. (1989). *Generalized Linear Models* (2nd ed.). Chapman and Hall.
- Nakagawa, S. & Schielzeth, H. (2013). A general and simple method for obtaining
  R² from generalized linear mixed-effects models. *Methods in Ecology and Evolution*,
  4(2), 133–142.
- Nakagawa, S., Johnson, P.C.D. & Schielzeth, H. (2017). The coefficient of determination R² and
  intra-class correlation coefficient from generalized linear mixed-effects models revisited
  and expanded. *Journal of the Royal Society Interface*, 14(134), 20170213.
- Reiss, P.T. & Ogden, R.T. (2009). Smoothing parameter selection for a class of semiparametric linear
  models. *Journal of the Royal Statistical Society, Series B*, 71(2), 505–523.
- Rue, H., Martino, S. & Chopin, N. (2009). Approximate Bayesian inference for latent
  Gaussian models by using integrated nested Laplace approximations. *Journal of the Royal
  Statistical Society: Series B*, 71(2), 319–392.
- Searle, S.R., Speed, F.M. & Milliken, G.A. (1980). Population marginal means in the
  linear model: an alternative to least squares means. *The American Statistician*,
  34(4), 216–221.
- Simpson, D., Rue, H., Riebler, A., Martins, T.G. & Sørbye, S.H. (2017). Penalising model
  component complexity: a principled, practical approach to constructing priors. *Statistical
  Science*, 32(1), 1–28.
- Smithson, M. & Verkuilen, J. (2006). A better lemon squeezer? Maximum-likelihood regression
  with beta-distributed dependent variables. *Psychological Methods*, 11(1), 54–71.
- Self, S.G. & Liang, K.-Y. (1987). Asymptotic properties of maximum likelihood estimators and likelihood ratio
  tests under nonstandard conditions. *Journal of the American Statistical Association*, 82(398), 605–610.
- Sørbye, S.H. & Rue, H. (2014). Scaling intrinsic Gaussian Markov random field priors in
  spatial modelling. *Spatial Statistics*, 8, 39–51.
- Sóskuthy, M. (2017). Generalised additive mixed models for dynamic analysis in linguistics: a
  practical introduction. arXiv:1703.05339.
- Sóskuthy, M. (2021). Evaluating generalised additive mixed modelling strategies for dynamic
  speech analysis. *Journal of Phonetics*, 84, 101017.
- Stan Development Team. *Stan Reference Manual*, section "Cholesky factors of correlation
  matrices". https://mc-stan.org/docs/reference-manual/
- Stram, D.O. & Lee, J.W. (1994). Variance components testing in the longitudinal mixed effects model.
  *Biometrics*, 50(4), 1171–1177.
- Tierney, L. & Kadane, J.B. (1986). Accurate approximations for posterior moments and
  marginal densities. *Journal of the American Statistical Association*, 81(393), 82–86.
- Vehtari, A., Mononen, T., Tolvanen, V., Sivula, T. & Winther, O. (2016). Bayesian leave-one-out cross-validation
  approximations for Gaussian latent variable models. *Journal of Machine Learning Research*, 17(103), 1–38.
- Vehtari, A., Gelman, A. & Gabry, J. (2017). Practical Bayesian model evaluation using
  leave-one-out cross-validation and WAIC. *Statistics and Computing*, 27(5), 1413–1432.
- Vehtari, A., Simpson, D., Gelman, A., Yao, Y. & Gabry, J. (2024). Pareto smoothed importance sampling.
  *Journal of Machine Learning Research*, 25(72), 1–58.
- Venables, W.N. & Ripley, B.D. (2002). *Modern Applied Statistics with S* (4th ed.). Springer.
- Watanabe, S. (2010). Asymptotic equivalence of Bayes cross validation and widely
  applicable information criterion in singular learning theory. *Journal of Machine Learning
  Research*, 11, 3571–3594.
- Wieling, M. (2018). Analyzing dynamic phonetic data using generalized additive mixed modeling:
  a tutorial focusing on articulatory differences between L1 and L2 speakers of English.
  *Journal of Phonetics*, 70, 86–116.
- Wood, S.N. (2003). Thin plate regression splines. *Journal of the Royal Statistical Society, Series B*,
  65(1), 95–114.
- Wood, S.N. (2004). Stable and efficient multiple smoothing parameter estimation for generalized
  additive models. *Journal of the American Statistical Association*, 99(467), 673–686.
- Wood, S.N. (2006). Low-rank scale-invariant tensor product smooths for generalized additive
  mixed models. *Biometrics*, 62(4), 1025–1036.
- Wood, S.N. (2011). Fast stable restricted maximum likelihood and marginal likelihood estimation
  of semiparametric generalized linear models. *Journal of the Royal Statistical Society, Series
  B*, 73(1), 3–36.
- Wood, S.N. (2013a). On p-values for smooth components of an extended generalized additive
  model. *Biometrika*, 100(1), 221–228.
- Wood, S.N. (2013b). A simple test for random effects in regression models. *Biometrika*,
  100(4), 1005–1010.
- Wood, S.N. (2017). *Generalized Additive Models: An Introduction with R* (2nd ed.).
  CRC Press.
- Wood, S.N., Pya, N. & Säfken, B. (2016). Smoothing parameter and model selection for general
  smooth models. *Journal of the American Statistical Association*, 111(516), 1548–1563.
- Zhang, J. & Stephens, M.A. (2009). A new and efficient estimation method for the generalized Pareto
  distribution. *Technometrics*, 51(3), 316–325.


.. |save| image:: ../icons/save.svg
    :height: 16px
    :width: 16px

.. |help| image:: ../icons/circle-help.svg
    :height: 16px
    :width: 16px

.. |settings| image:: ../icons/settings.svg
    :height: 16px
    :width: 16px
