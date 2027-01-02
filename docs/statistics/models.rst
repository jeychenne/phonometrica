.. title:: Mixed-effects models and regression
.. meta::
   :description: Linear, robust, logistic, count and beta regression in Phonometrica, with or without random effects, with an R-style formula.

.. _stat-models:

Regression and mixed models
===========================

This page presents the families of models that are available in Phonometrica, the tests of the fixed effects, the choice between
ML and REML, and the warnings that may accompany a model.

.. _stat-model-families:

Model families
--------------

The **Outcome** menu determines the statistical family of the model. All the families can be used with or without random effects,
and with smooth terms (see :ref:`stat-generalized-additive-models`).

.. list-table::
   :header-rows: 1
   :widths: 26 34 40

   * - Outcome
     - Family and link
     - Response
   * - **Continuous**
     - Gaussian, identity
     - Any numeric variable
   * - **Continuous (robust)**
     - Student *t*, identity
     - Any numeric variable
   * - **Binary**
     - Binomial, logit
     - Values 0 and 1, or a text variable with two values
   * - **Count**
     - Poisson, log
     - Non-negative integers
   * - **Overdispersed count**
     - Negative binomial, log
     - Non-negative integers
   * - **Proportion**
     - Beta, logit
     - Numbers strictly between 0 and 1

If the response is not suitable for the family, the model is not fitted and an error message describes the problem. All the
families other than the Gaussian call for a few additional remarks.

**Binary responses.** If the response is a text variable, the first value in alphabetical order is coded as 0, unless you choose
another reference level. The coefficients are expressed on the logit scale (log-odds). The data must contain one row per
observation: aggregated data, such as 7 realizations out of 10, are not supported.

**Counts.** The Poisson family assumes that the variance is equal to the mean. Since linguistic counts often vary more than
this, the negative binomial family adds a parameter :math:`\theta`, such that the variance is :math:`\mu + \mu^2/\theta`.
A small :math:`\theta` indicates strong overdispersion. If the data are not overdispersed, :math:`\theta` reaches its upper
limit (:math:`10^6`) and a warning recommends the Poisson model, which is simpler.

These two families are intended for counts without a fixed maximum. If each occurrence is one of two possible outcomes, such as the
deletion or the realization of a schwa, use the **Binary** outcome with one row per observation instead. If the counts come from
recordings of different lengths, add the logarithm of the duration as an :ref:`offset <stat-offset>`.

**Proportions.** The beta family (Ferrari & Cribari-Neto, 2004) is appropriate for continuous proportions, such as the proportion of a fricative that is
voiced. It does not allow values of exactly 0 or 1. If there are any, a common solution is to compress the data slightly
with :math:`(y(n - 1) + 0.5)/n`, where :math:`n` is the number of observations (Smithson & Verkuilen, 2006). Values that are
very close to 0 or 1 are used as they are, but they dominate the estimates, since the logarithm of :math:`y` or of
:math:`1 - y` is then large. A warning is displayed if a response is within :math:`10^{-8}` of 0 or 1: if these values are zeros
or ones that were recorded with rounding, compress the data in the same way.

**Robust regression.** The Student *t* distribution has heavier tails than the normal distribution (Lange et al., 1989). As a result, extreme values,
such as formant tracking errors, have less influence on the estimates. The parameter :math:`\nu` (degrees of freedom) is
estimated from the data and controls the weight of the tails: a value below 10 indicates a substantial departure from normality,
whereas a very large value indicates that a Gaussian model is sufficient. :math:`\nu` is restricted to the interval [2, 1000],
and a warning is displayed if it reaches either limit.

.. _stat-tests-of-the-fixed-effects:

Tests of the fixed effects
--------------------------

Each coefficient is tested with a Wald test, i.e. its estimate is divided by its standard error. The reference distribution
depends on the model:

.. list-table::
   :header-rows: 1
   :widths: 40 60

   * - Model
     - Reference distribution
   * - Linear model
     - *t* with :math:`n - p` degrees of freedom (as ``lm`` in R)
   * - Gaussian mixed model
     - *t* with Satterthwaite's degrees of freedom (as ``lmerTest``)
   * - Gaussian GAM
     - *t* (see :ref:`Tests of the parametric terms <gam-parametric-tests>`)
   * - Any other model
     - Standard normal, i.e. a *z* test (as ``glm`` and ``glmmTMB``)

Satterthwaite's method takes the number of groups into account. This is important if the number of speakers is small: with 12
speakers and a predictor that varies between speakers, a *z* test at the 5% level typically rejects a true null hypothesis in 7%
to 10% of cases, as opposed to about 5% with this method. No such correction exists for the non-Gaussian families, whose
*p*-values are approximate, and usually too small, if there are few speakers or few observations.

In a non-Gaussian mixed model, the likelihood is approximated with Laplace's method by default, as in ``glmer`` and
``glmmTMB``. The approximation is accurate in most cases. However, if the response is binary and there are few observations per
speaker, the standard deviation of the random effects is underestimated (see :ref:`laplace-approximation`). The likelihood can
then be computed by :ref:`adaptive quadrature <adaptive-quadrature>` instead, and a warning indicates the models for which this
is advisable.

The computation of the standard errors and of the degrees of freedom is described in :ref:`technical-standard-errors`.

.. _stat-maximum-likelihood-and-reml:
.. _stat-when-to-use-reml:
.. _stat-output-and-reproducibility:

Choice between ML and REML
--------------------------

Gaussian mixed models can be estimated by restricted maximum likelihood (REML, the default) or by maximum likelihood (ML). The
method can be chosen in the **Fitting options** menu (|settings|).

Maximum likelihood tends to underestimate the variance of the random effects, and therefore the standard errors of the fixed
effects, especially if the number of speakers is small. REML reduces this bias, which is why it is the default in Phonometrica, as
it is in ``lme4``. As a rule, you should report the REML fit.

On the other hand, models that differ in their fixed effects cannot be compared on the basis of REML fits. You do not need to
change the method yourself, however: when you compare such models, they are automatically refitted by ML for the comparison (see
:ref:`Comparison of REML fits <compare-reml>`). Likewise, the AIC and BIC of two REML fits should only be compared if their fixed
effects are identical.

In a model with smooth terms, REML refers to the method used to estimate the
:ref:`smoothing parameters <stat-smoothing-parameters>`. All the other models are estimated by maximum likelihood.

In a script, use the option ``fit_method``:

.. code:: phon

   var m_reml = fit("F1 ~ Gender + (1 | Speaker)", ds)                      # REML, the default
   var m_ml = fit("F1 ~ Gender + (1 | Speaker)", ds, fit_method = "ML")

.. _adaptive-quadrature:

Adaptive quadrature
-------------------

The Laplace approximation evaluates the contribution of each speaker to the likelihood at a single point, namely the most
likely value of the random effect of this speaker. *Adaptive Gauss–Hermite quadrature* evaluates it at several points, the
*nodes*, which are placed around this value. The result becomes exact as the number of nodes increases, and the Laplace
approximation is the special case of a single node. This method corresponds to the argument ``nAGQ`` of ``glmer``.

Quadrature is available for binomial, Poisson and negative binomial models with one random term that has a single effect per
group, such as ``(1 | speaker)``. It is mostly useful for binary responses with few observations per speaker. In simulated data
with 60 speakers and 4 observations per speaker, the standard deviation of the speakers obtained with the Laplace approximation
was 8% lower on average than the one obtained by quadrature, and the standard error of a predictor that varies between speakers
was 5% lower. With 20 observations per speaker, both differences were about 1%.

The number of nodes is chosen with **Quadrature nodes** in the **Fitting options** menu (|settings|), or with the option
``quadrature`` in a script:

.. code:: phon

   var m = fit("Realized ~ Position + (1 | Speaker)", ds, "binomial", quadrature = 25)

In most cases, 25 nodes are sufficient. After the fit, the result is verified against a rule with 101 nodes, and a warning is
displayed if the number of nodes is too small. This may happen if most speakers give the same response in all their
observations, in which case 51 nodes or more may be required. The computation time increases with the number of nodes.

A model fitted with the Laplace approximation is verified in the same way, provided that quadrature is available for it. If the
estimates are expected to change by more than half a standard error with quadrature, a warning recommends fitting the model
again with 25 nodes or more. Since standard errors decrease as the number of speakers increases, a given error of the
approximation matters more in a large sample. In simulated binary data with two observations per speaker, the warning was
displayed for a few data sets with 30 speakers and for nearly all of them with 120 speakers. With four observations per
speaker, it was never displayed with 30 speakers, and in most cases with 120. With eight, it was never displayed, even with 240
speakers. The warning concerns the estimates as a whole. In most cases, the standard deviation of the random effect is the
estimate that changes the most, followed by the standard errors of the coefficients.

It must be noted that the log-likelihood of a model fitted by quadrature is not comparable with that of a model fitted with the
Laplace approximation, since the two methods do not have the same error. If a :ref:`comparison <stat-model-comparison>` contains
mixed models of both kinds, it gives neither a likelihood ratio test nor a ranking by AIC or BIC for these models. All the mixed
models of a comparison should therefore be fitted by quadrature, preferably with the same number of nodes. In addition, a model
fitted by quadrature cannot be :ref:`exported to R <stat-exporting-an-analysis-to-r>`, since the exported script fits mixed
models with ``glmmTMB``, which only offers the Laplace approximation.

.. _stat-fit-warnings:

Warnings
--------

The warnings raised by a model are displayed in its summary. The most common ones are described below.

.. _stat-singular-fits:

Boundary (singular) fit
~~~~~~~~~~~~~~~~~~~~~~~

With few speakers or few items, the standard deviation of a random effect may be estimated as zero, or the correlation between two
random effects as ±1. Such a fit is legitimate, but the random-effects structure is more complex than the data can support, and
the inference about the effects concerned is fragile. The warning names these effects. Depending on the case, remove the
effect, or remove the correlation by writing the slope in a separate term: ``(1 | speaker) + (0 + x | speaker)`` for a covariate
*x* (see :ref:`Random effects <stat-uncorrelated-effects>` if the slope is that of a factor). It must be noted that a model
without the correlation is not the model that was fitted, in which the correlation is ±1 and not zero. It is therefore advisable to
choose a simpler structure that can be justified on linguistic grounds, and to check that the conclusions about the fixed effects
do not depend on this choice.

.. _separation:
.. _separation-mixed:

Separation
~~~~~~~~~~

Separation occurs if a predictor, or a combination of predictors, perfectly predicts the response in part of the data: for
example, if schwa is always realized in a given context, or if all the counts are 0 in a level of a factor. The maximum
likelihood estimate of the corresponding coefficient is then infinite, and its estimate, its standard error and its *p*-value
are meaningless.

Phonometrica detects this situation in binomial, Poisson and negative binomial models, with or without random effects. The warning
lists the coefficients that cannot be estimated; the other coefficients remain valid. There are three possible solutions:

- merge the level concerned with another one, if this is linguistically justified;
- remove the term from the model;
- use :ref:`Bayesian estimation <stat-bayesian-models>`, since the prior keeps the coefficient finite. The result
  then depends partly on the prior.

It should be pointed out that a speaker whose responses are all identical does not cause separation, since speakers are a
random effect. If all the speakers of a *group* give the same response, on the other hand, the effect of the group cannot be
estimated.

Inaccurate Laplace approximation
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

In a binomial, Poisson or negative binomial model with a single random effect per group, this warning indicates that the
estimates would change by more than half a standard error if the likelihood were computed more accurately. Fit the model again
by :ref:`adaptive quadrature <adaptive-quadrature>`, with 25 nodes or more.

Lack of convergence
~~~~~~~~~~~~~~~~~~~

If the model did not converge, the best estimates have not been found and the results should not be interpreted. Try the
following solutions, in this order: simplify the random effects, check that the outcome is appropriate, and increase the
**Maximum iterations** in the fitting options.

.. _stat-models-without-random-effects:

Goodness of fit
---------------

For a linear model, R² is the proportion of the variance of the response that is explained by the model. Adjusted R² takes the
number of coefficients into account. For a mixed model, Phonometrica reports the *marginal* R², which represents the variance
explained by the fixed effects alone, and the *conditional* R², which also includes the random effects (Nakagawa &
Schielzeth, 2013).

For the families other than Gaussian, these proportions must be interpreted with caution. In a model with a logit or log link, they
are calculated on the scale of the link, with a residual variance that depends on the family, and they do not describe the
variance of the observed probabilities or counts. In a Student *t* model, the residual component is the square of the scale
:math:`\sigma`, as in a Gaussian model. Since the variance of the residuals is larger than :math:`\sigma^2` (it is equal to
:math:`\sigma^2\nu/(\nu - 2)`, and is infinite if :math:`\nu = 2`), R² is an index based on the scale in this case, and not
the proportion of the variance of the response that is explained by the model.

R² is always calculated with respect to the mean of the response. For a formula without an intercept, R uses zero instead,
which yields a larger value that cannot be compared with that of other models.


.. |settings| image:: ../../icons/settings.svg
   :width: 16px
   :height: 16px
