.. _sound_annot:

Sound annotation
================

This page explains how to work with **annotation views**, which are used to create, display and edit sound annotations. Annotation views share most of their features with **sound views**, and 
we recommend that you first get familiar with how sound views work (see :ref:`sound-view`) before reading this page. 

.. screenshot:: annotation
   :alt: The waveform, spectrogram, pitch and intensity of a sound above the layers of its annotation

   An annotation view, with a word selected.


.. _annotation-terms:

Terminology
-----------

Phonometrica uses the following terms throughout its interface, this manual and its scripting functions:

* An annotation is made of **layers**. Each layer holds a sequence of **events**.
* An event is either an **interval**, which has a start time and an end time, or an **instant**, which marks a single
  time. A layer holds only one kind of event: it is an **interval layer** or an **instant layer**.
* An **anchor** is a time at which events are joined or placed: the start and end of intervals, and the time of
  instants. Adding an anchor to an interval layer splits an interval in two; adding one to an instant layer creates an
  instant.
* An event has a **label**, its text.

If you are used to Praat, these terms correspond to Praat's as follows:

======================  =================================
Phonometrica            Praat (TextGrid)
======================  =================================
layer                   tier
interval layer          interval tier
instant layer           point tier
interval                interval
instant                 point
anchor                  boundary (or the time of a point)
label                   text
======================  =================================

When Phonometrica reads a TextGrid, each tier becomes a layer, and when it writes one, each layer becomes a tier.


Opening annotation views
------------------------

Phonometrica currently supports two annotation formats: its own XML-based native format and Praat's TextGrid format. If you already have an annotation in
one of these formats in your current project, you can open it by double-clicking on it or right-clicking on it and choosing
``View file``. This will open a new annotation view in the viewer.

An annotation is usually bound to the sound file it annotates. To bind it, you can either select the annotation and the
sound you want to bind in the file manager, right-click on any of them, and choose ``Bind annotation to sound file``, or you can click on the annotation
in the file manager and click on the ``Bind...`` button in the **File** tab of the :ref:`inspector <inspector>`. Note that although you can have several annotations bound to the same
sound file, each annotation can be bound to one sound file at most.

.. _annotation-without-sound:

**Annotations without a sound file.** An annotation that is not bound to a sound file can still be opened, viewed and
edited: its view shows its layers only, over the time they span. A strip at the top of the view says so. What needs the
sound is unavailable and greyed out in the toolbar: playback and its speed, the **Display** and **Measure** menus,
moving to a zero crossing and exporting a figure; the :ref:`inspector <inspector>` does not measure the selection, and
its **Signal** tab is unavailable.
Everything else works as usual: selecting and editing events, adding and removing anchors, managing layers, bookmarks,
searching. Click **Bind a sound file...** in the strip (or use the **Bind...** button of the inspector) to bind a sound
file: the view is reopened with the sound, and your unsaved changes are kept.


Creating a new annotation
--------------------------

Phonometrica offers a complete environment for speech annotation, which allows you to create new annotations and edit existing ones.


Creating layers and events
~~~~~~~~~~~~~~~~~~~~~~~~~~

To create a new annotation, you must first import the sound you want to annotate into the current project, for example using the command ``File > Add file(s) to project...``.
Next, right-click on the sound file and choose ``Create annotation``: this will open a new annotation view in the viewer. Since your annotation is empty, the view will look similar to
a sound view, but it will contain a few additional buttons dedicated to sound annotation in its toolbar.

The first thing we need to do is to add one or more annotation **layers**. Each layer stores a specific type of speech **event**, and is relatively independent from the other layers
in the annotation. There are two types of events: **intervals** are used to identify a portion of the sound file, and have a start time and an end time (and hence a duration); **instants**
are used to stamp a specific point in the sound file. Intervals and instants cannot be mixed on a given layer: therefore, when you create a new layer, you need to decide whether it 
will store intervals or instants. You can create a new layer using the ``Add new layer...`` command from the layer menu |layer|. A new dialog will appear and will ask you the layer's
name (you can leave it empty), the layer's type (intervals vs instants) and the layer's index (by default, it will be added after all existing layers, if any).

.. screenshot:: layer-dialog
   :alt: The name, the position and the type of the new layer


Once the layer is created, it will appear below the sound plots. If it is an instant layer, it will be empty; otherwise, it will contain one interval spanning from the beginning to 
the end of the file. Whatever type of layer you created, you can create new events by adding **anchors**, which are time stamps in the sound file. Each layer is an independent sequence of events,
and each event stores its own start and end times: no link between layers is recorded in the annotation itself. Relations between layers are computed from those times whenever
they are needed, which is what lets a query express hierarchical structures (e.g. words that contain syllables that contain segments) and alignment (e.g. words that are aligned
with their part of speech) without the annotation having to declare them in advance. These are the relations of the annotation graph framework [BIR2001]_, computed on demand
rather than stored; see :ref:`complex-queries` for the ones you can use in a query.

To create one or more anchors, click on the ``Add anchors`` button |anchor|. You can then move your cursor anywhere in the layer you want to annotate and a moving anchor will follow
the mouse cursor: every time you click on the left button, a new anchor will be added where you click. Once you have added all the anchors you wanted, click again on the ``Add
anchor`` button. To remove one or more anchors, click on the ``Remove anchors`` button |remove|, click on the anchors you want to delete, and click again on the ``Remove
anchor`` button to let Phonometrica know that you have finished editing anchors.

By default, each layer is edited on its own: adding or removing an anchor affects only the layer you clicked on, and the ``Share/unshare anchors`` button |unshare| in the
toolbar shows a broken link. If you have more than one layer of the same type (i.e. two or more instant layers or two or more interval layers) and they have their anchors at the same
times, you can edit them together: click on that button to turn anchor sharing on, and the icon will become an unbroken link |share|. While sharing is on, adding, removing
or moving an anchor on one layer performs the same operation on all the visible layers of the same type. You can switch back and forth between the two modes at will, according
to your needs. Note that even when anchors are not shared, you can still place an anchor at the same time on several layers: whenever you add an anchor on a layer, a dotted gray
line will be projected on the other layers. If you click on any of these temporary anchors, it will be changed to a permanent anchor. This allows you to have more control over
which layers get an anchor at a given time.

Finally, you can move any anchor by clicking on it and dragging it with the mouse to the desired position. If anchor sharing is on, the anchor will be moved on all the visible
layers of the same type that have an anchor at that time. If it is off, the anchor will be moved on a single layer at a time.

To place an anchor exactly at a zero crossing, click in the waveform to set the cursor, then click on the ``Move cursor to nearest zero crossing`` button
|zerocross| in the toolbar (or press ``Ctrl+0``, ``Cmd+0`` on macOS). A dashed line shows the cursor's position on each layer: click on it in the layer you
want to annotate to add an anchor there.


Labelling events
~~~~~~~~~~~~~~~~

Once you have created events on one or more layers, you will most likely want to label them. To do this, you can simply double-click on the event you want to edit: this will open 
a small dialog where you can input the event's label. Once you are done editing the label, press the ``Enter`` key to validate the label. You can cancel the editing by pressing
``Esc``.

Instead of using the mouse, you can edit events using the keyboard. First click on any event to give it focus. Once an event is focused, you can use the arrow keys to navigate 
in the annotation. The Up and Down arrows allow you to move to the previous and next layer, respectively, whereas the Left and Right arrows allow you to move to the previous and next 
event within a single layer. Once you have focused the event you want to edit, simply press ``Enter`` to open the event editor and press ``Enter`` again to validate or ``Esc`` to 
cancel the editing. 

If you are repeatedly editing events on a given layer and you are not satisfied with the event editor's position, you can move it up or down. Phonometrica will remember its vertical
position for each layer and will place it at the same vertical position the next time you edit an event on this layer. This allows you, for example, to make sure that the pitch track
is always visible while annotating prosody. 


Managing layers
~~~~~~~~~~~~~~~

The layer menu |layer| offers a number of options to manage layers. You can click on any layer and choose the appropriate command to rename, remove, duplicate or clear the content 
of a layer. In addition, the ``Select visible layers`` command allows you to selectively show and hide layers. This is particularly useful when you have many layers and you would 
like to focus on a specific subset.

Each layer also has its own menu, which you can open with the button on the right of the layer's name (or with a right click on the name). It lets you rename, duplicate,
clear, move, hide or remove that layer directly, whether or not it is the layer you are working on. Clearing a layer empties its labels but keeps its events. ``Move up`` and
``Move down`` change the order of the layers, which is saved with the annotation; ``Move to position`` asks for the new position of the layer, which is convenient
when there are many layers. ``Show only this layer`` hides all the other layers. Hidden layers remain in the annotation: use
``Show all layers`` in the same menu, or ``Select visible layers``, to show them again. Renaming, duplicating, clearing, moving and removing a layer can be undone.

.. _merge-layers:

Merging and extracting layers
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

``Merge layers...`` in the layer menu |layer| (or ``Merge with another layer...`` in a layer's own menu) combines two layers into a new layer,
added after the last one; the two layers are left as they are, and the merge can be undone. This is useful, for instance, to gather the turns of
two speakers transcribed on separate layers, or two parts of a recording annotated on different layers. Both layers must have intervals, or
both instants.

For interval layers, only labelled intervals count: where only one of the layers has a labelled interval, the new layer has that interval. When
labelled intervals of the two layers overlap, you can either **keep every boundary**, in which case the overlapping intervals are cut where either
of them starts or ends and each piece gets the labels of the intervals that cover it, or **fuse** them into a single interval that spans them all.
The labels of overlapping intervals are joined with the **separator** (a space by default); two identical labels on the same stretch are kept
once. The rest of the time is filled with empty intervals, so that two layers covering the whole recording give a layer covering the whole
recording. For instant layers, the new layer has the instants of both layers, and instants at the same time are fused into one.

``Extract layers to a new annotation...`` in the layer menu (or ``Extract to a new annotation...`` in a layer's own menu) writes some of the
layers, including your unsaved changes, to a new annotation file which is added to the project; see :ref:`extract-layers`. The same
operations are available in scripts, with ``merge_layers()`` and ``extract_layers()``.


.. _validate-labels:

Validating labels with a coding protocol
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

When the labels of a layer follow a coding scheme, a :ref:`coding protocol <applying-coding-protocols>` can be used as a controlled vocabulary,
to find the labels that were mistyped. Choose ``Validate labels...`` in the menu of the layer, or ``Validate labels with a coding protocol...``
in the layer menu |layer| of the toolbar. In the dialog, choose the layer to check and the protocol: the list offers the protocols of the
installed plugins, and ``Browse...`` lets you use any protocol file (see :ref:`page-plugins` for the format, and
:ref:`applying-coding-protocols` to build one without writing it by hand). The protocol you used last is selected the next time.

Every label that is not empty must follow the protocol **as a whole**: the label must be made of one value for each field of the protocol,
in order, with the protocol's separator between them and nothing else before or after. The values of a field are those it lists; a field
that lists no value accepts whatever its ``match_all`` pattern matches. For instance, with a protocol made of a letter, a digit from 0 to 2
and a digit from 1 to 3, ``e12`` follows the protocol, but ``e15``, ``e1`` and ``e12?`` do not; and a field whose values are ``T``, ``V``
and ``D`` rejects ``X``, even if its ``match_all`` is as loose as ``.``. Letter case is ignored unless the protocol is case-sensitive. Empty events, and labels that only contain spaces, are not
checked. The layer that the protocol names for its queries is not used: the layer you choose is the one that is checked.

The dialog says how many labels were checked and lists those that do not follow the protocol, with their times (the first 1000 if there are
more). ``Build concordance`` opens them all in a :ref:`concordance <concordance-view>`, where ``Open in annotation`` takes you to each event
to fix its label. The concordance is the result of an ordinary text query on that layer, so you can run it again with
``Analysis > Edit last query...`` to see what is left to fix.


Saving annotations
~~~~~~~~~~~~~~~~~~

To save an annotation, simply click on the ``Save annotation`` button |save| in the toolbar, or press ``Ctrl+S``. The annotation will be saved to Phonometrica's own native format (with a ``.phon-annot`` extension).
This format is based on the XML standard and uses the UTF-8 encoding: as a result, it can be opened in any text editor and can be easily processed by any XML-compliant piece of software.

In addition to the layers and their events, a native annotation file contains all the metadata associated with the file (properties, description, sound file). Therefore, you can easily share or move these files without
losing any information.

If you have modified several annotations, you can save them all at once using ``File > Save project`` (``Ctrl+Shift+S``), which will save
all unsaved changes in the project.

To save an annotation under another name, click on the arrow next to the ``Save annotation`` button and choose ``Save annotation as...``.
The annotation, with its unsaved changes, is written to the new file, as a native annotation or as a Praat TextGrid depending on the
extension you choose, and keeps its sound file, properties and description. The original file is left as it was last saved: its unsaved
changes now belong to the new file, which replaces it in the view. Phonometrica asks whether to add the new file to the project. This is
handy to keep the result of an operation, such as :ref:`forced alignment <align-transcription>`, next to the original annotation.


Importing and exporting annotations
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

In addition to its own native annotation format (``.phon-annot`` extension), Phonometrica allows you to seamlessly work with annotations in the widely used TextGrid format (``.TextGrid`` extension),
which is produced by the `Praat <http://www.praat.org>`_ program. Phonometrica reads TextGrids saved in Praat's long ("text file") and short
("short text file") formats, encoded in UTF-8, UTF-16 or ISO Latin-1, and writes them in the long format, in UTF-8, with times written
with enough digits to be read back exactly. Praat's binary format is not supported. A TextGrid that cannot be read (for instance a
truncated file) causes an error that names the file and the line where the problem was found.

To convert a native Phonometrica annotation to a TextGrid, right-click on it in the file manager and choose ``Export to Praat TextGrid...``. Likewise,
to convert a TextGrid to a Phonometrica annotation, right-click on it and choose ``Export to Phonometrica annotation...``. Both commands will give you
the opportunity to import the converted file into the current project. When converting, Phonometrica
copies the file's properties, description, and sound file binding to the new file, so you do not lose
any metadata in the process.

TextGrid files can be visualized and edited like native annotations, but please note that due to the limitations of the TextGrid format, metadata will
*not* be stored in the TextGrid file itself. Instead, they will be stored inside the project file alongside the annotation.

You can also export annotations to plain text using ``File > Export > Export annotation(s) to plain text...``.


.. _elan-files:

ELAN files
~~~~~~~~~~

Phonometrica can import and export annotations in the format of `ELAN <https://archive.mpi.nl/tla/elan>`__
(``.eaf`` files, EAF version 2.x and 3.0).

**Importing.** Choose ``File > Import > Import ELAN files (.eaf)...`` and select one or more files. You can also drop
``.eaf`` files on the main window, or choose them in ``Add files...`` in the corpus. Each ELAN file is converted to a
Phonometrica annotation, saved next to it with the same name (``interview.eaf`` gives ``interview.phon-annot``), and added
to the project. The ELAN file itself is not modified. If an annotation with that name already exists, Phonometrica
asks whether to replace it, keep both (the new one gets a numbered name) or skip the file. When you import a single file,
it is opened.

The conversion works as follows:

- Each ELAN tier becomes an interval layer with the same name. Each annotation becomes an interval, and the gaps
  between annotations become empty intervals, so that the layer covers the whole recording.
- Annotations that have no time of their own in ELAN are given the times ELAN shows for them: the annotations of a
  *time subdivision* whose boundaries are not aligned are spread evenly over their parent annotation, a *symbolic
  association* takes the times of its parent, and the annotations of a *symbolic subdivision* share their parent's time
  equally, in order. Phonometrica tells you how many annotations were placed in this way.
- The sound is found from the file's media descriptor: its relative path, its absolute path, or a file with the same name
  next to the ``.eaf`` file (if you moved the media with the annotation). It is added to the project if needed, and the
  annotation is bound to it. Video files are ignored.
- What has no equivalent in Phonometrica is not kept: the hierarchy of the tiers (each layer is independent, but the
  times are preserved, so queries can still use the relations between layers), linguistic types, participants and
  annotators, controlled vocabularies, comments.

**Exporting.** Right-click an annotation in the project and choose ``Export to ELAN...``, or open it and choose ``File >
Export > Export annotation to ELAN...``. Each layer becomes an independent tier, and the sound the annotation is bound to
becomes the file's media. Empty intervals are left out, since ELAN tiers do not need to cover the whole recording. ELAN
has no point tiers: each instant becomes a short annotation (40 ms, or less if the next instant is closer) of a dedicated
type, ``phonometrica-instants``, which Phonometrica reads back as instants. Times are rounded to the millisecond, the
precision of ELAN files.


Bookmarking events
~~~~~~~~~~~~~~~~~~

While working on an annotation, you can bookmark any event so that you (or a collaborator) can
return to it later. To create a bookmark, click on an event to focus its layer, then click on
the |bookmark| **Bookmark** button in the toolbar or press ``Ctrl+B``. A dialog opens where you
can set the bookmark's title (pre-filled with the selected event's text) and add free-form notes
— for example, a reminder about why the token deserves a second look, or a reference to a
coding decision.

Bookmarks appear under the **Bookmarks** folder in the project tree. Their title is used as the
label in the tree, and hovering over an entry displays a tooltip showing the file name, the
layer and time span, and the notes you entered. Double-clicking a bookmark reopens the
annotation at the bookmarked location.

Bookmarks created from an annotation view are analogous to those created from a concordance
(see :ref:`concordance-view`): both are stored in the same folder and serialized to the project
file. The only difference is that annotation-view bookmarks have no surrounding "keyword in
context" window — there is no query — so the tooltip shows the layer and time span instead.


Opening annotations in Praat
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

If you have Praat installed and configured (see :ref:`praat-integration`), you can open the current
annotation and its bound sound file directly in Praat. Right-click anywhere in the annotation view
and choose **Open in Praat**, or use the corresponding command in the toolbar. This sends both files
to Praat so that you can view the annotation overlaid on the sound in Praat's editor.


Figures
-------

``Export figure...`` in the ``⋯`` menu (``Ctrl+Shift+E``) makes a figure of the sound and its annotation for a
publication or a presentation, with the anchors of the layers you choose drawn across the waveform and the
spectrogram. See :ref:`figure-export`.


.. _annotation-file-operations:

Annotation file operations
--------------------------

Phonometrica lets you transform annotations as files: making copies, pulling layers out, slicing
to a sub-interval, merging compatible annotations, and concatenating them end-to-end. All these
operations produce a **new** file on disk and add it to the current project. They are accessible
from the context menu in the file manager when one or more annotations are selected. Each operation
inherits the source's properties, description, and (where it still applies) sound binding; for
multi-source operations, the result has the properties of all the inputs, and when two inputs give a different value
to the same category, the value of the first one (the base, for a merge) is kept.
By default, the result keeps the source's format (native ``.phon-annot`` or Praat TextGrid); when the
sources disagree, a format selector appears in the dialog. The format always matches the extension of the file name: choosing a
format changes the extension, and typing a name ending in ``.phon-annot`` or ``.TextGrid`` selects that format. To hide parts of a recording and of its annotation, such as
names, see :ref:`anonymize`.

Duplicate
~~~~~~~~~

Right-click an annotation and choose **Duplicate**. A copy is created next to the source with the
suffix ``_copy``, in the same format, with the same properties, description, and sound binding.
This is the fastest way to fork an annotation before destructive edits.

.. _extract-layers:

Extract layers
~~~~~~~~~~~~~~

When you want only a subset of an annotation's layers (for example, the phone and word layers
from a richer annotation), right-click and choose **Extract layers...**. The dialog lists every
layer with its label and kind (intervals vs. instants); check the ones you want. The selected
layers are copied into a new annotation in display order. The sound binding is inherited because
the duration is unchanged. The same command is in the layer menu of an open annotation, where it
includes your unsaved changes (see :ref:`merge-layers`).

Extract slice
~~~~~~~~~~~~~

To cut out a time region, right-click and choose **Extract slice...**. The dialog has plain text
fields for the start and end times in seconds (so you can paste exact values from Praat or elsewhere)
and a checkbox for the events that are only partly inside the slice:

- **Clip events that cross the start or end of the slice** (default): events partially inside the slice are
  kept but clipped to the slice.
- **Off**: such events are dropped entirely.

Instants are never partial: an instant at time *t* is kept iff *t* lies in [start, end] inclusive.
Times in the resulting annotation are shifted so the slice starts at zero.

When the source annotation is bound to a sound, the dialog also lets you choose what to extract:
**Annotation only**, **Sound only**, or **Both**. In the **Both** mode, the matching portion of the
bound sound is extracted to a new audio file and the new annotation is automatically bound to it.
You can right-click a sound directly to extract a sound slice without involving an annotation.

Merge annotations
~~~~~~~~~~~~~~~~~

When two or more annotations cover the same time range with different layers (for example, one
annotation has phones and words, another adds POS tags), you can combine them into a single
annotation. Multi-select the annotations in the file manager (``Ctrl``-click, or ``Cmd``-click on macOS),
right-click, and choose **Merge annotations...**. The dialog lets you pick one as the **base** (its sound binding and
description are inherited); the layers of the others are appended after the base's. Under **Layers**, each annotation
is listed with its layers, all ticked: untick the layers you don't want in the new annotation, for example to take the
corrected layers from the annotation of each person who worked on the file. All sources
must have the same effective duration within 1 ms — the bound sound's duration if available,
otherwise the maximum event end time. Any annotation that doesn't match the base is listed in
red and the operation is blocked until you cancel and resolve the mismatch.

If two layers happen to have the same label, the duplicates are renamed ``label (2)``, ``label (3)``,
and so on.

Concatenate annotations
~~~~~~~~~~~~~~~~~~~~~~~

To glue annotations end-to-end (typically when you've split a long recording into chunks for
annotation and now want a single file), multi-select them, right-click, and choose
**Concatenate annotations...**. The dialog shows the sources in a list you can reorder by drag
and drop; the first source provides the layer labels, format, properties, and description for the
result. All sources must share the same number of layers and matching layer kinds (interval vs.
instant) at each index; layer-count mismatches are reported at OK time by the underlying operation.

For annotations bound to a sound, the source's duration is taken from the sound. For unbound
sources, the dialog shows one duration spinner per unbound annotation under "Durations for unbound
annotations" so you can give each one an explicit duration in seconds — inferring from the maximum
event end is unreliable when an annotation has meaningful trailing silence. Events from source *i*
are shifted by the cumulative duration offset; adjacent intervals where two sources meet are kept distinct
rather than merged, since their labels may differ.

The result is not automatically bound to any sound. If you want a concatenated annotation that is
bound, concatenate the matching sound files separately (see :ref:`sound-file-operations`) and bind
the result manually.


References
----------

.. [BIR2001] Bird, Steven & Mark Liberman. 2001. A Formal Framework for Linguistic Annotation. *Speech Communication* 33(1–2). 23–60.


.. |layer| image:: ../icons/layers.svg
    :height: 16px
    :width: 16px

.. |anchor| image:: ../icons/anchor.svg
    :height: 16px
    :width: 16px

.. |zerocross| image:: ../icons/zero-crossing.svg
    :height: 16px
    :width: 16px

.. |remove| image:: ../icons/trash-2.svg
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
