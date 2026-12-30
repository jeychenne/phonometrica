.. title:: Concordances of speech corpora
.. meta::
   :description: Browse the matches of a query with their context and measurements, listen to them, correct their annotation and prepare the data for analysis.

.. _concordance-view:

Concordances
============

A concordance is a data table that contains the matches of a :ref:`query <queries>`. Each row contains a match, its context, its position in the corpus, the properties of its file and, for an
:ref:`acoustic query <acoustic-queries>`, the measurements. From a concordance, you can listen to the matches, open and correct them in their annotation, and prepare the
data for a statistical analysis.

.. screenshot:: concordance
   :alt: A table of vowels with their context, duration and formants, and a summary of the current match in the inspector

   The formants of the vowels of eight speakers.

Concordances are in the folder **Data tables** of the file manager. A new concordance must be saved (``Ctrl+S``) if you want to keep it.

This page describes the features that are specific to concordances. Filters, sorting, outliers and the other operations on rows and columns are also available for
datasets, and are described in :ref:`data-tables`.

Matches
-------

Select a row to use the following commands, which are in the toolbar or in the context menu of the row:

.. list-table::
   :header-rows: 1
   :widths: 30 24 46

   * - Command
     - Shortcut
     - Action
   * - **Play**
     - ``Space``
     - Plays the match
   * - **Stop**
     - ``Esc``
     - Stops the playback
   * - **Match > Open in annotation**
     - ``Ctrl+Return``, or double-click a cell that cannot be edited
     - Displays the match in its annotation
   * - **Match > Bookmark**
     -
     - Adds a bookmark to the project, with a title and notes
   * - **Open in Praat**
     -
     - Displays the match in :ref:`Praat <praat-integration>`
   * - **Edit match text**
     -
     - Changes the text in the concordance only
   * - **Edit annotation event**
     -
     - Changes the label in the annotation itself
   * - **Remove match**
     -
     - Removes the match from the concordance

The **Selection** tab of the :ref:`inspector <inspector>` displays the current match in its context, along with its measurements. If the query had several constraints, **Active
target** determines the target that it displays.

Measurements can be corrected by hand: double-click a cell, enter the new value and press ``Enter``. Such a change, the removal of a match and the addition of a
column can be undone with ``Ctrl+Z``. It must be noted that the changes that precede a switch between the wide and the long formats can no longer be undone.

Displayed columns
-----------------

The menu **Display** determines the columns that are visible:

- **Match info**: the file, the layer, the start time and the end time.
- **Context**: the left and right contexts.
- **Measurement time**: the time of each measurement point.
- **Metadata**: the description and the :ref:`properties <properties>` of the file. A property is only displayed if at least one of the files has a value for it.
- **Long format**: one row per measurement point instead of one row per match (see :ref:`measurement-points`).
- **Parameter override values**: the settings that were used for each speaker (see :ref:`setting-by-speaker`).
- **Scales**: the formants in ERB or Bark, or the pitch in semitones or ERB. These columns are calculated from the values in Hz. The reference of the semitones is the same for all the speakers (see :ref:`semitones` for
  other possibilities).

Two other options determine whether the annotation opens beside the concordance (**Open matches in split view**) and whether the targets are highlighted.

.. note::

   In long format, the values that are common to all the points of a match, such as its file and its context, are only displayed in its first row. They are nevertheless present in all the rows
   when you filter, sort or export the concordance. **Remove match** removes all the points of the match.

.. _import-columns:

Columns from a file
-------------------

The menu ``Combine > Import columns`` adds the columns of an Excel workbook or of a CSV file to the concordance, for example the frequency of each word according to a lexicon. There are three ways of
associating the lines of the file with the rows:

.. list-table::
   :header-rows: 1
   :widths: 22 78

   * - Command
     - Association
   * - **Look up by key...**
     - Each row receives the values of the line that has the same key. The same key can occur in many rows. Example: the words of the concordance and a lexicon.
   * - **Match by ID...**
     - The same principle, with an identifier that is unique in the concordance and in the file.
   * - **Match by line...**
     - The first line is associated with the first row, the second line with the second row, and so on. The file must have as many lines as there are rows. Example: data
       that you exported and processed in another program.

1. Choose the file, then the sheet if it is a workbook. For a CSV file, the separator is detected automatically, but you can change it.
2. Choose the column that contains the key, both in the concordance and in the file. **Ignore case** disregards the difference between uppercase and lowercase letters.
3. Tick the columns that you want to import. Double-click a name to change it.
4. Choose the content of the cells for which there is no value: an empty cell, ``nan`` or a text of your choice. You can also cancel the import if a value is missing.

The dialog indicates how many rows have a line in the file. If the number is lower than you expect, check the key columns, and in particular the case and the spelling of the words.

The cells of a workbook are read as in a :ref:`dataset <xlsx-files>`. In particular, codes such as ``007`` remain texts if they are stored as texts in the file.

.. _concordance-script:

Columns from a script
---------------------

The menu ``Transform > Columns from a script...`` runs a :doc:`script </scripting/index>` on the concordance. As with the script of a :ref:`query <query-script>`, the script finds the
concordance in the variable ``concordance`` and adds columns with :func:`add_columns`. The new columns can be removed with **Undo**. If the script fails, the error is displayed in the console,
and no column is added.

Export
------

**Export data table**, in the toolbar, saves the concordance as an Excel workbook (``.xlsx``) or as a CSV file. A click proposes the :ref:`default format <preferences-table-format>`; to choose the format, click the arrow next to the icon. Both can be opened in a spreadsheet program or in R, and added to the
:ref:`project <saved-files>`. You can include the :ref:`units <units>` in the headers, and choose the separator of a CSV file. All the columns are exported, including those that you hid in the menu **Display**, and all the rows, even if a filter hides some of them: to export the visible rows only, create a
:ref:`subset <table-filter>` first.

.. seealso::

   - :ref:`data-tables` to filter, sort, transform and combine the data
   - :ref:`applying-coding-protocols` to split codes into several columns
   - :ref:`analysis-view` to explore the data and fit statistical models (button **Analyze**)
