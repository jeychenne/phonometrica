.. title:: GAMs for formant tracks and pitch contours
.. meta::
   :description: Model formant tracks and pitch contours with generalized additive models (GAMs), random smooths and difference smooths, without writing R code.

.. _stat-generalized-additive-models:

Generalized additive models
===========================

In a linear model, the effect of a numeric predictor is a straight line. This is rarely appropriate for dynamic data: the formants of
a vowel or the pitch contour of a phrase follow curves whose shape is not known in advance. Generalized additive models (GAMs)
estimate such curves from the data by means of *smooth terms*.

.. screenshot:: stat-gam
   :alt: The predicted F1 over time for three vowels, with confidence bands

   The formant tracks predicted by a GAM, one curve per vowel.

This page assumes that you are familiar with :ref:`mixed models <stat-models>`. For an introduction to GAMs in phonetics, see Sóskuthy (2017), as well as Wieling
(2018) and Sóskuthy (2021), whose models can be fitted in Phonometrica. The implementation follows that of the R package
``mgcv`` (Wood, 2011, 2017): when you report a GAM, please cite Wood (2017) in addition to Phonometrica.

A complete example
------------------

Suppose that a concordance in long layout contains the F1 of several vowels, measured at regular intervals in each token. The
following formula is a reasonable model of these data:

.. code:: text

   F1 ~ Vowel + s(Time, by=Vowel) + s(Time, Speaker, bs=fs)

It contains three terms: the mean F1 of each vowel (``Vowel``), one curve per vowel (``s(Time, by=Vowel)``), and one curve per speaker,
which represents individual variation (``s(Time, Speaker, bs=fs)``). We recommend that you proceed as follows:

1. Fit the model and open the **Effects** tab to look at the curves.
2. In the **Diagnostics** tab, choose the **Residual ACF** plot. If the residuals are autocorrelated, which is usually the case
   with such data, add an :ref:`AR(1) model <ar1-residuals>`.
3. Check in the summary that the EDF of each smooth is not too close to its maximum, as described below.

.. _stat-basis-types:

Smooth terms
------------

.. list-table::
   :header-rows: 1
   :widths: 42 58

   * - Term
     - Meaning
   * - ``s(x)``
     - One curve
   * - ``Vowel + s(x, by=Vowel)``
     - One curve per vowel
   * - ``Vowel + s(x) + s(x, by=Vowel)``
     - One curve for the reference vowel, and the difference between this curve and that of each other vowel
   * - ``s(x, Speaker, bs=fs)``
     - One curve per speaker, as a random effect
   * - ``s(Speaker, bs=re)``
     - Random intercept for each speaker
   * - ``s(Speaker, by=x, bs=re)``
     - Random slope of *x* for each speaker
   * - ``te(x, z)``
     - One surface, for two numeric variables
   * - ``s(x) + s(z) + ti(x, z)``
     - The same surface, divided into two main effects and their interaction

Most of these terms can also be added from the list of columns. Right-click a numeric column and choose *Add as smooth* for the splines and the tensor products, or a categorical column and choose
*Add smooth for grouping* or *Add smooth for random slope in...* for the terms with ``bs=re``. The random smooths (``bs=fs``) must be typed in the formula.

A smooth is a combination of simple functions, the number of which is given by the argument ``k`` (10 by default, and 9 for each
curve of a :ref:`random smooth <random-smooths>` in its default form). The larger the value of ``k``, the more complex the curve can be. This value is
only an upper limit, since the model includes a penalty that prevents the curve from being more complex than necessary. The actual
complexity is expressed by the *effective degrees of freedom* (EDF). For a smooth of one variable such as ``s(Time)``, the EDF lies
between 1, which corresponds to a straight line, and ``k`` − 1. These limits are different for tensor products and random smooths.

If the EDF of such a smooth is close to ``k`` − 1, increase ``k``, for example with ``s(Time, k=20)``. A value that is too large only
makes the computation slower, whereas a value that is too small may conceal part of the pattern.

Conversely, ``k`` cannot exceed the number of distinct values of the variable. If F1 was measured at only 7 points in each vowel, for
instance, the default value is too high and an error message is displayed: use ``s(Time, k=7)`` or less.

In the summary, the *p*-value of a smooth indicates whether the curve differs from a flat line. In a model with one curve per vowel,
it does *not* indicate whether the curves differ from each other. To answer this question, use difference smooths or
:ref:`compare two models <compare-gams>`.

A smooth is centered on zero: it describes the shape of the curve, not its height. For this reason, the factor in ``by`` must also be
included as a fixed effect, as in ``Vowel + s(Time, by=Vowel)``. The *Add as smooth* command adds it automatically. Conversely, do not
include a numeric variable both as a fixed effect and as a smooth, as in ``Time + s(Time)``: the smooth already contains the
linear effect, and the model is not fitted.

.. _difference-smooths:

Difference smooths
------------------

Difference smooths test whether the curves of two levels have a different shape. To obtain them, include the smooth twice, without
and with ``by``:

.. code:: text

   F2 ~ Vowel + s(Time) + s(Time, by=Vowel)

In this model, ``s(Time)`` is the curve of the reference vowel, for example *a*, and the summary contains a term such as
``s(Time):Vowel[i-a]`` for each of the other vowels, which represents the difference between its curve and that of *a*. If this term is
significant, the two curves differ in shape. The difference in height is expressed by the coefficient of ``Vowel``.

In R, this model requires an *ordered factor*, which you do not need to create in Phonometrica. If a formula contains several smooths
of the same variable with different factors, as in ``s(Time, by=Language) + s(Time, by=Condition)``, the first one
provides one curve per level, and the second one the differences between the conditions.

.. _numeric-by:

If the variable in ``by`` is numeric and coded as 0 and 1, the smooth represents the difference in height *and* in shape between the two
groups (a *binary difference smooth*):

.. code:: text

   F2 ~ s(Time) + s(Time, by=IsNasal)

In this case, the variable must not be included as a fixed effect. More generally, a numeric variable in ``by`` is multiplied by the
smooth, so that its effect changes over time.

.. _stat-random-intercepts-and-slopes:
.. _re-or-bar:

Random intercepts and slopes
----------------------------

In a formula with smooth terms, random effects are written with ``bs=re`` instead of the notation ``(1 | Speaker)``, and the two
notations cannot be combined:

.. list-table::
   :header-rows: 1
   :widths: 50 50

   * - Mixed model
     - GAM
   * - ``(1 | Speaker)``
     - ``s(Speaker, bs=re)``
   * - ``(0 + x | Speaker)``
     - ``s(Speaker, by=x, bs=re)``
   * - ``(1 | Speaker) + (1 | Word)``
     - ``s(Speaker, bs=re) + s(Word, bs=re)``

The correlation between intercepts and slopes cannot be estimated in a GAM. If a model does not contain any curve, use the usual
notation. You should not compare the AIC of the two forms, since their likelihoods are defined differently.

.. _random-smooths:

Random smooths
--------------

Speakers do not only differ in the height or in the slope of their trajectories, but also in their shape. A *random smooth*
accounts for this by assigning a curve to each speaker:

.. code:: text

   F2 ~ Vowel + s(Time) + s(Time, by=Vowel) + s(Time, Speaker, bs=fs)

Random smooths are strongly recommended for dynamic data. Without them, differences between speakers may be interpreted as differences
between conditions: in the simulations of Sóskuthy (2021), models that only contained random intercepts and slopes
found a spurious difference in 26% to 92% of cases.

The following points should be noted:

- A random smooth already contains a random intercept. Do not add ``s(Speaker, bs=re)``. This only applies to the default form: the
  version with cubic splines, which is described below, has different penalties. In both cases, the model displays a note if the
  two terms are combined.
- To allow the effect of a factor to vary between speakers, add a random difference smooth:
  ``s(Time, Speaker, bs=fs) + s(Time, Speaker, by=Vowel, bs=fs)``.
- Random smooths for speakers and for words can be combined: ``s(Time, Speaker, bs=fs) + s(Time, Word, bs=fs)``.
- Since there are ``k`` coefficients for each speaker, such models take longer to fit. If necessary, reduce ``k``, for instance to 5.

The term ``s(Time, Speaker, bs=fs)`` is equivalent to ``s(Time, Speaker, bs="fs", m=1)`` in ``mgcv``, which is the form used in the
tutorials. With ``xt=cr``, the curves are cubic splines instead. This version should not be used if the model contains a
variable that differs between speakers, such as their dialect, because the standard error of its effect is then too small (see
:ref:`validation-gam`). The default form of ``mgcv`` (``m=2``) is not available, since its results depend on the order of the rows.

.. _tensor-smooths:

Interactions between numeric variables
--------------------------------------

A tensor product represents the joint effect of two numeric variables as a surface. For instance, the effect of time on F2 may depend
on the duration of the vowel:

.. code:: text

   F2 ~ Vowel + te(Time, Duration)

The variables can be in different units. The argument ``k`` applies to each variable (5 by default), and ``k=c(8, 5)`` sets a
different value for each of them. Since the number of coefficients is the product of these values, they should remain small. As with
``s()``, ``by=Vowel`` provides one surface per vowel.

A term ``te(Time, Duration)`` includes the main effects of both variables and cannot be combined with ``s(Time)``. In order to
determine whether the two variables interact, use ``ti()``, which only contains the interaction:

.. code:: text

   F2 ~ Vowel + s(Time) + s(Duration) + ti(Time, Duration)

.. _ar1-residuals:

Autocorrelated residuals
------------------------

Successive measurements in a trajectory are not independent: if F1 is higher than predicted at one point, it is generally also higher
at the next one. A model that ignores this autocorrelation treats each measurement as new information, and its *p*-values are
therefore much too small. The usual solution is to model the correlation between consecutive residuals, :math:`\rho`, with a
first-order autoregressive process, or AR(1).

When the formula contains a smooth term, the **AR(1) residuals** section appears below it. Click it to display the settings:

- **Residuals**: choose *Estimate rho (profile REML)* to estimate the correlation from the data, or *Fixed rho* to specify it
  yourself.
- **Series column**: the column that identifies each trajectory, such as the number of the token. In a concordance in
  long layout, leave this setting on *(none)*: each match is a series. For any other data table, always choose a column, since all
  the rows form a single series otherwise.
- **Time column**: the column that determines the order of the rows within each series. It is not needed to fit the model if the data
  are already sorted, but Phonometrica uses it to detect gaps in the series (see below).

If the column instead contains *TRUE* in the first row of each series, as is customary in R, check **Column marks series starts**.

After the fit, display the **Residual ACF** plot again in the **Diagnostics** tab. The correlation at lag 1 should now be close to zero.

AR(1) residuals are only available for frequentist models with a Gaussian family and at least one smooth term. Missing measurements
within a series are ignored, i.e. the measurements before and after the gap are treated as consecutive, as in ``mgcv``. If the gaps are
long, as is the case when a pitch contour is interrupted by an unvoiced interval, the standard errors and the *p*-values may no longer be
reliable. When a time column is selected, Phonometrica therefore displays a warning if some series have gaps. It also displays a warning if
a series contains several rows with the same time, which usually indicates that the series column does not identify each trajectory.

In a script, use the options ``rho``, ``series`` and ``time`` of :func:`fit`:

.. code:: phon

   var m = fit("F1 ~ Vowel + s(Time, by=Vowel)", data, "gaussian", rho = "auto", series = "Token", time = "Time")
   print(m.rho)

.. _stat-smoothing-parameters:

Smoothing parameters
--------------------

The penalty on the complexity of each curve is controlled by a smoothing parameter, which is estimated from the data. The method is
selected in the **Fitting options**:

- **REML** (the default) is recommended in general.
- **ML** allows the comparison of models with different fixed effects. Phonometrica uses it automatically when you
  :ref:`compare GAMs <compare-gams>`.
- **GCV / UBRE** is the default in ``mgcv``, but it sometimes produces curves that are too complex. It is only available for the
  Gaussian, binomial and Poisson families.

If the summary reports that the standard deviation of a random effect is zero, the model is valid, but this term is not necessary.
If a binomial or Poisson model reports :ref:`separation <separation>`, reduce ``k`` or the number of smooth terms.

.. _gam-parametric-tests:

Tests of the parametric terms
-----------------------------

In a Gaussian GAM estimated by REML, the coefficients of the parametric terms (e.g. ``Vowel``) are tested in the same way as in a mixed
model, with Satterthwaite's degrees of freedom if there is a random effect. This takes into account the fact that the effect
of a variable such as dialect depends on the number of *speakers*, not on the number of measurements. Since ``mgcv`` does not apply this
correction, its *p*-values for such variables are smaller, and often too small.

The correction is not available for the other families, nor for models estimated by ML or GCV. If there are fewer than 30 speakers,
a note indicates that the tests of the variables that differ between speakers should be interpreted with care.

.. seealso::

   :ref:`technical-gam` describes the bases, the estimation of the smoothing parameters and the tests.
   :ref:`stat-gams-and-mgcv` lists the differences from ``mgcv``.
