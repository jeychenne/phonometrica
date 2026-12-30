.. title:: Datasets in Excel and CSV files
.. meta::
   :description: Open Excel (XLSX) and CSV files in Phonometrica, then filter, transform and analyze the results of an experiment or other measurements.

.. _dataset-view:

Datasets
========

A dataset is a data table that is stored in an Excel workbook (``.xlsx``) or in a CSV file (``.csv`` or ``.tsv``): for example, the results of an experiment, or measurements that were made with another program. Unlike a
:ref:`concordance <concordance-view>`, it is not linked to annotations. It can be filtered, transformed and analyzed in the same way.

.. screenshot:: dataset
   :alt: A table of formant measurements with the toolbar of the dataset view

   Formants measured at five points in long vowels.

Opening a dataset
-----------------

Choose ``File > Add files to project...`` and select the file. It is added to the folder **Data tables** of the file manager. Double-click it to open it.

The first row must contain the names of the columns, which must all be different. A :ref:`unit <units>` can be added after a name, in square brackets: ``F1 [Hz]``. The type of each column (numbers, Booleans
or text) is detected automatically.

.. _xlsx-files:

Excel workbooks
~~~~~~~~~~~~~~~

Phonometrica reads and writes the format of Excel (``.xlsx``), which LibreOffice, Google Sheets, Numbers and R packages can also produce. You do not need any of these programs to use it. Files in the
older format ``.xls`` or in the format of LibreOffice (``.ods``) must first be saved as ``.xlsx``.

A dataset corresponds to one sheet of the workbook. If the file that you add has several sheets, Phonometrica asks which one should be read. To read another sheet later, right-click the dataset in the
file manager and select it in the menu **Sheet**, which also contains the hidden sheets. If you add several files at once, or a folder, the first visible sheet of each file is read.

The cells are read as follows:

- A text remains a text, even if it only contains digits: a speaker whose code is ``007`` does not become number 7. A column is numeric if it contains only numbers and missing values.
- An empty cell is a missing value, as are ``NA`` and ``nan`` in a column of numbers.
- A formula is replaced with its value. If the file was made by a program that does not calculate formulas, such as a Python script, they have no value: open and save the file in a spreadsheet program first.
- A cell that contains an error, such as ``#DIV/0!``, is a missing value.
- A date is read as a text, such as ``2026-12-30``.
- Colors, fonts and rounding have no effect: a number has all its decimals, even if Excel only displays two of them.

Hidden rows are read like the others, and only the first of a group of merged cells has a value. If the file contains such rows or cells, formulas without a value or errors, a message above the table
indicates them, so that you can check the data.

.. _csv-files:

CSV files
~~~~~~~~~

The separator (tab, comma or semicolon) is detected automatically. If the columns are not read correctly, right-click the dataset in the file manager and choose another one in the menu **Separator**.

A cell may be written in double quotes, as in the files exported by R or Excel. It can then contain the separator, line breaks and doubled quotes (``""``). If the file contains IPA symbols, its encoding must be UTF-8.

Modification of a dataset
-------------------------

Double-click a cell to change its value. The menu **Edit** deletes the selected rows or columns. In addition to the :ref:`operations that all data tables share <data-tables>`, the context menu of a
header contains two commands:

- **Duplicate column...** creates a copy of the column;
- **Move column...** changes its position.

Changes can be undone with ``Ctrl+Z``, and are written to the file when you save the dataset (``Ctrl+S``). If you want to keep the original data, work on a copy of the file.

A workbook that was made or modified by another program is never replaced, since its other sheets, its formulas and its formatting would be lost. When you save your changes, Phonometrica proposes a new
file, to which the dataset then corresponds. The original remains on your disk. By contrast, the workbooks that Phonometrica created are saved in place, like CSV files.

A dataset that has no file yet, for example a :ref:`subset <table-filter>`, is saved as an Excel workbook or as a CSV file. The dialog proposes the :ref:`default format <preferences-table-format>` first, but you can choose the other.

Export
------

**Export data table**, in the toolbar, saves a copy of the dataset. A click proposes the :ref:`default format <preferences-table-format>`; to choose between an Excel workbook and a CSV file, click the arrow next to the icon. The new file can be added to the :ref:`project <saved-files>`. In a workbook, numbers are written with all their
decimals, and missing values are empty cells.

.. seealso::

   - :ref:`data-tables` to filter, recode and combine the data, and to exclude outliers
   - :ref:`transform` to calculate new columns
   - :ref:`analysis-view` to explore the data and fit statistical models (button **Analyze**)
