.. _sound-file-operations:

Operations on files
===================

Phonometrica can extract, combine and transform sounds and annotations. These operations always create new files, which are added to the
project: the original files are not modified. They are available when you right-click one or more files in the file manager.

.. list-table::
   :header-rows: 1
   :widths: 34 18 48

   * - Command
     - Files
     - Result
   * - **Extract slice...**
     - 1 sound or annotation
     - A part of the file, between two times
   * - **Concatenate sounds...**, **Concatenate annotations...**
     - 2 or more
     - The files one after the other
   * - **Process sound**
     - 1 or more sounds
     - A sound that is resampled, converted to mono, filtered, without DC offset or hum, louder or softer, or in another format (see
       :ref:`process-sound`)
   * - **Duplicate**
     - 1 annotation
     - A copy, whose name ends in ``_copy``
   * - **Extract layers...**
     - 1 annotation
     - An annotation that only contains some of the layers
   * - **Merge annotations...**
     - 2 or more annotations
     - An annotation that contains the layers of all the files

To hide names and other personal information in a recording, see :ref:`anonymize`.

Extraction of a slice
---------------------

Enter the **start** and the **end** of the slice in seconds. If the file is an annotation that is associated with a sound, you can extract the
annotation, the sound, or both. In the latter case, the new annotation is associated with the new sound.

In the new annotation, times start at 0. By default, the intervals that cross the start or the end of the slice are shortened. If you
untick **Clip events that cross the start or end of the slice**, they are removed instead.

Concatenation
-------------

Select the files, right-click them and choose the command. Drag the files in the list to change their order.

**Sounds** must have the same sample rate and the same number of channels. If this is not the case, use **Process sound** first to
convert them (see :ref:`process-sound`).

**Annotations** must have the same number of layers, with the same types (intervals or instants) in the same order. The first one determines the names of the
layers. The times of each annotation are shifted by the duration of the previous ones; if an annotation is not associated with a sound, enter its
duration. The result is not associated with any sound: to do so, concatenate the sounds in the same order, then bind
the annotation to the new sound.

.. _annotation-file-operations:

Annotations
-----------

The new annotations keep the properties and the description of the original ones. If several files are combined and have different values for the same
property, the value of the first file (or of the base, for a merge) is kept. The format is that of the original file; you can choose between a
Phonometrica annotation and a Praat TextGrid.

.. _extract-layers:

Extraction of layers
~~~~~~~~~~~~~~~~~~~~

Tick the layers that you want to keep in the new annotation, which is associated with the same sound. The command is also available in the menu of the
layers when the annotation is open, in which case your unsaved changes are included (see :ref:`merge-layers`).

Merge
~~~~~

Use this command if several people annotated different aspects of the same recording, for example words and phones in one file and parts of speech in
another. Choose the **base**, which determines the sound and the description of the new file, and untick the layers that you do not need. The layers of the other
annotations are added after those of the base. If several layers have the same name, a number is added to it.

All the annotations must have the same duration, within 1 ms.
