.. title:: Datasets in CSV files
.. meta::
   :description: Open CSV and TSV files in Phonometrica, then filter, transform and analyze the results of an experiment or measurements made with another program.

.. _dataset-view:

Datasets
========

A dataset is a data table that is stored in a CSV file (``.csv`` or ``.tsv``): for example, the results of an experiment, or measurements that were made with another program. Unlike a
:ref:`concordance <concordance-view>`, it is not linked to annotations. It can be filtered, transformed and analyzed in the same way.

.. screenshot:: dataset
   :alt: A table of formant measurements with the toolbar of the dataset view

   Formants measured at five points in long vowels.

Opening a dataset
-----------------

Choose ``File > Add files to project...`` and select the CSV file. It is added to the folder **Data tables** of the file manager. Double-click it to open it.

The separator (tab, comma or semicolon) and the type of each column are detected automatically. The first line must contain the names of the columns, which must all be different. A
:ref:`unit <units>` can be added after a name, in square brackets: ``F1 [Hz]``.

A cell may be written in double quotes, as in the files exported by R or Excel. It can then contain the separator, line breaks and doubled quotes (``""``).

To analyze a spreadsheet, first save it as a CSV file in Excel or LibreOffice, with the encoding UTF-8 if it contains IPA symbols.

Modification of a dataset
-------------------------

Double-click a cell to change its value. The menu **Edit** deletes the selected rows or columns. In addition to the :ref:`operations that all data tables share <data-tables>`, the context menu of a
header contains two commands:

- **Duplicate column...** creates a copy of the column;
- **Move column...** changes its position.

Changes can be undone with ``Ctrl+Z``, and are written to the file when you save the dataset (``Ctrl+S``). If you want to keep the original data, work on a copy of the file. **Export to CSV**
saves the dataset under another name, and the new file can be added to the :ref:`project <saved-files>`.

.. seealso::

   - :ref:`data-tables` to filter, recode and combine the data, and to exclude outliers
   - :ref:`transform` to calculate new columns
   - :ref:`analysis-view` to explore the data and fit statistical models (button **Analyze**)
