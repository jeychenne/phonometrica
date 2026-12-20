.. _stat-model-comparison:

Model comparison
================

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

.. screenshot:: stat-comparison
   :alt: The preferred model, the formulas and the information criteria of two models

   Two models of vowel height: the second one adds an interaction.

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

.. _compare-gams:

**Models with smooth terms** are compared by their ML scores, as ``compareML()`` does in the R package ``itsadug`` (Wieling
2018; Sóskuthy 2021). The ML score is the negative log marginal likelihood: lower is better. The test is

.. math::

   \chi^2 = 2\,(\text{score}_{\text{simpler}} - \text{score}_{\text{larger}})

on as many degrees of freedom as the larger model has more smoothing parameters and unpenalized coefficients, a count shown
next to the scores in the table. A model without smooth terms or random effects takes part with its ordinary log-likelihood.

- Models fitted by REML (the default) or GCV are **refitted by ML** for the comparison, and a note says so; the models
  themselves are not changed. A model loaded from a saved analysis cannot be refitted: the comparison then asks you to fit it
  with ML. Never compare REML scores yourself: they are not comparable between models whose parametric terms differ.
- There is no test when the two models have the same degrees of freedom (the lower score is the better model), or when the
  larger model has the higher score (the simpler model is preferred).
- There is no test either when the models are not nested, when their AR(1) residuals have different coefficients ρ, or when
  they were fitted to different observations.
- The test is approximate, and conservative for a smooth or a random effect that the model does not need. To describe an
  effect, look at the smooth terms in the summary of the larger model and at its plots, on a fit by REML.

.. note::

   A variance cannot be negative, so the test of a random effect is conservative (Self & Liang, 1987; Stram & Lee, 1994): its
   *p*-value is too large, as in ``lme4``, and a note says so. For a single variance, such as ``(1|speaker)`` against no random
   effect, half the *p*-value is a better one.

.. _compare-reml:

**REML fits** (the default for Gaussian mixed models) can only be compared by their REML criteria when the models have the same
fixed effects. Phonometrica chooses for you, and a note says what it did:

- If the models differ in their random effects only, their REML criteria are compared.
- Otherwise, every REML fit is **refitted by maximum likelihood** for the comparison, as ``anova()`` does in ``lme4``. The
  models themselves are not changed. A model loaded from a saved analysis cannot be refitted: the comparison then asks you to
  refit it with maximum likelihood.
