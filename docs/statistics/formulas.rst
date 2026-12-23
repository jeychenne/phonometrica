.. _stat-formulas:

Formulas
========

A model is specified by a formula, whose syntax is that of R: the response is on the left of the tilde, and the predictors are on
the right, separated by ``+``. For example, ``F1 ~ Vowel + Duration`` models the first formant as a function of the vowel and its
duration.

.. _stat-fixed-effects:

Fixed effects
-------------

In the following table, *a* and *b* are categorical variables (*factors*), and *x* and *z* are numeric variables (*covariates*).

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Formula
     - Model
   * - ``y ~ a + b``
     - Effects of *a* and *b*, without an interaction
   * - ``y ~ a * b``
     - Effects of *a* and *b* and their interaction, i.e. ``y ~ a + b + a:b``
   * - ``y ~ a + a:b``
     - Effect of *b* within each level of *a*
   * - ``y ~ a + a:x``
     - One slope of *x* for each level of *a*
   * - ``y ~ 0 + a``
     - One mean for each level of *a*, without an intercept (``y ~ a - 1`` is equivalent)
   * - ``y ~ 0 + a:b``
     - One mean for each combination of *a* and *b*
   * - ``y ~ x + offset(z)``
     - Effect of *x*, with the variable *z* added to the predictor with a coefficient of 1

The terms ``a:b`` and ``b:a`` are equivalent, and a term that is written twice is only counted once. The operator ``:`` takes
precedence over ``*``.

.. _stat-offset:

An offset is added to the predictor as it is, and it must therefore be on the scale of the link. In a model of counts, for example, use
the logarithm of the duration or of the number of words in each observation, not the duration or the number itself. If the link is a
logarithm or a logit, a warning is displayed when the offset spans more than 20 units, i.e. a factor of about 500 million. The
estimates of such a model should not be interpreted, even if it converged: with an offset of this size, those of a Bayesian negative
binomial model with smooth terms, in particular, can be far from the posterior distribution. Correct the offset and fit the model again.

Functions such as ``log(x)`` are not allowed in a formula. Instead, create a column that contains the transformed
variable (see :ref:`Transformations <transform>`) and use this column in the model. The operators ``^``, ``/`` (except in random
effects) and ``%in%`` are not supported either, nor is the removal of a term with ``-``. In each case, an error message describes
the problem.

Smooth terms, such as ``s(x)``, are described in :ref:`stat-generalized-additive-models`.

.. _stat-random-effects:

Random effects
--------------

Random effects account for the fact that observations from the same speaker, the same word or any other group are not
independent. They are written in parentheses, with the grouping factor after the vertical bar:

.. list-table::
   :header-rows: 1
   :widths: 46 54

   * - Formula
     - Model
   * - ``y ~ a + (1 | speaker)``
     - Random intercept: the mean response varies between speakers
   * - ``y ~ a + (1 + a | speaker)``
     - Random intercept and random slope: the effect of *a* varies as well, and may be correlated with the intercept
   * - ``y ~ x + (1 | speaker) + (0 + x | speaker)``
     - Random intercept and random slope of the covariate *x*, without a correlation between them
   * - ``y ~ a + (1 | speaker) + (1 | word)``
     - Crossed random effects for speakers and words
   * - ``y ~ a + (1 | school/class)``
     - Nested random effects: classes within schools

The last formula is equivalent to ``(1 | school) + (1 | school:class)``. This notation is necessary if the same label is used in
several groups (e.g. if each school has a *Class 1*). If all the labels are different, ``(1 | school) + (1 | class)`` specifies
the same model. The notation ``||`` of lme4 is not supported.

.. _stat-uncorrelated-effects:

Effects that are written in separate terms are not correlated. This notation is only suitable for covariates, however. In a term
without an intercept, a factor has one column for each of its levels, and these columns add up to the intercept:
``(0 + a | speaker)`` is therefore the same model as ``(1 + a | speaker)``, with correlated effects, and
``(1 | speaker) + (0 + a | speaker)`` contains the random intercept twice. Since the variances of the two terms cannot be
distinguished in this case, Phonometrica refuses the model and displays an error. The same error is displayed if an effect is
repeated in two terms of the same grouping factor, as in ``(1 + x | speaker) + (0 + x | speaker)``.

In order to remove the correlation between the intercept and the effect of a factor *a* with two levels, :ref:`recode <data-tables>`
the factor as a column *x* that contains 0 for the reference level and 1 for the other level. The factor remains in the fixed
part, and the new column is used in the random part: ``y ~ a + (1 | speaker) + (0 + x | speaker)``. If the factor has more than two
levels, each contrast needs a column and a term of its own. It must be noted that the absence of a correlation depends on the
coding of the column. With the values 0 and 1, the random intercept is the deviation of a speaker at the reference level, whereas
with −0.5 and 0.5 it is the deviation of this speaker's mean over the two levels.

Random slopes can be used with predictors in any unit: the same model is obtained whether a duration is expressed in seconds or
in milliseconds. Note that these terms cannot be combined with smooth terms. In a GAM, use ``s(speaker, bs=re)`` instead (see
:ref:`Random intercepts and slopes <re-or-bar>`).

.. _how-a-formula-is-read:

Interpretation of formulas
--------------------------

Since formulas are interpreted in the same way as in R, a given formula specifies the same model in both programs. The
following rules are worth keeping in mind.

Numeric and categorical variables
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

A predictor is numeric if all its values are numbers, and categorical otherwise. As a result, a factor whose levels are coded as
1, 2, 3... is treated as a covariate. To avoid this, use labels such as ``c1`` and ``c2``. This rule does not apply to a grouping
factor, which is always treated as a set of groups: ``(1 | Speaker)`` has the expected meaning even if the speakers are identified
by numbers. By contrast, ``s(Speaker, bs=re)`` requires text labels, as does a speaker that is used as a fixed effect.

If a few values in an otherwise numeric column are not numbers (at most 10%), the model is not fitted and the offending values
are listed. They are usually typing errors, numbers with a decimal comma or unknown codes for missing values. If the variable
is in fact categorical, choose a reference level for it (*Set reference level...*) and it is treated as a factor.

Missing values
~~~~~~~~~~~~~~

Rows in which a variable of the model is missing are ignored. Empty cells and the codes ``NA``, ``nan``, ``NaN``,
``undefined`` and ``--undefined--`` are treated as missing values (the last two are used by Praat). Infinite values, by
contrast, raise an error. Since each model ignores its own missing values, two models may be fitted to different observations, in
which case they cannot be :ref:`compared <stat-model-comparison>`.

Coding of factors
~~~~~~~~~~~~~~~~~

By default, each level of a factor is compared with the reference level (*treatment contrasts*). In ``F1 ~ Vowel``, for
instance, the intercept is the mean of the reference vowel, and each coefficient is the difference between another vowel and
this one. If the formula has no intercept, the coefficients of the first factor are the means of its levels instead.

More generally, a factor is coded with contrasts in a term if the model also contains this term without the factor. Thus, in
``F1 ~ Vowel + Vowel:Duration``, there is one slope of the duration for each vowel, because there is no main effect of the
duration.

Redundant coefficients
~~~~~~~~~~~~~~~~~~~~~~

If some coefficients cannot be determined from the data, the model is not fitted, and a message describes the problem and its
likely cause. The most common causes are the following:

- a combination of levels that does not occur in the data (e.g. a vowel that never occurs in a given context, in
  ``Vowel * Context``);
- a factor nested in another one (e.g. speakers and dialects, both as fixed effects: speakers should be a random effect);
- a constant or duplicated predictor;
- an interaction without its main effects, such as ``y ~ a:b``: use ``y ~ a * b`` or ``y ~ 0 + a:b``.

In this situation, R fits the model and reports some of the coefficients as ``NA``.
