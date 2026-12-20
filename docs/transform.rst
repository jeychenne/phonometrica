.. _transform:

Column transformations
======================

Phonometrica lets you create new numeric columns by applying a mathematical formula to one or more existing numeric
columns, without exporting the table to compute them elsewhere. To transform a column, right-click on its header in a
dataset or concordance view and choose **Transform...** from the context menu. To compute a column from several
columns, choose **Formula column...** in the **Transform** menu of the toolbar, or select several numeric columns of a
dataset and choose **Transform...** on one of their headers: they are then bound to ``x``, ``y``, ``z``... in order.
Both open the transform dialog.


Transform dialog
----------------

.. screenshot:: transform
   :alt: The column x, the formula, the name of the new column and a preview of the result

   Converting F1 to the Bark scale.

The dialog contains the following elements:

- **Columns**: the columns the formula reads. Each one is bound to a variable: ``x``, ``y`` and ``z`` for up to three
  columns, ``x1`` to ``x9`` beyond (see :ref:`transform-several-columns`). Click **Add column** to use one more column
  (up to nine), and the cross next to a column to remove it.
- **Formula**: enter a mathematical expression using these variables. With a single column, ``x`` represents the value
  in each cell.
- **New column name**: automatically generated from the formula, with the column names in place of the variables
  (e.g. ``bark(F1)`` or ``F2 - F1``), but you can edit it. It must differ from the names of the existing columns.
- **Preview**: shows the first few values of the columns along with the computed result, updated in real time as you
  type.

The formula is validated as you type. If there is an error, it is displayed in red below the formula field and the
**OK** button is disabled. A column that the formula does not use is pointed out, but it does not prevent you from
computing the new column.


.. _transform-several-columns:

Several columns
---------------

A formula can combine up to nine columns. With two or three columns, they are called ``x``, ``y`` and ``z``; with more,
``x1``, ``x2``, ... ``x9``, and ``x``, ``y``, ``z`` remain other names for ``x1``, ``x2``, ``x3``. A formula uses one
style or the other: ``x + x2`` is refused. A variable that has no column bound to it (``z`` with two columns) is an
error. The formula is computed row by row: if any of the columns has no value in a row, the result is missing (NaN) in
that row.

For example:

.. list-table::
   :widths: 40 60
   :header-rows: 1

   * - Formula
     - Purpose
   * - ``y - x``
     - Difference between two columns, e.g. F2 − F1
   * - ``bark(y) - bark(x)``
     - The same difference on the Bark scale
   * - ``x / y``
     - Ratio of two columns, e.g. the duration of a vowel relative to that of its syllable
   * - ``mean(x, y, z)``
     - Mean of three columns, e.g. a formant measured at three points of a vowel
   * - ``hypot(y - x, z)``
     - Square root of the sum of the squares of its arguments
   * - ``sqrt((x1 - x3)^2 + (x2 - x4)^2)``
     - Euclidean distance between two points in the F1 × F2 plane (e.g. F1 and F2 at 20 % and 80 % of the vowel)


Syntax
------

Formulas follow standard mathematical notation:

- **Variables**: ``x`` represents the value in each cell of the source column; ``y`` and ``z``, or ``x1`` to ``x9``,
  the values of the other columns (see :ref:`transform-several-columns`).
- **Constants**: ``pi`` (3.14159...) and ``e`` (2.71828...).
- **Operators**: ``+``, ``-``, ``*``, ``/``, ``^`` (exponentiation).
- **Parentheses**: use ``(`` and ``)`` to group sub-expressions.
- **Unary minus**: ``-x`` negates a value. Unary plus (``+x``) is also accepted.

Operator precedence follows standard conventions (from lowest to highest):

1. Addition and subtraction (``+``, ``-``)
2. Multiplication and division (``*``, ``/``)
3. Unary minus and plus
4. Exponentiation (``^``, right-associative)

For example, ``-x^2`` is interpreted as ``-(x^2)``, and ``2 * x ^ 3`` is interpreted as ``2 * (x^3)``.


Math functions
--------------

The following general-purpose mathematical functions are available:

.. list-table::
   :widths: 25 75
   :header-rows: 1

   * - Function
     - Description
   * - ``log(x)``
     - Natural logarithm (base *e*). Requires *x* > 0.
   * - ``log10(x)``
     - Base-10 logarithm. Requires *x* > 0.
   * - ``log2(x)``
     - Base-2 logarithm. Requires *x* > 0.
   * - ``sqrt(x)``
     - Square root. Requires *x* ≥ 0.
   * - ``abs(x)``
     - Absolute value.
   * - ``exp(x)``
     - Exponential function (*e*\ :sup:`x`).
   * - ``pow(x, n)``
     - Power function (*x*\ :sup:`n`). Equivalent to ``x^n``.
   * - ``round(x)``
     - Round to the nearest integer.
   * - ``floor(x)``
     - Round down to the nearest integer.
   * - ``ceil(x)``
     - Round up to the nearest integer.
   * - ``sin(x)``, ``cos(x)``, ``tan(x)``
     - Trigonometric functions (*x* in radians). Formulas that use them cannot be back-transformed.


Functions of several values
---------------------------

These functions take any number of arguments, separated by commas. If any argument is missing (NaN), the result is
NaN.

.. list-table::
   :widths: 25 75
   :header-rows: 1

   * - Function
     - Description
   * - ``min(a, b, ...)``
     - Smallest of the values.
   * - ``max(a, b, ...)``
     - Largest of the values.
   * - ``mean(a, b, ...)``
     - Arithmetic mean of the values.
   * - ``sum(a, b, ...)``
     - Sum of the values.
   * - ``hypot(a, b, ...)``
     - Square root of the sum of the squares of the values: ``hypot(a, b)`` = √(*a*\ :sup:`2` + *b*\ :sup:`2`).

Formulas that use them cannot be back-transformed.


Phonetic scale functions
------------------------

The following functions convert acoustic values (typically in Hertz) to perceptual scales commonly used in phonetics:

.. list-table::
   :widths: 25 75
   :header-rows: 1

   * - Function
     - Description
   * - ``bark(x)``
     - Convert *x* Hz to the Bark scale (Traunmüller 1990). Formula: 26.81 / (1 + 1960 / *x*) − 0.53. Requires *x* > 0.
   * - ``erb(x)``
     - Convert *x* Hz to the ERB-rate scale (Glasberg & Moore 1990). Formula: 21.4 × log\ :sub:`10`\ (0.00437 × *x* + 1).
   * - ``mel(x)``
     - Convert *x* Hz to the mel scale (O'Shaughnessy 1987). Formula: 2595 × log\ :sub:`10`\ (1 + *x* / 700).
   * - ``st(x)``
     - Convert *x* Hz to semitones relative to 100 Hz. Formula: 12 × log\ :sub:`2`\ (*x* / 100). Requires *x* > 0.
   * - ``st(x, ref)``
     - Convert *x* Hz to semitones relative to *ref* Hz. Formula: 12 × log\ :sub:`2`\ (*x* / *ref*). Requires *x* > 0 and *ref* > 0.


Handling of special values
--------------------------

- If an input value is **NaN** (not a number), the result is NaN.
- If a function receives an input outside its domain (e.g. ``log(-1)`` or ``sqrt(-2)``), the result is NaN.
- Division by zero produces NaN.
- After the transform is applied, a message indicates how many values produced NaN (if any).


Examples
--------

Here are some common transformations:

.. list-table::
   :widths: 40 60
   :header-rows: 1

   * - Formula
     - Purpose
   * - ``log(x)``
     - Log-transform (e.g. for normalizing skewed distributions)
   * - ``bark(x)``
     - Convert formant values from Hz to Bark
   * - ``erb(x)``
     - Convert formant values from Hz to ERB-rate
   * - ``st(x)``
     - Convert F0 in Hz to semitones (ref = 100 Hz)
   * - ``st(x, 200)``
     - Convert F0 in Hz to semitones (ref = 200 Hz)
   * - ``x / 1000``
     - Convert milliseconds to seconds
   * - ``(x - 500) / 100``
     - Center and scale a variable
   * - ``x ^ 2``
     - Square the values
   * - ``1 / x``
     - Inverse (e.g. for speech rate from duration)
   * - ``round(x)``
     - Round to the nearest integer


Unit of the new column
----------------------

If the original column has a :ref:`unit <units>`, the new column gets a unit derived from it: ``log(x)`` on a duration
in ms gives ``log(ms)``, ``bark(x)`` gives ``Bark``, ``x / 1000`` on ms gives ``s``, and so on. Phonometrica also
remembers how the column was computed, so that the predictions of a statistical model can be shown back on the original
scale (for example in ms rather than in ``log(ms)``) in the Effects tab of the analysis view. See :ref:`units` for the
details and for the transformations that can be undone.

With several columns, the unit follows from theirs: the difference, sum, mean, minimum or maximum of columns in the
same unit keeps that unit (``y - x`` on two columns in Hz gives Hz), the ratio of two columns in the same unit has no
unit, and a difference of Bark values is in Bark. Otherwise, the unit is the formula with the units of the columns in
place of the variables (``x/y`` on syllables and seconds gives ``syll/s``), or no unit if one of the columns has none.
A column computed from several columns cannot be shown back on the original scale.

The tooltip of the header of a computed column shows how it was computed, e.g. ``F2 - F1``.


Scripts
-------

The function :func:`transform` computes a column in a script, with the same formulas::

   transform(ds, "y - x", ["F1", "F2"], "F2-F1")


References
----------

- Glasberg, B. R. & Moore, B. C. J. (1990). Derivation of auditory filter shapes from notched-noise data. *Hearing Research*, 47(1–2), 103–138.
- O'Shaughnessy, D. (1987). *Speech Communication: Human and Machine*. Addison-Wesley.
- Traunmüller, H. (1990). Analytical expressions for the tonotopic sensory scale. *Journal of the Acoustical Society of America*, 88(1), 97–100.
