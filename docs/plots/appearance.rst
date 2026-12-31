.. title:: Colors, order, text and annotations of plots
.. meta::
   :description: Change the colors, the order of the categories, the text size and the axes of a plot, and add reference lines and notes to it.

.. _plots-appearance:

Appearance of plots
===================

The buttons above a plot change its appearance: **Customize…** opens the settings of the axes, of the text and of the marks, **Colors…** those of the
colors, and **Order…** the order of the categories. Most of these settings are also options of the function :ref:`plot <plotting>`.

.. _stat-customize-dialog:

Titles and axes
---------------

**Customize…** allows you to change the title, the labels and the range of the axes, the limits of the color scale if the plot has one, and
the number of panels per row. If each measurement has its own axis, there is one range for each of them. On a :ref:`logarithmic scale <stat-axis-scales>`, the
range is in the original unit; with semitones, it is in semitones. These settings are kept when you change the variables, but not when you choose another type of plot. The
limits of the color scale are also reset when it represents another variable.

Text and legend
---------------

**Custom font** and **Text size** determine the text of the plots. The size, in points, is that of the axes and the legend (11 by default).
The margins, the legend, the lines and the points follow it, so that the plot keeps its proportions. A smaller text leaves more room for
the data, whereas a larger one remains legible if the figure is reduced in a document. To obtain a figure of a
given size, in which the text has exactly the size that you choose, see :ref:`figure-size`. Both settings are shared by the plots of the **Explore**, **Effects** and
**Diagnostics** tabs, and they are kept when you choose another type of plot.

The legend is inside the frame if there is enough room for it. If it would cover more than a fifth of the frame, it is on the right of
the plot instead, in several columns if there are many groups. In a small plot, its text is reduced if necessary, and long names are
shortened in the middle. The legend of a bar chart and that of a plot with several panels are always on the right.

.. _stat-lines-and-notes:

Lines and notes
---------------

**Lines and notes** contains the marks that you add to the plot. Click **Add**, and then choose one of the following:

- A *horizontal line* or a *vertical line* is a dashed line at a value of an axis, for example the chance level in a plot of proportions
  or the boundary between two categories. It can have a label.
- A *note* is a short text at a position of the plot.

The positions are in the unit of the axes: hertz in a formant chart in hertz and semitones on an axis in semitones, for example. On a
logarithmic scale, they are in the original unit. The lines and notes are displayed in all the panels, and the axes are extended if
necessary, unless you chose their range. A line requires a numeric axis: a boxplot, for example, can only have horizontal lines, and
heatmaps and charts in three dimensions have none. Likewise, if each measurement has its own Y axis, only vertical lines are available.

.. _stat-plot-colors:

Colors
------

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

Order of the categories
-----------------------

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
