.. _inspector:

Inspector
=========

The inspector is the panel on the right of the main window. It describes the object that you are working on, and most of the
information that it contains can be edited. To show or hide it, click the last button in the top right corner of the window, or choose
``Window > Inspector``.

Its content is divided into tabs, which depend on the type of the file that is displayed in the current view:

.. list-table::
   :header-rows: 1
   :widths: 18 52 30

   * - Tab
     - Content
     - Available for
   * - **Selection**
     - The selected event and its measurements, the current match of a concordance, or the current column of a data table
     - Sounds, annotations, concordances and datasets
   * - **Outline**
     - The functions, the classes and the main variables of a script, and the help of the function at the cursor (see
       :ref:`script-outline`)
     - Scripts
   * - **File**
     - The type, the properties and the description of a file
     - All files
   * - **Signal**
     - The settings of the spectrogram and of the pitch, formant and intensity analyses
     - Sounds, and annotations that have a sound

A script has the tabs **Outline** and **File** only. In the other views, a tab that is not available is grayed out: for example, only
**File** can be used in an analysis or a note.

The inspector displays the most relevant tab automatically: **File** when you click a file in the file manager, and **Selection** (or
**Outline**) when you return to an annotation, a sound, a data table or a script. You can also choose a tab yourself at any time.

Selection in a sound or an annotation
-------------------------------------

.. screenshot:: inspector-selection
   :alt: The label, the times and the mean pitch, formants and intensity of a vowel

   The Selection tab, with a vowel selected in an annotation.

If you click an event in an annotation, the tab displays its number, its layer and its **label**, which you can edit. Press ``Enter`` to apply
the change, ``Shift+Enter`` to start a new line, or ``Escape`` to cancel. The keyboard button opens the IPA keyboard.

Below the label, you can find the **start**, the **end** and the **duration** of the selection, followed by **measurements** of the
pitch, the first three formants and the intensity. These are the values at the position of the cursor or, if a portion of the signal
is selected, their means, which are only meaningful if the portion is homogeneous, such as a vowel. They are intended for a quick
inspection and have the following limitations:

- they are based on the settings of the **Signal** tab: make sure that these are appropriate for the speaker;
- a selection shorter than 30 ms is measured over 30 ms around its center;
- a selection longer than 5 seconds is not measured;
- a dash indicates that a value cannot be measured, such as the pitch of a voiceless consonant.

**Copy values** copies the times and the measurements, which can be pasted into a spreadsheet. To measure many events, use an
:ref:`acoustic query <acoustic-queries>` instead.

Selection in a data table
-------------------------

In a :ref:`concordance <concordance-view>`, the tab first displays the current **match** in its context, with its file, its position and
its measurements. Use the buttons to play it, to open it in its annotation or to add a bookmark.

In a concordance or a dataset, the tab also contains a **summary of the current column**. For a numeric column, it includes the mean, the
standard deviation, the minimum, the median, the maximum and a histogram. For a text column, it lists the most frequent values. Missing
values are counted in both cases. This summary is a convenient way to detect typing errors and implausible measurements.

The summary only takes into account the rows that are displayed: if you apply a filter, it is updated. If you select several rows, they
are also described separately.

File
----

.. screenshot:: inspector-file
   :alt: The kind, bound sound, properties and description of an annotation

   The File tab.

This tab displays the type of the file. For a sound, it also indicates the duration, the sample rate and the number of channels. For an
annotation, it indicates the associated sound, which you can change with **Bind...**.

The **properties** describe the file and are used in queries and analyses (see :ref:`properties`):

- to add a property, click **+**, then enter its type, its category (e.g. *Speaker*) and its value;
- to edit a property, double-click it;
- to remove a property, select it and click the trash button.

The **description** is a free text, which is saved as you type.

If you select several files in the file manager, the changes apply to all of them. The list then indicates how many of these files have each
property (e.g. *2/3*), and *mixed* means that its value is not the same in all the files. Since a new description replaces that
of every selected file, the field is left empty if the descriptions are different.

The buttons at the bottom import or export the properties of all the files of the project (see :ref:`import-metadata`).

Signal
------

.. screenshot:: inspector-signal
   :alt: The settings of the spectrogram, pitch, formants and intensity

   The Signal tab.

This tab contains the settings of the **spectrogram**, the **pitch**, the **formants** and the **intensity**, which are described in
:ref:`sound-view`. They apply to all the sounds and annotations, and are kept when you close Phonometrica.

Options that you choose in a list are applied immediately. If you type a value, press ``Enter`` or click **Apply** to apply it.
**Reset to defaults** restores the default values of a section.
