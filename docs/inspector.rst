.. _inspector:

Inspector
=========

The **inspector** is the panel on the right of the main window. It shows details about what you are working on, and
lets you edit them, in three tabs:

- **Selection**: the event or the portion of the signal selected in a sound or annotation view, with live
  measurements; in a concordance, the match of the current row; in a dataset or a concordance, a summary of the
  current column.
- **File**: the information and the properties (metadata) of a file.
- **Signal**: the settings of the spectrogram, pitch, formant and intensity analyses.

To show or hide the inspector, click the right panel button in the menu bar (on macOS, on the right of the document
tabs), or use ``Window > Inspector``. The panel can be resized, moved to the left side of the window, or detached like
the other panels.

.. screenshot:: inspector-selection
   :alt: The label, the times and the mean pitch, formants and intensity of an interval

   The Selection tab, with an interval of an annotation selected.


Which tab is shown
------------------

The inspector follows the current tab of the main window:

- In a **sound or annotation view**, it shows the **Selection** tab, and the **Signal** tab is available (except for an
  annotation that is not bound to a sound file: there is no signal to analyse, and no measurements either).
- In a **dataset or a concordance**, it shows the **Selection** tab, with a summary of the current column (see
  `Column summary`_). The Signal tab is unavailable, since it only concerns sound views.
- In any **other view** (a script, a note, an analysis...), it shows the **File** tab, with the information about
  that view's file.

You can switch tabs at any time with the buttons at the top of the panel. When you **click a file in the project
tree**, the inspector shows its information in the File tab; as soon as you work in the current sound, annotation,
dataset or concordance view again (by selecting something in it), it goes back to the Selection tab.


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



Match
-----

In a concordance view, when a row is selected, the Selection tab first shows its **match**:

- its number (*Match 12 of 1,047*), and in long layout which point of the match the row is (*point 3 of 5*);
- the active target (see *Active target* in the concordance view), large, with the file (the full path in its
  tooltip), the times of the target and its layer;
- the match in its context, with the target highlighted, when the concordance has context;
- the other targets of a query with several targets;
- the **measurements** of the row (for an acoustic query), with their units, and the durations;
- **Play** (if the annotation is bound to a sound), **Open** (open the match in its annotation) and the bookmark button,
  which act on this match.

The panel follows the current row and the active target. The column summary (below) comes after it.


Column summary
--------------

In a dataset or a concordance view, the Selection tab summarizes the column of the current cell: click a cell to see
its column. The summary follows the current cell, the edits and the filter, and is computed over the rows shown (when
a filter hides rows, they are left out).

- At the top: the column's type (**#** numeric, **Aa** text), its name and its :ref:`unit <units>`. For a column
  created with the Transform dialog, the formula it was computed with (e.g. ``= log(Duration)``).
- **Values** and **Missing**: the number of values, and of empty or missing cells (``NA``…).
- For a numeric column: the **mean**, the **standard deviation**, the **minimum**, the **median** and the
  **maximum**, and a histogram of the **distribution** with the smallest and largest values under it.
- For a text column: its number of **levels**, and the most frequent ones with a bar, their count and their share of
  the values. Up to eight levels are listed; the others are summed up below.

When **several rows are selected**, a card below the summary describes the selected rows: their mean, standard
deviation and sum for a numeric column, and their number of values and levels and the most frequent level for a text
column.


File
----

The File tab shows the information about a file, and lets you edit its metadata. It shows:

- the file's **name** and its kind (*Annotation · TEXTGRID*); hover over the name to see the full path;
- for a sound, its **duration**, **sample rate** and **channels**;
- for an annotation, the **sound file** it is bound to, with a **Bind...** button to bind it to another sound file;
- its **properties**: see :ref:`properties <properties>` for what properties are and how they are used;
- its **description**, a free text, which is saved as you type.

.. screenshot:: inspector-file
   :alt: The kind, bound sound, properties and description of an annotation

   The File tab.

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

Changes apply to all the open sound and annotation views, and to the measurements of the Selection tab. A choice
made in a list or a box applies right away. A value you type applies when you press ``Enter`` or click **Apply**:
while a typed value has not been applied, the section's **Apply** button is enabled, and it is greyed out again once
the value is applied. **Reset to defaults** applies the default values of the section at once. The settings are
shared by all views and kept from one session to the next.

In a sound or annotation view, **Display > Signal settings...** opens this tab. The command palette (see
:ref:`command-palette`) also has a command for each section, such as *Pitch settings*, which opens the tab at that
section.

.. screenshot:: inspector-signal
   :alt: The settings of the spectrogram, pitch, formants and intensity

   The Signal tab.

