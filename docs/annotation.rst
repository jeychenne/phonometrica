.. _sound_annot:

Annotation
==========

An annotation associates labels with portions of a recording, such as words, phones or prosodic events. This page explains how to create and
edit annotations. Annotation views offer the same commands as sound views for playback, navigation and measurement, which are described in
:ref:`sound-view`.

.. screenshot:: annotation
   :alt: The waveform, spectrogram, pitch and intensity of a sound above the layers of its annotation

   An annotation view, with a word selected.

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
4. Press ``Ctrl+S`` to save the annotation, and choose its name and its format.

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
- Click |anchor| in the toolbar, then click in a layer as many times as necessary. Click |anchor| again when you have finished.

Moving and removing anchors
~~~~~~~~~~~~~~~~~~~~~~~~~~~

To move an anchor, drag it. A vertical line shows its position in the plots. An anchor cannot be moved beyond the next one.

To remove an anchor, click it and press ``Delete``. To remove several anchors, click |remove| in the toolbar, click the anchors, then
click |remove| again. When you remove an anchor between two intervals, they are merged.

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
     - The file only contains the layers. The other information is stored in the project.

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
