.. _data-tables:

Rows and columns
================

Concordances and datasets are *data tables*, and have the same features. This page describes the operations that prepare the data for an analysis: filtering the rows, recoding
and adding columns, excluding outliers, and combining several data tables.

Columns
-------

The header of a column displays its type (**#** for numbers, **Aa** for text), its name and its :ref:`unit <units>`. Select a cell to display a summary of its column in the **Selection**
tab of the :ref:`inspector <inspector>`: the mean, the median and a histogram for numbers, or the frequency of each value for text.

Right-click a header to display the commands that apply to the column:

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Command
     - Action
   * - **Sort ascending**, **Sort descending**
     - Sorts the rows. Missing values are always at the end. **Remove sort** restores the original order.
   * - **Rename column...**
     - Changes the name of the column.
   * - **Set unit...**
     - Adds or changes the :ref:`unit <units>`.
   * - **Recode values...**
     - Adds a column in which the values of a text column are replaced with others.
   * - **Transform...**
     - Adds a column that is calculated with a :ref:`formula <transform>` (numbers only).
   * - **Convert to text...**
     - Adds a text column based on numbers, for example *Subject 1* instead of 1.
   * - **Delete column**
     - Removes the column. In a concordance, only the columns that you added can be removed.

.. _unique-column-names:

Names must be unique. If a new column would have the same name as another one, Phonometrica displays an error and the data table is not modified. In a concordance, the original
name of a column that you renamed is still reserved, as are the names of the measurement columns that only exist in the other format (wide or long).

Numbers with many decimals are rounded on the screen. Hover over a cell to display the full value, which is the one that all the operations use.

Recoding
~~~~~~~~

Recoding is particularly useful to group categories: for example, a column *Vowel* can be recoded into a column *Height* with the values *high*, *mid* and *low*. Right-click the header, choose
**Recode values...**, and enter the new value of each level. The original column is not modified.

.. _table-filter:

Filter
------

Click **Filter** to display only the rows that satisfy some conditions. Each rule contains a column, a comparison and a value:

.. screenshot:: filter
   :alt: The filter bar above a concordance, with a rule on F1

   The vowels whose F1 is above 600 Hz.

- For numbers, the comparisons are =, ≠, <, ≤, > and ≥.
- For text, they are **equals**, **does not equal**, **contains**, **does not contain**, **matches** (a regular expression) and **is** (one or more values in a list).
- **is missing** and **is not missing** apply to all columns.

If there are several rules, choose whether the rows must satisfy **all rules** or **any rule**. The number of visible rows is displayed above the data table.

A filter only hides rows. Two commands keep its result:

- **Subset** creates a new data table that only contains the visible rows. Since statistical models are fitted to all the rows of a data table, use this command before an analysis.
- **Add as a column** adds a column with the value 1 for the visible rows and 0 for the others.

**Clear** removes all the rules.

.. _missing-values:

Missing values
~~~~~~~~~~~~~~

A value is missing if the cell is empty or contains ``nan``, ``NA`` or ``undefined``. This is the case, for example, of the pitch of a voiceless sound. The comparisons <, ≤, > and ≥
never select a missing value: the rule *F0 > 100* also excludes the rows in which f0 was not measured.

.. _outliers:

Outliers
--------

Automatic measurements always contain errors, such as formants that were confused with each other. The command ``Transform > Metric column...`` calculates the distance between each value and
the others, so that you can examine or exclude the most extreme ones:

1. Choose the **metric** and the column to which it applies. The Euclidean and Mahalanobis distances apply to two or more columns.
2. Under **Group by**, tick the categories within which the values must be compared. For formants, we recommend the speaker and the vowel: a high F2 is normal for [i] but suspicious for [u].
3. If **Add filter** is ticked, the rows whose distance is above the threshold are hidden.

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Metric
     - Definition
   * - **Z-score**
     - The distance to the mean, in standard deviations.
   * - **Modified z-score**
     - The same principle, based on the median and the median absolute deviation. The outliers themselves have little influence on it, so it is usually preferable.
   * - **Percentile rank**
     - The proportion of the values that are lower, from 0 to 1.
   * - **Euclidean distance**
     - The distance to the mean over several columns, based on their z-scores.
   * - **Mahalanobis distance**
     - The same principle, taking into account the correlation between the columns. It is suitable for F1 and F2.

The absolute versions of the z-scores disregard their sign. Use them with the filter, since a threshold on a signed score would only exclude the highest values.

If the values follow a normal distribution, the following thresholds of the Mahalanobis distance exclude the most distant 5% or 1% of them:

.. list-table::
   :header-rows: 1
   :widths: 40 30 30

   * - Columns
     - 5% excluded
     - 1% excluded
   * - 2 (F1 and F2)
     - 2.45
     - 3.03
   * - 3 (F1, F2 and F3)
     - 2.80
     - 3.37

.. note::

   An extreme value is not necessarily an error. Before you exclude it, open some of these matches in their annotation, and report the criterion that you used.

.. _combine-tables:

Combination of data tables
--------------------------

The menu **Combine** creates a new data table from the current one (A) and another one (B):

.. list-table::
   :header-rows: 1
   :widths: 35 65

   * - Command
     - Result
   * - **Union...**
     - The rows of both data tables. Rows that are in both are only included once.
   * - **Intersection...**
     - The rows of A that are also in B.
   * - **Complement...**
     - The rows of A that are not in B.
   * - **Merge columns from a table...**
     - The rows of A, with the columns of both data tables.

The first three commands require data tables that have the same columns. In concordances, the matches themselves are compared, i.e. their file, their position and their text.

A merge associates the rows according to their order: both data tables must have the same number of rows and, in the case of two concordances, the same matches. It can for example add
the pitch to the formants of the same vowels. If a column has the same name but different values in both data tables, Phonometrica asks whether you want to add it with the suffix ``(B)`` or, if both are datasets, whether to
replace the values of A with those of B. If you merge a dataset with a concordance, the result is a concordance, whose columns come first.

To associate rows by a key, for example words and their frequency, use :ref:`Import columns <import-columns>` in a concordance.
