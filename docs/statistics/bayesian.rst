.. _stat-bayesian-models:

Bayesian models
===============

All the types of models available in Phonometrica can be estimated in a Bayesian framework. The result is then a *posterior
distribution* for each parameter, which combines the data with prior knowledge and describes the plausible values of the parameter.
To fit a Bayesian model, set **Estimation** to **Bayesian** and click **Fit**. The formulas are the same as for frequentist models.

.. screenshot:: stat-bayesian
   :alt: The headline numbers and the fixed effects of a Bayesian mixed model

   The report of a Bayesian mixed model.

.. _stat-when-to-use-bayesian-estimation:

Uses of Bayesian estimation
---------------------------

With a reasonable amount of data and the default priors, the Bayesian and the frequentist estimates are usually very close. Bayesian
estimation is particularly useful in the following situations:

- you want to make direct statements about the parameters, such as "the probability that the effect is positive is 0.99";
- there are few speakers, few observations, or :ref:`separation <separation>`, in which case the priors stabilize the estimates;
- you have prior knowledge, for instance from an earlier study, that you want to include in the model.

.. _bayesian-range:

Reliability of the approximation
--------------------------------

Programs such as Stan and ``brms`` estimate Bayesian models by drawing a large number of samples from the posterior distribution, which
may take minutes or hours. Phonometrica calculates an approximation of this distribution instead, with a method similar to INLA (Rue,
Martino & Chopin, 2009). Most models are fitted in a few seconds, and fitting the same model twice gives the same results.
The accuracy of the approximation, however, depends on the model.

.. list-table::
   :header-rows: 1
   :widths: 24 76

   * - Recommendation
     - Models
   * - **Report as they are**
     - Models without random effects; models with one random term and up to three correlated effects, or with crossed terms up to
       ``(1 + x | Speaker) + (1 | Word)``; GAMs with random intercepts. In the negative binomial, beta and Student *t* families,
       up to two correlated effects per term
   * - **Confirm important results**
     - Models with a more complex random structure; GAMs with random smooths or difference smooths; Student *t* models with
       :math:`\nu` close to 2; separated data; standard deviations of crossed random effects in beta and Student *t* models,
       and in models of binary data or counts in which two terms both have few observations per level; comparisons of
       non-Gaussian models with crossed random effects
   * - **Use another program**
     - Models with many correlated random effects per speaker (more than four or so)

For the models in the first group, the estimates were compared with exact results or with Stan: the posterior means differ by a small
fraction of a posterior standard deviation, and the standard deviations by a few percent at most (see :ref:`stat-validation`).
One exception should be noted: if the response is binary and there are only two or three observations per speaker, the intervals of the
coefficients are slightly too narrow. Writing the random intercept as ``s(Speaker, bs=re)`` reduces this problem.

To confirm a result with ``brms``, export the frequentist version of the model :ref:`to R <stat-exporting-an-analysis-to-r>`, then use
the exported data and formula with ``brm()``, along with the priors listed in the summary.

Always read the warnings in the summary. They indicate, among other things, that the data are separated, that the random structure is
too complex, or that the numerical integration is imprecise. If a model is likely to take more than two minutes, a message is
displayed before the fit and you can cancel it. Simplifying the random effects is usually the best solution.

.. _stat-summary-of-a-bayesian-model:

Summary of a Bayesian model
---------------------------

The table of fixed effects contains the following columns:

- **Median** is the estimate. In the text format, the mean of the posterior distribution is given instead (*Estimate*). They are
  almost identical unless the distribution is skewed.
- **95% CrI** is the *credible interval*. Given the data and the priors, there is a 95% probability that the parameter lies in this
  interval.
- **SD** is the standard deviation of the posterior distribution. It plays the same role as the standard error.
- **pd** is the *probability of direction*, i.e. the probability that the effect has the same sign as the estimate. It ranges from
  50% to 100%. If it is above 97.5%, the credible interval does not include 0.

Note that pd is not a *p*-value. In particular, a low value does not mean that there is no effect, but that its direction is uncertain.

The **hyperparameters** are the standard deviations and the correlations of the random effects, the residual standard deviation, and the
other parameters of the family, such as :math:`\nu`. They have credible intervals too, which is an advantage over frequentist
models. The **priors** used in the model are listed at the end of the report and should be mentioned in a publication.

.. _stat-priors:

Priors
------

A prior describes the plausible values of a parameter before the data are taken into account. By default, Phonometrica uses *weakly
informative* priors, which are calculated from the scale of the data. They exclude absurd values, such as an effect of 10,000 Hz on F1,
but have little influence on the results if there are enough data. The results do not depend on the unit of the variables.

.. list-table::
   :header-rows: 1
   :widths: 40 60

   * - Parameter
     - Default prior
   * - Intercept, at the mean of the predictors
     - Normal, centered on the mean of the response (on the scale of the link), with a standard deviation of :math:`s`
   * - Slopes and differences between levels
     - Normal, centered on 0, with a standard deviation of :math:`s` (:math:`s/d` for a numeric predictor)
   * - Standard deviations (random effects, smooths, residual)
     - :math:`\mathrm{PC}(s, 0.05)` (:math:`s/d` for a random slope)
   * - Correlations between random effects
     - LKJ(1), i.e. all the correlation matrices are equally likely
   * - :math:`\theta` (negative binomial) and :math:`\varphi` (beta)
     - Gamma, with a shape of 1 and a rate of 0.01
   * - :math:`\nu` (Student *t*)
     - Gamma, with a shape of 2 and a rate of 0.1, between 2 and 1000

In this table, :math:`s` is 2.5 times the standard deviation of the response, and :math:`d` is the standard deviation of the predictor.
For models with a logit or log link, :math:`s` is calculated on the scale of the link and is at least 2.5, and the prior of the
intercept is centered on the link of the mean response: with 20% of successes, for example, its center is the logit of 0.2,
i.e. −1.39. In a binomial GAM, the prior of the smooths is always :math:`\mathrm{PC}(2.5, 0.05)` (see :ref:`binomial-gam-priors`).
In a Student *t* model, the residual parameter is the scale :math:`\sigma`, which is smaller than the standard deviation of the
residuals.

If the model contains a random slope for a numeric predictor, such as a year of birth, whose values are far from zero, center this
predictor. The approximation is more accurate in this case.

Choice of other priors
~~~~~~~~~~~~~~~~~~~~~~

Click **Priors**, below the formula, to display the settings. To change a prior, uncheck **Auto** and enter the new values:

- **Slopes**: the mean and the standard deviation of the normal prior, which applies to all the slopes;
- **Variance components**: the type and the scale of the prior for the standard deviations of the random effects and of the smooths;
- **Residual SD**: the type and the scale of the prior for the residual standard deviation.

There are three types of priors for standard deviations. They differ in the probability that they assign to large values, as shown in
the figure below:

- **PC** (*penalized complexity*, the default) is an exponential distribution, defined by a statement such as "the
  probability that the standard deviation exceeds 100 is 0.05" (Simpson et al., 2017). It favors simple models.
- **Half-Cauchy** allows very large values (Gelman, 2006). It is appropriate if there are many groups, about 15 or more, but may lead
  to implausibly large estimates if there are few.
- **Half-Normal** practically excludes values that are much larger than its scale. Use it only if you can justify this limit.

.. figure:: ../img/prior_comparison.png
   :alt: The densities of the priors compared
   :align: center
   :width: 85%

   Half-Normal, Half-Cauchy and PC priors for a standard deviation, with the same median.

If you are unsure about a prior, fit the model with a different one. If the conclusions change, the data do not contain enough
information, and this should be reported. Scripts provide access to the priors of individual coefficients, of the correlations and of
the other parameters (see :func:`set_fixed`).

.. _prior-scale-mismatch:

Priors on the wrong scale
~~~~~~~~~~~~~~~~~~~~~~~~~

In a Gaussian or Student *t* model, the priors are expressed in the unit of the response. A normal prior with a standard deviation
of 10, which is reasonable for standardized data, is much too narrow for formants in hertz: it draws the coefficients toward
zero, and the estimates reflect the prior rather than the data. A warning is displayed if the estimates suggest that this is
the case. The solution is generally to restore the default priors with **Reset to defaults**.

.. _stat-post-hoc-tests-of-a-bayesian-model:

Post-hoc tests
--------------

The **Post-hoc** tab displays the same :ref:`means, contrasts and slopes <stat-post-hoc-tests>` as for a frequentist model, with credible
intervals and the probability of direction. A contrast is considered credible if its pd is at least 97.5%. There is no adjustment for
multiple comparisons, since pd is not a *p*-value. If you make many comparisons, however, some of them may appear credible by chance.

.. _stat-diagnostics-of-a-bayesian-model:

Diagnostics
-----------

The :ref:`residual plots and tests <stat-diagnostics>` are also available for Bayesian models and are interpreted in the same way. The
**Diagnostics** tab provides two additional plots.

.. _stat-posterior-predictive-check:

Posterior predictive check
~~~~~~~~~~~~~~~~~~~~~~~~~~

If a model is adequate, data that are simulated from it should resemble the observed data. This plot compares the distribution of
the response with that of 200 data sets simulated from the model, for new speakers.

.. screenshot:: stat-ppc
   :alt: The density of the observed F2 and those of 30 replicates

   The observed F2 of two vowels is more peaked and more skewed than the replicates of a Gaussian model.

The representation depends on the response:

- **Continuous variables and proportions**: the dark curve represents the observed data, and the light curves 30 of the simulated data
  sets. The dark curve should lie among the light ones.
- **Binary variables**: the bars represent the observed proportions, which should lie within the simulated intervals.
- **Counts**: each bar represents the square root of the number of observations for a given count, and should also lie within the
  interval. The square root makes small numbers visible.

.. list-table::
   :header-rows: 1
   :widths: 34 33 33

   * - Pattern
     - Likely cause
     - Remedy
   * - More extreme values than in the simulations
     - Outliers, measurement errors
     - **Continuous (robust)** outcome
   * - Asymmetric distribution
     - Durations, intensities and other positive variables
     - Log transformation
   * - Two peaks
     - Missing predictor, e.g. vowel or sex
     - Additional fixed or random effect
   * - Too many zeros in counts
     - Overdispersion
     - **Overdispersed count** outcome

This check is visual, and there is no test associated with it.

.. _stat-posterior-densities:

Posterior densities
~~~~~~~~~~~~~~~~~~~

This plot displays the posterior distribution of each coefficient. A narrow curve corresponds to a precise estimate. If the curve lies
almost entirely on one side of zero, the direction of the effect is well established. Use the list above the plot to select the
coefficients.

.. _stat-comparison-of-bayesian-models:

Comparison of Bayesian models
-----------------------------

Bayesian models are :ref:`compared <stat-model-comparison>` with each other in the same way as frequentist models, but with different
criteria. The two types of models cannot be mixed in a comparison.

Predictive accuracy
~~~~~~~~~~~~~~~~~~~

**LOO-IC** and **WAIC** estimate how accurately the model predicts new observations. Like AIC, they are used to compare models, and lower
values are better. The table displays the difference from the best model, along with its standard error. As a rule of thumb, a
difference of less than two standard errors does not distinguish the models.

We recommend that you use LOO-IC, because the report indicates whether it is reliable. If some observations are flagged, or if they have a
high *Pareto k*, examine them: they may be measurement errors, or belong to speakers or words with very few
observations. It must be noted that these indicators concern the computation of the criterion: they do not show that the
approximation of the posterior is accurate for the model as a whole (see :ref:`bayesian-range`).

These criteria concern new observations from the *same* speakers. As a result, they hardly change if you add a predictor that only
differs between speakers, such as sex or dialect, even if its effect is large. In this case, rely on the estimate and its credible
interval instead.

Bayes factors
~~~~~~~~~~~~~

A Bayes factor expresses the relative support of the data for two models. It is reported as a logarithm: a value above 3 is usually
considered as strong evidence for the better model.

Bayes factors must be interpreted with caution, since they depend heavily on the priors. A very wide prior for an effect favors
the model *without* this effect, but the relation is not monotonic: a prior that is too narrow to contain the effect weakens the
evidence for it as well. The default priors are not intended for this purpose, since they are intentionally wide and their scale
is calculated from the observed response. Before you report a Bayes factor, choose realistic priors that do not depend on the
data, use the same priors for the parameters that the two models share, mention them, and verify the result with a narrower and a
wider prior.

A Bayes factor is not given if the straight-line component of the smooths differs between the models, e.g. for a GAM and a linear model.
Use LOO-IC instead.

.. _bayesian-smooths:

Smooth terms
------------

In a Bayesian :ref:`GAM <stat-generalized-additive-models>`, the complexity of each smooth is estimated along with the other parameters,
so that the intervals include the uncertainty about the shape of the curve. It is expressed by a standard deviation, listed among the
hyperparameters as ``sd(s(Time))``: a value close to zero corresponds to a straight line. Its prior is that of the **variance
components**.

The EDF of a smooth is calculated at the most probable values of the hyperparameters and is never exactly 1. A smooth is probably not
necessary if the interval of its standard deviation extends almost to zero. :ref:`AR(1) residuals <ar1-residuals>` are not available
in Bayesian models.

.. seealso::

   :ref:`stat-bayesian-estimation-method` describes the approximation, and :ref:`technical-bayesian-comparison` the computation of WAIC,
   LOO-IC and the log marginal likelihood.
