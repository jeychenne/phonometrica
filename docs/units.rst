.. _units:

Units
=====

A numeric column can have a unit, such as Hz for a formant or ms for a duration. It is displayed in the header of the column, in the results of the statistical models ("Effects on F1, in Hz")
and on the axes of the plots.

A unit is only a label: changing it does not convert the values. Use a :ref:`transformation <transform>` for this purpose. It is not part of the name of the column either, so a formula or a script refers to
``F1``, not to ``F1 [Hz]``.

Unit of a column
----------------

The measurements of an :ref:`acoustic query <acoustic-queries>` have the appropriate unit. For the other columns, right-click the header, choose **Set unit...** and select a common unit or enter another
one. An empty field removes the unit. If you changed the unit of a measurement in a concordance, **Reset unit to "Hz"**, for example, restores
the original one. For the other columns, the command is called **Remove unit**.

If the name of a column already ends with its unit, for example *Duration (ms)*, the unit is not repeated in the header.

Units in files
--------------

In an Excel workbook or a CSV file, the unit is written after the name of the column, in square brackets and after a space:

.. code-block:: text

   Speaker,Vowel,F1 [Hz],F2 [Hz],Duration [ms],Rate [syll/s]

When you open this file, the third column is called ``F1`` and its unit is Hz. Units are written in the same way when a dataset is saved. When you export a concordance, you can leave them out if another
program expects the names only.

Transformed columns
-------------------

The unit of a column that is calculated with a formula is derived from that of the original column:

.. list-table::
   :header-rows: 1
   :widths: 35 30 35

   * - Formula
     - Original unit
     - New unit
   * - ``log(x)``
     - ms
     - log(ms)
   * - ``bark(x)``, ``st(x)``
     - Hz
     - Bark, st
   * - ``x / 1000``
     - ms
     - s
   * - ``x - 100``, ``round(x)``
     - ms
     - ms
   * - ``y - x``, ``mean(x, y)``
     - Hz and Hz
     - Hz
   * - ``x / y``
     - ms and ms
     - none
   * - ``x / y``
     - syll and s
     - syll / s

The unit of a square or a cube is written with an exponent, such as ms² for ``x^2``. In most other cases, the unit is the formula itself, in which the unit replaces the variable. If the original column has no
unit, neither does the new one, except for the scales whose result has its own unit, such as Bark.

.. _original-scale:

Original scale
--------------

If the response or the predictor of a model was transformed, the **Effects** tab of the :ref:`analysis view <stat-units-and-transformed-variables>` can display the predictions on the original scale, for example in ms instead of log(ms).
To do so, choose **Original** next to **Scale of transformed variables**.

This is possible for logarithms, ``exp``, ``sqrt``, powers, perceptual scales and operations with a constant, as well as their combinations. It is not possible for ``abs``, ``round``, ``floor`` and ``ceil``,
for trigonometric functions, for formulas that use ``x`` more than once, or for formulas based on several columns. In a dataset from another program, the conversion is also available if the unit
indicates the transformation, as in ``logDur [log(ms)]``.

.. note::

   If the response is a logarithm, the predictions on the original scale are geometric means. They are lower than the arithmetic means, and close to the medians.
