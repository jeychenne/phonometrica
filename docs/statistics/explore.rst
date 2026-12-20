.. _stat-exploratory-plots:

Exploratory plots
=================

The **Explore** tab (exploratory data analysis) lets you visualize your data before fitting a model.
Axes show the :ref:`units <units>` of the variables. It is
organized around four roles you can fill: a **plot type**, the **variables** that map to it,
the **overlay options** that customize what's drawn, and a **Customize dialog** for cosmetic
adjustments.

The tab's bar has **Refresh** (read the data again, after editing it in its table) and **Customize…** on the left, and
**Save as** (the plot as a PNG image, a PDF or an SVG file, or the summary as a CSV file) and **Detach** on the right.
**Copy as script**, in the **Save as** menu, puts on the clipboard the script that draws the plot with :func:`plot`,
with every choice of the tab: run it to draw the same plot, or change it to draw the plot for each speaker of a corpus
(see :ref:`plotting`).
Below it, a strip holds the choices: the plot type and the variables on the first row, the options of the current
plot type (bins, overlays, ellipses…) on a second row when it has any. When the tab is too narrow for all of them,
the rows wrap onto more lines (a label always stays with its menu).

.. screenshot:: stat-explore
   :alt: A boxplot of F1 for each vowel, above a table of summary statistics

   The F1 of each vowel, as boxplots.

.. screenshot:: vowels
   :alt: The vowels of a speaker by F1 and F2, with means and ellipses

   The vowel space of one speaker, as a formant chart.

.. _stat-choosing-a-plot-type:

Choosing a plot type
--------------------

The **Plot** menu, first in the strip of choices, selects what kind of chart to build:

- **Auto** (default) infers the chart from the variables you select. The original inference
  rules apply: Numeric × Numeric → scatter, Numeric × (none) → histogram, Categorical × Numeric
  → boxplot, Categorical × (none) → bar chart.
- **Histogram**, **Bar chart**, **Boxplot**, **Scatter** force a specific chart. If the
  selected variables don't fit (e.g. Histogram with a categorical X), a short hint appears
  below the plot — for instance, *"Histogram needs a numeric X; "survey" is categorical."* —
  and the variable combos stay populated so you can fix the selection without losing context.
- **Bar chart** counts the rows of each level of a categorical X. With **Y** set to a
  numeric variable, it shows instead the mean of Y for each level of X, with error bars
  (for instance, mean vowel duration by stress, grouped by condition).
- **Means** shows the mean of a numeric Y for each level of a categorical X, with error
  bars, and joins the means of each **Group** level with a line: the interaction plot of,
  for instance, vowel duration by stress × condition, or VOT by place × voicing. Unlike a
  boxplot (medians), it shows means; unlike **Proportion**, Y can be any numeric variable.
  The groups are slightly offset sideways so that their error bars do not overlap.
- **Proportion** shows, for each level of a categorical X, the proportion of a binary Y
  (two numeric values, such as 0 and 1: the larger counts as a success), with 95% Wilson
  intervals, one line per Group level.
- **Heatmap** shows the counts of the combinations of two categorical variables.
- **Formant chart** is a Scatter with axes reversed by convention (high values at the
  bottom-left, as in F1 × F2 plots), and the redundant Formant checkbox is hidden. Its
  **Chart** choice selects the formants: **F1 × F2** (the vowel chart: F2 across, F1 up),
  **F2 × F3** (F2 across, F3 up, e.g. for front rounded vowels such as French /y/ and /ø/,
  which differ from /i/ and /e/ mainly in F3), or **F1 × F2 × F3 (3D)**. The slots are
  renamed after the formants, and columns named F1, F2 and F3 (as in formant concordances)
  fill them automatically. Its **Scale** choice converts the frequencies to **Bark**
  (Traunmüller 1990) or **ERB**-rate (Glasberg & Moore 1990) before plotting: means,
  ellipses and the summary table are then computed on the converted values, and the axes
  say which unit they show.

  The **3D** chart draws F2 across, F1 up (both reversed) and F3 in depth, in a box with
  ticks on its front edges. **Drag** it to rotate it, and **double-click** to go back to
  the initial view; the view is kept when you change the variables, and exported figures
  show it as it is on screen. Group, Label and Means work as in 2D (each mean is labelled
  with its group's name), and so does **Pool by** (one point per group and pool level, at
  the mean of its rows; pooled points cannot be clicked). **Ellipsoids** draws the
  confidence ellipsoid of each group with at least 4 points, at the chosen level (the
  ellipsoid of the three formants' covariance, scaled by the χ² quantile with 3 degrees of
  freedom): its outline as seen from the current angle, lightly filled, with its three
  principal rings. Style, Facet and the axis ranges of Customize do not apply. A click on
  a point (without dragging) opens its row.
- **Trajectory** draws a numeric Y over time: f0 contours, formant trajectories, or any
  measure taken at several points of each token. Each token is a thin line (a *track*), and
  the mean (or median) track of each group is drawn on top with a 95% confidence ribbon. The X slot is
  renamed **Time**; with a concordance in long layout, it is set to *Time (normalized)* when
  that column exists, and each match is a track.

Switching the plot type clears every variable slot (X, Y, Group, Facet, Pool, Style, Label)
so prior selections from a different chart don't carry over and produce surprising results.
Any customization you set via the Customize dialog (see below) is also reset on type change.

.. _stat-variables:

Variables
---------

Variable slots adapt to the active plot type:

- **X** and **Y**: the primary axes. Required by all plot types except Histogram, which
  takes only X, and Bar chart, which counts X's levels without Y and shows means of Y with
  it. **Boxplot** also takes a single numeric variable, in X or
  in Y, and then draws one box of its values; otherwise it needs a categorical X and a
  numeric Y.
- A numeric column that contains only 0s and 1s is accepted as a categorical variable by the
  plot types that need one (the X of a bar chart, a boxplot or a proportion plot, and both
  variables of a heatmap). **Auto** treats it as numeric.
- **Group**: split the data within each panel into colored subseries. Works for every
  plot type:

  - In **Histogram**, groups appear as overlaid translucent fills with their own legend.
  - In **Bar chart**, groups appear as side-by-side (dodged) sub-bars.
  - In **Boxplot**, groups appear as side-by-side boxes clustered by primary X level (or
    side by side in the middle of the plot for a single variable).
  - In **Scatter** / **Formant chart**, groups encode color (and, with Style, marker shape).

- **Facet**: split the plot into one panel per level of a categorical variable (small
  multiples). All four chart types support it. Group and Facet combine: facet by speaker,
  group by condition → overlaid histograms per speaker. A group has the same color in every
  panel, and a level of Style the same shape, even if a panel lacks some of them. By default panels are laid out
  near-square with a cap of four columns per row so each panel stays readable; you can
  override the column count via Customize.
- **Pool by** *(Scatter / Formant chart)*: average the X and Y values of each level of a
  variable before plotting — e.g. pool by speaker to get one point per speaker. With Group,
  there is one point per group and pool level (one per speaker and vowel), and with Facet,
  the averages are computed within each panel. Fit lines, ellipses, axis ranges and the
  summary table are then those of the averaged points.
- **Style** *(Scatter / Formant chart with Group set)*: differentiate marker shape (and
  ellipse line style) by a second categorical variable. Color continues to encode Group. The
  legend shows both, and the rows without a value for Style are left out.
- **Label** *(Scatter)*: render the value of a variable as text at each data point.
- **Series** *(Trajectory)*: the column that identifies each track, such as a token id: the
  rows that share a value form one track. With a concordance in long layout, the default,
  *(each match)*, makes one track of each match. With *(None)* on other data, no tracks are
  drawn, only the mean, and each row counts as one observation.

.. _stat-overlay-options:

Overlay options
---------------

Which overlays are visible depends on the active plot type and the variable selection.

Histogram:

- **Bins**: histogram bin count (0 = automatic, using Sturges' rule).
- **Show**: **Bars** (the default), **Bars + density** or **Density**. *Bars + density*
  overlays a kernel density estimate on the bars, scaled to them: when Group is set, one
  curve is drawn per group, colored to match its bars and scaled to that group's count so
  curve heights match the matching group's bars. *Density* draws the density curves alone,
  filled, as densities (each of area 1, like ggplot2's ``geom_density()``): groups of very
  different sizes then compare by their shapes, and the curves extend a little beyond the
  data, as kernel densities do. The Y axis is then labelled *Density*, and **Bins** is
  hidden. When Facet is set, each panel gets its own curve(s), on shared axes.
- **Smoothing**: bandwidth adjustment factor for the density curves (1.00 = Silverman's
  rule of thumb).

Bar chart:

- **Bars** *(counts, with Group set)*: **Side by side** (the default), **Stacked** (the
  groups of each level of X on top of each other, so the height is the level's total), or
  **100 %** (stacked and rescaled to 100, showing the share of each group within each level
  of X, for instance the share of each variant of a variable for each speaker). Shares are
  written in the bars when they fit.
- **Error bars** *(means, with Y set)*: **95% CI** (the default; a Student *t* confidence
  interval of the mean), **± 1 SE** (standard error), **± 1 SD** (standard deviation), or
  **None**. The caption under the title says what they show (in a faceted plot, the title
  does). Bars of means start at 0 and go below it for negative means.

The legend of the groups is drawn to the right of the plot, so that it never hides a bar.

Means:

- **Error bars**: as for bars of means (above).

Boxplot:

- **Means**: mark the mean of each box with a red diamond.
- **Points**: draw every value as a point, spread sideways at random (the same way each
  time) so that they do not overlap; they are fainter when there are many. Outliers are
  among them. Every point can be clicked to open its source row (see below).
- **Violins**: draw the distribution of each box as a violin, a kernel density of its
  values (Gaussian, with Silverman's bandwidth, as R's ``bw.nrd0``) mirrored on both sides
  and trimmed to the range of the values, with a narrower box inside. Each violin is as
  wide as its slot where its density is highest, so that the shapes compare; the number of
  values is in the summary table and, with Points, in the points, which then stay within
  the violin's outline.

Scatter and Formant chart:

- **Regression line** *(Scatter)*: overlay an OLS regression line. Hidden for Formant
  charts where a global regression isn't meaningful.
- **LOESS** *(Scatter)*: overlay a LOESS smoother, for relations that are not straight
  lines (F2 by age, f0 by position in the utterance…): a local quadratic regression with
  tricube weights, as R's ``loess`` and ggplot2's ``geom_smooth()``, drawn with its 95%
  confidence band. With Group, each group gets its own curve, over the range of its own
  values; with Pool by, the curve follows the pooled points. **Span** is the fraction of the
  points in each local fit (0.75 by default, as in R): smaller values follow the data more
  closely, larger values smooth more. The fit and its standard errors are those of
  ``loess(y ~ x, span = s, degree = 2, surface = "direct", statistics = "exact")``.
  Hidden for Formant charts.
- **Means**: show the mean of each group as a marker.
- **Ellipses**: draw confidence ellipses around each group with an adjustable confidence
  level (default 68% ≈ 1σ for plain Scatter; 95% for Formant chart).
- **Formant** *(Scatter only)*: reverse both axes. Equivalent to choosing the Formant
  chart plot type but lets you toggle the convention on top of a plain Scatter setup;
  hidden when the type is already Formant chart.

Trajectory:

- **Bins**: the time points over which the mean is computed. With *Auto*, each distinct
  time value is a point when there are at most 50 of them (as when measurements are taken at
  fixed percentages of the duration); otherwise, the time range is split into 20 equal bins.
  A number sets the count of bins.
- **Align** *(needs series)*: *As is* plots the time values unchanged; *From onset* plots
  the time since the first point of each track, so tokens of different durations start
  together; *Normalized* rescales each track from 0 to 1, so they also end together.
- **Tracks** *(needs series)*: draw each track. Tracks are fainter when there are many of
  them, so the overall shape stays readable. Hovering over a track highlights it, with its
  measured points, and shows where it comes from (the file and start time of the match, or
  its Series value) and its group.
- **Smooth** *(on by default)*: draw the tracks and the mean as smooth curves through the
  measured points instead of straight segments. The interpolation is shape-preserving
  (monotone piecewise cubic, as R's ``splinefun(method = "monoH.FC")``): the curve goes
  through every measured point and never overshoots, so its peaks and valleys are at
  measured points. It only changes how the lines are drawn, not the values in the summary.
- **Line**: the central track of each group, drawn with its 95% confidence interval:

  - **Mean** (default): the interval is a Student *t* interval. Where only one track has a
    value, the mean is drawn without an interval.
  - **Median**: robust to tracking errors, such as pitch halving or doubling, which pull the
    mean towards them. The interval is the distribution-free interval between two order
    statistics, whose coverage is at least 95%; it needs at least 6 tracks at a time point.
  - **None**: tracks only.

  Both are computed over tracks, not over rows: at each time point, the values of a track
  are first averaged, then the mean or median of those values is taken. A token measured
  more densely thus weighs no more than the others. The axes always cover every value, so
  that stray tracks stay visible; to zoom in on the central track, set the Y range in
  **Customize…**, or turn **Tracks** off.

Raw formant charts (clouds with no overlay) are useful too — Mean and Ellipse default to
OFF when you switch to the Formant chart type. Enable them after you see the cloud if the
centroids and confidence ellipses would help.

.. _stat-customize-dialog:

Customize dialog
----------------

The **Customize…** button in the Explore toolbar opens a dialog that overrides cosmetic and
layout aspects of the current plot:

- **Title**: replace the auto-generated title (e.g. *"F2 by gender"*).
- **X label**, **Y label**: replace the auto-generated axis labels (typically the variable
  names).
- **X range**, **Y range**: override the auto-fit range with explicit min/max. Both bounds
  must be set for the override to take effect; leaving either blank falls back to auto-fit
  on both axes. Inverted min/max are silently swapped. Comma decimal separators (e.g.
  *"1,5"*) are accepted alongside dot separators.
- **Facet columns**: number of panels per row in faceted layouts. 0 means auto (capped at
  4 for readability); any positive value is used as-is.

A **Reset** button clears all customizations. Customizations persist across variable
changes — if you re-pick X or Group, your title and labels remain — but reset automatically
on plot type change, since the auto-generated labels would no longer match the new chart.

.. _stat-summary-table:

Summary table
-------------

Below the plot, the **Summary** table shows descriptive statistics for the plotted variables: count,
mean, standard deviation, minimum and maximum, plus the quartiles (Q1, median, Q3) for box plots
and histograms. The quartiles are computed as for the boxes of the plot, by linear interpolation
between the two nearest values (type 7 in R).

The table follows the plot's groupings: when **Facet** is set, the statistics are computed
separately for each panel, and when **Group** is set, separately for each group within a panel (each box of a box plot, each overlaid histogram, each set of
dodged bars, each coloured group of a scatter plot, each proportion curve). The facet and group
levels appear as the first columns of the table. Like the plot, the table leaves out rows that
have no value for the Facet or Group variable (or for the Label, Style or Pool variable of a
scatter plot). The **Missing** column counts the rows that do not appear in the plot: for a
histogram, it is given for each panel and group (rows without a value for X); for the other
plots, it is a single total shown on the first row.

For a **Bar chart**, the table gives the bars: for each panel, level of X and group, the count
and its percentage (of the panel without Group; of the level of X with Group, as in 100 %
bars), or, for bars of means, the count, mean, standard deviation, standard error and 95%
confidence interval of the mean. A **Means** plot has the same table as bars of means.

For a **Trajectory** plot, the table gives the central track instead: for each panel, group
and time point (or bin centre), the number of tracks with a value there, then their mean,
standard deviation and 95% confidence interval, or their median, quartiles and 95% confidence
interval of the median.

The **Copy** and **Save as CSV…** buttons above the table copy it as tab-separated values or save it to a file.

The Explore plot can be **detached** into a resizable floating window with **Detach** in the toolbar. It can be
exported to PNG, PDF, or SVG via the **Save as** menu.

.. _stat-navigating-from-a-plotted-point-to-its-source-row:

Navigating from a plotted point to its source row
-------------------------------------------------

Each plotted observation in the Explore tab is linked back to the row of the source dataset or
concordance it was drawn from. Hovering over a clickable point changes the cursor to a hand,
and **left-clicking** the point opens the source data table — switching to its tab if it is
already open, or creating a new tab otherwise — and selects, scrolls to, and highlights the
corresponding row. This is useful for inspecting outliers, suspicious points, or any
observation whose context you want to verify before refining the analysis.

Which points are clickable depends on the plot type:

- **Scatter** and **grouped scatter**: every plotted point is clickable. In a faceted
  scatter, points remain clickable within each panel.
- **3D formant chart**: every point is clickable, as long as the mouse does not move
  between press and release (dragging rotates the chart).
- **Trajectory**: a track is clickable anywhere along its line, and opens the row of its
  measured point nearest to the click. This makes it easy to find the token behind a stray
  track (for instance, a pitch or formant tracking error). The mean track is not clickable.
- **Box plot**: the outlier dots are clickable, and with **Points**, every point. The box
  body itself summarises many observations and has no single source row.
- **Histogram** and **bar chart**: not clickable. Each bin or bar aggregates many rows.
- **Pooled scatter and formant charts** (when a *Pool by* variable is set): not clickable.
  Each plotted point is the mean of *N* source rows, so there is no single observation to
  highlight.

If the source data table is open with an active filter and the clicked observation is hidden
by that filter, Phonometrica displays a brief notice; clear the filter from the data view's
toolbar to inspect the row.
