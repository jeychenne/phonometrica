.. _stat-formulas:

Formulas
========

A model is specified by a formula, whose syntax is that of R: the response is on the left of the tilde, and the predictors are on
the right, separated by ``+``. For example, ``F1 ~ Vowel + Duration`` models the first formant as a function of the vowel and its
duration.

.. _stat-quoted-names:

Names of variables
------------------

Most names are written as they are, without quotes, as in ``F1 ~ Vowel + Duration``. This is the case of all names that start with a
letter and only contain letters, digits, ``_`` and ``.``, such as ``F1``, ``Speech_rate`` or ``Durée``.

Any other name must be written between single quotes, in particular if it contains spaces or parentheses:

.. code-block:: text

   'F1 (Hz)' ~ Vowel + 'Speech rate' + (1 | 'Speaker ID')

The quotes are added automatically when you build the formula from the :ref:`list of columns <stat-columns-panel>`.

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

.. _stat-transformed-variables:

Functions are not calculated in a formula: ``log(Duration) ~ Vowel`` displays an error message. Instead, create a column that contains
the transformed variable: right-click the variable in the list of columns and choose *Transform...* (see
:ref:`Transformations <transform>`). By default, the new column is named after the calculation, for example ``log(Duration)``. Since
this name contains parentheses, write it between single quotes:

.. code-block:: text

   'log(Duration)' ~ Vowel + (1 | Speaker)

Here, ``'log(Duration)'`` is simply the name of a column whose values have already been calculated. If this column does not exist, the
model cannot be fitted.

R users should know that the operators ``^`` and ``%in%`` are not supported, nor is the removal of a term with ``-``
(except ``- 1``, which removes the intercept). The operator ``/`` is only allowed in the grouping factor of a random
effect, where it indicates nesting, as in ``(1 | school/class)`` (see below). In all other cases, an error message is displayed.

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

.. _stat-coding-of-factors:

Coding of factors
~~~~~~~~~~~~~~~~~

A factor with *k* levels is represented by *k* − 1 coefficients. Their meaning depends on the coding of the factor, which can be
one of the following:

- **Treatment contrasts** (the default): each level is compared with the reference level. The intercept is the mean of the reference
  level, and each coefficient is the difference between another level and this one.
- **Sum contrasts** (also known as *deviation coding*): each level is compared with the mean of all the levels. The intercept is the
  mean of the means of the levels, each of which has the same weight regardless of its number of observations, and each coefficient
  is the deviation of a level from this mean. The deviation of the reference level is not displayed: since the deviations add up to
  zero, it is minus the sum of the others.

To choose the coding, right-click the factor in the list of variables and use *Set contrasts...*. In a script, use the option
``contrasts`` of the function :func:`fit`.

As an example, suppose that the mean F1 is 750 Hz for *a*, 300 Hz for *i* and 330 Hz for *u*, so that the mean of the three vowels
is 460 Hz. The model ``F1 ~ Vowel`` has the following coefficients:

.. list-table::
   :header-rows: 1
   :widths: 40 30 30

   * - Coefficient
     - Treatment contrasts
     - Sum contrasts
   * - Intercept
     - 750 (*a*)
     - 460 (mean of the vowels)
   * - *i*
     - −450 (*i* − *a*)
     - −160 (*i* − mean)
   * - *u*
     - −420 (*u* − *a*)
     - −130 (*u* − mean)

With sum contrasts, the deviation of *a* is −(−160 − 130) = 290 Hz. In the R-style text, the coefficients of the two codings are
named ``Vowel[i]`` and ``Vowel[i-mean]`` respectively.

The two codings describe the same model: the fitted values, the predictions, the marginal means and the :ref:`post-hoc tests
<stat-post-hoc-tests>` are identical. The choice of a coding is therefore a matter of interpretation. It is mostly relevant if
the factor is involved in an interaction. In ``F1 ~ Vowel * Gender``, the coefficient of *i* is the following:

- with treatment contrasts, the difference between *i* and *a* for the reference level of *Gender* only (a *simple effect*);
- if *Gender* has sum contrasts, the effect averaged over the two genders (a *main effect* in the sense of an analysis of variance).

It must be noted that the meaning of the coefficients of *Vowel* depends on the coding of the *other* factor. In order to
interpret all the coefficients as main effects, use sum contrasts for every factor of the interaction. A numeric predictor that
interacts with a factor should also be centered, since the coefficients of the factor are its effects when this predictor is zero.
The coding of an interaction also affects the usual variance inflation factors, but not those of Phonometrica
(see :ref:`stat-collinearity`).

With either coding, the :ref:`tests of the terms <stat-tests-of-the-terms>` in the summary of the model assess each factor
as a whole, on average over the other factors.

.. note::

   In a mixed model that is fitted by REML, the REML criterion, and therefore the log-likelihood, AIC and BIC that are displayed, depend on
   the coding, as in R. When :ref:`models are compared <stat-model-comparison>`, Phonometrica refits them by ML if their codings
   differ.

Some terms need one coefficient per level instead. If the formula has no intercept, the coefficients of the first factor are the
means of its levels, regardless of the coding. More generally, a factor is coded with contrasts in a term if the model also
contains this term without the factor. Thus, in ``F1 ~ Vowel + Vowel:Duration``, there is one slope of the duration for each
vowel, because there is no main effect of the duration. Similarly, the coding of a factor has no effect on the smooth terms of a
GAM.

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
