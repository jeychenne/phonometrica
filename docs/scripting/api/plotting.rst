.. _plotting:

Plotting
========

Scripts draw the same plots as the analysis view: the plots of the **Explore** tab for data, and those of the
**Effects** and **Diagnostics** tabs for fitted models (see :ref:`analysis-view`). The plotting functions follow the
model-fitting functions: :func:`plot` computes a plot from a formula and a data table, as :func:`fit` fits a model,
and returns a ``Plot`` value, which :func:`view` shows, :func:`export_figure` writes to a file and :func:`summarize`
prints.

A plot made by a script is the plot the tab would draw with the same choices, and the tab can give the script that
makes the plot on screen: choose ``Copy as script`` in the ``Save as`` menu of the Explore, Effects or Diagnostics tab.
This is also the simplest way to learn the options.

These functions need the graphical interface: they are not available in scripts run from the command line.

.. code:: phon

   var ds = get_dataset("/home/me/data/vowels.csv")

   # Vowel chart with the mean and the 95% ellipse of each vowel, one panel per gender
   var p = plot("F1 ~ F2", ds, "formant", group = "vowel", facet = "gender", means = true, ellipses = true)
   view(p)
   export_figure(p, "/home/me/figures/vowels.pdf", width = 16, height = 8)

   # Interaction plot, and the numbers behind it
   var p2 = plot("duration ~ stress", ds, "means", group = "condition", error_bars = "se")
   summarize(p2)
   var means = p2.summary


Plots of data
-------------

.. function:: plot(formula as String, data as DataTable [, kind as String] [, options as Table])

Returns a ``Plot`` of the data table ``data`` (a dataset or a concordance). ``formula`` gives the variables on the axes:
``"y ~ x"``, or ``"~ x"`` for a single variable. Columns whose name is not a plain identifier are quoted, as in
:func:`fit`: ``"f0 ~ 'Time (normalized)'"``. ``kind`` is one of the plot types of the Explore tab (``"auto"`` if it is
omitted):

====================  =========================  ===========================================================
kind                  formula                    plot
====================  =========================  ===========================================================
``"auto"``            ``~ x`` or ``y ~ x``       chosen from the types of the variables, as **Auto** does
``"histogram"``       ``~ x``                    histogram (and density curves) of a numeric variable
``"bar"``             ``~ x`` or ``y ~ x``       counts of the levels of x, or means of y for each level of x
``"means"``           ``y ~ x``                  means of y for each level of x, joined by group (interaction plot)
``"proportion"``      ``y ~ x``                  proportion of a binary y for each level of x
``"boxplot"``         ``y ~ x`` or ``~ y``       boxes of y for each level of x, or one box
``"scatter"``         ``y ~ x``                  scatter plot of two numeric variables
``"heatmap"``         ``y ~ x``                  counts of the combinations of two categorical variables
``"formant"``         ``F1 ~ F2``, ``F3 ~ F2``   formant chart (both axes reversed)
                      or ``F1 ~ F2 + F3``
``"trajectory"``      ``y ~ time``               tracks of y over time, with their mean or median
====================  =========================  ===========================================================

For a formant chart, the formula gives the chart: ``"F1 ~ F2"`` is the vowel chart (F2 across, F1 up), a formula
whose left side is a column named ``F3`` is the F2 × F3 chart, and ``"F1 ~ F2 + F3"`` is the 3D chart, with F3 in
depth. A ``+`` is only allowed in this case.

The options are named arguments, or a ``Table`` (see :ref:`named arguments <named_arguments>`):
``plot("F1 ~ F2", ds, "formant", group = "vowel")`` is the same as ``plot("F1 ~ F2", ds, "formant", { "group":
"vowel" })``. They have the names of the choices of the Explore tab:

**Variables** (column names):

* ``group``: one color per level (not for heatmaps). With a bar chart or a boxplot, side-by-side bars or boxes; with a
  histogram, overlaid histograms.
* ``facet``: one panel per level (not for the 3D formant chart). The colors of ``group`` and the shapes of ``style`` are
  the same in all the panels.
* ``pool`` (scatter, formant): one point per group and level of this column, at the mean of its rows
  (in each panel, with ``facet``).
* ``style`` (scatter, formant, with ``group``): the marker shape varies with this column.
* ``label`` (scatter, formant): the values of this column are written at the points.
* ``series`` (trajectory): the column that identifies each track. A concordance in long layout has one track per match
  without it.

**Options of each kind**:

* histogram: ``bins`` (a whole number from 0 to 200; 0 = automatic, the default), ``show`` (``"bars"``, the default,
  ``"bars+density"`` or ``"density"``), ``smoothing`` (the bandwidth factor of the density curves, from 0.1 to 5; 1 by
  default, Silverman's rule). ``smoothing`` needs density curves: ``show = "density"`` or ``show = "bars+density"``.
* bar: ``bars`` (``"dodge"``, the default, ``"stack"`` or ``"fill"``: the layout of bars of counts, so only with a
  formula ``"~ x"`` and a ``group``), ``error_bars`` (only for bars of means, ``"y ~ x"``: ``"ci"``, the default,
  ``"se"``, ``"sd"`` or ``"none"``).
* means: ``error_bars``.
* boxplot: ``means``, ``points``, ``violins`` (Booleans, ``false`` by default).
* scatter: ``regression``, ``loess`` (Booleans, ``false`` by default), ``span`` (the fraction of the points in each
  local fit of the LOESS curve, from 0.1 to 1; 0.75 by default; needs ``loess = true``), ``means``, ``ellipses``
  (Booleans, ``false`` by default), ``level`` (the confidence level of the ellipses, from 0.5 to 0.99; 0.68 by
  default), ``reverse`` (reverse both axes, as in a formant chart; ``false`` by default).
* formant: ``means``, ``ellipses`` (ellipsoids in 3D), ``level`` (0.95 by default), ``scale`` (``"hertz"``, the
  default, ``"bark"`` or ``"erb"``), ``rotation`` (the view of the 3D chart only: ``[azimuth, elevation]`` in degrees;
  about ``[31.5, 20]`` by default).
* trajectory: ``bins`` (the time bins of the mean, from 0 to 200; 0 = automatic), ``align`` (``"none"``, the default,
  ``"onset"`` or ``"normalized"``), ``tracks``, ``smooth`` (Booleans, ``true`` by default), ``line`` (``"mean"``, the
  default, ``"median"`` or ``"none"``). ``align`` and ``tracks`` have no effect without tracks (a ``series``, or a
  concordance in long layout).

**Title and axes** (all kinds; the **Customize** dialog of the tab): ``title``, ``xlab``, ``ylab``, ``xlim`` and
``ylim`` (two different numbers, in either order, e.g. ``[200, 1000]``; a ``List`` or an ``Array``), ``columns`` (the
number of panels per row of a faceted plot, from 0 to 8; 0 = automatic, at most 4 per row).

Options are checked strictly: an unknown option, an option that does not apply to the kind of plot, or a value of the
wrong type raises an error, as do variables that do not suit the kind (``"Histogram needs a numeric X."``, the hint of
the Explore tab). With ``"auto"``, the options must apply to the kind that was chosen. The defaults do not depend on the
preferences, so that a script draws the same plot on every machine.

Example::

   var ds = get_dataset("/home/me/data/f0.csv")

   # f0 contours, one figure per speaker
   for spk in ["s01", "s02", "s03"] do
       var sub = filter(ds, "speaker == '" & spk & "'")
       var p = plot("f0 ~ time", sub, "trajectory", series = "token", group = "tone", align = "normalized", line = "median")
       export_figure(p, "/home/me/figures/f0_" & spk & ".png", dpi = 300)
   end

To plot values computed in a script, make a dataset of them with :func:`create_dataset`::

   var d = create_dataset(["time", "f0"], [times, values])
   view(plot("f0 ~ time", d, "scatter", loess = true))


Plots of models
---------------

.. function:: plot(model as Model, data as DataTable [, kind as String] [, options as Table])

Returns a ``Plot`` of a model fitted by :func:`fit` on ``data`` (as for :func:`export_r`, the model needs the data it
was fitted on). ``kind`` is ``"effects"`` (the default: the **Effects** tab) or a plot of the **Diagnostics** tab:

======================  ==========================================================
kind                    plot
======================  ==========================================================
``"effects"``           effect of a predictor, the others held fixed
``"residuals"``         residuals against fitted values
``"qq"``                normal Q-Q plot of the residuals
``"scaled_residuals"``  scaled (simulation-based) residuals against the ranks of the predictions (the plot
                        **Scaled Residuals vs Predicted**)
``"scaled_qq"``         Q-Q plot of the scaled residuals against the uniform
``"acf"``               autocorrelation of the residuals (frequentist GAMs)
``"ppc"``               posterior predictive check (Bayesian models)
``"posterior"``         posterior densities of the coefficients (Bayesian models)
======================  ==========================================================

Options of effects plots, which use the names of :func:`predict` where it has the same choice:

* ``term``: the predictor on the X axis (by default, as in the tab: the first predictor, or the covariate of the first
  smooth term). A ``List`` of two numeric predictors draws a surface (the **and** choice of the tab).
* ``by``: a categorical predictor: one curve per level.
* ``re_form``: a random-effects grouping factor (or the factor of a random-effect smooth): one curve per level,
  including its random effects (the **per** choice of the tab). ``"none"`` (the default) gives the population-level
  prediction. Cannot be used with ``by``.
* ``levels``: a ``List`` of the levels of ``re_form`` to draw (all by default). Needs ``re_form``.
* ``intervals``, ``legend``: Booleans. By default, intervals are drawn for population-level curves and not for one
  curve per group.
* ``scale``: ``"model"`` (the default) or ``"original"``, to undo the transformation of a transformed response or
  predictor (e.g. ``log(duration)``).

``"posterior"`` takes ``coefficients``, the list of the coefficients to draw. ``"scaled_residuals"`` and
``"scaled_qq"`` take ``nsim``, the number of simulated data sets (an integer from 2 to 5000, 1000 by default), and
``seed``, the seed of the simulations (an integer from 0 to 4294967295, 42 by default), as :func:`dharma`. All model
plots take ``title``, ``xlab``, ``ylab``, ``xlim`` and ``ylim``.

Example::

   var ds = get_dataset("/home/me/data/formants.csv")
   var m = fit("F2 ~ vowel + s(time, by=vowel) + s(speaker, bs=re)", ds)
   view(plot(m, ds, term = "time", by = "vowel"))
   view(plot(m, ds, term = "time", re_form = "speaker", levels = ["s01", "s04"]))
   export_figure(plot(m, ds, "scaled_qq"), "/home/me/figures/qq.pdf")


Plot fields
-----------

A ``Plot`` has the following read-only fields:

.. attribute:: kind

The kind of plot drawn: the kind given to :func:`plot`, or the one ``"auto"`` chose.

.. attribute:: formula

The formula of a plot of data (empty for a model plot).

.. attribute:: nobs

The number of rows drawn: those that have a value for every variable of the plot (for a model plot, the number of
observations of the model).

.. attribute:: missing

The number of rows of the data table that are not drawn.

.. attribute:: title

.. attribute:: xlab

.. attribute:: ylab

The title and the axis labels, as drawn.

.. attribute:: summary

The numbers behind the plot, as a ``Dataset``: the **Summary** table of the Explore tab (counts, means and confidence
intervals, quartiles, the central track of trajectories...), the predictions drawn in an effects plot (``Fit``, ``CI
lower``, ``CI upper``, the same columns as :func:`predict`), or the tests of the scaled residuals (for a family whose
dispersion test is not informative, its row is labelled so: see :func:`dharma`). Statistics are
numeric columns, with missing values where the statistic cannot be computed. The dataset is not added to the project.


Functions on plots
------------------

.. function:: view(plot as Plot)

Shows a plot. A plot of data is shown in the Explore tab of an analysis of its data, with the choices of the tab set to
those of the plot, so that you can click its points to open their rows, rotate a 3D chart or change the plot. An
analysis of the same data that has no model and no file, such as one opened by an earlier ``view()``, is reused. A plot
of a model is shown in the Effects or Diagnostics tab of a new analysis holding the model. These analyses are not saved
unless you save them.

------------

.. function:: export_figure(plot as Plot, path as String [, options as Table])

Writes a plot to the file ``path``, whose extension gives the format: ``.pdf``, ``.svg``, ``.png``, or ``.tif`` and
``.tiff``, as for sounds (see :func:`export_figure`). The figure has a white background. Options:

* ``width``, ``height`` (numbers): the size of the figure, in centimetres, from 2 to 100 (default: 16 × 10). The plot is
  laid out at that size, with its text at 11 pt: a smaller figure has larger text relative to it.
* ``dpi`` (number): the resolution of PNG and TIFF files, from 72 to 2400 (default: 300).
* ``title`` (string): a title instead of the plot's.

Sizes and resolutions outside these ranges are brought within them. Any other option raises an error: unlike figures
of sounds, plots have no ``font``, ``font_size`` or ``colour`` option. The plot is drawn again from its data when it is
written, so a data table edited since :func:`plot` gives the edited values.

------------

.. function:: summarize(plot as Plot)

Prints the plot's title and its summary table (see the ``summary`` field) to the console, one line per row, with the
key columns (facet, group, level...) aligned to the left and the statistics to the right. A plot without a summary
(e.g. a residuals plot) prints ``(no summary for this plot)``.

Example::

   summarize(plot("f1 ~ vowel", ds, "means", group = "gender"))
