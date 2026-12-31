.. _plotting:

Plots
=====

The functions on this page create the same plots as the :ref:`analysis view <analysis-view>`. They are only available in the application, and not in scripts that are run :ref:`from a terminal <command-line>`.

.. code:: phon

   var data = load("/home/ana/vowels.csv")

   # Vowel chart with the mean and the 95% ellipse of each vowel, separately for women and men
   var p = plot("F1 ~ F2", data, "formant", group = "Vowel", facet = "Gender", means = true, ellipses = true)
   view(p)
   export_figure(p, "/home/ana/vowels.pdf", width = 16, height = 8)

.. note::

   The simplest way to find the options is to create the plot in the analysis view, and to choose ``Save as > Copy as script``.

To make a figure of a sound or an annotation, see :ref:`sound-type`.


Plots of data
-------------

.. function:: plot(formula as String, data as DataTable [, type as String] [, options as Table])

Creates a plot of a dataset or a concordance. The formula indicates the variables: ``"y ~ x"``, or ``"~ x"`` for a single variable. If the name of a column contains spaces or other special characters, write it between single quotes, as in ``"f0 ~ 'Normalized time'"``. A formula such as ``"F1 + F2 + F3 ~ Time"`` displays up to four measurements (see :ref:`below <plotting-measurements>`).

.. list-table::
   :header-rows: 1
   :widths: 22 28 50

   * - Type
     - Formula
     - Plot
   * - ``"auto"``
     - ``~ x`` or ``y ~ x``
     - Type that is suitable for the variables (the default)
   * - ``"histogram"``
     - ``~ x``
     - Histogram or density curve
   * - ``"bar"``
     - ``~ x`` or ``y ~ x``
     - Number of observations, or means
   * - ``"means"``
     - ``y ~ x``
     - Means connected by lines (interaction plot)
   * - ``"proportion"``
     - ``y ~ x``
     - Proportions of a binary variable, by category or :ref:`along a numeric variable <stat-rates>`
   * - ``"boxplot"``
     - ``y ~ x`` or ``~ y``
     - Box plots
   * - ``"scatter"``
     - ``y ~ x``
     - Scatter plot
   * - ``"heatmap"``
     - ``y ~ x``
     - Number of observations, percentage or mean for each combination of two categorical variables
   * - ``"formant"``
     - ``F1 ~ F2``, ``F3 ~ F2`` or ``F1 ~ F2 + F3``
     - Formant chart, in three dimensions with the last formula
   * - ``"trajectory"``
     - ``y ~ time``
     - Trajectories and their mean

The plots are described in :ref:`stat-exploratory-plots`. The values of the options must be suitable for the type of plot; otherwise, an error occurs.

.. list-table:: Variables
   :header-rows: 1
   :widths: 25 75

   * - Option
     - Value
   * - ``group``
     - Column whose levels have different colors
   * - ``color``
     - Scatter plots, formant charts in two dimensions and trajectories: numeric column displayed with a :ref:`color scale
       <stat-color-scale>`. It cannot be combined with ``group``. The colors themselves are chosen with ``colors`` and ``palette``.
   * - ``facet``
     - Column whose levels are in separate panels, or list of two columns that gives a :ref:`table of panels <stat-panels>`: ``["Vowel", "Gender"]``
       puts the vowels in columns and the genders in rows
   * - ``free_axes``
     - Axes that are not shared by the panels: ``"none"`` (the default), ``"x"``, ``"y"`` or ``"both"``. It requires ``facet`` and is not
       available for heatmaps.
   * - ``style``
     - Column that determines the shape of the points (scatter plots and formant charts) or the type of the lines (means,
       proportions and trajectories). It requires ``group``.
   * - ``label``
     - Scatter plots and formant charts: column whose values are written next to the points
   * - ``pool``
     - Column for which the observations are averaged first, for example the speaker. It is not available for histograms,
       bars of counts, and heatmaps of counts or percentages.
   * - ``value``
     - Heatmaps with ``cells = "mean"``: numeric column that is averaged in each cell
   * - ``path``
     - Formant charts in two dimensions: column that the :ref:`path <stat-formant-paths>` of each group follows, instead of the
       points. It is a time, or a categorical variable such as the age group.
   * - ``series``
     - Trajectories, and formant charts with a ``path`` over time: column that identifies each trajectory. It is not necessary for a
       concordance in long layout.
   * - ``order``
     - Order of the levels of categorical variables: a table that associates columns with the list of their levels. By default,
       the levels are in the order of the data.

The option ``order`` applies to the axes, the groups, the panels and the summary. The levels that are left out come last, and those
that the data do not contain are ignored:

.. code:: phon

   var p = plot("F1 ~ Vowel", data, "boxplot", group = "Gender", order = {"Vowel": ["i", "e", "a", "o", "u"], "Gender": ["F", "M"]})

.. list-table:: Content
   :header-rows: 1
   :widths: 25 25 50

   * - Option
     - Type of plot
     - Value
   * - ``bins``
     - ``histogram``, ``proportion`` with a numeric ``x``, ``trajectory``, ``formant`` with ``path``
     - Number of intervals, or 0 to choose it automatically (the default)
   * - ``show``
     - ``histogram``
     - ``"bars"`` (the default), ``"density"``, ``"bars+density"``, or ``"ridges"`` for the density curve of each level of ``group`` on a
       row of its own
   * - ``smoothing``
     - ``histogram``, ``scatter``, ``formant``
     - Smoothing of the density curves or of the ``contours``, between 0.1 and 5 (1 by default)
   * - ``bars``
     - ``bar``
     - Position of the bars of a ``group``: ``"dodge"`` (the default), ``"stack"`` or ``"fill"``
   * - ``cells``
     - ``heatmap``
     - Content of the cells: ``"count"`` (the default), ``"row"`` or ``"column"`` for the percentage of the row or of the column, or
       ``"mean"`` for the mean of ``value``
   * - ``error_bars``
     - ``bar``, ``means``
     - ``"ci"`` (the default), ``"se"``, ``"sd"`` or ``"none"``
   * - ``means``
     - ``boxplot``, ``scatter``, ``formant``
     - ``true`` to display the means
   * - ``points``, ``violins``
     - ``boxplot``
     - ``true`` to display the observations or their density
   * - ``points``
     - ``scatter``, ``formant``
     - ``false`` to hide the points, if the plot has contours, ellipses, means or lines
   * - ``regression``, ``loess``
     - ``scatter``
     - ``true`` to add a regression line or a smooth curve. ``span``, between 0.1 and 1, is the smoothness of the latter.
   * - ``logistic``
     - ``proportion`` with a numeric ``x``
     - ``true`` to add the curve of a logistic regression to each group
   * - ``ellipses``, ``level``
     - ``scatter``, ``formant``
     - ``true`` to add ellipses, and their confidence level (0.68 by default for scatter plots, and 0.95 for formant charts)
   * - ``contours``
     - ``scatter``, ``formant``
     - ``true`` to outline the smallest regions that contain given shares of the estimated distribution of each group
   * - ``contour_levels``
     - ``scatter``, ``formant``
     - Shares of the ``contours``: one to five numbers between 0.05 and 0.99 (``[0.5, 0.95]`` by default)
   * - ``reverse``
     - ``scatter``
     - ``true`` to reverse both axes
   * - ``scale``
     - ``formant``
     - ``"hertz"`` (the default), ``"bark"`` or ``"erb"``
   * - ``rotation``
     - ``formant``
     - Orientation of a chart in three dimensions: ``[azimuth, elevation]``, in degrees
   * - ``align``
     - ``trajectory``, ``formant`` with ``path``
     - Alignment of the trajectories: ``"none"`` (the default for trajectories), ``"onset"`` or ``"normalized"`` (the default for paths)
   * - ``line``
     - ``trajectory``, ``formant`` with ``path``
     - Central curve: ``"mean"`` (the default), ``"median"`` or ``"none"``
   * - ``tracks``
     - ``trajectory``, ``means``, ``proportion``, ``formant`` with ``path``
     - ``false`` to hide the individual trajectories, or the lines of the levels of ``pool``. They are hidden by default in a
       formant chart: use ``true`` to display them.
   * - ``smooth``
     - ``trajectory``
     - ``false`` to avoid smoothing the curve

.. _plotting-measurements:

If the formula has several measurements on its left-hand side, :ref:`each of them <stat-several-measurements>` has a row of panels and its own Y axis. They
are available for trajectories, means, boxplots and scatter plots. In a trajectory plot, ``same_panel = true`` draws them on the same axes,
provided that they have the same unit:

.. code:: phon

   var p = plot("F1 + F2 + F3 ~ 'Time (normalized)'", data, "trajectory", group = "Vowel", facet = "Gender")
   var q = plot("F1 + F2 + F3 ~ 'Time (normalized)'", data, "trajectory", group = "Vowel", same_panel = true)
   var r = plot("F1 + F2 ~ Vowel", data, "boxplot", ylim = {"F1": [200, 1000]})

With ``pool``, the plot displays the :ref:`means of the speakers <stat-pooled-means>` and their intervals, in which every speaker
has the same weight:

.. code:: phon

   var p = plot("Duration ~ Stress", data, "means", group = "Gender", pool = "Speaker")

In a plot of proportions, ``x`` can be a number, such as the speech rate or the step of a continuum. The summary then contains the
limits of the bins and, with ``logistic``, the intercept, the slope and the 50% point of each curve:

.. code:: phon

   var p = plot("Deleted ~ Rate", data, "proportion", group = "Style", bins = 8, logistic = true)
   summarize(p)

A numeric variable can be represented by the color of the points or of the trajectories. The first plot below displays the duration of each
vowel in this way; the second one is a heatmap of the mean duration of vowels according to the surrounding consonants:

.. code:: phon

   var p = plot("F1 ~ F2", data, "formant", color = "Duration", colorlim = [40, 200])
   var q = plot("Preceding ~ Following", data, "heatmap", cells = "mean", value = "Duration", pool = "Speaker")

If there are many observations, the shape of their distribution may be easier to read than the points. The first plot below displays the
:ref:`density contours <stat-density-contours>` of each vowel instead of its tokens; the second one draws the distribution of F0 for
each speaker on a row of its own:

.. code:: phon

   var p = plot("F1 ~ F2", data, "formant", group = "Vowel", contours = true, points = false)
   var q = plot("~ F0", data, "histogram", group = "Speaker", show = "ridges")

The contours are not available in three dimensions or with ``path``.

With ``path``, a formant chart displays the movement of each group, with an arrow at the end. The following plots show the movement of
diphthongs over time, and the change of vowels from one generation to the next:

.. code:: phon

   var p = plot("F1 ~ F2", data, "formant", group = "Vowel", path = "Time", series = "Token")
   var q = plot("F1 ~ F2", data, "formant", group = "Vowel", path = "Generation", pool = "Speaker", order = {"Generation": ["old", "young"]})

The options ``series``, ``bins`` and ``align`` require a numeric ``path``, and ``label`` and ``means`` are not available with it.

.. list-table:: Appearance
   :header-rows: 1
   :widths: 25 75

   * - Option
     - Value
   * - ``title``, ``xlab``, ``ylab``
     - Title of the plot and of the axes
   * - ``xscale``, ``yscale``
     - Scale of an axis with a numeric variable: ``"linear"`` (the default), ``"log"`` or ``"semitones"`` (relative to 100 Hz). The statistics are
       :ref:`calculated on this scale <stat-axis-scales>`. ``xscale`` applies to histograms, scatter plots and proportions, and ``yscale`` to means,
       boxplots, scatter plots and trajectories.
   * - ``xlim``, ``ylim``
     - Limits of the axes, for example ``[200, 1000]``. They are in the original unit with a logarithmic scale, and in semitones with the scale
       in semitones. With several measurements, ``ylim`` is a table such as ``{"F1": [200, 1000]}``.
   * - ``colorlim``
     - Limits of the color scale of a heatmap or of ``color``, for example ``[40, 200]``. The values beyond them have the color of the
       nearest limit.
   * - ``columns``
     - Number of panels per row with ``facet`` (automatic by default). It is not available for a table of panels.
   * - ``palette``
     - ``"default"``, ``"colorblind"``, ``"deep"``, ``"soft"`` or ``"grayscale"`` (see :ref:`the palettes <stat-plot-colors>`)
   * - ``colors``
     - Colors of the groups: a table with the names of the groups, or a list in the order of the legend. If the plot has no
       groups, a single color. It is not available with ``color``, nor for a heatmap of means.
   * - ``font``, ``font_size``
     - Font of the plot, and size of its text in points, between 4 and 36 (11 by default). The margins, the legend and the points follow the size.
   * - ``hline``, ``vline``
     - Horizontal or vertical :ref:`lines <stat-lines-and-notes>`: a value of the axis, a list of values, or a table that associates labels with
       values. They require a numeric axis.
   * - ``notes``
     - List of notes. Each of them is a list that contains its position on both axes and its text: ``[1500, 300, "merger"]``.

A color is a name, such as ``"darkred"``, or a hexadecimal code, such as ``"#1f77b4"``. In a table, the groups that are left out
have the colors of the palette:

.. code:: phon

   var p = plot("F1 ~ F2", data, "formant", group = "Vowel", palette = "colorblind", colors = {"a": "#d62728"})

The lines and the notes have their positions in the unit of the axes, as is the case for ``xlim`` and ``ylim``, and they are drawn in every
panel. The first plot below has a line at chance level; the second one has two vertical lines, only one of which has a label, and a note:

.. code:: phon

   var p = plot("Correct ~ Step", data, "proportion", group = "Language", hline = {"chance level": 0.5}, font_size = 9)
   var q = plot("F1 ~ F2", data, "formant", group = "Vowel", vline = {"boundary": 1500, "": 2000}, notes = [[1200, 700, "merger"]])

The following plots display the geometric mean of the duration, and the pitch in semitones with a separate Y axis for each speaker:

.. code:: phon

   var p = plot("Duration ~ Stress", data, "means", yscale = "log", facet = ["Vowel", "Gender"])
   var q = plot("F0 ~ Time", data, "trajectory", yscale = "semitones", facet = "Speaker", free_axes = "y")

The following script creates one figure per speaker:

.. code:: phon

   for speaker in ["s01", "s02", "s03"] do
       var rows = filter(data, "Speaker == '{speaker}'")
       var p = plot("F1 ~ Time", rows, "trajectory", series = "Token", group = "Vowel")
       export_figure(p, "/home/ana/F1_{speaker}.png")
   end

To draw values that were calculated in a script, gather them in a dataset with :func:`create_dataset`.


Plots of models
---------------

.. function:: plot(model as Model, data as DataTable [, type as String] [, options as Table])

Creates a plot of a model. ``data`` must be the data to which the model was fitted.

.. list-table::
   :header-rows: 1
   :widths: 25 75

   * - Type
     - Plot
   * - ``"effects"``
     - :ref:`Effect <stat-effects-plots>` of a predictor (the default)
   * - ``"residuals"``, ``"qq"``
     - Residuals as a function of the fitted values, or normal Q-Q plot
   * - ``"scaled_residuals"``, ``"scaled_qq"``
     - The same for the :ref:`scaled residuals <stat-scaled-residuals>`. The options are ``nsim``, ``seed`` and ``random_effects``, as for :func:`dharma`.
   * - ``"acf"``
     - Autocorrelation of the residuals of a GAM
   * - ``"collinearity"``
     - :ref:`Variance inflation factors <stat-collinearity>` of the terms
   * - ``"ppc"``
     - Bayesian models: :ref:`posterior predictive check <stat-posterior-predictive-check>`
   * - ``"posterior"``
     - Bayesian models: :ref:`posterior densities <stat-posterior-densities>`. The option ``coefficients`` is the list of the coefficients.

.. code:: phon

   var m = fit("F1 ~ Vowel + s(Time, by=Vowel) + s(Speaker, bs=re)", data)
   view(plot(m, data, term = "Time", by = "Vowel"))
   view(plot(m, data, term = "Time", re_form = "Speaker", levels = ["s01", "s04"]))
   view(plot(m, data, term = "Time", by = "Vowel", points = "partial"))
   export_figure(plot(m, data, "scaled_qq"), "/home/ana/qq.pdf")

.. list-table:: Options of effects plots
   :header-rows: 1
   :widths: 25 75

   * - Option
     - Value
   * - ``term``
     - Predictor on the horizontal axis. With a list of two numeric predictors, the plot is a surface.
   * - ``by``
     - Categorical predictor: one curve per level
   * - ``re_form``
     - Random effect: one curve per level, for example per speaker. It cannot be combined with ``by``.
   * - ``levels``
     - List of the levels of ``re_form`` to display
   * - ``points``
     - :ref:`Data <stat-effects-data>` displayed behind the predictions: ``"observations"``, ``"means"`` or ``"partial"`` (partial
       residuals). They are not available for surfaces.
   * - ``pool``
     - Grouping factor of the model with one mean per level, for example the speaker. It is required by ``points = "means"``.
   * - ``intervals``, ``legend``
     - ``true`` or ``false`` to display or hide the intervals or the legend
   * - ``scale``
     - ``"model"`` (the default), or ``"original"`` to display transformed variables in their original unit
   * - ``order``
     - Order of the levels of categorical variables, as for the plots of data. By default, the reference level comes first,
       followed by the other levels in alphabetical order.

The options ``title``, ``xlab``, ``ylab``, ``xlim``, ``ylim``, ``palette``, ``colors``, ``font``, ``font_size``, ``hline``, ``vline`` and ``notes`` are
available for all the types.


Use of a plot
-------------

.. function:: view(plot as Plot)

Displays a plot in the analysis view, where it can be modified.

------------

.. function:: export_figure(plot as Plot, path as String [, options as Table])

Saves a plot to a file. The extension determines the format: ``.pdf``, ``.svg``, ``.png`` or ``.tif``. The options are ``width`` and ``height``, in centimeters (16 × 10 by default), ``dpi`` (300 by default), ``title``, and ``font`` and ``font_size``, which replace those of the plot.

------------

.. _figure-page:

.. function:: export_figure(figures as List, path as String [, options as Table])

Puts several figures on the same page, from left to right and from top to bottom. The list can contain plots, sounds and annotations. To give options to a sound or to an annotation, replace it with a list that contains the sound or the annotation and a table of the options described for :func:`export_figure`, except the size and the resolution, which are those of the page. The following script places the spectrogram of a word next to the trajectories of its formants, above a formant chart:

.. code:: phon

   var spectrogram = [annot, {"t1": 1.2, "t2": 1.8, "panels": ["spectrogram"], "layers": [1]}]
   var p = plot("F1 + F2 ~ Time", data, "trajectory", group = "Vowel", same_panel = true)
   var q = plot("F1 ~ F2", data, "formant", group = "Vowel", means = true)
   export_figure([spectrogram, p, q], "/home/ana/figure2.pdf", columns = 2, letters = true, width = 17, height = 14, font_size = 8)

.. list-table:: Options
   :header-rows: 1
   :widths: 25 75

   * - Option
     - Value
   * - ``columns``
     - Number of columns (2 by default)
   * - ``letters``
     - ``true`` to write (a), (b), (c)... at the top left of the figures
   * - ``widths``, ``heights``
     - Proportions of the columns and of the rows: with ``widths = [2, 1]``, the first column is twice as wide as the second one. By default, all
       the figures have the same size.
   * - ``width``, ``height``
     - Size of the page in centimeters. The default width is 16, and by default the height of a figure is three quarters of its width.
   * - ``font``, ``font_size``
     - Font of the text and its size in points. On a page, the default values are those of each plot, and 11 points for sounds and annotations.
   * - ``dpi``
     - Resolution of images and spectrograms (300 by default)

Each plot keeps its own legend and its own axes.

------------

.. function:: summarize(plot as Plot)

Displays the numbers that the plot represents, such as the means and the confidence intervals.

Fields
~~~~~~

.. list-table::
   :widths: 25 75

   * - ``summary``
     - ``Dataset`` that contains the numbers represented by the plot
   * - ``nobs``, ``missing``
     - Number of rows that are represented, and number of rows that are omitted because of a missing value
   * - ``kind``, ``formula``
     - Type of the plot and formula
   * - ``title``, ``xlab``, ``ylab``
     - Titles
