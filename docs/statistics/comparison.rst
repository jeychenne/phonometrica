.. _stat-model-comparison:

Model comparison
================

Comparing several models is the usual way to determine whether a predictor or a random effect improves a model. Select the
models in the list and click **Compare…**. If fewer than two models are selected, all the models of the analysis are compared.

.. screenshot:: stat-comparison
   :alt: The preferred model, the formulas and the information criteria of two models

   Two models of vowel height. The first one contains by-speaker slopes, the second one only random intercepts.

Like the summary of a model, the comparison can be displayed as a report or as text. The report starts with a verdict, followed by
the formulas, the information criteria and the tests. Bayesian models are compared with different criteria (see
:ref:`Comparison of Bayesian models <stat-comparison-of-bayesian-models>`), and cannot be compared with frequentist models.

The models must have the same response and must be fitted to the same observations. Since rows with missing values are ignored, adding a
predictor may reduce the number of observations, in which case Phonometrica displays the criteria of each model without comparing
them. To solve this problem, remove the incomplete rows from the data and fit the models again.

Information criteria
--------------------

AIC and BIC are measures of the fit of a model that include a penalty for its number of parameters: the lower the value, the better
the model. The models do not need to be nested, but they must have converged, and their likelihoods must be comparable: the same
response, the same observations, and probabilities of the same kind. A Gaussian and a Student *t* model of the same response can
thus be compared, but not a model of a duration and a model of its logarithm, nor a model for a continuous response and a model for
counts: in this last case, the report displays the criteria of each model without comparing them. Likewise, a GAM with ``s(Speaker, bs=re)`` should not be compared with a mixed model that contains ``(1 | Speaker)``
(see :ref:`re-or-bar`). BIC penalizes complex models more heavily than AIC, which explains why the two criteria sometimes disagree.

The number of parameters of a GAM is its effective degrees of freedom. If the smoothing parameters were estimated by REML or ML, their
uncertainty is taken into account (Wood, Pya & Säfken, 2016): otherwise, AIC would select the more complex model too often. Version 1.0.0
did not include this correction. If a comparison contains a GAM that was saved by this version, a warning asks you to fit it again.

A model is *preferred* if it has both the lowest AIC and the lowest BIC, and if its AIC is lower than that of the next model
by at least 2. If the two criteria disagree, the report indicates the model
that each of them prefers; otherwise, there is no clear winner. This rule is a convention of the report and not a
test. The Akaike weights represent the relative support for each model, and sum to 1. They only concern the models in the table,
which may all be inadequate.

Likelihood-ratio tests
----------------------

If one model is a special case of another (i.e. if they are *nested*), the report also contains a likelihood-ratio test. A
significant result means that the additional terms improve the fit. For example, "χ²(2) = 84.4, p < .001" indicates that the two
additional parameters are justified.

A test is not available for every pair of models. If it cannot be calculated, a message describes the reason: for example, the
models are not nested, they belong to different families, or one of them did not converge to its maximum. AIC can still
be used in most of these cases, under the conditions given above. If a model did not converge, a warning is displayed with the
comparison: neither the criteria nor the test should be interpreted until the model has been fitted successfully.

The test of a random effect is conservative, because a variance cannot be negative: its *p*-value is too large. For a single
variance, such as ``(1 | speaker)``, dividing the *p*-value by two provides a better approximation in large samples, as long as
the statistic is above zero (Self & Liang, 1987; Stram & Lee, 1994). This rule does not apply if the larger model adds a
correlated slope, since it then contains a correlation in addition to a variance. With few groups, a test based on simulated
data (a parametric bootstrap) is more accurate (Crainiceanu & Ruppert, 2004).

.. _compare-reml:

Comparison of REML fits
~~~~~~~~~~~~~~~~~~~~~~~

Gaussian mixed models are estimated by :ref:`REML <stat-maximum-likelihood-and-reml>` by default, but REML fits can only be
compared if the models have the same fixed effects. If this is not the case, Phonometrica refits the models by maximum
likelihood for the comparison, like the function ``anova()`` of ``lme4``, and displays a note to this effect. Since this can take
as long as the original fits, you are asked to confirm first. The new fits are kept until you close the analysis, so that
the models are only refitted once. The original models are not modified, and you should still report the REML fit of the model
that you retain.

A mixed model that was loaded from a saved analysis can only be refitted automatically if its data table is still available, and a
GAM that was loaded from a saved analysis cannot be. In these cases, fit the model again with maximum likelihood.

.. _compare-gams:

Comparison of GAMs
~~~~~~~~~~~~~~~~~~

Models with smooth terms are compared on the basis of their ML scores, like the function ``compareML()`` of the R package
``itsadug`` (Wieling, 2018; Sóskuthy, 2021). As with AIC, the lower the score, the better the model. The test statistic is twice
the difference between the two scores. Models that were fitted with another method are refitted by ML for the comparison, as
described above: models with different fixed effects should not be compared on the basis of REML fits (Sóskuthy, 2017).

There is no test if the two models have the same number of degrees of freedom or if the simpler one has the lower score, in which
case the model with the lower score is preferred. The models are not tested either if they are not nested, or if their
:ref:`AR(1) <ar1-residuals>` coefficients are different. The test itself is approximate. Once you
have selected a model, it is therefore advisable to examine its smooth terms and its plots as well.

Export
------

**Copy** and **Save as** export the comparison as text or as an image. An image can be saved as a PDF, SVG, PNG or TIFF file (see
:ref:`figure-formats`).
