.. title:: Anonymization of speech recordings
.. meta::
   :description: Hide names, places and other personal information in recordings and in their annotations before you share a corpus.

.. _anonymize:

Anonymization
=============

Recordings often contain personal information, such as names, places or phone numbers, which must be hidden before they are shared. The command **Anonymize** creates a copy of a sound in which some parts are replaced, for
example with silence or a tone. It can also create a copy of the annotation, in which the corresponding labels are replaced. The original files are not modified.

.. screenshot:: anonymize
   :alt: The files, the parts to anonymize, their replacement, the labels and the output files

One or two names
----------------

1. In a sound or annotation view, select the part to hide. In an annotation, you can simply click its interval.
2. Choose **Anonymize...** in the menu **…** of the toolbar. The option **The selection** is already selected.
3. Choose the replacement and click **Anonymize**.

Many parts or files
-------------------

1. In each annotation, :ref:`create a layer <sound_annot>` of intervals called ``anon``, for example, and add an interval with a label over each part to hide. This layer also documents the parts that were anonymized.
2. Choose ``Speech > Anonymize...``. If a sound is open in the current tab, the command only applies to it. Otherwise, it displays all the annotations of the project that have a sound, and you can tick those to process. You can also select the annotations in the file manager and choose **Anonymize...** in their context menu.
3. Choose **Intervals of layer**, select the layer, then the labels that indicate the parts: all those that are not empty, or those that are equal to a text, contain it or match a regular expression.
4. Choose the replacement and click **Anonymize**.

You can also use an existing layer. If names are written between angle brackets in a layer of words, for example, the regular expression ``^<.*>$`` selects them.

.. warning::

   The labels of the layer that indicates the parts are never replaced in the copy of the annotation, since they document the parts that were anonymized. If they contain the names themselves, correct them by hand in the copy.

Replacement
-----------

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Method
     - Result
   * - **Silence**
     - The part is silent.
   * - **A tone (beep)**
     - A pure tone, whose frequency and level can be adjusted.
   * - **The low-pass filtered signal**
     - Muffled speech: the words are unintelligible, but the melody, the rhythm and the intensity are preserved. If a word can still be understood, decrease the cutoff frequency (400 Hz by default).
   * - **A formula**
     - A signal that you define (see below).

The duration of the sound does not change, so the anchors of the annotation remain correct. The **fade** (5 ms by default) avoids clicks at the beginning and at the end of each part.

In a formula, ``t`` is the time in seconds and ``x`` the original signal, from −1 to 1. The :ref:`functions <transform>` are the same as in the transformation of a column. For example, ``0.05 * sin(2*pi*500*t)`` is a soft tone
at 500 Hz.

Labels
------

The labels of an annotation often contain the same information as the sound. If you create a copy of the annotation, there are three possibilities:

- **Keep them**: the labels are not modified.
- **Replace those of the events inside the parts** (default): only the labels of the events that are entirely within an anonymized part are replaced, for example those of a word and its phonemes.
- **Replace those of the events that overlap the parts**: the label of a whole utterance is also replaced if it contains an anonymized name.

The replacement is ``xxx`` by default. If you choose the second option, remember to correct the layers with longer intervals by hand in the copy.

Output
------

The copies are in the same folder as the original files, and are added to the project just after them. If you process only one file, the copy is opened in a new view. The suffix ``_anon`` is added to their names, for example ``interview_anon.wav`` and ``interview_anon.TextGrid``. You can change it in the field **Add to the names**. The **sound format** is that of the source by default.

.. warning::

   Always listen to the new sound and check all the layers of the new annotation before you share them. The file name and the metadata may also contain personal information.
