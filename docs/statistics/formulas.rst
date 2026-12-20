.. _stat-formulas:

Formulas
========

Phonometrica uses R-style formula syntax. The left-hand side is the response variable, and
the right-hand side lists the predictors separated by ``+``.

.. _stat-fixed-effects:

Fixed effects
-------------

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

These are the models R fits for the same formulas: see :ref:`How a formula is read <how-a-formula-is-read>` below for the
rules, which follow R's.

.. _how-a-formula-is-read:

How a formula is read
---------------------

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

.. _stat-random-effects:

Random effects
--------------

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

   If the levels of the inner factor are unique (no two schools have a *Class 1*), ``(1 | school) + (1 | classroom)`` is also
   a nested model. Otherwise, use one of the two forms above: without them, the classes that share a label would be treated as
   one class.

You can combine fixed effects with smooth terms, or fixed effects with random effects.
To combine smooth terms with grouping structure, use ``s(group, bs=re)`` (see :ref:`Random intercepts and slopes <re-or-bar>`).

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

.. _separation-mixed:

**Separation.** Separation (see :ref:`Separation <separation>`) is a property of the response and of the fixed effects, and random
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
