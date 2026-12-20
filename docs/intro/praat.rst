.. _praat-integration:

Praat and ELAN
==============

Phonometrica can read and write the annotations of `Praat <https://www.praat.org>`_ and `ELAN <https://archive.mpi.nl/tla/elan>`_. You can therefore use it
along with these programs, or continue in Phonometrica the work that you started in another one.

Praat TextGrids
---------------

TextGrids are opened and saved directly, without any conversion. Tiers are displayed as layers (see :ref:`annotation-terms` for the corresponding terms).

A TextGrid only contains the labels and their times. Its properties, its description and its sound are stored in the project instead. If you want
to keep this information in the file itself, for example to share it, right-click the TextGrid in the file manager and choose **Export to
Phonometrica annotation...**. Conversely, **Export to Praat TextGrid...** converts a Phonometrica annotation to a TextGrid. In both cases, the new file can be added to
the project, with the same properties.

.. note::

   Phonometrica reads TextGrids in the long and short text formats, encoded in UTF-8, UTF-16 or ISO Latin-1. It does not read the binary format. TextGrids are
   always saved in the long text format, in UTF-8.

Opening files in Praat
----------------------

If Praat is installed, you can open sounds and TextGrids in it from Phonometrica:

- in the file manager, right-click a sound or a TextGrid and choose **Open in Praat**. The sound of the TextGrid is opened as well;
- in a concordance whose annotations are TextGrids, right-click a match and choose **Open in Praat** to display it in the editor of Praat.

Phonometrica finds Praat automatically if it is in its usual location. Otherwise, indicate its location in ``Edit > Preferences...`` (**Path to Praat**).

The command is not available for Phonometrica annotations, since Praat cannot read them: export them to TextGrids first.

.. _elan-files:

ELAN files
----------

Import
~~~~~~

Choose ``File > Import > Import ELAN files (.eaf)...``, or drag the files to the window. Each file is converted to a Phonometrica annotation with the same
name, in the same folder, and added to the project along with its sound. The original file is not modified.

ELAN tiers become layers of intervals, and the gaps between annotations become empty intervals. Some information has no equivalent and is not kept: the
hierarchy of the tiers, linguistic types, participants, controlled vocabularies, comments and video files.

.. note::

   Some ELAN annotations have no time of their own, because they depend on another annotation. They are placed where ELAN displays them, for example at equal
   distances within the annotation that contains them. Phonometrica indicates the number of these annotations.

Export
~~~~~~

Right-click an annotation in the file manager and choose **Export to ELAN...**. If the annotation is open, you can also choose ``File > Export > Export annotation to
ELAN...``.

Each layer becomes an independent tier. Empty intervals are omitted, and times are rounded to the millisecond, which is the precision of ELAN. Since ELAN has
no points, instants are converted to very short annotations (40 ms at most). They become instants again if you import the file into
Phonometrica.

Plain text
----------

``File > Export > Export annotation(s) to plain text...`` exports the labels without their times, for example to process a transcription in another
program.
