.. _scripting-dataset:

Datasets and concordances
=========================

This page documents the ``Dataset`` and ``Concordance`` types, which represent tabular data in Phonometrica.
Both types inherit from ``DataTable`` and share common functions for cell access and export. A ``Dataset``
is typically a CSV file imported into the project, while a ``Concordance`` is the result of a query.
Both ``Dataset`` and ``Concordance`` are :ref:`non-clonable <clonability>`: assignment shares the underlying
project document rather than producing an independent copy.


Functions
---------

.. function:: get_datasets()

Return a list of all the datasets in the current project.

------------

.. function:: get_dataset(path as String)

Return the ``Dataset`` object from the current project whose path is ``path``, or ``null`` if there is no such
dataset.

------------

.. function:: get_concordances()

Return a list of all the concordances in the current project.

------------

.. function:: get_concordance(path as String)

Return the ``Concordance`` object from the current project whose path is ``path``, or ``null`` if there is no such
concordance.


Cell and column access
----------------------

In every function of this page, a column is given by its number (1-based, negative from the end) or by its name, and a
row by its number (1-based, negative from the end).

.. function:: get_cell(table as DataTable, row as Integer, col as Object)

Returns the value of a cell, with the type of its column: a number in a numeric column (``null`` when the value is
missing), ``true`` or ``false`` in a boolean column, and a string otherwise. In a concordance, the numeric columns are
the times, durations and measurements, and the numeric columns that were added.

Example::

   var ds = load("data.csv")
   print(get_cell(ds, 1, 1))          # first cell
   print(get_cell(ds, -1, "F1") + 1)  # last row, column F1: a number

------------

.. function:: set_cell(table as DataTable, row as Integer, col as Object, value as Object)

Sets the value of a cell. ``value`` may be a number, a boolean, a string, which is read as the column's type, or
``null``, which makes the value missing.

------------

.. function:: get_header(table as DataTable, col as Object)

Returns the header (column name) of a column.

------------

.. function:: get_unit(table as DataTable, col as Object)

Returns the :ref:`unit <units>` of a column as a string (for instance ``"Hz"`` or ``"log(ms)"``). Returns an empty
string if the column has no unit.

------------

.. function:: set_unit(table as DataTable, col as Object, unit as String)

Sets the :ref:`unit <units>` of a column. An empty string removes the unit. The unit is only a label: the values are
not converted. It is saved with the dataset (in its CSV header, e.g. ``F1 [Hz]``) or the concordance.

Example::

   var ds = get_dataset("/path/to/vowels.csv")
   set_unit(ds, "F1", "Hz")
   print(get_unit(ds, "F1"))   # Hz

------------

.. function:: reset_unit(concordance as Concordance, col as Object)

Gives a column of a concordance its unit again: the query's unit for a measurement column (Hz for ``F1``), none for
the others. It undoes :func:`set_unit`, as **Reset unit** does in the view.

------------

.. function:: recode(table as DataTable, col as Object, mapping as Table, name as String)

Adds a text column ``name`` in which each value of the column ``col`` is replaced by its value in ``mapping``, a
``Table`` from old to new values (both strings, the old ones as the table shows them), as **Recode values** does in
the views. Values that the mapping does not list are kept.

Example::

   recode(ds, "vowel", {"i": "front", "e": "front", "u": "back", "o": "back"}, "place")

------------

.. function:: format_column(table as DataTable, template as String, columns as Object, name as String)

Adds a text column ``name`` built from a template, as **Convert to text** does in the views. ``columns`` is a column
(by number or name) or a list of up to 9 columns. In the template, ``%`` stands for the value of the column (of the
first one if there are several), ``%1`` to ``%9`` for the value of each column, and ``%%`` for a percent sign.

Example::

   format_column(ds, "%1-%2", ["speaker", "task"], "session")

------------

.. function:: get_column(table as DataTable, col as Object)

Returns all the values of a column: an ``Array`` for a numeric column (NaN where a value is missing), a ``List`` of
strings otherwise. The type of a column is the one :func:`get_column_type` gives.

Example::

   var ds = load("vowels.csv")
   var f1_values = get_column(ds, "F1")
   print(mean(f1_values))

------------

.. function:: get_column_type(table as DataTable, col as Object)

Returns the type of a column as a string: ``"numeric"``, ``"text"``, or ``"boolean"``. A dataset's columns have the
types found when it was read, or given when they were made (:func:`add_column` makes a numeric column from a list of
numbers); in a concordance, the times, durations and measurements are numeric.


Adding columns
--------------

.. function:: add_column(table as DataTable, values as List, name as String)

Appends a new column named ``name`` to the table (a ``Dataset`` or a ``Concordance``). ``values`` must have exactly
one item per row. If every item is a number (or ``null``, a missing value), the column is numeric, as in
:func:`create_dataset`; otherwise it is a text column, and each item is converted to a string the same way ``print``
and string interpolation do.

Example::

   var ds = load("data.csv")
   var labels = []
   for i = 1 to ds.nrow do
       append(labels, "item {i}")
   end
   add_column(ds, labels, "item_label")

------------

.. function:: add_column(table as DataTable, values as Array, name as String)

Appends a new numeric column named ``name`` to the table. ``values`` must have exactly one
element per row.

Example::

   var ds = load("data.csv")
   var f1 = get_column(ds, "f1")
   add_column(ds, hertz_to_bark(f1), "f1_bark")


------------

.. function:: transform(table as DataTable, formula as String, columns as List, name as String)
.. function:: transform(table as DataTable, formula as String, column as String, name as String)

Appends a new numeric column named ``name`` to the table, computed row by row from a :ref:`formula <transform>` over
one to nine numeric columns. ``columns`` lists these columns, by name or by number (1-based), in the order of the
variables ``x``, ``y``, ``z`` (or ``x1`` to ``x9``); a single column can be given by its name alone. A row in which one
of the columns has no value gets no value. The new column gets a unit derived from those of the columns, and
remembers how it was computed, as with the **Transform...** dialog. Raises an error if the formula is invalid, uses a
variable that has no column, or if a column is not numeric.

Example::

   var ds = get_dataset("/path/to/vowels.csv")
   transform(ds, "y - x", ["F1", "F2"], "F2-F1")
   transform(ds, "mean(x, y, z)", ["F1_20", "F1_50", "F1_80"], "F1_mean")
   transform(ds, "log(x)", "duration", "log_duration")

------------

.. function:: create_dataset(names as List, columns as List [, options as Table])

Returns a new dataset made of columns computed in a script, for instance to plot them with :func:`plot`. ``names`` is
a ``List`` of column names and ``columns`` a ``List`` of the same length whose elements are the columns: an ``Array``
gives a numeric column, and a ``List`` a numeric column if all its elements are numbers (or ``null``, a missing value) and a text column otherwise.
All the columns must have the same length. The option ``label`` is the name the dataset is shown with
(``create_dataset`` by default). The dataset is added to the Data folder of the project, as the results of :func:`predict` and :func:`filter`
are. It has no file: saving the project does not save it, so write it with :func:`to_csv` to keep it.

Example::

   var times = [0.1, 0.2, 0.3, 0.4, 0.5]
   var d = create_dataset(["time", "f0", "speaker"], [times, [112, 118, 121, 117, 109], ["s1", "s1", "s1", "s1", "s1"]])
   view(plot("f0 ~ time", d, "scatter"))


Table operations
----------------

These functions do what the menus of the dataset and concordance views do. A column is given by its number (1-based,
negative from the end) or by its name. In the long layout of a concordance, a row is a measurement point and a match
spans several rows: :func:`filter`, :func:`subset`, :func:`intersect` and :func:`subtract` work on rows, so that a match
can keep some of its points only, and an added column has one value per row.

.. function:: filter(table as DataTable, expression as String [, options as Table])

Returns a new table (a dataset, or a concordance for a concordance) with only the rows that match the filter
expression. It is added to the project, without a file. The option ``label`` gives it its name (by default,
``filter:`` and the expression).

Example::

   var ds = load("data.csv")
   var females = filter(ds, "gender == 'F'")

The comparisons ``<``, ``<=``, ``>`` and ``>=`` never match a missing value (an empty cell, ``nan``, ``NaN``, ``NA`` or
``undefined``). To select on missing values, write ``"f0 is missing"`` or ``"f0 is not missing"`` (``"f0 == nan"`` and
``"f0 != nan"`` do the same), however the missing value is written in the cell.

``in`` and ``not in`` test a list of values in brackets, separated by commas, each compared as ``==`` compares it:
``"vowel in [i, y, u]"``, ``"F1 not in [0, 5000]"``, ``"word in ['pomme de terre', chou]"``.

The option ``flag`` adds a column of that name to the table instead of making a new one, with 1 in the rows that
match and 0 in the others, and ``filter`` then returns the number of rows that match::

   var n = filter(ds, "F1 > 1000 and vowel in [i, y, u]", flag = "suspect")
   print(n & " suspect rows")

------------

.. function:: remove_rows(table as DataTable, rows as List)

Removes the rows whose numbers are in ``rows`` (1-based, negative from the end). In the long layout of a concordance,
the whole match of each row is removed.

------------

.. function:: remove_column(table as DataTable, col as Object)

Removes a column. In a concordance, only the columns that were added (with :func:`add_column`, a coding protocol or a
merge) can be removed.

------------

.. function:: rename_column(table as DataTable, col as Object, name as String)

Renames a column. A name already used by another column is refused. In a concordance, the column keeps its original
name, which the new one stands for, as when a column is renamed in the view; renaming it back to that name removes
the new name.

------------

.. function:: move_column(table as Dataset, col as Object, position as Integer)

Moves a column of a dataset to ``position`` (1-based, negative from the end).

------------

.. function:: duplicate_column(table as Dataset, col as Object, name as String)

Inserts a copy of a column of a dataset, named ``name``, after it.

------------

.. function:: subset(table as DataTable, rows as List [, options as Table])

Returns a new table with the rows whose numbers are in ``rows``, in the order of the table. The new table is added to
the project, as the results of :func:`filter` are. The option ``label`` names it.

------------

.. function:: unite(table1 as DataTable, table2 as DataTable [, options as Table])
              intersect(table1 as DataTable, table2 as DataTable [, options as Table])
              subtract(table1 as DataTable, table2 as DataTable [, options as Table])

Return a new table with the rows that are in either table, in both, or in the first one only (the views' Union,
Intersection and Complement). Both tables must be datasets with the same columns, or both concordances. The new table
is added to the project; the option ``label`` names it. The same functions work on two lists: see :doc:`list`.

------------

.. function:: merge(table1 as DataTable, table2 as DataTable [, options as Table])

Returns a new table with the rows and columns of ``table1``, followed by the columns of ``table2``, row by row, as the
views' **Merge** does: both tables must have the same number of rows. The result has the kind of ``table1``: put a
concordance first to keep a concordance. A column of ``table2`` that has the name and the values of a column of
``table1`` is left out; one that has the name but other values is an error, unless the options say what to do with it:

* ``columns``: the columns of ``table2`` to take, by number or name (all of them by default);
* ``overwrite``: the name, or a list of names, of the columns of ``table1`` whose values those of ``table2`` replace
  (``table1`` must be a dataset);
* ``suffix``: the other conflicting columns are added with this suffix, e.g. ``" (B)"``;
* ``label``: the name of the new table.

The new table is added to the project.

Example::

   var formants = load("formants.csv")
   var durations = load("durations.csv")   # same rows, in the same order
   var both = merge(formants, durations, columns = ["duration"], label = "formants and durations")

------------

.. function:: save(table as DataTable)
              save(table as DataTable, path as String)

Writes a dataset (as CSV) or a concordance (as a ``.phon-conc`` file, the extension being added if it is missing) to its
file, or to ``path``. A table that has no file yet, such as the result of a query or of :func:`filter`, needs a path:
it is then added to the project's data, as with the view's "Save as". Without :func:`save`, changes made by a script
(:func:`set_cell`, :func:`add_column`...) are lost when the project is closed.


Concordance rows and columns
----------------------------

.. function:: get_match(concordance as Concordance, row as Integer)

Returns where a row of a concordance comes from, as a ``Table``: ``"annotation"``, the annotation of the match, and
``"targets"``, a ``List`` with one ``Table`` per target of the query (one per constraint): ``"layer"`` and
``"event"`` (numbers from 1, usable with :func:`get_event_text`, :func:`set_event_text`...), ``"start"`` and ``"end"``
(times of the target), ``"match"`` (the text that matched), ``"text"`` (the event's whole label) and ``"reference"``
(``true`` for the target the concordance is built on). In the long layout, a row is a measurement point: its match is
returned.

Example::

   var m = get_match(conc, 1)
   var t = m["targets"][1]
   set_event_text(m["annotation"], t["layer"], t["event"], "checked")
   save(m["annotation"])

------------

.. function:: set_layout(concordance as Concordance, layout as String)

Shows the measurements of several points in the wide layout (``"wide"``, one row per match) or the long layout
(``"long"``, one row per point), as the view's layout button does. A column that was added in the long layout and whose
values differ between the points of a match has one column per point in the wide layout, e.g. ``z(10%)`` and ``z(50%)``.
A point that was filtered out is missing (``nan``) in the wide layout.

------------

.. function:: import_columns(concordance as Concordance, path as String [, options as Table])

Adds columns of a delimited text file to a concordance, as the view's **Import columns** does, and returns a ``Table``
that says how it went: ``matched``, ``unmatched``, ``missing_cells`` and ``unused_rows``. A column whose values are all
numbers becomes numeric. Options:

* ``mode``: ``"line"`` (the *n*-th data row of the file goes to the *n*-th match; the default without ``key``),
  ``"id"`` (a column of unique IDs in both; the default with ``key``) or ``"lookup"`` (a key that may repeat in the
  concordance, such as a word, looked up in the file);
* ``key``: the concordance's key column, by number or name; ``file_key``: the file's (by default, the column of the
  same name);
* ``columns``: the names of the file's columns to import (all but the key by default);
* ``ignore_case``: compare keys without case (``false``);
* ``missing``: what to write when a value is missing: ``"empty"`` (the default), ``"nan"``, ``"error"`` (import nothing),
  or any other string;
* ``separator`` (guessed from the first lines by default) and ``header`` (``true``: the first line holds the names).

Example::

   var report = import_columns(conc, "/data/lexicon.csv", mode = "lookup", key = "Target", columns = ["frequency"])
   print(report["unmatched"] & " matches not found in the lexicon")


Metric columns and vowel normalisation
--------------------------------------

.. function:: add_metric_column(table as DataTable, columns as Object, metric as String, name as String [, options as Table])

Adds a numeric column ``name`` computed from one numeric column, or from several (a list of columns given by number
or name), as the views' "Metric column" dialog does. The metrics of one column are ``"zscore"``, ``"modified_zscore"``
(0.6745 × (*x* − median) / MAD), ``"abs_zscore"``, ``"abs_modified_zscore"`` and ``"percentile"`` (the percentile rank,
between 0 and 1); those of several columns are ``"euclidean"`` (the square root of the sum of the squared z-scores)
and ``"mahalanobis"``. The option ``groups`` (a column or a list of columns) computes the metric within each group,
for instance each speaker.

Example::

   add_metric_column(ds, "F1", "zscore", "F1_z", groups = "speaker")
   add_metric_column(ds, ["F1", "F2"], "mahalanobis", "distance", groups = ["speaker", "vowel"])

------------

.. function:: normalize_vowels(table as DataTable, method as String, formants as Object, options as Table)

Adds normalised formant columns, as the views' "Normalise vowels" dialog does, and returns the list of their names
(each formant column's name followed by ``_`` and a suffix). ``method`` is ``"lobanov"`` (z-scores within each
speaker), ``"nearey1"`` (log of each formant minus the speaker's mean log of that formant), ``"nearey2"`` (log
minus the speaker's mean log over all formants) or ``"watt_fabricius"`` (the S-centroid method, on F1 and F2).
``formants`` is a column or a list of columns. Options:

* ``speaker`` (required): the speaker column.
* ``vowel``: the vowel column (Watt & Fabricius only).
* ``point_vowels``: the labels of /i/ and /a/ in the vowel column (``["i", "a"]`` by default; Watt & Fabricius only).
* ``suffix``: the suffix of the new columns (by default ``lob``, ``nr1``, ``nr2`` or ``wf``).

Missing formants are left out of the speaker's means and remain missing in the new columns.

Example::

   var names = normalize_vowels(ds, "lobanov", ["F1", "F2"], speaker = "speaker")
   print(names)   # [F1_lob, F2_lob]


Export
------

.. function:: to_csv(table as DataTable, path as String [, options as Table])

Exports the table to a delimited text file at ``path``. Options: ``separator`` (a comma by default) and ``units``
(``true`` by default: a column's unit is written after its name in the header, as ``F1 [Hz]``).

Example::

   var ds = load("data.csv")
   var filtered = filter(ds, "gender == 'F'")
   to_csv(filtered, "/tmp/females.csv")
   to_csv(filtered, "/tmp/females.tsv", separator = "\t", units = false)


Dataset fields
--------------

.. attribute:: path

Returns the path of the file.

.. attribute:: label

Returns the label of the dataset.

.. attribute:: description

Returns the description of the dataset.

.. attribute:: nrow

Returns the number of rows.

.. attribute:: ncol

Returns the number of columns.

.. attribute:: empty

Returns ``true`` if the dataset has no rows.

.. attribute:: headers

Returns a list of column names.

.. attribute:: length

Same as ``nrow``.


Concordance fields
------------------

.. attribute:: path

Returns the path of the file.

.. attribute:: label

Returns the label of the concordance.

.. attribute:: description

Returns the description of the concordance.

.. attribute:: nrow

Returns the number of rows (occurrences).

.. attribute:: ncol

Returns the number of columns.

.. attribute:: empty

Returns ``true`` if the concordance has no rows.

.. attribute:: headers

Returns a list of column names.

.. attribute:: target_count

Returns the number of target columns in the concordance.

.. attribute:: length

Same as ``nrow``.
