.. title:: Praat TextGrid and ELAN files
.. meta::
   :description: Open and save Praat TextGrids directly in Phonometrica, convert them to annotations, and import or export the labels and times of ELAN files.

.. _praat-integration:

Praat and ELAN
==============

Phonometrica opens and saves the TextGrids of `Praat <https://www.praat.org>`_ directly. It can also import and export the labels of `ELAN
<https://archive.mpi.nl/tla/elan>`_ files, but not all the information that they contain (see :ref:`elan-files`).

Praat TextGrids
---------------

TextGrids are opened and saved directly, without any conversion. Tiers are displayed as layers (see :ref:`annotation-terms` for the corresponding terms).

A TextGrid only contains the labels and their times. Its properties, its description and its sound are stored in the project instead, unless you choose to
:ref:`store them in the TextGrid <textgrid-metadata>`.

To convert a TextGrid to a Phonometrica annotation, right-click it in the file manager and choose **Export to Phonometrica annotation...**. Conversely, **Export to
Praat TextGrid...** converts a Phonometrica annotation to a TextGrid. In both cases, the new file can be added to the project, with the same properties.

.. note::

   Phonometrica reads TextGrids in the long and short text formats, encoded in UTF-8, UTF-16 or ISO Latin-1. It does not read the binary format. TextGrids are
   always saved in the long text format, in UTF-8.

.. _textgrid-metadata:

Metadata in TextGrids
~~~~~~~~~~~~~~~~~~~~~

If you share your TextGrids, or use them in several projects, you can store their properties, their description and the location of their sound in the files
themselves:

- for all your projects, tick **Store metadata in TextGrids** on the General page of the :ref:`preferences <preferences>`. A TextGrid that has no metadata is not modified;
- for some files only, select them in the file manager, right-click one of them and tick **Store metadata in TextGrid**. This command is not available if the preference is active.

The files are modified when you save the project. To remove the metadata from TextGrids, make sure that the preference is not active, then select them and untick **Store metadata in
TextGrid**: the project keeps it. If you only change the preference, the TextGrids that already contain their metadata still do.

The metadata is stored in an additional tier named ``metadata``, whose only label has the same form as the properties of a :ref:`note <notes-metadata>`:

.. code-block:: yaml

   ---
   description: Reading of the word list
   Speaker: F03
   Age: 34
   sound_file: ../sounds/s01.wav
   ---

Phonometrica does not display this tier as a layer. In Praat, it is an ordinary tier: you can edit its label, but keep the lines of dashes. It is always the last one
when Phonometrica saves the file, so that the numbers of the other tiers do not change in your Praat scripts. The location of the sound starts from the folder of the TextGrid.

If the TextGrid and the project disagree, the TextGrid is right. The project keeps a copy of the metadata, which is used if the tier is lost, for example because another
program created the TextGrid again. If the metadata cannot be added to a TextGrid, for example because you are not allowed to modify the file, Phonometrica displays a warning and the
metadata remains in the project.

To create a TextGrid with metadata from a Phonometrica annotation, choose **Praat TextGrid with metadata** as the type of file in **Export to Praat TextGrid...**.

.. note::

   Versions of Phonometrica older than 1.0 display the tier as a layer named ``metadata``.

Opening files in Praat
----------------------

If Praat is installed, you can open sounds and TextGrids in it from Phonometrica:

- in the file manager, right-click a sound or a TextGrid and choose **Open in Praat**. The sound of the TextGrid is opened as well;
- in a concordance whose annotations are TextGrids, right-click a match and choose **Open in Praat** to display it in the editor of Praat.

Phonometrica finds Praat automatically if it is in its usual location. Otherwise, indicate its location in ``File > Preferences...`` (**Path to Praat**).

The command is not available for Phonometrica annotations, since Praat cannot read them: export them to TextGrids first.

.. _elan-files:

ELAN files
----------

The support for ELAN files is partial: Phonometrica imports and exports the labels and their times, but not the other information that an ELAN file contains. It
does not open ELAN files directly; they are converted to its own format.

.. list-table::
   :header-rows: 1
   :widths: 40 60

   * - Content of an ELAN file
     - Import to Phonometrica
   * - Tiers, annotations and their times
     - Kept. Tiers become layers of intervals, and the gaps between annotations become empty intervals.
   * - Annotations without a time of their own, which depend on another annotation
     - Placed where ELAN displays them, for example at equal distances within the annotation that contains them. Phonometrica indicates their number.
   * - Audio file
     - Added to the project if it is found. Only the first one is used.
   * - Synchronization offset of the audio file
     - Applied to the labels, so that they match the sound. Phonometrica indicates the offset, and the labels that precede the beginning of the sound are left out.
   * - Hierarchy of the tiers and linguistic types
     - Not kept: all the layers are independent.
   * - Participants, annotators and languages of the tiers
     - Not kept
   * - Controlled vocabularies, lexicons, comments and document properties
     - Not kept. The labels that were chosen from a vocabulary are kept as text.
   * - Video files
     - Not kept

.. warning::

   An ELAN file that is imported and then exported again loses all the information that is not kept. Keep the original file, and
   export to a file with another name.

Import
~~~~~~

Choose ``File > Import > Import ELAN files (.eaf)...``, or drag the files to the window. Each file is converted to a Phonometrica annotation with the same
name, in the same folder, and added to the project along with its sound. The original file is not modified.

ELAN files are also converted if you add them with ``File > Add files to project...``, or if they are in a folder that you add to the project. In a
folder, an ELAN file that already has an annotation with the same name next to it is not converted again, so that the changes made to this annotation
are kept. To convert it again, import the file itself.

Export
~~~~~~

Right-click an annotation in the file manager and choose **Export to ELAN...**. If the annotation is open, you can also choose ``File > Export > Export annotation to
ELAN...``.

Each layer becomes an independent tier, and the sound is indicated as the media file. Empty intervals, properties, the description and bookmarks are not exported. Times are rounded to
the millisecond, which is the precision of ELAN. Since ELAN has no points, instants are converted to very short annotations (40 ms at most). They become instants again if
you import the file into Phonometrica.

Plain text
----------

``File > Export > Export annotation(s) to plain text...`` exports the labels without their times, for example to process a transcription in another
program.
