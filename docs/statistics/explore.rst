.. title:: Exploratory plots and vowel charts
.. meta::
   :description: Draw vowel charts, boxplots, histograms, scatter plots and trajectories from phonetic data, before you fit a statistical model.

.. _stat-exploratory-plots:

Exploratory plots
=================

It is always advisable to look at the data before fitting a model: a plot reveals measurement errors, skewed distributions and
interactions that are difficult to detect in a table. The **Explore** tab provides a range of plots for this purpose. It does not
require a model.

.. screenshot:: stat-explore
   :alt: A boxplot of F1 for each vowel, above a table of summary statistics

   The F1 of each vowel, as boxplots.

To create a plot, choose a type in the **Plot** menu, then the variables. The options that apply to this type are displayed below
the variables. If you edit the source data, click **Refresh** to update the plot.

.. _stat-choosing-a-plot-type:

Types of plots
--------------

.. list-table::
   :header-rows: 1
   :widths: 20 34 46

   * - Plot
     - Variables
     - Use
   * - **Histogram**
     - Numeric X
     - Distribution of a variable, e.g. durations
   * - **Bar chart**
     - Categorical X, optional numeric Y
     - Number of observations for each level of X, or mean of Y
   * - **Boxplot**
     - Optional categorical X, numeric Y
     - Comparison of distributions, e.g. F1 by vowel
   * - **Scatter**
     - Numeric X and Y
     - Relation between two measurements
   * - **Formant chart**
     - F1, F2 and possibly F3
     - Vowel space, with reversed axes
   * - **Heatmap**
     - Two categorical variables
     - Number of observations, percentage or mean of a variable for each combination
   * - **Means**
     - Categorical X, numeric Y
     - Interaction plot, e.g. duration by stress and condition
   * - **Proportion**
     - X, numeric Y with two values (0 and 1)
     - Rate of a variant, e.g. schwa deletion by context or by speech rate
   * - **Trajectory**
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

Options
-------

.. _stat-axis-scales:

Scales of the axes
~~~~~~~~~~~~~~~~~~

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

Distributions
~~~~~~~~~~~~~

In a **histogram**, **Bins** sets the number of bars (0 for an automatic choice). **Show** adds a density curve to the bars, or
replaces them with it, and **Smoothing** controls the smoothness of this curve. Density curves are preferable if the groups have
very different sizes, since each curve has an area of 1. If they are drawn
on top of the bars, however, they are scaled to the counts.

If there are more than four or five groups, their curves hide each other. *Ridgelines*, in the **Show** menu, draws the curve of each
level of **Group** on a row of its own, for example the distribution of F0 or VOT for each speaker. All the curves have the same area
and the same vertical scale: a high, narrow curve therefore indicates that the values of a group are close to each other, not that
the group has more observations. A curve may overlap the row above it. The rows are easier to compare if they are sorted: use *Median*
in the **Order…** dialog. A group whose values are all identical is represented by a vertical line instead of a curve.

In a **boxplot**, **Means** adds the mean of each box, **Points** displays the individual observations, and **Violins** represents
the shape of each distribution. The latter is useful to detect distributions with two peaks, which a box cannot show. With **Pool
by**, the boxes, the points and the violins represent the means of the speakers instead of the observations.

Counts, means and proportions
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

If a **bar chart** represents counts for several groups, the bars can be displayed **side by side**, **stacked**, or stacked
as percentages with **100 %**. The last option is appropriate to compare the share of each variant between speakers.

If the plot displays means, **Error bars** offers a choice between the 95% confidence interval of the mean, the standard error (SE)
and the standard deviation (SD), or *None*. The first two represent the uncertainty of the mean, whereas the third represents the
variation between observations. In a **proportion** plot, the error bars are 95% confidence intervals.

.. _stat-pooled-means:

Means and proportions by speaker
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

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
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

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
~~~~~~~~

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

Scatter plots
~~~~~~~~~~~~~

**Regression line** draws a straight line through the points, and **LOESS** a smooth curve with its 95% confidence band. Compare
the two to determine whether a relation is linear. A smaller **Span** makes the curve follow the data more closely. **Means** and
**Ellipses** show the center and the dispersion of each group. **Formant chart** reverses both axes, for a plot of F1 and F2 whose
columns have other names.

.. _stat-density-contours:

**Contours** outlines the regions in which the points are most concentrated. The inner and outer lines enclose the smallest regions
that contain 50% and 95% of the estimated distribution of each group, or of all the points if there is no **Group**. Unlike an ellipse,
a contour does not assume that the points are normally distributed: it can be asymmetrical, or consist of several parts if a category
has several variants. **Smoothing** controls the level of detail. With a small value, however, the contours follow individual points
rather than the distribution. At least 20 points are necessary: a message below the plot indicates the groups that have fewer.

If there are thousands of points, they may hide each other. In this case, uncheck **Points** in order to keep only the contours, the
ellipses, the means or the lines. Observations can only be opened with a click if the points are displayed.

.. _stat-formant-charts:

Formant charts
~~~~~~~~~~~~~~

.. screenshot:: vowels
   :alt: The vowels of a speaker by F1 and F2, with means and ellipses

   The vowel space of one speaker, as a formant chart.

Columns named *F1*, *F2* and *F3* are selected automatically. The **Chart** menu determines the formants that are displayed:
*F1 × F2*, *F2 × F3* (useful for front rounded vowels) or all three in a 3D chart, which you can rotate with the mouse. Double-click
the 3D chart to restore the initial view. The **Scale** menu converts the frequencies to Bark or ERB, which are closer to the
perception of vowels than hertz.

**Means** displays the mean of each vowel, and **Ellipses** an ellipse that is expected to contain a given proportion of the tokens
of this vowel (95% by default), provided that they are normally distributed. The proportion of the observed tokens that lie inside
the ellipse may therefore be slightly different. If a vowel has several allophones, or if two vowels are partly merged, its tokens are
probably not normally distributed: :ref:`Contours <stat-density-contours>` displays the shape of their distribution.

.. _stat-formant-paths:

Movement in the vowel space
~~~~~~~~~~~~~~~~~~~~~~~~~~~

Diphthongs and sound changes are movements rather than positions. In order to display them in a formant chart (*F1 × F2* or *F2 × F3*),
choose a variable in **Path by**. The points are then replaced with one path per group, which connects the successive mean positions
of the group and ends with an arrow. There are two kinds of paths:

- If the variable is *numeric*, typically the time of the measurements, the path goes from the onset to the offset of the vowel. There
  must be one row per time point, as in the *long format* of a concordance with several :ref:`measurement points <measurement-points>`.
- If the variable is *categorical*, such as the age group or the decade of birth, the path goes through its levels. Use **Order…** to
  put them in the right order; the first and the last levels are indicated at the top of the plot.

The options of trajectories are also available for paths. In a dataset, choose the column that identifies each token in **Series**, so
that every token has the same weight. By default, **Align** is set to *Normalized*, which means that tokens of different durations are
compared at the same proportions of their duration. **Tracks** displays the path of each token, or of each speaker if you use
**Pool by**. If you set **Bins** to 2, each path is a simple arrow, from the mean of the first half of the vowel to that of the second
half. **Ellipses** represent the dispersion of all the measurements of a group, whatever their position on the path.

The summary table contains the mean formants at each point and the length of the path up to this point, in the unit of the chart. The
length of the whole path is a measure of the amount of movement, but it must be interpreted with caution: it is that of the mean
path, not the mean length of the paths of the tokens, and it increases with the number of points, since measurement error makes the
path less regular.

Trajectories
~~~~~~~~~~~~

A trajectory plot displays the evolution of a measurement over time. Each token is represented by a thin line (a *track*), and each
group by a thick line with a 95% confidence band. In a concordance in long layout, each match is a track. For other data, choose the
column that identifies each token in **Series**.

- **Align** allows you to compare tokens of different durations: *From onset* aligns their beginnings, and *Normalized* also
  aligns their ends.
- **Line** determines the central line of each group. The *median* is less affected by tracking errors than the *mean*, such as
  octave jumps in pitch. *None* only displays the tracks.
- **Bins** sets the number of time points at which the central line is calculated.
- **Tracks** displays the individual tokens, and **Smooth** draws curves instead of straight segments between the measured
  points.

If you choose the speaker in **Pool by**, the thin lines represent the mean track of each speaker, and the central line and its
band are calculated from these tracks, so that every speaker has the same weight.

Since the axes include all the values, a few tracking errors may compress the rest of the plot. In this case, set the range of the
Y axis in the **Customize…** dialog, or uncheck **Tracks**.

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

.. _stat-customize-dialog:

Customization and export
------------------------

**Customize…** allows you to change the title, the labels and the range of the axes, the limits of the color scale if the plot has one, and
the number of panels per row. If each measurement has its own axis, there is one range for each of them. On a :ref:`logarithmic scale <stat-axis-scales>`, the
range is in the original unit; with semitones, it is in semitones. These settings are kept when you change the variables, but not when you choose another type of plot. The
limits of the color scale are also reset when it represents another variable.

**Custom font** and **Text size** determine the text of the plots. The size, in points, is that of the axes and the legend (11 by default).
The margins, the legend, the lines and the points follow it, so that the plot keeps its proportions. A smaller text leaves more room for
the data, whereas a larger one remains legible if the figure is reduced in a document. In addition, the function :func:`export_figure` creates
figures of a given size, in which the text has exactly the size that you choose. Both settings are shared by the plots of the **Explore**, **Effects** and
**Diagnostics** tabs, and they are kept when you choose another type of plot.

The legend is inside the frame if there is enough room for it. If it would cover more than a fifth of the frame, it is on the right of
the plot instead, in several columns if there are many groups. In a small plot, its text is reduced if necessary, and long names are
shortened in the middle. The legend of a bar chart and that of a plot with several panels are always on the right.

.. _stat-lines-and-notes:

**Lines and notes** contains the marks that you add to the plot. Click **Add**, and then choose one of the following:

- A *horizontal line* or a *vertical line* is a dashed line at a value of an axis, for example the chance level in a plot of proportions
  or the boundary between two categories. It can have a label.
- A *note* is a short text at a position of the plot.

The positions are in the unit of the axes: hertz in a formant chart in hertz and semitones on an axis in semitones, for example. On a
logarithmic scale, they are in the original unit. The lines and notes are displayed in all the panels, and the axes are extended if
necessary, unless you chose their range. A line requires a numeric axis: a boxplot, for example, can only have horizontal lines, and
heatmaps and charts in three dimensions have none. Likewise, if each measurement has its own Y axis, only vertical lines are available.

To put several plots on the same page, use the function :func:`export_figure` :ref:`in a script <figure-page>`.

.. _stat-plot-colors:

**Colors…** opens a dialog in which you can choose one of the following palettes, and then the color of each group. The plot is
updated immediately.

.. list-table:: Palettes
   :header-rows: 1
   :widths: 25 75

   * - Palette
     - Use
   * - Default
     - Ten contrasting colors
   * - Color-blind safe
     - Eight colors that remain distinct with the most common forms of color blindness (Okabe and Ito's palette)
   * - Deep
     - Eight dark colors, suited to lines and points (ColorBrewer's Dark2)
   * - Soft
     - Eight light colors, suited to bars and boxes (ColorBrewer's Set2)
   * - Grayscale
     - Shades of gray, for printing in black and white. Beyond four groups, the shades are difficult to tell apart.

If the plot has no groups, you can choose its main color instead. If its colors represent a numeric variable, only the *Grayscale* palette
changes them. The colors are shared by the plots of the **Explore**,
**Effects** and **Diagnostics** tabs and are attached to the names of the groups: a vowel has the same color in a formant chart
and in an effects plot. They are kept until the analysis is closed, but they are not saved with it.

.. note::

   In the dark theme, colors that would be difficult to see are displayed in a lighter shade. Exported figures have a white
   background and use the exact colors that you chose.

.. _stat-level-order:

**Order…** opens a dialog in which you can choose the order of the levels of the categorical variables of the plot, for example
*i e a o u* instead of the order in which the vowels appear in the data. Choose a variable, and then drag its levels or use the
buttons **Up** and **Down**. The plot is updated immediately. The **Sort** menu arranges all the levels at once, and you can
then adjust the result:

.. list-table:: Sort menu
   :header-rows: 1
   :widths: 30 70

   * - Command
     - Order
   * - Default order
     - Order of the data in the **Explore** tab; reference level, then alphabetical order in the **Effects** tab
   * - Alphabetical
     - Alphabetical order, in which numbers are sorted by value (*s2* precedes *s10*)
   * - Number of observations
     - From the most frequent level to the least frequent one
   * - Median of *Y*
     - From the lowest median of the variable on the Y axis to the highest one, if this variable is numeric
   * - Reverse
     - Opposite of the current order

The order applies to the axes, the groups, the panels, the legend and the summary table. It belongs to the variable: it is kept
when you choose another type of plot, it is shared by the **Explore** and **Effects** tabs, and it is saved with the analysis.
It does not modify the models, whose reference level is chosen separately. Since the colors of a palette are assigned in the order
of the groups, they may change with this order, unlike the colors that you chose for a group. If new levels appear in the data,
they are displayed after the others. The command *Order of the levels in plots...* of the list of variables (right-click a column)
opens the same dialog.

**Save as** exports the plot as a PDF, SVG, PNG or TIFF file (see :ref:`figure-formats`), or the summary table. **Copy as script**, in the
same menu, copies a script that draws the same plot, which you can adapt, for example to create one figure per speaker (see
:ref:`plotting`). **Detach** displays the plot in a separate window.
