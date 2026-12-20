.. _scripting-dataset:

Datasets and concordances
=========================

A ``Dataset`` is a table of data, for example from a CSV file, and a ``Concordance`` is the result of a :doc:`query <query>`. They have most of their functions in common: on this page, ``DataTable`` represents both types.

A column is designated by its number or by its name, and a row by its number. They are numbered from 1, and negative numbers count from the end.

The following script selects the rows of one speaker, adds a column and saves the result:

.. code:: phon

   var data = load("/home/ana/vowels.csv")
   var s01 = filter(data, "Speaker == 's01'")
   transform(s01, "log(x)", "Duration", "LogDuration")
   print(mean(get_column(s01, "LogDuration")))
   save(s01, "/home/ana/s01.csv")

In the other examples, ``data`` represents this dataset.

.. note::

   Functions that create a table add it to the project, but it has no file yet. Use :func:`save` to keep it. Similarly, modifications of an existing table are lost if it is not saved.


Access to tables
----------------

.. function:: get_datasets()
              get_concordances()

Return the list of the datasets or of the concordances in the project.

------------

.. function:: get_dataset(path as String)
              get_concordance(path as String)

Return the table of the project whose path is ``path``, or ``null`` if it is not in the project. To open a file in all cases, use :func:`load`.

------------

.. function:: create_dataset(names as List, columns as List [, options as Table])

Creates a dataset from the names of its columns and from their content. Each column is a ``List`` or an ``Array``. It is numeric if it only contains numbers (or ``null``, for a missing value), and contains text otherwise. The option ``label`` is the name of the dataset in the project.

.. code:: phon

   var d = create_dataset(["Vowel", "F1"], [["a", "i", "u"], [750, 300, null]], label = "Means")

------------

.. function:: save(table as DataTable [, path as String])

Saves a dataset in the CSV format, or a concordance in the format of Phonometrica (``.phon-conc``). A table that has no file yet requires a ``path``.

------------

.. function:: to_csv(table as DataTable, path as String [, options as Table])

Exports a table to a text file. The option ``separator`` is the character between the columns (a comma by default), and ``units = false`` omits the units in the header.
Cells that contain the separator, a double quote or a line break are written in double quotes, so that R, Python and spreadsheet programs read the file correctly.

.. code:: phon

   to_csv(data, "/home/ana/vowels.tsv", separator = "\t", units = false)

Fields
~~~~~~

.. list-table::
   :widths: 25 75

   * - ``nrow``, ``ncol``
     - Number of rows and of columns
   * - ``headers``
     - List of the names of the columns
   * - ``empty``
     - ``true`` if there are no rows
   * - ``path``, ``label``, ``description``
     - Path, name and description of the file
   * - ``target_count``
     - Number of targets of a concordance (one per constraint of the query)


Cells and columns
-----------------

.. function:: get_column(table as DataTable, col)

Returns the content of a column: an ``Array`` if it is numeric, in which missing values are represented by ``nan``, and a ``List`` of texts otherwise.

.. code:: phon

   print(mean(get_column(data, "F1")))

------------

.. function:: get_cell(table as DataTable, row as Integer, col)
              set_cell(table as DataTable, row as Integer, col, value)

Read and modify a cell. Its value is a number in a numeric column, ``true`` or ``false`` in a Boolean column, and a text otherwise. ``null`` represents a missing value.

------------

.. function:: get_header(table as DataTable, col)

Returns the name of a column.

------------

.. function:: get_column_type(table as DataTable, col)

Returns ``"numeric"``, ``"text"`` or ``"boolean"``.

------------

.. function:: get_unit(table as DataTable, col)
              set_unit(table as DataTable, col, unit as String)

Read and modify the :ref:`unit <units>` of a column, such as ``"Hz"``. The values are not converted. An empty text removes the unit.

------------

.. function:: reset_unit(concordance as Concordance, col)

Restores the original unit of a column of a concordance.

------------

.. function:: rename_column(table as DataTable, col, name as String)

Renames a column.

------------

.. function:: remove_column(table as DataTable, col)

Removes a column. In a concordance, only added columns can be removed.

------------

.. function:: move_column(dataset as Dataset, col, position as Integer)
              duplicate_column(dataset as Dataset, col, name as String)

Move a column of a dataset, or insert a copy of it on its right.


New columns
-----------

.. function:: add_column(table as DataTable, values, name as String)

Adds a column at the end. ``values`` is a ``List`` or an ``Array`` with one value per row.

.. code:: phon

   var f1 = get_column(data, "F1")
   add_column(data, hertz_to_bark(f1), "F1_bark")

------------

.. function:: transform(table as DataTable, formula as String, columns, name as String)

Adds a numeric column that is calculated with a :ref:`formula <transform>`. ``columns`` is the name of a column, or a list of one to nine columns. They are represented in the formula by ``x``, ``y`` and ``z``, or by ``x1`` to ``x9``.

.. code:: phon

   transform(data, "log(x)", "Duration", "LogDuration")
   transform(data, "y - x", ["F1", "F2"], "F2-F1")

------------

.. function:: recode(table as DataTable, col, mapping as Table, name as String)

Adds a column in which the values of another column are replaced. Values that are not in ``mapping`` are kept.

.. code:: phon

   recode(data, "Vowel", { "i": "front", "u": "back" }, "Place")

------------

.. function:: format_column(table as DataTable, template as String, columns, name as String)

Adds a column of text that combines up to nine columns. In the template, ``%1`` to ``%9`` represent the value of each column, ``%`` the first one, and ``%%`` a percent sign.

.. code:: phon

   format_column(data, "%1-%2", ["Speaker", "Word"], "Item")

------------

.. function:: add_metric_column(table as DataTable, columns, metric as String, name as String [, options as Table])

Adds a column that indicates the position of each value with respect to the others, for example to find outliers (see :ref:`outliers`). The option ``groups`` is a column, or a list of columns: the calculation is then performed separately in each group, such as each speaker.

.. list-table::
   :header-rows: 1
   :widths: 36 64

   * - Metric
     - Result
   * - ``"zscore"``, ``"abs_zscore"``
     - *z*-score and its absolute value
   * - ``"modified_zscore"``, ``"abs_modified_zscore"``
     - *z*-score based on the median, which is less sensitive to outliers
   * - ``"percentile"``
     - Percentile rank, between 0 and 1
   * - ``"euclidean"``, ``"mahalanobis"``
     - Distance from the mean, for several columns

.. code:: phon

   add_metric_column(data, "F1", "zscore", "F1_z", groups = "Speaker")
   add_metric_column(data, ["F1", "F2"], "mahalanobis", "Distance", groups = ["Speaker", "Vowel"])

------------

.. function:: normalize_vowels(table as DataTable, method as String, formants, options as Table)

Adds :ref:`normalized formants <vowel-normalization>` and returns the list of the names of the new columns. ``formants`` is a column or a list of columns.

.. list-table::
   :header-rows: 1
   :widths: 36 64

   * - Method or option
     - Value
   * - ``method``
     - ``"lobanov"``, ``"nearey1"``, ``"nearey2"`` or ``"watt_fabricius"``
   * - ``speaker``
     - Column of the speakers (mandatory)
   * - ``vowel``
     - Watt & Fabricius: column of the vowels
   * - ``point_vowels``
     - Watt & Fabricius: labels of the vowels /i/ and /a/ (``["i", "a"]`` by default)
   * - ``suffix``
     - Suffix of the new columns (``lob``, ``nr1``, ``nr2`` or ``wf`` by default)

.. code:: phon

   var names = normalize_vowels(data, "lobanov", ["F1", "F2"], speaker = "Speaker")
   print(names)       # [F1_lob, F2_lob]


Rows
----

.. function:: filter(table as DataTable, expression as String [, options as Table])

Creates a table with the rows that satisfy a condition. The option ``label`` is its name.

.. code:: phon

   var women = filter(data, "Sex == 'F' and Duration > 0.05")
   var high = filter(data, "Vowel in [i, u] and F1 is not missing")

.. list-table::
   :header-rows: 1
   :widths: 36 64

   * - Condition
     - Example
   * - Comparison
     - ``F1 > 500``, ``Sex == 'F'``, ``Vowel != 'a'``
   * - Text
     - ``Word contains 'ch'``, ``Word matches '^ch'`` (regular expression)
   * - List
     - ``Vowel in [i, u]``, ``Vowel not in [i, u]``
   * - Missing value
     - ``F1 is missing``, ``F1 is not missing``
   * - Combination
     - ``and``, ``or``

With the option ``flag``, the function does not create a table. It adds a column of this name to the original, with the value 1 in the rows that satisfy the condition and 0 in the others, and returns the number of these rows:

.. code:: phon

   var n = filter(data, "F1 > 1000", flag = "Suspect")
   print("{n} suspect rows")

------------

.. function:: subset(table as DataTable, rows as List [, options as Table])

Creates a table with the rows whose numbers are in the list. The option ``label`` is its name.

------------

.. function:: remove_rows(table as DataTable, rows as List)

Removes the rows whose numbers are in the list. In a concordance with several rows per match, the whole match is removed.


Several tables
--------------

.. function:: unite(table1 as DataTable, table2 as DataTable [, options as Table])
              intersect(table1 as DataTable, table2 as DataTable [, options as Table])
              subtract(table1 as DataTable, table2 as DataTable [, options as Table])

Create a table with the rows that are in at least one of the tables, in both of them, or only in the first one. The tables must be datasets with the same columns, or concordances. The option ``label`` is the name of the result.

------------

.. function:: merge(table1 as DataTable, table2 as DataTable [, options as Table])

Creates a table with the columns of both tables, which must have the same rows in the same order.

.. list-table::
   :header-rows: 1
   :widths: 20 80

   * - Option
     - Value
   * - ``columns``
     - Columns of ``table2`` to add (all of them by default)
   * - ``suffix``
     - Text to add to the name of a column that already exists with other values, such as ``" (B)"``
   * - ``overwrite``
     - Name, or list of names, of the columns of ``table1`` that must be replaced (datasets only)
   * - ``label``
     - Name of the result


Concordances
------------

.. function:: get_match(concordance as Concordance, row as Integer)

Returns the match that a row represents. Its fields are:

.. list-table::
   :header-rows: 1
   :widths: 25 75

   * - Field
     - Value
   * - ``annotation``, ``sound``
     - Annotation in which the match was found, and its sound (``null`` if there is none)
   * - ``target``
     - Event that was found, as an ``Event`` (see :func:`get_event`). If the query has several constraints, it is that of the reference constraint.
   * - ``targets``
     - List of the events, one per constraint
   * - ``text``, ``texts``
     - Text that was found in the target, and in each of the targets. It may be only a part of the label, which is the field ``text`` of the event.

The following script modifies the label of the first match in the annotation itself:

.. code:: phon

   var concordance = run(Query({ "layer": "phoneme", "op": "equals", "text": "aa" }))
   var m = get_match(concordance, 1)
   set_event_text(m.annotation, m.target.layer, m.target.index, "a")

------------

.. function:: add_columns(concordance as Concordance, names as List, f as Function)

Adds columns whose values are calculated by a function. The latter is called once for each match, and receives it in the form described in :func:`get_match`. It returns the list of the values of the new columns, in the order of ``names``, with ``null`` for a missing value.

This function makes it possible to measure other events than the target in a single query. The following script measures F2 in the middle of the vowel that precedes each [l], and the pitch in the middle of the following vowel:

.. code:: phon

   var concordance = run(Query({ "measure": "formants", "layer": "phoneme", "op": "equals", "text": "l" }))

   local function midpoint(event)
       return (event.start_time + event.end_time) / 2
   end

   add_columns(concordance, ["F2 before", "F0 after"], function(m)
       var before = get_previous(m.target)
       var after = get_next(m.target)
       var f2 = null
       var f0 = null
       if before then
           f2 = get_formants(m.sound, 1, midpoint(before))[2, 1]
       end
       if after then
           f0 = get_pitch(m.sound, 1, midpoint(after))
       end
       return [f2, f0]
   end)

Events of other layers are obtained with :func:`get_events`. If the bursts are annotated as instants in the layer ``burst``, the voice onset time of stops that end at the onset of voicing is calculated as follows:

.. code:: phon

   add_columns(concordance, ["VOT"], function(m)
       var bursts = get_events(m.annotation, "burst", m.target.start_time, m.target.end_time)
       if is_empty(bursts) then
           return null
       end
       return m.target.end_time - bursts[-1].start_time
   end)

A column is numeric if all its values are numbers or ``null``. If there is only one column, the function can return the value itself instead of a list. If an error occurs, no column is added, and the message indicates the row. In the long layout, the value is repeated on all the rows of the match.

These calculations can be stored in a file of their own and attached to a query, which runs the file after each search (see :ref:`query-script`, and the key ``script`` of :func:`Query`). Such a file finds the results in the variable ``concordance``:

.. code:: phon

   # vot.phon
   add_columns(concordance, ["VOT"], function(m)
       var bursts = get_events(m.annotation, "burst", m.target.start_time, m.target.end_time)
       if is_empty(bursts) then
           return null
       end
       return m.target.end_time - bursts[-1].start_time
   end)

The same file can be run on an open concordance with ``Transform > Columns from a script...``.

------------

.. function:: create_concordance(rows as List [, options as Table])

Creates a concordance whose rows are events chosen by the script, for the cases that a query cannot express. Each row is an ``Event`` (see :func:`get_event`), or a list of events of the same annotation, which play the role of the constraints of a :ref:`complex query <complex-queries>`. All the rows must have the same number of events, and the annotations must have a file. The text of a target is the whole label of its event. The concordance is added to the project, as that of :func:`run`, and :func:`add_columns` can then add measurements to it.

The following script finds the stops that are followed by a vowel, and measures their voice onset time from the bursts annotated in the layer ``burst``:

.. code:: phon

   var rows = []
   for annot in get_annotations() do
       for e in get_events(annot, "phoneme") do
           var next = get_next(e)
           if contains(["p", "t", "k"], e.text) and next and contains(["a", "e", "i", "o", "u"], next.text) then
               append(rows, e)
           end
       end
   end

   var stops = create_concordance(rows, label = "Stops before a vowel")
   add_columns(stops, ["VOT"], function(m)
       var bursts = get_events(m.annotation, "burst", m.target.start_time, m.target.end_time)
       if is_empty(bursts) then
           return null
       end
       return m.target.end_time - bursts[-1].start_time
   end)

With ``append(rows, [e, next])`` instead, each row would have two targets, the stop and the vowel.

.. list-table::
   :header-rows: 1
   :widths: 25 75

   * - Option
     - Value
   * - ``label``
     - Name of the concordance
   * - ``reference``
     - Number of the event of each row that provides the time, the context and the target of :func:`get_match` (1 by default)
   * - ``context``, ``context_length``
     - Context of the matches, as in :func:`Query`
   * - ``include_duration``, ``duration_in_ms``
     - ``true`` to add the duration of each event, in seconds or in milliseconds

------------

.. function:: set_layout(concordance as Concordance, layout as String)

Displays the measurement points of each match in separate columns (``"wide"``) or in separate rows (``"long"``).

------------

.. function:: import_columns(concordance as Concordance, path as String [, options as Table])

Adds columns from a text file. The keys of the result are ``matched``, ``unmatched``, ``missing_cells`` and ``unused_rows``.

.. list-table::
   :header-rows: 1
   :widths: 25 75

   * - Option
     - Value
   * - ``mode``
     - ``"line"`` (same order in both), ``"id"`` (unique identifier in both) or ``"lookup"`` (key that can occur several times in the concordance, such as a word)
   * - ``key``, ``file_key``
     - Columns that contain the key, in the concordance and in the file
   * - ``columns``
     - List of the columns to import (all of them by default)
   * - ``ignore_case``
     - ``true`` to ignore the difference between uppercase and lowercase letters in the keys
   * - ``missing``
     - Value if the key is not in the file: ``"empty"`` (the default), ``"nan"``, another text, or ``"error"`` to cancel the import
   * - ``separator``, ``header``
     - Separator of the file, which is detected by default, and ``false`` if there is no header

.. code:: phon

   var concordance = run(Query({ "layer": 1, "op": "matches", "text": ".+" }))
   var report = import_columns(concordance, "/home/ana/lexicon.csv", mode = "lookup", key = "Target", file_key = "Word")
   print("{report["unmatched"]} words are not in the lexicon")

To separate the fields of a code, see :func:`apply_protocol`.
