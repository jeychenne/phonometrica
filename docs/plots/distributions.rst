.. title:: Histograms, boxplots, means, proportions and heatmaps
.. meta::
   :description: Compare distributions, means and rates between groups and speakers: histograms, ridgelines, boxplots, proportions, heatmaps, scatter plots.

.. _plots-distributions:

Distributions, means and proportions
====================================

This page describes the plots that compare measurements or rates between groups, speakers or contexts. They are available in the **Explore** tab
of an :ref:`analysis <analysis-view>` and in :ref:`scripts <plotting>`. The variables that they have in common with the other plots, such as the groups and
the panels, are described in :ref:`stat-exploratory-plots`.

.. _stat-distributions:

Distributions
-------------

Histograms
~~~~~~~~~~

.. example-plot:: histogram
   :alt: Three density curves of duration on a logarithmic axis

   The duration of vowels according to their position, on a logarithmic axis. Vowels are much longer at the end of an utterance.

In a **histogram**, **Bins** sets the number of bars (0 for an automatic choice). **Show** adds a density curve to the bars, or
replaces them with it, and **Smoothing** controls the smoothness of this curve. Density curves are preferable if the groups have
very different sizes, since each curve has an area of 1. If they are drawn
on top of the bars, however, they are scaled to the counts.


.. _stat-ridgelines:

Ridgelines
~~~~~~~~~~

.. example-plot:: ridgelines
   :alt: Ten density curves of F0, one above the other

   The distribution of F0 for five men (s01 to s05) and five women (s06 to s10).

If there are more than four or five groups, their curves hide each other. *Ridgelines*, in the **Show** menu, draws the curve of each
level of **Group** on a row of its own, for example the distribution of F0 or VOT for each speaker. All the curves have the same area
and the same vertical scale: a high, narrow curve therefore indicates that the values of a group are close to each other, not that
the group has more observations. A curve may overlap the row above it. The rows are easier to compare if they are sorted: use *Median*
in the **Order…** dialog. A group whose values are all identical is represented by a vertical line instead of a curve.


.. _stat-boxplots:

Boxplots and violins
~~~~~~~~~~~~~~~~~~~~

.. example-plot:: boxplot
   :alt: Boxplots inside violins for each vowel, in two colors for men and women

   The mean F1 of 40 speakers for each vowel, with **Violins**.

In a **boxplot**, **Means** adds the mean of each box, **Points** displays the individual observations, and **Violins** represents
the shape of each distribution. The latter is useful to detect distributions with two peaks, which a box cannot show. With **Pool
by**, the boxes, the points and the violins represent the means of the speakers instead of the observations.

.. _stat-counts:

Counts
------

.. example-plot:: bars
   :alt: One stacked bar for each position, divided into seven vowels

   The share of each vowel according to its position. /ɯ/ is frequent within words, but it rarely ends an utterance.

If a **bar chart** represents counts for several groups, the bars can be displayed **side by side**, **stacked**, or stacked
as percentages with **100 %**. The last option is appropriate to compare the share of each variant between speakers.


.. _stat-pooled-means:

Means and proportions by speaker
--------------------------------

.. example-plot:: means
   :alt: Means of duration in three positions, with error bars and one thin line for each speaker

   Final lengthening: the duration of vowels within words, at the end of words and at the end of utterances. The thin lines are the 40 speakers,
   almost all of whom have the same pattern.

If the plot displays means, **Error bars** offers a choice between the 95% confidence interval of the mean, the standard error (SE)
and the standard deviation (SD), or *None*. The first two represent the uncertainty of the mean, whereas the third represents the
variation between observations. In a **proportion** plot, the error bars are 95% confidence intervals.

By default, the intervals treat all the observations as independent. If there are several observations per speaker, they are
usually too narrow, since the observations of a speaker tend to resemble each other. In addition, the speakers who produced more
tokens have more weight in the means.

To avoid both problems, choose the speaker in **Pool by**. The mean (or the proportion) of each speaker is calculated first, for each
combination of category, group and panel. The plot then displays the mean of these values, in which every speaker has the same
weight, and the error bars are based on the number of speakers rather than on the number of tokens. A mean that is based on a
single speaker has no error bar.

In **means** and **proportion** plots, **Tracks** draws a thin line for each speaker behind the means. The line is interrupted if the
speaker has no data for a category. Hover the mouse over a line to display the name of the speaker.

It must be noted that each interval describes one mean, and not the difference between two means. If the same speakers produced both
categories, the intervals may overlap even though the difference is consistent. The lines of the speakers are more informative in
this case: if most of them go in the same direction, the difference does not depend on a few speakers. In order to test it, use a
:ref:`mixed model <stat-random-effects>`.

.. _stat-rates:

Proportions along a numeric variable
------------------------------------

.. example-plot:: proportion
   :alt: Proportions in six bins of speech rate, with a logistic curve for men and one for women

   The deletion of /h/ after a vowel or a sonorant as a function of the speech rate, in syllables per second, with **Logistic curve**.

The X axis of a **Proportion** plot can also be a numeric variable, such as the speech rate, the age of the speaker or the step of a
continuum in an identification task. If the variable has 20 distinct values or fewer, there is one proportion for each of them.
Otherwise, its values are divided into 10 bins with the same number of observations, and each point is placed at the mean of its bin.
**Bins** sets another number of bins. A larger number shows more detail, but the intervals become wider. The bins are the same for all the
groups and panels, so that they can be compared.

**Logistic curve** adds the curve of a simple logistic regression to each group, with its 95% confidence band. Since it is based on the
observations and not on the bins, it does not depend on their number. If the points follow the curve, the effect of the variable is linear on
the scale of log-odds, which is the assumption made by a logistic model. If they depart from it in a systematic way, consider a
:ref:`smooth term <stat-generalized-additive-models>`.

The summary table contains the limits of the bins, and the intercept, the slope and the *50% point* of each curve. The latter is the value of X
at which both variants are equally likely, i.e. the category boundary in an identification task. It must be interpreted with caution if
it lies outside the range of the data.

With **Pool by**, each point is the mean of the proportions of the speakers. The curve is still based on all the observations, but it
is displayed without its band, which would be too narrow because it treats the observations of a speaker as independent. To estimate the
effect and its uncertainty, use a :ref:`mixed model <stat-random-effects>`.

If the two values of Y do not overlap along X in a group, for instance if all the tokens above a given speech rate are deleted and none
below it, the slope of the curve is infinite. The curve is then left out, and a message below the plot indicates the reason.

.. _stat-heatmaps:

Heatmaps
--------

.. example-plot:: heatmap
   :alt: A table of colored cells, with places of articulation in rows and vowels in columns

   The share of each vowel after the consonants of each place of articulation. The glottal consonant /h/ mostly precedes /a/, partly because of the frequent
   verb *hada* 'to do'.

A heatmap is a table of two categorical variables in which the color of each cell represents its value. The **Cells** menu determines this
value:

- *Counts* displays the number of observations.
- *Percent of the row* and *Percent of the column* display the share of the cell in its row or its column. They are preferable to counts if the rows
  or the columns have very different sizes. In a confusion matrix whose rows are the stimuli, for instance, the percentages of the
  rows are the rates of each response.
- *Mean of...* displays the mean of a numeric variable, which you choose in the **Variable** menu, for example the duration of a vowel
  according to the preceding and the following consonant. If its values are 0 and 1, the mean is a proportion, which is displayed as a
  percentage. Choose the speaker in **Pool by** to give the same weight to every speaker.

A blank cell has no observations, which must not be confused with a zero. With **Facet**, the panels share the same colors, and the
percentages are calculated separately in each panel. If the cells are too small for their values, only the colors are displayed.

A mean that is based on a few observations has the same appearance as a reliable one. It is therefore advisable to check the number
of observations of each cell in the summary table.

.. _stat-scatter-plots:

Scatter plots
-------------

.. example-plot:: scatter
   :alt: A cloud of points with a straight line and a smooth curve

   The duration of the vowels of a speaker as a function of the speech rate, with a regression line and a LOESS curve.

**Regression line** draws a straight line through the points, and **LOESS** a smooth curve with its 95% confidence band. Compare
the two to determine whether a relation is linear. A smaller **Span** makes the curve follow the data more closely. **Means** and
**Ellipses** show the center and the dispersion of each group. **Formant chart** reverses both axes, for a plot of F1 and F2 whose
columns have other names.

**Contours** outlines the regions in which the points are most concentrated, as in :ref:`formant charts <stat-density-contours>`.

If there are thousands of points, they may hide each other. In this case, uncheck **Points** in order to keep only the contours, the
ellipses, the means or the lines. Observations can only be opened with a click if the points are displayed.
