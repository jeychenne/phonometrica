.. title:: Pause detection and word lists
.. meta::
   :description: Find the silences of a recording automatically, create an annotation of the speech intervals, and label them from a word list.

.. _pauses:

Pauses and word lists
=====================

Phonometrica can find the pauses in a recording and create an annotation in which each stretch of speech is an interval. If the text is known, as in a word list, it can also fill these intervals from a file.

.. _find-silences:

Find silences
-------------

1. Choose ``Speech > Find silences...`` and select the **sound file**. The command is also in the context menu of a sound in the file manager, and in the menu **…** of a sound view.
2. If you have a list of the words or sentences in the order in which they were read, select it under **Fill speech intervals**. It must be a text file with one item per line.
3. Click **OK**.

.. screenshot:: find-silences
   :alt: The sound, the name of the layer, the settings of the pause detection and the optional text file

The new annotation contains a single layer of intervals that covers the whole recording, in which speech and silences alternate. By default, the former are labeled ``speech`` and the latter are empty; you can change
these labels. The annotation is not saved yet: press ``Ctrl+S`` to save it and add it to the project.

If you selected a text file and the number of lines is equal to the number of intervals, they are filled immediately. If not, Phonometrica offers to compare them (see :ref:`fill-intervals`).

Corrections
~~~~~~~~~~~

Always check the result, even if the numbers are equal: a missed word and a noise that was taken for speech compensate each other, and the words between them are shifted.

.. list-table::
   :header-rows: 1
   :widths: 40 60

   * - Problem
     - Solution
   * - Words are divided in two
     - Increase **Minimum pause**.
   * - Successive words are in the same interval
     - Decrease **Minimum pause**.
   * - Words are missing
     - Decrease the **threshold**, or **Minimum speech** if the words are very short.
   * - Noises are identified as speech
     - Increase the **threshold**, or **Minimum speech** if the noises are very short.

If there are only a few errors, it is faster to correct the :ref:`anchors <sound_annot>` in the annotation.

.. _pause-detection:

Detection settings
------------------

The following settings are shared by **Find silences** and the :ref:`transcription <transcribe-pauses>`. There are two methods:

- **Speech detection (Silero)** is based on a small neural network that distinguishes speech from other sounds. It is suitable for most recordings with the default settings.
- **Intensity threshold** considers as speech all the sounds whose intensity is high enough, as Praat does. The threshold must often be adapted to the recording, and noises are not distinguished from speech. Use it if the
  first method misses some of the speech, which may happen after strong noise reduction. Phonometrica displays a warning when the first method finds speech in less
  than 20% of the recording.

.. list-table::
   :header-rows: 1
   :widths: 22 14 14 50

   * - Setting
     - Silero
     - Intensity
     - Description
   * - **Speech threshold**
     - 0.50
     -
     - The minimum probability of speech, from 0 to 1.
   * - **Silence threshold**
     -
     - −25 dB
     - The level below which a sound is considered as silence, relative to the maximum of the recording. If there is a lot of background noise, try −20 to −15 dB.
   * - **Minimum pause**
     - 100 ms
     - 0.20 s
     - Shorter pauses do not divide an interval. For inter-pausal units in a conversation, try 200 ms or more.
   * - **Minimum speech**
     - 250 ms
     - 0.10 s
     - Shorter stretches of speech are ignored. Decrease it to keep short words such as *mm* or *oui*.
   * - **Padding**
     - 30 ms
     - 0.10 s
     - The duration that is added before and after each stretch of speech, so that its beginning and its end are not cut.

.. _fill-intervals:

Fill intervals from text
------------------------

This command fills the intervals of an existing layer with the lines of a text file, in order.

1. Click a layer in the annotation, and choose ``Manage layers > Fill intervals from text...``.
2. Select the **text file**, with one item per line. Empty lines are ignored if **Skip empty lines** is ticked.
3. Choose the **intervals to fill**: those that have a given label (such as ``speech``), all except those that have a given label, or those that are empty.
4. Check the preview, which displays the line that each interval will receive. Double-click a row to display the interval in the annotation.
5. Click **Fill**.

If the number of lines and the number of intervals are different, look for the first interval that does not correspond to its line. An anchor is probably missing there, or a noise was taken for speech. Correct the anchors
in the annotation, then start again. If the layer was already filled, choose **All intervals except those labeled** with the label of the silences.

The operation can be undone with ``Ctrl+Z``.
