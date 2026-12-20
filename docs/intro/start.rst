Getting started
---------------


Main window
~~~~~~~~~~~

.. screenshot:: annotation
   :alt: The main window with the file manager on the left, an annotation in the viewer and the inspector on the right

   The main window: the file manager, the viewer and the inspector.

The main window is divided into several areas:

- The **file manager** (left panel) displays the hierarchical structure of the project. It contains
  folders for your corpus files, queries, data tables, analyses, scripts, research notes, and bookmarks.
- The **inspector** (right panel) shows details about what you are working on: the selected event and live
  measurements in sound and annotation views (**Selection** tab), the information and metadata of a file, including
  a batch editing view when several files are selected (**File** tab), and the settings of the acoustic analyses
  (**Signal** tab). See :ref:`inspector`.
- At the bottom of the file manager, a card shows the **properties** of the file you are working on.
- The **utilities panel** (bottom) contains three tabs:

  - **Console**: an interactive command line for Phonometrica's scripting engine.
  - **Output**: a read-only panel where results from acoustic measurements, script execution, and
    other operations are displayed.
  - **IPA**: a clickable IPA chart for inserting phonetic symbols into annotations, scripts, or any
    text field. Click on a symbol to insert it at the cursor in the currently focused text widget.

- The **viewer** (center) is the main working area. It displays views as tabs, similar to web pages in a
  modern browser. The **Start** tab, shown when Phonometrica opens, has two columns. **Start** lists common
  operations, each with a short description (and its keyboard shortcut, if it has one):

  - **Open project...**: open an existing project file.
  - **Add files...**: import sound files, annotations, or data files into the current project.
  - **New annotation...**: create a new annotation from a sound file already in the project.
  - **Analyze data...**: open a CSV file or concordance for statistical analysis.
  - **Documentation**: open the built-in help.

  **Recent projects** lists the projects you have opened recently (up to 8), with the folder each one is in. Click
  on a project to reopen it; the full path is shown as a tooltip. A project that can no longer be found is marked
  as such. To remove a project from the list (the project itself is not deleted), hover over it and click the cross
  on its right; ``File > Recent projects > Clear recent projects`` empties the list. When the window is narrow, the two columns are shown one below the other.

All panels can be shown or hidden with the buttons on the right of the menu bar (on macOS, on the right of the
document tabs) or via the **Window** menu. You can also resize and rearrange them by dragging their borders.

To give all the space to the viewer, choose ``Window > Maximize viewer`` (``Ctrl+Up``, ``Cmd+Up`` on macOS) or
double-click a document tab: every panel is hidden. Do it again to show the panels that were open. If you open a panel
while the viewer is maximized, the next ``Ctrl+Up`` hides all the panels again. ``Window > Restore default layout``
shows every panel at its original place and size.

The search field in the menu bar opens the **command palette** (``Ctrl+K``, ``Cmd+K`` on macOS), which finds any
command or file of the project from a few letters of its name. On macOS, there is no search field: use the shortcut or
``Window > Command palette...``. See :ref:`command-palette`.


Typical workflow
~~~~~~~~~~~~~~~~

A typical workflow in Phonometrica involves the following steps:

1. **Create a project** and import your sound files and annotations.
2. **Add metadata** to your files using properties (e.g. Speaker, Gender, Dialect).
3. **Annotate** your speech data, or import existing annotations (e.g. Praat TextGrids).
4. **Run queries** to search for patterns in your annotations and/or extract acoustic measurements (formants, pitch, intensity).
5. **Explore and filter** the results in concordance or dataset views: recode categories, transform values, exclude outliers.
6. **Fit statistical models** in the analysis view: linear regression, mixed-effects models, GAMs.
7. **Export** your results to CSV or LaTeX for inclusion in publications.

Each of these steps is described in detail in the following sections of the documentation.


.. _crash-recovery:

Recovering unsaved changes
~~~~~~~~~~~~~~~~~~~~~~~~~~

While you work, Phonometrica keeps a copy of the unsaved changes to your **annotations**, **scripts**, **notes**,
**concordances** and **analyses**, updated every minute and whenever you modify or save a file. A new concordance
(the result of a query, which may have taken long to compute) is copied as soon as it opens, without waiting for
the next update. Concordances and analyses are only copied again when they change, so large ones do not slow you
down. The copies are deleted when you quit Phonometrica
normally. They are only used if Phonometrica does not close properly: after a crash, a power cut, or if the program
is forced to quit.

The next time you start Phonometrica, it lists the files whose changes were kept, with the time of the copy, and
offers to:

- **Restore** them: Phonometrica opens the project you were working on and each file, with the recovered changes. The
  restored files are marked as modified (``*``) but nothing is written to disk until you save them, so you can review
  the changes first, then save them, or close the file without saving to go back to the version on disk. Files that
  were never saved (a new script, or the concordance produced by a query, for instance) are restored as new, unsaved
  files. An analysis is restored with its models; if its data were never saved (an analysis of the results of a
  query), they are restored with it.
- **Discard** them: the copies are deleted (this cannot be undone).
- **Not now**: the copies are kept, and Phonometrica asks again at the next start.

A copy is not offered if its file was saved after the copy was made, since the file on disk is then more recent.

Recovery copies do not replace saving your work: save regularly with ``Ctrl+S``. Changes made in the last minute
before a crash may not be in the copy. Changes to datasets are not kept, nor are analyses of a dataset that was never
saved. The filters of a concordance or a dataset are saved with the project, not with the file: they are not kept
either.


Corpus management
~~~~~~~~~~~~~~~~~

Several commands in the ``File`` menu let you import files into a project, either individually
(``File > Add files to project...``) or by importing a directory recursively
(``File > Add content of directory to project...``).

The logical structure of a project is independent from the
physical organization of the files on your computer: once files
have been added to a project, they can be moved around, merged into new
directories or removed without affecting the files on disk. Phonometrica supports
several annotation formats, including TextGrid (Praat) and its own native XML-based
format. It also supports a number of audio formats, including WAV,
AIFF and FLAC (the exact number of supported formats depends on the
platform). By default, Phonometrica will try to automatically bind an
annotation and a sound file if they have the same base name but a
different extension. If the names differ, it is possible to bind them
manually, by right-clicking on them and choosing the corresponding
option in the context menu, or semi-automatically using the
``Import metadata...`` feature from the file menu or using the scripting
engine.


.. _properties:

.. _missing-files:

Missing files
~~~~~~~~~~~~~

A project refers to its files where they are on your disk. The files inside the project's folder are stored relative to
it, so a project whose folder you move or copy elsewhere, with its files, keeps working. If a file is moved or renamed
outside the project (or is on a drive that is not connected, or the project is opened on another computer), Phonometrica
cannot find it when it opens the project.

Such files stay in the project: they are shown in grey in the project panel, with a broken link icon, in the folder
where they were, and their properties and description are kept (those of native annotations and notes are in the files
themselves, and come back when the files are found). When you open the project, Phonometrica says how many
files were not found and offers to locate them. You can also choose ``File > Locate missing files...``, or double-click a
missing file.

The **Locate missing files** dialog lists the files that were not found, with the folder where they were. To find them:

- **Locate file...**: show where one of the files is now. The other files that were in the same folder (or in its
  subfolders) are found at once: if your corpus folder was moved or renamed as a whole, locating one file is enough.
  This also works if the file was renamed.
- **Search a folder...**: choose a folder; Phonometrica looks for the missing files in it and in its subfolders, by
  name. If several files have the same name, it chooses the one whose folders match the old path best, and leaves the
  file missing if it cannot tell.
- **Remove from project**: remove files that you deleted on purpose. Only the project's entries for them are removed.

Files that are found again keep their place in the project, their properties and their description, and annotations are
bound again to their sound file. Concordances and analyses that refer to the old location of a file still find it.
Save the project to keep the new locations. Until you locate them, missing files are kept in the project when you save
it, so that you can find them later (for instance once the drive is connected again).


Properties
~~~~~~~~~~

The hierarchical organization of a project is a matter of pure
convenience to the user and is irrelevant for Phonometrica. Instead, the
program relies on metadata to keep files organized internally and to
perform queries. File names represent the most basic type of metadata
and for small projects (containing a dozen of files or so) this may be
all that is needed. When you need to sort and organize a larger
collection of files, Phonometrica offers a flexible mechanism called
**properties**. A property is a typed key/value pair. Each file can be
tagged with an arbitrary number of properties: the key represents a
**category**, which is always a text string, and the value may be either
Boolean, textual or numeric. Typical examples of properties would be
*Speaker* (where each unique speaker identifier represents a distinct
value, for example *11ajp1*) and *Gender* (with the values *Male* and
*Female*). Properties can be managed in the **File** tab of the :ref:`inspector <inspector>` when a
file is selected.

When multiple files are selected in the file manager, the File tab edits them all at once. It lists the properties
of all the selected files, and for each one how many of the files have it (e.g. *2/3*). If a property has different
values across the selected files, its value reads *mixed*. You can add, edit, or remove properties for all selected
files at once. If the selected files have different descriptions, the description field is empty, and typing in it
replaces all of them.

In addition to properties, each file can be annotated with a
**description**, a free-form string which can be used to store any kind of
information, and which is also exposed to the search engine to filter
files.

**Where metadata is stored.** Native annotations (``.phon-annot``) and research notes keep their properties and
description in the file itself, so that they travel with it: a file copied to another project, or shared with a
colleague, keeps its metadata. Notes store it as YAML front matter, which other Markdown editors understand too (see
:ref:`notes-markdown`). For the other files (sounds, TextGrids, scripts, datasets...), whose formats have no room for
it, the metadata is stored in the project file. 


.. _import-metadata:

Import metadata
~~~~~~~~~~~~~~~

Phonometrica lets you import metadata from a CSV file, which is a tabular format where each line 
represents a row and values in a row are separated by a **separator character**. When you click on 
``Import metadata...`` in the ``File > Import`` menu, a dialog opens and asks you to choose 
a file as well as the separator character. The semicolon is used by default, since this is the separator used by
Excel when it exports a spreadsheet to CSV. The file must have the following structure:

* the first line must be a header: the first field is ignored, and the following fields correspond to property categories.
* the first column must contain the name of the file to which you want to add metadata; the remaining columns contain values for the corresponding categories. Cells can be left empty for files that don't have a given property.

The cells in the first column represent file names as they are normally displayed by your operating system. For instance,
if you want to tag the file ``C:\Test\loc1f26.wav``, i.e. a file named ``loc1f26.wav`` located in a directory named 
``Test`` on the ``C:`` drive (on Windows), you should only provide ``loc1f26.wav`` as the file name. (Bear in mind that matching
is case sensitive, so ``LOC1F26.WAV`` would not work in this case.) In addition, Phonometrica allows you to use regular expressions
to define a *file name pattern* instead of an exact file name. To use a regular expression, the file name pattern must start with ``^`` 
(the metacharacter that indicates the beginning of a string) and end with ``$`` (the metacharacter that indicates the end of a string). You
can use any valid regular expression supported by Phonometrica, including capturing parentheses. You can refer to the whole matched pattern or to any subgroup in subsequent fields, using ``$0`` or the placeholders ``$1`` to ``$9`` (or ``${n}``), respectively; ``$$`` is a dollar sign. This is the same syntax as in search and replace and in scripts. 

By default, properties are assigned the type ``text``. If a column only contains numeric or Boolean values, Phonometrica will automatically set the property's type accordingly.
the header line to indicate that the property is a Boolean, a number or a text string, respectively. In addition, there are two special fields for columns: ``%SOUND%`` and ``%DESCRIPTION%``. ``%SOUND%`` allows you
to provide the full path of a sound file for an annotation. If the sound file exists and the file is indeed an 
annotation, Phonometrica will bind the annotation to the sound; otherwise, the value will be dismissed. ``%DESCRIPTION%`` 
allows you to set the description field of a file.
