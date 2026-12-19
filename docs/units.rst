.. _units:

Column units
============

A column of a dataset or a concordance can have a **unit**: Hz for a formant, ms for a duration, syll/s for a speech
rate, and so on. Phonometrica uses units to make results easier to read: they are shown in column headers, in the
summary of a statistical model ("Effects on F1, in Hz", "per syll/s") and on the axes of plots ("F1 (Hz)"). When a
column was computed by transforming another one, for instance by taking the logarithm of a duration, its unit records
the transformation (``log(ms)``), and model predictions can be shown back on the original scale (see
`Units in statistical analyses`_).

A unit is only a label: Phonometrica never converts values from one unit to another. It is also separate from the
column's name, so formulas, filters and scripts keep using the name alone (``F1``, not ``F1 [Hz]``).


Units in the column headers
---------------------------

The unit of a column is shown after its name in the column header, in a lighter color: **F1** Hz. Hover over a header
to see its unit in a tooltip.

When a column's name already ends with its unit, as in ``Duration (ms)`` or ``Intensity(dB)``, the unit is not repeated.


Setting a unit
--------------

Right-click a column header in a dataset or concordance view and choose **Set unit...**. The dialog suggests common
units (Hz, kHz, s, ms, dB, st, ERB, Bark, mel, %, syll/s), but you can type any unit. Leave the field empty to remove
the unit.

Units are saved with the dataset or concordance.


Units of acoustic measurements
------------------------------

The measurement columns of concordances produced by acoustic queries get their units automatically:

.. list-table::
   :widths: 30 70
   :header-rows: 1

   * - Query
     - Units
   * - Formants
     - Formants (F1, F2...) and bandwidths (B1, B2...): Hz; ERB values: ERB; Bark values: Bark; maximum frequency: Hz
   * - Pitch
     - F0 and the pitch range: Hz; semitones: st; ERB-rate: ERB
   * - Intensity
     - dB
   * - Spectral moments
     - Center of gravity and spread: Hz; skewness and kurtosis have no unit
   * - Voice quality
     - The unit shown in each column's name: % (voicing, jitter, shimmer...), ms (period), Hz (F0), µs (absolute
       jitter), dB (shimmer in dB, HNR)
   * - All queries
     - Start time, end time and measurement time: s; duration: ms or s, depending on the query's setting

You can change the unit of a measurement column with **Set unit...**. To go back to the original unit, right-click the
header and choose **Reset unit**.


Units in CSV files
------------------

In a CSV file, a column's unit is written after its name, in square brackets and after a space:

.. code-block:: text

   Speaker  Vowel  F1 [Hz]  F2 [Hz]  Duration [ms]  Rate [syll/s]

When a dataset is opened, ``F1 [Hz]`` becomes a column named ``F1`` with the unit ``Hz``. The form ``F1::Hz`` is also
recognized. Only a bracket at the very end of the name, preceded by a space, is read as a unit: ``vowel[i]`` is an
ordinary column name. If reading a unit would give a column the same name as an earlier column, the brackets are kept
as part of its name.

When a dataset is saved, the headers of the columns that have a unit are written in the ``F1 [Hz]`` form, so that the
units are kept in the file. Columns without a unit are written as before.

When you **export a concordance to CSV**, the export dialog has an option to **include units in column headers**, which
is checked by default. With it, the exported file can be opened as a dataset with its units. Uncheck it if another
program expects bare column names.

When you **import columns** into a concordance from a CSV file (see :ref:`concordance-view`), units written in the
file's header are read in the same way. The new columns' units are shown after their names in the list of columns to
import; right-click a name to set or change its unit before importing.


Transformed columns
-------------------

When you create a column with the **Transform** dialog (see :ref:`transform`), Phonometrica gives it a unit derived
from the unit of the original column, and remembers how it was computed:

.. list-table::
   :widths: 35 30 35
   :header-rows: 1

   * - Formula
     - Original unit
     - Unit of the new column
   * - ``log(x)``, ``log10(x)``, ``log2(x)``
     - ms
     - ``log(ms)``, ``log10(ms)``, ``log2(ms)``
   * - ``sqrt(x)``, ``x^2``
     - ms
     - ``sqrt(ms)``, ``ms²``
   * - ``bark(x)``, ``erb(x)``, ``mel(x)``, ``st(x)``
     - Hz
     - ``Bark``, ``ERB``, ``mel``, ``st``
   * - ``x/1000``
     - ms, Hz
     - ``s``, ``kHz``
   * - ``x * 1000``
     - s
     - ``ms``
   * - ``x - 100``, ``round(x)``, ``abs(x)``
     - ms
     - ``ms``

For other formulas, the unit is the formula itself, with the original unit in place of ``x``. As always, you can
change it with **Set unit...**.

Most transformations can be undone, which is what makes it possible to show results on the original scale:
logarithms, ``exp``, ``sqrt``, powers, ``bark``, ``erb``, ``mel``, ``st``, and additions, subtractions,
multiplications and divisions by constants, alone or combined (``2 * log(x) + 1``). ``abs``, ``round``, ``floor`` and
``ceil`` cannot be undone, nor can a formula that uses ``x`` more than once, nor a formula over several columns (see
:ref:`transform-several-columns` for the units these get).


Units in statistical analyses
-----------------------------

When a model is fitted, Phonometrica records the units of its response and of its numeric predictors, as they are in the
data at that time. They are saved with the analysis.

- The **Columns** panel shows the unit of each numeric column.
- The **Summary** tab shows the response with its unit, the typical error (residual standard deviation) in that unit,
  and reads the estimates in it: "Effects on F1, in Hz". A numeric predictor's coefficient is the change in the
  response for one unit of the predictor, which the summary spells out: "Rate per syll/s", and when you hover over the
  estimate, "F1 changes by −5.9 Hz per 1 syll/s of Rate". The unit is also shown under the effect plot of the fixed
  effects and with the standard deviations of the random effects. For models with a log or logit link (counts, binary
  outcomes, proportions), the estimates are on the log or log-odds scale: the response's unit then does not apply to
  them, but the units of the predictors still do.
- The R-style text of the summary has a ``Response: F1 (Hz)`` line.
- The axes of the **Effects** and **Explore** plots show units: "Predicted F1 (Hz)", "Rate (syll/s)".

**Back to the original scale.** When the response or the plotted predictor of an **Effects** plot is a transformed
variable that can be undone, a **Scale** switch appears at the right of the plot's controls:

- **Model** shows the variables as they are in the model, for instance ``log(ms)``.
- **Original** undoes the transformations: predictions and their intervals are converted back to the original variable
  (Duration, in ms), and so are the values of a transformed predictor along the x axis.

Phonometrica knows how to undo a transformation either because the column was created with the Transform dialog, or
because its unit has the form ``log(ms)``, ``log10(Hz)``, ``sqrt(ms)``... (for example in a dataset whose CSV header
reads ``logDur [log(ms)]``).

.. note::

   Back-transformed predictions of a log-transformed response are **geometric means**, not arithmetic means: the
   exponential of the mean of log durations is smaller than the mean of the durations, and is close to their median.
   The plot's caption says so. The intervals remain valid: the bounds are simply converted.


Scripting
---------

Units can be read and set from scripts with ``get_unit`` and ``set_unit`` (see :ref:`scripting-dataset`)::

   var ds = get_dataset("/path/to/vowels.csv")
   set_unit(ds, "F1", "Hz")
   print(get_unit(ds, "F1"))   # Hz
