.. meta::
   :description: First steps with Phonometrica: the main window, then a complete analysis, from the creation of a project to the first statistical model.

Getting started
===============

This page presents the main window of Phonometrica, then the steps of a typical analysis, from the creation of a project to the first
statistical model.

Main window
-----------

.. screenshot:: main-window
   :alt: The main window with the file manager on the left, an annotation in the viewer, the inspector on the right and the utilities at the bottom

   The main window: the file manager, the viewer, the inspector and the utilities.

The main window is divided into four areas:

- The **file manager**, on the left, contains the files of the project: sounds and annotations, queries, data tables, analyses,
  scripts, notes and bookmarks. The properties of the current file are displayed below them.
- The **viewer**, in the center, displays the files that are open. Each file has its own tab, as in a web browser.
- The **inspector**, on the right, provides details about the current selection or file (see :ref:`inspector`).
- The **utilities**, at the bottom, contain tools for scripts, measurements and phonetic symbols.

The utilities are divided into six tabs:

- **Console** executes the commands that you type, one line at a time.
- **Output** displays the results of scripts and measurements.
- **Variables** lists the variables of the current script after a run, and those of the console, with their type and their value (see
  :ref:`script-variables`).
- **Problems** lists the errors found in the script that you are editing (see :ref:`script-errors`).
- **Script search** finds a text in several scripts at once (see :ref:`script-search`).
- **IPA** is a keyboard of phonetic symbols: click a symbol to insert it in the current text field.

You can show or hide the file manager, the utilities and the inspector with the buttons at the top right of the window, or from the
**Window** menu. To hide all of them at once, double-click a tab or press ``Ctrl+Up``; do it again to restore them. If the layout becomes confusing, choose
``Window > Restore default layout``.

Press ``Ctrl+K`` to search for any command or file by its name. This is usually the fastest way to find a command whose menu you do not
remember (see :ref:`command-palette`).

.. note::

   On macOS, use ``Cmd`` instead of ``Ctrl`` in all the shortcuts of this manual.

Start tab
~~~~~~~~~

When you open Phonometrica, the **Start** tab lists common operations and the projects that you opened recently. Click a project to
open it. To remove a project from this list, point to it and click the cross on its right: the project itself is not deleted.

.. screenshot:: start
   :alt: The common operations on the left and the recent projects on the right

   The Start tab.

First analysis
--------------

The following steps show how the different parts of Phonometrica fit together. You can follow them with your own files, for example a
few sounds and their Praat TextGrids.

1. **Create a project.** Choose ``File > Add content of directory to project...`` and select the folder that contains your files, or
   drag the files to the window. Each annotation is automatically associated with the sound that has the same name. Then choose
   ``File > Save project`` (see :ref:`projects`).

2. **Describe the files.** Select one or more files in the file manager, open the **File** tab of the inspector and click **+** to add a
   property, such as *Speaker* or *Gender*. Properties are used to select files in queries, and as variables in statistical analyses.

3. **Open an annotation.** Double-click an annotation in the file manager. Click an interval to select it: its label and its duration
   are displayed in the inspector, along with its pitch, formants and intensity. Press ``Space`` to play it. See
   :ref:`sound-view` and :ref:`sound_annot`.

4. **Search the corpus.** Choose ``Analysis > Find in annotations...``, type a label and click **Search**. The result is a *concordance*,
   in which each row is a match. To measure the matches as well, use one of the other commands of this menu, such as
   ``Analysis > Measure formants...`` (see :ref:`queries`).

5. **Check the data.** In the concordance, select a row and click **Play** in the inspector to listen to the match. You can filter the rows,
   recode the values and add columns (see :ref:`concordance-view`).

6. **Analyze the data.** Click **Analyze** in the toolbar of the concordance. Plot the variables in the **Explore** tab, then type a
   formula and click **Fit** to fit a model (see :ref:`analysis-view`).

7. **Save the results.** Plots can be saved as images, and tables as Excel, CSV or LaTeX files. Save the project again to find everything in
   the same place the next time.

.. seealso::

   If your recordings are not annotated yet, Phonometrica can help you transcribe them, convert the transcription to phonetic symbols and align it
   with the signal: see :doc:`../speech/index`.
