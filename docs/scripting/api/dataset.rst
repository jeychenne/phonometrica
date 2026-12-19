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

.. function:: get_cell(table as DataTable, row as Integer, col as Integer)

Returns the value of the cell at row ``row`` and column ``col`` as a string. Both indices are 1-based
and can be negative (negative indices start from the end).

Example::

   var ds = load("data.csv")
   print(get_cell(ds, 1, 1))         # first cell
   print(get_cell(ds, ds.nrow, 1))   # last row, first column

------------

.. function:: set_cell(table as DataTable, row as Integer, col as Integer, value as String)

Sets the value of the cell at row ``row`` and column ``col``. The string ``value`` is automatically
converted to the appropriate type (numeric, boolean, or text) based on the column's type.

------------

.. function:: get_header(table as DataTable, col as Integer)

Returns the header (column name) of column ``col`` (1-based).

------------

.. function:: get_unit(table as DataTable, col as Integer)
.. function:: get_unit(table as DataTable, name as String)

Returns the :ref:`unit <units>` of a column, given by its number (1-based) or its name, as a string (for instance
``"Hz"`` or ``"log(ms)"``). Returns an empty string if the column has no unit. Raises an error if the table has no
column of that name.

------------

.. function:: set_unit(table as DataTable, col as Integer, unit as String)
.. function:: set_unit(table as DataTable, name as String, unit as String)

Sets the :ref:`unit <units>` of a column, given by its number (1-based) or its name. An empty string removes the unit.
The unit is only a label: the values are not converted. It is saved with the dataset (in its CSV header, e.g.
``F1 [Hz]``) or the concordance.

Example::

   var ds = get_dataset("/path/to/vowels.csv")
   set_unit(ds, "F1", "Hz")
   print(get_unit(ds, "F1"))   # Hz

------------

.. function:: get_column(dataset as Dataset, col as Integer)

Returns all the values in column ``col`` (1-based). For numeric columns, returns an ``Array``; for text
or boolean columns, returns a ``List``.

Example::

   var ds = load("vowels.csv")
   var f1_values = get_column(ds, 2)   # assuming F1 is column 2
   print(mean(f1_values))

------------

.. function:: get_column(table as DataTable, name as String)

Returns all the values in the column named ``name``. Raises an error if the table has no such
column. For a ``Dataset``, the column's declared type decides the result type (``Array`` for
numeric columns, ``List`` otherwise), as in the previous overload. For a ``Concordance``, the
column type is auto-detected: if every cell parses as a number (or is a missing-value marker),
an ``Array`` is returned, otherwise a ``List`` of strings.

Example::

   var ds = load("vowels.csv")
   var f1_values = get_column(ds, "f1")
   print(mean(f1_values))

------------

.. function:: get_column(concordance as Concordance, col as Integer)

Returns all the values in column ``col`` (1-based) of a concordance. The index space includes the
system columns (file, match, context, metadata) as well as auxiliary measurement columns. The
column type is auto-detected as described above.

------------

.. function:: get_column_type(dataset as Dataset, col as Integer)

Returns the type of column ``col`` as a string: ``"numeric"``, ``"text"``, or ``"boolean"``.


Adding columns
--------------

.. function:: add_column(table as DataTable, values as List, name as String)

Appends a new text column named ``name`` to the table (a ``Dataset`` or a ``Concordance``).
``values`` must have exactly one item per row; each item is converted to a string the same
way ``print`` and string interpolation do. (This function was named ``append`` in the old
engine.)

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
gives a numeric column, and a ``List`` a numeric column if all its elements are numbers and a text column otherwise.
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
negative from the end) or by its name. In a concordance, rows are matches: in the long layout, where a match spans
several rows, a row operation acts on the match of each row given.

.. function:: remove_rows(table as DataTable, rows as List)

Removes the rows whose numbers are in ``rows`` (1-based, negative from the end).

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

.. function:: save(table as DataTable)
              save(table as DataTable, path as String)

Writes a dataset (as CSV) or a concordance (as a ``.phon-conc`` file, the extension being added if it is missing) to its
file, or to ``path``. A table that has no file yet, such as the result of a query or of :func:`filter`, needs a path:
it is then added to the project's data, as with the view's "Save as". Without :func:`save`, changes made by a script
(:func:`set_cell`, :func:`add_column`...) are lost when the project is closed.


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
* ``point_vowels``: the labels of /i/, /a/ and /u/ in the vowel column (``["i", "a", "u"]`` by default).
* ``suffix``: the suffix of the new columns (by default ``lob``, ``nr1``, ``nr2`` or ``wf``).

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
