.. _inspector:

Inspector
=========

The **inspector** is the panel on the right of the main window. It shows details about what you are working on, and
lets you edit them, in three tabs:

- **Selection**: the event or the portion of the signal selected in a sound or annotation view, with live
  measurements.
- **File**: the information and the properties (metadata) of a file.
- **Signal**: the settings of the spectrogram, pitch, formant and intensity analyses.

To show or hide the inspector, click the right panel button in the menu bar, or use ``Window > Inspector``. The panel
can be resized, moved to the left side of the window, or detached like the other panels.

.. figure:: img/inspector_selection.png
   :width: 320px

   The Selection tab, with an interval of an annotation selected.


Which tab is shown
------------------

The inspector follows the current tab of the main window:

- In a **sound or annotation view**, it shows the **Selection** tab, and the **Signal** tab is available.
- In any **other view** (a concordance, a dataset, a script...), it shows the **File** tab, with the information about
  that view's file. The Signal tab is then unavailable, since it only concerns sound views.

You can switch tabs at any time with the buttons at the top of the panel. When you **click a file in the project
tree**, the inspector shows its information in the File tab; as soon as you work in the current sound or annotation
view again (by selecting something in it), it goes back to the Selection tab.


Selection
---------

The Selection tab describes the current selection of a sound or annotation view.

**The selected event.** In an annotation view, click an event (an interval or a point) in a layer to select it. The
tab shows which event it is (e.g. *Interval 12 of 48*) and the name of its layer, and its **label** in an editable
field. Edit the label there and press:

- ``Enter`` to apply the change (it can be undone with ``Ctrl+Z``, like any edit of the annotation);
- ``Shift+Enter`` to start a new line;
- ``Escape`` to discard your changes.

Leaving the field also applies the change. The keyboard button next to the field opens the IPA keyboard in the Tools
panel, to type phonetic symbols.

**A portion of the signal.** If you select a stretch of the signal rather than an event, or click to place the cursor,
the tab shows the time selection or the cursor position instead.

**Times.** The start, the end and the duration of the selection (or the position of the cursor).

**Measurements.** The tab measures the selection as soon as you make it:

- **pitch** (F0), the first three **formants** (F1, F2, F3) and **intensity**;
- at the cursor, the values at that point; for a selection, their **means** over the selection (the title then reads
  *Measurements (mean)*). A selection shorter than 30 ms is measured over 30 ms around its centre, and the tab says
  so;
- the measurements use the analysis settings of the **Signal** tab, on the first visible channel of the sound (the
  channel is indicated when the sound has several);
- for performance, selections longer than 5 seconds are not measured.

A value that cannot be measured (for instance the pitch of a voiceless stretch) is shown as a dash. **Copy values**
copies the times and the measurements to the clipboard, as two tab-separated lines (a header and the values), ready to
be pasted into a spreadsheet.


File
----

The File tab shows the information about a file, and lets you edit its metadata. It shows:

- the file's **name** and its kind (*Annotation · TEXTGRID*); hover over the name to see the full path;
- for a sound, its **duration**, **sample rate** and **channels**;
- for an annotation, the **sound file** it is bound to, with a **Bind...** button to bind it to another sound file;
- its **properties**: see :ref:`properties <properties>` for what properties are and how they are used;
- its **description**, a free text, which is saved as you type.

To add a property, click the **+** button next to the *Properties* heading. A card opens below the list: the type
is set to *Text*, and the cursor is placed in the **Category** field. Type the category, press ``Enter`` to move to
the **Value** field, type the value, and press ``Enter`` again (or click **Add**). ``Escape`` or **Cancel** closes the
card without adding anything.

To change a property, double-click it (or select it and press ``Enter``): the card opens with its type, category and
value, ready to change the value; click **Save** to apply. To remove a property, select it and click the trash button
next to the heading (or press ``Delete``).

When several files are selected in the project tree, the tab edits them all at once. The heading says how many files
are selected and what they are (*2 annotations · 1 sound*), and the list shows the properties of all the selected
files, with how many of the files have each one (*2/3*). A property whose values differ between the files reads
*mixed*. Properties that you add, change or remove apply to all the selected files. If the files have different
descriptions, the description field is empty, and typing in it replaces all of them.

At the bottom of the tab, **Import...** and **Export...** (under *Project metadata*) read and write the properties of
all the files of the project from and to a CSV file (see :ref:`import-metadata`).

.. tip::

   The properties of the file you are working on are also shown at the bottom of the project panel, so that you can
   keep an eye on them while you annotate, even when the inspector shows another tab or is hidden. Clicking them opens
   the File tab.


Signal
------

The Signal tab holds the settings of the acoustic analyses shown in sound and annotation views, in four sections that
you can open and close: **Spectrogram**, **Pitch**, **Formants** and **Intensity**. The settings are described in
:ref:`sound-view`.

Changes apply right away to all the open sound and annotation views, and to the measurements of the Selection tab.
The settings are shared by all views and kept from one session to the next.

In a sound or annotation view, **Display > Signal settings...** opens this tab. The command palette (see
:ref:`command-palette`) also has a command for each section, such as *Pitch settings*, which opens the tab at that
section.

.. figure:: img/inspector_signal.png
   :width: 320px

   The Signal tab.
