.. _scripting-concordance:

Concordances
============

A ``Concordance`` lists the matches of a :doc:`query <query>`, one per row, or the events that a script chose with :func:`create_concordance`. It is also a data table: the functions of :ref:`scripting-dataset`, such as :func:`get_cell`, :func:`save` or :func:`to_csv`, apply to it as well, and so do the :ref:`square brackets <table-brackets>`: for example, ``concordance[:, ["Target", "F1"]]`` is a dataset with these two columns. The functions on this page apply only to concordances.


Functions
---------

.. function:: create_concordance(rows as List [, options as Table])

Creates a concordance whose rows are events chosen by the script. To measure the matches of a query, attach a script to the query instead (see :ref:`query-script`): ``create_concordance`` is meant for selections that constraints cannot express, such as a condition on the duration of a neighboring event. Each row is an ``Event`` (see :func:`get_event`), or a list of events of the same annotation, which play the role of the constraints of a :ref:`complex query <complex-queries>`. All the rows must have the same number of events, and the annotations must have a file. The text of a target is the whole label of its event. The concordance is added to the project, as that of :func:`run`, and :func:`add_columns` can then add measurements to it.

The following script lists the vowels that precede a pause of more than 200 ms, i.e. an empty interval:

.. code:: phon

   var rows = []
   for annot in get_annotations() do
       for e in get_events(annot, "phoneme") do
           var next = get_next(e)
           if contains(["a", "e", "i", "o", "u"], e.text) and next and next.text == "" and next.end_time - next.start_time > 0.2 then
               append(rows, e)
           end
       end
   end

   var vowels = create_concordance(rows, label = "Vowels before a pause")

With ``append(rows, [e, next])`` instead, each row would have two targets, the vowel and the pause.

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
   * - ``include_duration``
     - ``true`` to add the duration of each event, in seconds
   * - ``duration_in_ms``
     - ``true`` to express this duration in milliseconds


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

   var concordance = run(Query(layer = "phoneme", op = "equals", text = "aa"))
   var m = get_match(concordance, 1)
   set_event_text(m.annotation, m.target.layer, m.target.index, "a")


------------

.. function:: add_columns(concordance as Concordance, names as List, f as Function)

Adds columns whose values are calculated by a function. The latter is called once for each match, and receives it in the form described in :func:`get_match`. It returns the list of the values of the new columns, in the order of ``names``, with ``null`` for a missing value.

This function makes it possible to measure other events than the target in a single query. The following script measures F2 in the middle of the vowel that precedes each [l], and the pitch in the middle of the following vowel:

.. code:: phon

   var concordance = run(Query(measure = "formants", layer = "phoneme", op = "equals", text = "l"))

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

.. function:: set_layout(concordance as Concordance, layout as String)

Displays the measurement points of each match in separate columns (``"wide"``) or in separate rows (``"long"``).


------------

.. function:: import_columns(concordance as Concordance, path as String [, options as Table])

Adds columns from a text file or from an XLSX file. The keys of the result are ``matched``, ``unmatched``, ``missing_cells`` and ``unused_rows``.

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
     - Separator of a text file, which is detected by default, and ``false`` if there is no header
   * - ``sheet``
     - Name of the sheet of an XLSX file (by default, the first one that is not hidden)

.. code:: phon

   var concordance = run(Query(layer = 1, op = "matches", text = ".+"))
   var report = import_columns(concordance, "/home/ana/lexicon.csv", mode = "lookup", key = "Target", file_key = "Word")
   print("{report["unmatched"]} words are not in the lexicon")

To separate the fields of a code, see :func:`apply_protocol`.
