.. title:: Exploratory plots of phonetic data
.. meta::
   :description: Plot phonetic data by speaker, group or context: types of plots, colors, tables of panels, several measurements and scales of the axes.

.. _stat-exploratory-plots:

Plots of data
=============

It is always advisable to look at the data before fitting a model: a plot reveals measurement errors, skewed distributions and
interactions that are difficult to detect in a table. The **Explore** tab of an :ref:`analysis <analysis-view>` provides a range of plots for this
purpose. It does not require a model. The :ref:`overview <plots>` shows an example of each type of plot.

.. screenshot:: stat-explore
   :alt: A boxplot of F1 for each vowel, above a table of summary statistics

   The F1 of each vowel, as boxplots.

To create a plot, open a concordance or a dataset and click **Analyze**. In the **Explore** tab, choose a type in the **Plot** menu, then the
variables. The options that apply to this type are displayed below the variables. If you edit the source data, click **Refresh** to update the plot.

This page describes the variables and the settings that several types of plots have in common. The options of each type are described in
:doc:`../plots/vowels` and :doc:`../plots/distributions`.

.. _stat-choosing-a-plot-type:

Types of plots
--------------

.. list-table::
   :header-rows: 1
   :widths: 20 34 46

   * - Plot
     - Variables
     - Use
   * - :ref:`Histogram <stat-distributions>`
     - Numeric X
     - Distribution of a variable, e.g. durations
   * - :ref:`Bar chart <stat-counts>`
     - Categorical X, optional numeric Y
     - Number of observations for each level of X, or mean of Y
   * - :ref:`Boxplot <stat-distributions>`
     - Optional categorical X, numeric Y
     - Comparison of distributions, e.g. F1 by vowel
   * - :ref:`Scatter <stat-scatter-plots>`
     - Numeric X and Y
     - Relation between two measurements
   * - :ref:`Formant chart <stat-formant-charts>`
     - F1, F2 and possibly F3
     - Vowel space, with reversed axes
   * - :ref:`Heatmap <stat-heatmaps>`
     - Two categorical variables
     - Number of observations, percentage or mean of a variable for each combination
   * - :ref:`Means <stat-pooled-means>`
     - Categorical X, numeric Y
     - Interaction plot, e.g. duration by stress and condition
   * - :ref:`Proportion <stat-rates>`
     - X, numeric Y with two values (0 and 1)
     - Rate of a variant, e.g. schwa deletion by context or by speech rate
   * - :ref:`Trajectory <stat-trajectories>`
     - Time, numeric Y
     - Formant or pitch contours

With **Auto** (the default), the type is determined by the variables: for instance, a categorical X and a numeric Y produce a
boxplot. If the variables are not suitable for the type that you have chosen, a message below the plot indicates the problem. Note
that choosing another type resets the variables.

If a model is selected in the list, its *(fitted)* values, its *(residuals)* and its *(scaled residuals)* are also available as X
and Y. You can thus examine whether the residuals depend on a variable that is not in the model.

.. _stat-variables:

Groups and panels
-----------------

In addition to X and Y, you can use other variables to divide the data. They are optional, and some of them are only available for
certain types of plots.

- **Group** displays each level of a variable in a different color (e.g. one color for each vowel).
- **Color by** displays a numeric variable, such as the duration or F3, with a :ref:`color scale <stat-color-scale>` (scatter plots,
  formant charts and trajectories). It replaces **Group**: if you choose one, the other is reset.
- **Facet** draws a separate panel for each level of a variable (e.g. one panel per speaker). A group has the same color in all
  the panels, and the categories of the X axis are in the same order. A category that has no data in a panel leaves an empty space
  there. With **Facet rows**, the panels form a :ref:`table <stat-panels>`.
- **Style** represents the levels of a second categorical variable with different markers (scatter plots and formant charts) or
  different types of lines (means, proportions, trajectories and paths). It is only available if you have chosen a **Group**: you can
  thus display vowels in different colors, and stressed and unstressed syllables with solid and dashed lines. Since there are only
  four markers and types of lines, use **Facet** instead if the variable has more levels.
- **Label** displays the value of a variable next to each point (scatter plots and formant charts).
- **Path by** displays the :ref:`movement <stat-formant-paths>` of each group in a formant chart instead of its points.
- **Pool by** replaces the observations with their mean for each level of a variable, usually the speaker. If you group a formant
  chart by vowel and pool it by speaker, for instance, each point represents the mean of a speaker for a vowel. This variable is
  also available for :ref:`means, proportions <stat-pooled-means>`, boxplots, trajectories and :ref:`heatmaps <stat-heatmaps>` of means.

.. _stat-panels:

Tables of panels
~~~~~~~~~~~~~~~~

.. example-plot:: panels
   :alt: Four panels with the vowels of the speakers, one for each age group

   The vowels of 40 speakers of Korean, with one panel for each age group. Each point is the mean of a speaker.

Once you have chosen a **Facet**, a second variable is available in **Facet rows**. The panels then form a table: the levels of **Facet** are the
columns, and those of **Facet rows** are the rows. You can thus compare the generations from left to right, and women and men from top to
bottom. If the data do not contain a combination, its panel is empty.

By default, all the panels have the same axes, so that they can be compared directly. If the values of a panel are much larger than those of
the others, however, the latter may be difficult to read. In this case, choose the axes that remain identical in **Shared axes**: *Both*, *X only*, *Y only* or *None*.
An axis that is not shared covers the values of its panel only, or those of its column (X) or its row (Y) in a table of panels, and
the categories that have no data there are left out. The title of the plot indicates which axes are free, since the same position no longer represents
the same value in every panel.

.. _stat-several-measurements:

Several measurements
~~~~~~~~~~~~~~~~~~~~

.. example-plot:: formant-tracks
   :alt: The first three formants of two diphthongs over time, on the same axes

   The first three formants of /ja/ and /wa/, with **Same panel**. F2 falls after /j/ and rises after /w/. The thin lines are the speakers.

Trajectories, means, boxplots and scatter plots can display up to four measurements, for instance F1, F2 and F3 over time. Click the button **+** next
to **Y** to add a measurement, and the button **−** next to a measurement to remove it. Each measurement has its own row of panels and its own Y axis,
whereas the X axis is shared. The other choices apply to all the measurements: a group has the same color everywhere, and the levels of **Facet**
are the columns. **Facet rows** is therefore not available.

A row of the data in which a measurement is missing is only left out of the panels of this measurement. If the third formant could not be measured in
a token, for example, its F1 and F2 are still displayed. In the summary table, the first column contains the name of the measurement.

If the measurements of a trajectory plot have the same unit, **Same panel** draws them on the same axes, as the formants of a spectrogram. The curves of a
group have the same color for all the measurements. **Facet rows** and **Shared axes** are then available again.

It is thus not necessary to reshape the data in order to compare measurements. In Phonometrica, the long layout is meant for time points.

.. _stat-color-scale:

Color scale of a numeric variable
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. example-plot:: color-scale
   :alt: A formant chart in which the color of each point represents a duration

   The vowels of a speaker, in which the color represents the duration.

With **Color by**, the color of each point represents its value, from violet for the lowest one to yellow for the highest one. With the
*Grayscale* :ref:`palette <stat-plot-colors>`, the scale is made of shades of gray. The bar to the right of the plot indicates the values that
correspond to the colors, which are the same in all the panels. A formant chart can thus show whether the shortest vowels are also the most
centralized ones.

The scale covers all the values. If a few extreme values take up most of it, the other points have similar colors. In this case, set the
**Custom color range** in the **Customize…** dialog: the values beyond the limits have the color of the nearest one. Since the
points do not belong to groups, **Means** and **Ellipses** are not available, unlike the regression line and the LOESS curve. The rows
that have no value for this variable are left out, and they are counted as missing in the summary table.

In a trajectory plot, the colors are those of the tracks, and the central line is displayed in a neutral color. The value of a track is the mean of
its rows, and if you use **Pool by**, the value of a speaker is the mean of their tracks.

A color scale gives a general impression of a third variable, but colors are more difficult to compare than positions. If the relation
is important for your analysis, plot this variable on one of the axes as well.

.. _stat-overlay-options:
.. _stat-axis-scales:

Scales of the axes
------------------

Durations, frequencies and speech rates are often skewed: most values are small, and a few of them are much larger. Moreover, a difference of
20 Hz is far more noticeable at 100 Hz than at 300 Hz. For these reasons, the axis of a numeric variable has an **X scale** or **Y scale** menu:

- *Linear* is the default.
- *Logarithmic* gives the same length to equal ratios: the distance between 50 and 100 ms is the same as between 100 and 200 ms. The labels
  remain in the original unit.
- *Semitones* is intended for pitch. The labels are in semitones relative to 100 Hz, so that 200 Hz corresponds to 12.

It should be pointed out that the scale also applies to the calculations. On a logarithmic scale or in semitones, the mean is the *geometric mean*, which is less sensitive to
large values than the arithmetic mean, and the bins, the regression lines, the LOESS and logistic curves, the density curves and the intervals are calculated
on the transformed values. If a point is an outlier in a boxplot, it is therefore an outlier on this scale. The labels of the axis indicate the scale.

The summary table gives the means, the quartiles and the intervals in the original unit. On a logarithmic scale, however, the standard deviation
is a factor: with a geometric mean of 80 ms and a *Geometric SD* of 1.5, the values that are one standard deviation away from the mean are
80 / 1.5 = 53 ms and 80 × 1.5 = 120 ms. In semitones, it is a number of semitones.

Zero and negative values have no logarithm. They are left out and counted as missing, and a message below the plot indicates their number.
The menus are not available for counts, proportions and the time of trajectories. Formant charts have their own :ref:`scale <stat-formant-charts>`.

.. _stat-navigating-from-a-plotted-point-to-its-source-row:

From a point to its source
--------------------------

Click a point to open the corresponding row in the concordance or dataset. This is the most efficient way to examine an outlier:
from the row, you can listen to the token and correct its annotation or exclude it. In a trajectory plot, click anywhere on
a track, and likewise in a formant chart with **Path by** and **Tracks**; in a boxplot, click an outlier or check **Points** to access all the observations.

Points that represent several observations cannot be clicked, as is the case for histograms, bar charts and pooled data. If the row is
hidden by a filter, a message asks you to clear the filter first.

.. _stat-summary-table:

Summary table
-------------

The table below the plot contains descriptive statistics for the variables that are displayed. They depend on the type of plot: the count, the
mean, the standard deviation and the quartiles for a histogram or a boxplot, for example, and proportions with their intervals for a **Proportion** plot. For a heatmap of counts or percentages, it is a contingency table with the percentages of the rows or of the columns; for a heatmap of means, it has one row per cell. With **Pool by**, a column such as *N(Speaker)* indicates the number of
speakers next to the number of observations, and the other statistics are those of the speakers' means. If there are groups or panels, the statistics are given separately for each of them. If the plot displays several measurements, the first column indicates the measurement. In some types of plots, a
**Missing** column indicates the number of rows that were left out because a value is missing.

Use **Copy** to paste the table into a spreadsheet, or **Save as…** to save it as an Excel workbook or as a CSV file. A click
proposes the :ref:`default format <preferences-table-format>`, and the arrow lets you choose the format. The file can then be added to the :ref:`project <saved-files>`.
