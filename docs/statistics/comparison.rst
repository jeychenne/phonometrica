.. _stat-model-comparison:

Model comparison
================

Comparing several models is the usual way to determine whether a predictor or a random effect improves a model. Select the
models in the list and click **Compare…**. If fewer than two models are selected, all the models of the analysis are compared.

.. screenshot:: stat-comparison
   :alt: The preferred model, the formulas and the information criteria of two models

   Two models of vowel height. The second one adds an interaction.

Like the summary of a model, the comparison can be displayed as a report or as text. The report starts with a verdict, followed by
the formulas, the information criteria and the tests. Bayesian models are compared with different criteria (see
:ref:`Comparison of Bayesian models <stat-comparison-of-bayesian-models>`).

The models must have the same response and must be fitted to the same observations. Since rows with missing values are ignored, adding a
predictor may reduce the number of observations, in which case Phonometrica displays the criteria of each model without comparing
them. To solve this problem, remove the incomplete rows from the data and fit the models again.

Information criteria
--------------------

AIC and BIC are measures of the fit of a model that include a penalty for its number of parameters: the lower the value, the better
the model. They can be used for any pair of models, whether nested or not. BIC penalizes complex models more heavily than
AIC, which explains why the two criteria sometimes disagree.

A model is *preferred* if it has both the lowest AIC and the lowest BIC, and if its AIC is lower than that of the next model
by more than 2. Otherwise, the report indicates that there is no clear winner. The Akaike weights represent the relative support for
each model, and sum to 1. They only concern the models in the table, which may all be inadequate.

Likelihood-ratio tests
----------------------

If one model is a special case of another (i.e. if they are *nested*), the report also contains a likelihood-ratio test. A
significant result means that the additional terms improve the fit. For example, "χ²(2) = 84.4, p < .001" indicates that the two
additional parameters are justified.

A test is not available for every pair of models. If it cannot be calculated, a message describes the reason: for example, the
models are not nested, they belong to different families, or one of them did not converge to its maximum. AIC can still
be used in most of these cases.

The test of a random effect is conservative, because a variance cannot be negative: its *p*-value is too large. For a single
variance, such as ``(1 | speaker)``, dividing the *p*-value by two provides a better approximation (Self & Liang, 1987; Stram & Lee,
1994).

.. _compare-reml:

Comparison of REML fits
~~~~~~~~~~~~~~~~~~~~~~~

Gaussian mixed models are estimated by :ref:`REML <stat-maximum-likelihood-and-reml>` by default, but REML fits can only be
compared if the models have the same fixed effects. If this is not the case, Phonometrica refits the models by maximum
likelihood for the comparison, like the function ``anova()`` of ``lme4``, and displays a note to this effect. The
original models are not modified, and you should still report the REML fit of the model that you retain.

A model that was loaded from a saved analysis cannot be refitted automatically. In this case, fit it again with maximum
likelihood.

.. _compare-gams:

Comparison of GAMs
~~~~~~~~~~~~~~~~~~

Models with smooth terms are compared on the basis of their ML scores, like the function ``compareML()`` of the R package
``itsadug`` (Wieling, 2018; Sóskuthy, 2021). As with AIC, the lower the score, the better the model. The test statistic is twice
the difference between the two scores. Models that were fitted with another method are refitted by ML for the comparison, as
described above.

There is no test if the two models have the same number of degrees of freedom, in which case the model with the lower score is
preferred, or if their :ref:`AR(1) <ar1-residuals>` coefficients are different. The test itself is approximate. Once you
have selected a model, it is therefore advisable to examine its smooth terms and its plots as well.

Export
------

**Copy** and **Save as** export the comparison as text or as an image. An image can be saved as a PDF, SVG, PNG or TIFF file (see
:ref:`figure-formats`).
