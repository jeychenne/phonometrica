.. title:: Speech corpus projects and metadata
.. meta::
   :description: Organize recordings, annotations, queries and analyses in a project, and describe files and speakers with metadata that can be used in queries and models.

.. _projects:

Projects and metadata
=====================

A project brings together all the files of a study: recordings, annotations, queries, results, analyses, scripts and notes. It also
contains information about these files, such as the name and the age of the speakers, which can then be used in queries and in
statistical analyses.

Project files
-------------

A new project is created when you open Phonometrica. Add files to it, then choose ``File > Save project`` to save it as a
``.phon-project`` file.

There are three ways to add files to a project:

- ``File > Add files to project...`` adds the files that you select;
- ``File > Add content of directory to project...`` adds all the files of a folder and of its subfolders;
- you can also drag files to the main window. On macOS, you can drop them on the application's icon as well, in the Dock or in the
  Finder. If Phonometrica is not running, it starts with a new project that contains these files.

Phonometrica opens its own annotations (``.phon-annot``) and Praat TextGrids directly. ELAN files are converted when you add them, and only the labels and their times are kept (see
:ref:`elan-files`). As for sounds, the most common formats are supported, including WAV, AIFF, FLAC, OGG and MP3.

The project only contains *references* to your files, which remain where they are on your disk. You can therefore organize them into
folders, move them and rename these folders in the file manager without affecting the files themselves. Likewise, removing a
file from the project does not delete it.

.. _saved-files:

The new files that you save, such as scripts, notes, queries, coding protocols, concordances, datasets and analyses, are added to the project automatically.
If you *export* a data table to an Excel workbook or a CSV file or an annotation to another format, or save an annotation under another name, Phonometrica asks whether you want to add the
new file to the project, since it may be intended for another program. If you export a data table to a file that is already in the project, the dataset is
updated, unless it has unsaved changes. Text (``.txt``) and LaTeX (``.tex``) summaries and images are only written to your disk.

Association of sounds and annotations
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

If an annotation and a sound are in the same folder and have the same name, as is the case for ``s01.TextGrid`` and ``s01.wav``, they are
automatically associated. This applies to WAV, FLAC and AIFF sounds. In the other cases, select both files in the file manager, right-click them and choose **Bind annotation to sound
file**, or select the annotation and click **Bind...** in the **File** tab of the inspector.

.. _properties:

Properties and descriptions
---------------------------

A **property** consists of a category and a value, such as *Speaker* = *s01*, *Gender* = *female* or *Age* = *25*. The value can be a text, a
number or a Boolean (*true* or *false*). A category always has the same type: if *Age* is a number, its value cannot be *unknown*.

Properties serve two purposes. First, they determine the files in which a :ref:`query <queries>` is run, for example only the
female speakers over 40. Second, they are added to the results of the query, where they can be used as variables. For this reason, we
recommend that you define at least a property for the speaker, since it is needed as a random effect in most
:ref:`statistical models <stat-random-effects>`.

To edit properties, select a file in the file manager and open the **File** tab of the :ref:`inspector <inspector>`. If you select several
files, the changes apply to all of them, which is convenient to describe all the recordings of a speaker at once.

A file can also have a **description**, which is a free text. Descriptions can be used to select files in queries too.

.. note::

   Phonometrica annotations, :ref:`notes <notes-metadata>` and :ref:`scripts <script-metadata>` contain their own properties and
   description, which are kept if you share these files. For all the other files, including TextGrids and sounds, this information is
   stored in the project. You can also :ref:`store it in the TextGrids <textgrid-metadata>`.

.. _import-metadata:

Import of metadata
------------------

If you already have a table that describes your files, you do not need to enter the properties by hand. Choose
``File > Import > Import metadata from file...`` and select an Excel workbook (``.xlsx``) or a CSV file. For a workbook, indicate the sheet that contains
the table; for a CSV file, indicate the separator (tab, comma or semicolon). Note that Excel uses a semicolon in many languages.

The first row contains the names of the categories, and the first column the names of the files, without their folder:

.. list-table::
   :header-rows: 1

   * - File
     - Speaker
     - Gender
     - Age
   * - s01.TextGrid
     - s01
     - female
     - 25
   * - s02.TextGrid
     - s02
     - male
     - 31
   * - s03.TextGrid
     - s03
     - female
     -

In a CSV file, the first two lines of this table are:

.. code:: text

   File;Speaker;Gender;Age
   s01.TextGrid;s01;female;25

An empty value, like the age of the last speaker, is ignored. In a CSV file, all the lines must nevertheless have the same number of columns.

The type of each property is determined by its values. A code that consists of digits, such as ``007``, is a number in a CSV file and loses its
zeros, unless the category already contains texts. In a workbook, it remains a text if the cell contains a text. We therefore recommend a workbook for
such codes.

Uppercase and lowercase letters are distinguished in the names of the files.

Two columns have a special meaning: ``%DESCRIPTION%`` contains the description of the file, and ``%SOUND%`` the full path of the sound that
is associated with an annotation.

File name patterns
~~~~~~~~~~~~~~~~~~

If the names of the files already contain the information, as in ``s01_reading.TextGrid`` and ``s02_interview.TextGrid``, a single line is
sufficient. Use a regular expression that starts with ``^`` and ends with ``$`` instead of the name of the file. In the other columns,
``$1``, ``$2``, etc. represent the parts of the name that match the expressions in parentheses, and ``$0`` the whole name:

.. list-table::
   :header-rows: 1

   * - File
     - Speaker
     - Task
   * - ``^(s\d+)_(\w+)\.TextGrid$``
     - ``$1``
     - ``$2``

With this table, the first file has the properties *Speaker* = *s01* and *Task* = *reading*.

Export of metadata
~~~~~~~~~~~~~~~~~~

Conversely, ``File > Export > Export project metadata to file...`` writes the properties of all the files to a table, as an Excel workbook or as a CSV
file. This table can be edited in a spreadsheet program, then imported again.

.. _missing-files:

Missing files
-------------

If you move the folder of a project along with its files, the project still works, because the files in this folder are located relative
to the project. By contrast, if you move or rename files outside Phonometrica, or if they are on a drive that is not
connected, they can no longer be found. They are then displayed in gray in the file manager, and Phonometrica offers to locate
them when you open the project. You can also do this later with ``File > Locate missing files...``:

.. screenshot:: missing-files
   :alt: The list of missing files, with buttons to locate a file, search a folder or remove files from the project

   The files of a project that were not found.

- **Locate file...** lets you select the new location of a file. The other files that were in the same folder are then found
  automatically, so that locating one file is usually enough.
- **Search a folder...** looks for all the missing files in a folder and in its subfolders, according to their names.
- **Remove from project** removes the files that you no longer need from the project.

Missing files keep their properties and their place in the project. Once they are found, save the project to keep their new
location.

.. _crash-recovery:

Recovery of unsaved changes
---------------------------

Phonometrica regularly keeps a copy of the unsaved changes to your annotations, concordances, analyses, scripts and notes. If the
program closes unexpectedly, for example because of a power cut, it offers to restore them the next time you open it:

- **Restore** opens the project and the files with their changes. The files on disk are not modified until you save them, so that you can
  review the changes first.
- **Discard** permanently deletes the copies.
- **Not now** keeps the copies and asks again the next time.

The copies are made every minute, so the last changes may be missing. Moreover, the copies do not include changes to datasets, analyses
of a dataset that was never saved, or the filters of concordances and datasets. Recovery is therefore not a substitute for saving your work regularly with ``Ctrl+S``.
