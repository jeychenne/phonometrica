.. title:: Annotation of speech recordings
.. meta::
   :description: Create and edit time-aligned annotations of speech recordings: layers, intervals, instants and labels for words, phones or prosodic events.

.. _sound_annot:

Annotation
==========

An annotation associates labels with portions of a recording, such as words, phones or prosodic events. This page explains how to create and
edit annotations. Annotation views offer the same commands as sound views for playback, navigation and measurement, which are described in
:ref:`sound-view`.

.. screenshot:: annotation
   :alt: The waveform, spectrogram, pitch and intensity of a sound above the layers of its annotation

   An annotation view, with a vowel selected.

.. _annotation-terms:

Structure of annotations
------------------------

An annotation consists of **layers**, each of which contains a sequence of **events**. There are two types of events: an **interval** has a start and an
end, for example a word or a phone, whereas an **instant** corresponds to a single time, for example a tone. All the events of a layer have the
same type. The text of an event is its **label**.

The times at which intervals start and end, and the times of instants, are called **anchors**. Adding an anchor to a layer of intervals splits an
interval in two, and adding one to a layer of instants creates an instant.

.. list-table:: Corresponding terms in Praat
   :header-rows: 1
   :widths: 50 50

   * - Phonometrica
     - Praat
   * - layer
     - tier
   * - interval
     - interval
   * - instant
     - point
   * - anchor
     - boundary
   * - label
     - text

Layers are independent from one another. Phonometrica determines the relations between them from their times, following the approach of annotation
graphs [BIR2001]_. As a result, you can search for the vowels of a given word, or for the syllables that contain a high tone, without having to
define a hierarchy (see :ref:`complex-queries`).

New annotation
--------------

1. Add the sound to the project, then right-click it in the file manager and choose **Create annotation**.
2. Click |layer| in the toolbar and choose **Add new layer...**. Enter its name and choose its type.
3. Add anchors and labels to the layer, as described below.
4. Press ``Ctrl+S`` to save the annotation, and choose its name. It is saved in the format of Phonometrica (``.phon-annot``). To obtain a TextGrid, choose
   **Save annotation as...** afterwards.

.. screenshot:: layer-dialog
   :alt: The name, the position and the type of the new layer

   The creation of a layer.

A new layer of intervals contains a single empty interval that covers the whole recording, and a new layer of instants is empty.

Instead of starting from scratch, you can also let Phonometrica detect the speech intervals or transcribe the recording, then correct the result (see
:doc:`speech/index`).

Anchors
-------

Adding anchors
~~~~~~~~~~~~~~

The most precise method is to start from the signal. Click the waveform or the spectrogram at the desired time: a dashed line appears in each
layer at this time. Click this line in the layer that you want to annotate, and the anchor is added. You can press ``Ctrl+0`` first to move the cursor to the
nearest zero crossing.

There are two faster methods:

- Hold ``Ctrl`` and click a plot to add an anchor to the current layer directly.
- Click |anchor| in the toolbar, then click in a layer as many times as necessary. Click **Select** when you have finished.

Moving and removing anchors
~~~~~~~~~~~~~~~~~~~~~~~~~~~

To move an anchor, drag it. A vertical line shows its position in the plots. An anchor cannot be moved beyond the next one.

To remove an anchor, click it and press ``Delete``. To remove several anchors, click |remove| in the toolbar, click the anchors, then
click **Select**. When you remove an anchor between two intervals, they are merged.

Shared anchors
~~~~~~~~~~~~~~

By default, each layer is edited separately. If the anchors of several layers must be at the same times, for instance those of an orthographic and of a
phonemic transcription, click |unshare|. The icon becomes |share|, and adding, moving or removing an anchor in a layer then has the same effect on all the
visible layers of the same type. Click the button again to return to separate layers.

Labels
------

Click an event to select it, and press ``Enter`` or double-click it to edit its label. You can also edit it in the **Selection** tab of the
:ref:`inspector <inspector>`.

.. list-table::
   :header-rows: 1
   :widths: 32 68

   * - Key
     - Effect
   * - ``Enter``
     - Confirm the label
   * - ``Tab``
     - Confirm the label and edit the next one
   * - ``Shift+Enter``
     - Start a new line in the label
   * - ``Escape``
     - Cancel the changes
   * - ``Left``, ``Right``
     - Select the previous or the next event
   * - ``Up``, ``Down``
     - Select the event at the same time in the layer above or below
   * - ``Space``
     - Play the selected event
   * - ``Delete``
     - Remove the label of the selected event

The **IPA** tab of the utilities, at the bottom of the window, inserts phonetic symbols in the label that you are editing.

All the changes can be undone with ``Ctrl+Z``.

Find and replace
~~~~~~~~~~~~~~~~

Press ``Ctrl+F`` to search for a label in the annotation, or ``Ctrl+H`` to replace it. You can limit the search to one layer, distinguish uppercase and
lowercase letters (**Case**) and use regular expressions (**Regex**). To search several files, use a :ref:`query <text-queries>`.

Layers
------

Each layer has its own menu, which you can open with the button next to its name. It contains the commands that **rename**, **duplicate**, **move**,
**hide** or **remove** the layer, and **Clear labels**, which removes the labels but keeps the events. |layer| in the toolbar contains similar commands, which
apply to the current layer.

Hidden layers remain in the annotation. If there are many layers, hide those that you do not need, or choose **Show only this layer**. To display them
again, choose **Show all layers**, or **Display > Select visible layers...** in the toolbar.

To fill a layer with the lines of a text file, for example a list of words, see :ref:`fill-intervals`.

.. _merge-layers:

Merging and extracting layers
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

**Merge layers...**, in the menu |layer|, creates a new layer from two layers of the same type, which are not modified. You can use it to gather two parts of
a recording that were annotated separately, or the turns of two speakers. If intervals with a label overlap, there are two possibilities:

- **Keep every boundary** divides the intervals wherever one of them starts or ends. Where they overlap, their labels are joined.
- **Fuse them into a single interval** creates one interval that contains both labels.

**Extract layers to a new annotation...** copies some of the layers to another file (see :ref:`extract-layers`).

.. _validate-labels:

Validation of labels
~~~~~~~~~~~~~~~~~~~~

If the labels of a layer follow a coding scheme, Phonometrica can find those that contain a typing error. The scheme must be described by a
:ref:`coding protocol <applying-coding-protocols>`, which lists the possible values of each field.

1. Choose **Validate labels...** in the menu of the layer.
2. Select the protocol, or click **Browse...** to open a file.
3. The labels that do not follow the protocol are listed with their times. Click **Build concordance** to display them in a
   :ref:`concordance <concordance-view>`, from which you can open and correct each one.

The whole label must follow the protocol. For example, if the protocol consists of a vowel followed by a digit from 0 to 2, *e1* is valid, but *e3*, *e* and
*e1?* are not. Empty labels are not checked.

.. _compare-layers:

Agreement between two layers
~~~~~~~~~~~~~~~~~~~~~~~~~~~~

When two people have coded the same recording, Phonometrica can measure their agreement and list the events on which they disagree. This
measure is known as inter-rater, inter-annotator or inter-coder agreement (or reliability). The same command measures the accuracy of an automatic :ref:`alignment <align-transcription>` or tagging, if you compare it with a corrected copy of the layer.

1. The two layers must be in the same annotation. If they are in two files, select both files in the file manager and choose **Merge annotations...**.
2. Choose **Compare with another layer...** in the menu of the first layer, and select the second layer. Both must contain intervals, or both must contain instants.
3. If the labels follow a :ref:`coding protocol <applying-coding-protocols>`, select it: the agreement is then also calculated for each field.
4. Click **Build concordance** to open the disagreements in a :ref:`concordance <concordance-view>`, where you can listen to each of them and correct it. **Copy results** copies the
   tables as text.

Pairing of events
^^^^^^^^^^^^^^^^^

The events of the two layers are first paired. Events without a label are ignored. There are two rules:

- **By overlap**: two intervals are paired if they overlap for more than half of the longer one. Instants are paired **by distance**: they must be at most 50 ms apart, a value that you can
  change.
- **By order**: the first event is paired with the first, the second with the second, and so on. Both layers must have the same number of labels.

The second rule is intended for an alignment whose boundaries were corrected: a short segment that was moved by 20 ms may no longer overlap enough with the original, and
leaving it out would hide the largest errors. **Automatic** chooses this rule if the labels of the two layers are identical and in the same order, and if it does not contradict the overlaps. The
rule that was applied is displayed with the results, and should be reported with them.

Results
^^^^^^^

**Events.** The agreement on the events is twice the number of pairs, divided by the total number of labels in both layers. It is 100% if each event has a partner. The other measures only take the pairs into account:
a high kappa therefore means little if many events were found by one person only.

**Labels.** Cohen's kappa corrects the percentage of agreement for the agreement expected by chance: it is 1 if all the labels are identical, and 0 if there is no more agreement than chance would produce. It is
displayed with a 95% confidence interval (:ref:`Fleiss, Cohen and Everitt 1969 <stat-references>`). The tab **Confusions** shows the labels that were confused with each other. A few precautions are necessary:

- The confidence interval assumes that the events are independent. If many of them come from the same speaker, it is too narrow.
- Kappa is low when one label is much more frequent than the others, even if the agreement is high. For example, if two people agree on 91 tokens out of 100, but almost all of them have the same label, kappa may be as low as 0.13. It is
  therefore preferable to report the percentage of agreement as well.
- Kappa is undefined if both layers contain a single label, the same one.
- Labels must be identical, including case, unless the protocol ignores it. An accented character can be encoded in two ways, as one character or as a letter followed by a diacritic; these count as different labels.

**Boundaries.** The differences are those of the second layer minus the first. The median difference indicates a systematic shift, whereas the median absolute difference indicates the size of a typical error. The
percentages are those of the boundaries that differ by at most 10, 20 and 50 ms.

To measure the agreement over several files, use the function :func:`compare_layers` in a script.

Bookmarks
---------

To find an event again later, for instance a token that you want to discuss with a colleague, select it and press ``Ctrl+B`` or click |bookmark| in the toolbar. Enter a
title and, if necessary, notes. Bookmarks are listed in the file manager: double-click a bookmark to open the annotation at this position.

Saving
------

Press ``Ctrl+S`` to save the annotation, or ``Ctrl+Shift+S`` to save all the modified files of the project. To save it under another name, click the arrow next to
|save| and choose **Save annotation as...**. The original file then remains as it was when you last saved it.

Annotations can be saved in two formats:

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Format
     - Characteristics
   * - Phonometrica (``.phon-annot``)
     - The file contains the layers, the properties, the description and the name of the sound. It is an XML file, which can be read by other programs.
   * - Praat (``.TextGrid``)
     - By default, the file only contains the layers, and the other information is stored in the project. It can also be stored in the file, in an additional tier (see :ref:`textgrid-metadata`).

To convert an annotation to another format, or to open it in Praat or ELAN, see :ref:`praat-integration`.

.. _annotation-without-sound:

Annotations without a sound
---------------------------

You can open and edit an annotation that is not associated with a sound, but only its layers are displayed, and the commands that need the signal are not
available. To associate it with a sound, click **Bind a sound file...** at the top of the view. Your unsaved changes are kept.

Several annotations can be associated with the same sound, but each annotation can only be associated with one sound.

References
----------

.. [BIR2001] Bird, Steven & Mark Liberman. 2001. A formal framework for linguistic annotation. *Speech Communication* 33(1–2). 23–60.

.. |layer| image:: ../icons/layers.svg
    :height: 16px
    :width: 16px

.. |anchor| image:: ../icons/anchor.svg
    :height: 16px
    :width: 16px

.. |remove| image:: ../icons/eraser.svg
    :height: 16px
    :width: 16px

.. |share| image:: ../icons/link.svg
    :height: 16px
    :width: 16px

.. |unshare| image:: ../icons/unlink.svg
    :height: 16px
    :width: 16px

.. |save| image:: ../icons/save.svg
    :height: 16px
    :width: 16px

.. |bookmark| image:: ../icons/book-marked.svg
    :height: 16px
    :width: 16px
