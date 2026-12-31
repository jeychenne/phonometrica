.. title:: Transformations: log, Bark, semitones
.. meta::
   :description: Calculate new columns with a formula: logarithm of a duration, formants in Bark, pitch in semitones, or the difference between F2 and F1.

.. _transform:

Transformations
===============

A transformation calculates a new column from one or several numeric columns by means of a formula: for example, the logarithm of a duration, a formant in Bark, or the difference between F2
and F1. The original columns are not modified.

.. screenshot:: transform
   :alt: The column x, the formula, the name of the new column and a preview of the result

   Conversion of F1 to the Bark scale.

1. Right-click the header of a numeric column and choose **Transform...**, or choose ``Transform > Formula column...`` in the toolbar. In an analysis, right-click a numeric variable in the :ref:`list of columns <stat-columns-panel>` instead: the new column is added to the dataset or concordance that is being analyzed.
2. Enter the **formula**, in which ``x`` stands for the value of the column. The preview displays the first values.
3. If necessary, change the name of the new column, and click **OK**.

Common formulas
---------------

.. list-table::
   :header-rows: 1
   :widths: 35 65

   * - Formula
     - Result
   * - ``log(x)``
     - Natural logarithm, which is commonly used for durations and frequencies
   * - ``bark(x)``, ``erb(x)``, ``mel(x)``
     - Frequency on a perceptual scale
   * - ``st(x)``
     - Pitch in semitones, relative to 100 Hz (see :ref:`semitones` for other references)
   * - ``x / 1000``
     - Conversion of milliseconds to seconds
   * - ``(x - 500) / 100``
     - Centered and scaled variable
   * - ``y - x``
     - Difference between two columns, for example F2 − F1
   * - ``x / y``
     - Ratio of two columns, for example the duration of a vowel relative to its syllable
   * - ``mean(x, y, z)``
     - Mean of three columns, for example a formant measured at three points

.. _transform-several-columns:

Several columns
---------------

Click **Add column** to use up to nine columns in the same formula. If there are two or three columns, they are called ``x``, ``y`` and ``z``. If there are more, they are called ``x1`` to ``x9``.
For example, the distance between two points of a vowel in the F1 × F2 plane is ``sqrt((x1 - x3)^2 + (x2 - x4)^2)``, where ``x1`` and ``x2`` are F1 and F2 at the first point, and ``x3`` and
``x4`` their values at the second one.

In a dataset, you can also select several columns before you choose **Transform...**.

Operators and functions
-----------------------

The operators are ``+``, ``-``, ``*``, ``/`` and ``^`` (power), with the usual precedence: ``2 * x^3`` means ``2 * (x^3)``, and ``-x^2`` means ``-(x^2)``. The constants ``pi`` and ``e`` are also
available.

Mathematical functions
~~~~~~~~~~~~~~~~~~~~~~

.. list-table::
   :header-rows: 1
   :widths: 35 65

   * - Function
     - Result
   * - ``log(x)``, ``log10(x)``, ``log2(x)``
     - Natural, base-10 and base-2 logarithm
   * - ``exp(x)``
     - Exponential
   * - ``sqrt(x)``
     - Square root
   * - ``pow(x, n)``
     - Power, as ``x^n``
   * - ``abs(x)``
     - Absolute value
   * - ``round(x)``, ``floor(x)``, ``ceil(x)``
     - Nearest, lower and upper integer
   * - ``sin(x)``, ``cos(x)``, ``tan(x)``
     - Trigonometric functions, in radians
   * - ``min(a, b, ...)``, ``max(a, b, ...)``
     - Lowest and highest value
   * - ``mean(a, b, ...)``, ``sum(a, b, ...)``
     - Mean and sum
   * - ``hypot(a, b, ...)``
     - Square root of the sum of the squares

Perceptual scales
~~~~~~~~~~~~~~~~~

The following functions convert a frequency in Hz:

.. list-table::
   :header-rows: 1
   :widths: 20 45 35

   * - Function
     - Formula
     - Reference
   * - ``bark(x)``
     - 26.81 / (1 + 1960 / *x*) − 0.53, with the corrections of the author below 2 Bark and above 20.1 Bark
     - Traunmüller (1990)
   * - ``erb(x)``
     - 21.4 × log\ :sub:`10`\ (0.00437 *x* + 1)
     - Glasberg and Moore (1990)
   * - ``mel(x)``
     - 2595 × log\ :sub:`10`\ (1 + *x* / 700)
     - O'Shaughnessy (1987)
   * - ``st(x)``
     - 12 × log\ :sub:`2`\ (*x* / 100)
     -
   * - ``st(x, ref)``
     - 12 × log\ :sub:`2`\ (*x* / *ref*)
     -

The same definitions are used everywhere in Phonometrica: in the **Scales** of a concordance, in the plots and in the :ref:`functions <frequency-conversion>` of scripts.

.. _semitones:

Pitch in semitones
------------------

Semitones express the distance between two frequencies as an interval: an octave is equal to 12 semitones, whatever the voice. They make it possible to compare the intonation of a woman with that of a man, for example, provided that
the reference (the frequency of 0 semitones) is adapted to each voice. If the reference is the same for all the speakers, the shape of the contours can be compared, but the difference in height between the voices remains.

1. In a concordance or in a dataset, choose ``Transform > Convert to semitones...`` in the toolbar.
2. Tick the **pitch columns**, in Hz. Those whose name looks like a pitch measurement are already ticked.
3. Choose the **reference** (see below).
4. Click **OK**. The values are added as new columns, whose names end with the **suffix** that is displayed.

.. screenshot:: semitones
   :alt: The pitch column, a reference for each gender and the suffix of the new column

.. list-table::
   :header-rows: 1
   :widths: 34 66

   * - Reference
     - Use
   * - **Same frequency for all**
     - Description of a single speaker, or comparison of the height of the voices. The default value is 100 Hz.
   * - **One frequency per group**
     - Each value of the **group column** has its own reference. If this column contains the gender of the speakers, the usual references are proposed: 150 Hz for women and 100 Hz for men.
   * - **Median of each speaker**
     - The reference is calculated from the data, and 0 semitones represents the usual pitch of the speaker.

The median is that of all the values of the speaker in the columns that are ticked. If there are several measurement points per vowel, they thus have the same reference. Exclude :ref:`outliers <outliers>` first, and make sure
that there are enough values for each speaker. The median is preferable to the mean, since octave errors have little influence on it.

The columns are not updated if you remove rows later: convert the values again in this case. In a script, use :func:`hertz_to_semitones`.

Missing results
---------------

If a value is missing, or if the formula is not defined for it (for example the logarithm of a negative number, or a division by zero), the result is missing. After the calculation, a message
indicates the number of values for which the formula is not defined.

Unit and original scale
-----------------------

The :ref:`unit <units>` of the new column is derived from that of the original one: for example, the logarithm of a duration in ms is in log(ms). Phonometrica also keeps the formula, which
is displayed when you hover over the header. The predictions of a statistical model can then be :ref:`converted back <original-scale>` to the original scale.

.. seealso::

   The function :func:`transform` applies the same formulas in a script.

References
----------

- Glasberg, B. R. & Moore, B. C. J. (1990). Derivation of auditory filter shapes from notched-noise data. *Hearing Research*, 47(1–2), 103–138.
- O'Shaughnessy, D. (1987). *Speech Communication: Human and Machine*. Addison-Wesley.
- Traunmüller, H. (1990). Analytical expressions for the tonotopic sensory scale. *Journal of the Acoustical Society of America*, 88(1), 97–100.
