.. _stat-effects-plots:

Effects plots
=============

The coefficients of a model can be difficult to interpret, especially if it contains interactions, smooth terms or a transformed
response. The **Effects** tab displays the predictions of the model instead: it shows the expected value of the response
for each value of a predictor, all other things being equal.

.. screenshot:: stat-effects
   :alt: The predicted F1 of seven vowels as a function of the speech rate, one line per vowel

   The effect of speech rate on the F1 of each vowel.

.. _stat-choosing-a-predictor:

Choice of a predictor
---------------------

Choose a predictor in the **Effect of** menu. A categorical predictor is represented by one point per level, with an error bar, and
a numeric predictor by a line or a curve, with a band. In both cases, the interval is a 95% interval. The options **Intervals** and
**Legend** display or hide the intervals and the names of the curves.

.. _stat-what-the-others-held-fixed-means:

The other predictors are held constant: numeric variables (and the offset) are set to their mean, and categorical variables to
their reference level. This rule is recalled below the title. Changing the value of the other predictors shifts the whole plot
up or down, but it does not change the effect itself, unless the predictor interacts with them. In a logistic or Poisson model,
this is only true on the scale of the model (log-odds or log counts): the same increase in log-odds raises a probability from
0.05 to 0.12 if the log-odds go from −3 to −2, and from 0.50 to 0.73 if they go from 0 to 1.

.. _stat-comparing-levels-of-another-factor-the-by-option:

Interactions
------------

In order to visualize an interaction, choose the second variable in the **by** menu: the plot then displays a separate line for each
of its levels. With the model ``F1 ~ Vowel * Sex``, for example, choose the effect of *Vowel* by *Sex*. If the lines are
parallel, the difference between women and men is the same for all vowels, and there is no interaction. If they diverge or cross,
the difference depends on the vowel. The effect of a numeric variable can be displayed in the same way. In the picture above, F1 decreases with speech
rate in [a], but hardly changes in the high vowels.

Note that the lines are always parallel if the formula does not contain an interaction, since the model assumes that there is none.
In a logistic or Poisson model, lines that are parallel on the scale of the model are generally no longer parallel once they are
converted to probabilities or counts, which does not indicate an interaction.

.. _stat-how-to-read-the-error-band:

Interpretation of the intervals
-------------------------------

The interval represents the uncertainty about the *mean* response, not the variation between observations: most of the individual
observations lie outside it. In a frequentist model, it is a confidence interval; in a Bayesian model, it is a credible
interval, i.e. the mean lies in this range with a probability of 95%, given the data and the priors.

It must be noted that two intervals may overlap even if the difference between the two means is significant. To test a difference,
use the :ref:`post-hoc tests <stat-post-hoc-tests>`.

.. _stat-units-and-transformed-variables:

Transformed variables
---------------------

If the response or the predictor was transformed, for instance into log durations, the switch **Scale** appears on the right of the
menus. **Model** displays the variables as they are in the model, and **Original** converts them back to their
original :ref:`unit <units>`, which is usually easier to interpret. The mean of a log-transformed variable then becomes a geometric
mean. If the log values are normally distributed, it corresponds to the median of the original variable, and it is lower than
its arithmetic mean.

.. _stat-mixed-effects-models:

Mixed models
------------

By default, the plot of a mixed model represents a typical speaker, whose random effects are equal to zero. This is the appropriate
plot to describe the effect of a predictor in general. In a model with a logit or log link, the probabilities or counts of
this speaker are not the average over all the speakers (see :ref:`stat-estimated-marginal-means`).

.. _stat-conditional-prediction-per-group-curves:
.. _stat-what-conditional-prediction-means-precisely:

In order to examine the differences between speakers, choose *Speaker* in the **per** menu. The plot then displays one line per
speaker, based on the random effects of the model, and you can select the speakers in the list on the right. If the model only
has a random intercept, the lines are parallel on the scale of the model. If it has a random slope, they are not, which allows you
to determine whether the effect goes in the same direction for all speakers.

The **by** menu is not available in this case. The intervals are hidden by default, because they quickly become unreadable: check
**Intervals** to display them, preferably for a small number of speakers. They are slightly too narrow if there are few speakers or
few observations per speaker.

.. _effects-gam:

Generalized additive models
---------------------------

For a GAM, the plot initially displays the first tensor product, if there is one, or else the first smooth term.

.. screenshot:: stat-gam
   :alt: The predicted F1 over time for three vowels, with confidence bands

   The formant tracks predicted by a GAM, one curve per vowel.

- If the model has one smooth per level of a factor, as in ``F1 ~ Vowel + s(Time, by=Vowel)``, the plot displays one curve
  per level.
- If the model contains :ref:`random smooths or random effects <re-or-bar>`, choose the grouping factor in the **per** menu to
  display one curve per speaker.
- If the model contains a tensor product, such as ``te(Time, Duration)``, the plot is a surface, in which the color represents the
  predicted value. The small dots are the observations: the surface is not reliable in the regions without dots. The second
  variable is selected in the **and** menu. Choose *(None)* to return to curves. Surfaces do not display intervals, and they cannot be drawn
  for each level of the **per** menu.

The **and** menu is available in all models with two numeric predictors or more, for example to represent the interaction of two
numeric variables in a linear model.

.. _stat-exporting:

Export
------

**Colors…** allows you to choose a palette or the color of each group (see :ref:`Colors <stat-plot-colors>`).
**Order…** allows you to choose the order of the levels of the categorical variables, which is the same as in the **Explore** tab (see
:ref:`Order <stat-level-order>`). By default, the reference level comes first, followed by the other levels in alphabetical order.

**Save as** exports the plot as a PDF, SVG, PNG or TIFF file (see :ref:`figure-formats`), and **Copy as script** copies a script that fits the model and draws the
same plot (see :ref:`plotting`). **Detach** displays the plot in a separate window.

.. _stat-when-the-tab-is-unavailable:

If a plot cannot be drawn, for example because the source data were moved, a message describes the reason. For other predictions, such
as specific combinations of values, use the function :func:`predict` in a script.

.. seealso::

   :ref:`technical-predictions` describes the computation of the predictions and of their intervals.
