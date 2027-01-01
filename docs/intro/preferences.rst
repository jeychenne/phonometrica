.. _preferences:

Preferences
===========

The **Preferences** dialog lets you customize Phonometrica's behavior. To open it, go to
``File > Preferences...`` (on Windows and Linux) or ``Phonometrica > Preferences...`` (on macOS).

The options are grouped in five pages, listed on the left of the dialog: General, Measurement, Statistics,
Appearance and Shortcuts. Within a page, related options are grouped in sections. The dialog reopens on the page you last used.
Changes are applied when you click **OK**. **Reset to defaults**, at the bottom, sets every option, on all the pages,
back to its default value (you can still click **Cancel** to keep your settings). For the file in which they are
stored, see :ref:`settings-folder`.

.. screenshot:: preferences
   :alt: The General page of the Preferences dialog


General
-------

**Startup**

- **Load most recent project on startup**: when checked, Phonometrica automatically opens the last
  project you were working on when it starts. This is convenient if you work on the same project
  across multiple sessions. Disabled by default.
- **Restore open views on startup**: when checked (and when the option above is also checked), Phonometrica
  reopens the tabs (annotations, concordances, analyses, etc.) that were open when you last closed
  the application. Disabled by default.
- **Check for updates automatically on startup**: when checked, Phonometrica checks whether a newer version is
  available when it starts. Enabled by default.
- **Check for plugin updates automatically on startup**: when checked, Phonometrica looks for new versions of the installed
  :ref:`plugins <page-plugins>` when it starts, at most once a day. Enabled by default.

**Project**

- **Automatically save project on exit**: when checked, Phonometrica saves the project and all
  modified files automatically when you quit, without asking for confirmation. Disabled by default.
  Independently of this option, unsaved changes are kept in case Phonometrica does not close properly (see
  :ref:`crash-recovery`).

.. _preferences-table-format:

**Data tables**

- **Default format**: the format that is proposed first for new :ref:`datasets <dataset-view>` and for exports (datasets,
  concordances, summaries of plots and metadata): **Excel workbook (XLSX)**, the default, or **CSV**. You can still choose the
  other format in the dialog, or with the arrow next to the export button of datasets and concordances and next to the
  **Save as…** button of summaries. Existing files keep their format, and concordances that you save rather than export remain
  in the format of Phonometrica (``.phon-conc``).

**Scripts**

- **Activate syntax hints in script views by default**: when checked, the script editor and the console
  suggest names as you type, and the editor shows the parameters of functions and the description of names (see
  :ref:`script-completion`). Enabled by default. Each script view can switch them on and off in its **View** menu.
- **Close brackets and quotation marks in script views by default**: when checked, the script editor adds the closing sign
  when you type ``(``, ``[``, ``{``, ``"`` or ``'`` (see :ref:`script-editing`). Enabled by default. Each script view can
  switch this on and off in its **Edit** menu.

**Speech recognition**

- **Show whisper transcription logs in output panel**: when checked, the messages of the speech recognition engine
  are shown in the Output panel during automatic transcription. Disabled by default.

**Praat integration**

- **Path to Praat**: the file system path to the Praat executable on your computer. Phonometrica
  needs this to use the "Open in Praat" feature (see :ref:`praat-integration`). Click **Browse...**
  to locate the Praat executable on your system. Phonometrica
  automatically detects Praat if it is in its usual location: the ``/Applications`` folder on macOS, the default installation
  directory on Windows, and ``/usr/bin/praat`` on Linux. If Praat is installed elsewhere, you need to set the path manually.
- **Store metadata in TextGrids**: when checked, the properties, the description and the sound of the TextGrids of a project are also
  stored in the files, in an additional tier, when you save the project (see :ref:`textgrid-metadata`). Disabled by default.


Measurement
-----------

The Measurement page controls defaults for queries and display precision.

**Queries**

The **default context of the matches** controls what context information is extracted around each match when you
run a text query (see :ref:`text-queries`). The setting chosen here becomes the default for new queries; you
can override it in the query editor for individual queries.

- **No context**: extract only the matched event, with no surrounding text. Useful for acoustic
  queries where you only need the measurement columns.
- **Surrounding labels**: extract the text of the events immediately to the left and right of the
  matched event, rather than a fixed number of characters. Useful when you want to see the
  neighboring intervals or instants.
- **Number of characters** (KWIC): extract a fixed number of characters to the left and right
  of the match (default: 40). This is the standard Key Word In Context model and is the default.

**Discard empty queries**: when checked, queries that return no matches are silently discarded
instead of creating an empty concordance. Enabled by default.

**Search several files at the same time**: when checked, a query examines several files at once, which is faster on large
projects. The results are the same. Enabled by default. Projects with fewer than 8 annotations are searched one file at a
time.

**Number of threads**: the maximum number of files examined at the same time. **Automatic**, the default, uses all the
threads of the processor but one. Choose a smaller number if long queries slow down the other programs on your computer. The
change applies to the next query.

**Display**

- **Decimal places for Hz values**: the number of decimal digits shown for frequency values
  (formants, pitch, bandwidths) in concordances and measurement output. The default is 0, which
  rounds to the nearest Hz. ERB and Bark values automatically use 2 additional decimal places beyond
  this setting.


Statistics
----------

These options apply to analyses opened from then on.

- **Default estimation method**: choose between **Frequentist** (maximum likelihood, the default)
  and **Bayesian** (approximate Bayesian inference with weakly informative priors). This controls
  which estimation method is pre-selected in the analysis view's **Estimation** dropdown when you
  open a new analysis. You can always switch between the two methods in the analysis view itself.
- **Show model results as**: choose whether the Summary and Comparison tabs of the analysis view show a **Report**
  (formatted tables, intervals and plots, the default) or **R-style text** (the classic plain-text summary, similar
  to R's ``summary()``). Each analysis view can still switch between the two (see :ref:`analysis-view`).


Appearance
----------

**Colors**

- **Theme**: **Light**, **Dark**, or **Follow system** (the default), which follows the light or dark mode of your
  operating system, also when it changes while Phonometrica is running.
- **Accent color**: the color of selections, of the play button and of other highlights. Choose one of the
  presets, or **Custom...** to pick any color. **Automatic** uses amber (on macOS, the accent color of the system).
- **Spectrogram colors**: the color map of spectrograms. **Automatic** follows the theme; **Ice**, **Gray** and
  **Magma** are always used, whatever the theme.

**Code font**

- **Font of the console, the Output panel and scripts**: select a monospaced font from those available on your system
  and set its size. By default, Phonometrica uses its bundled JetBrains Mono font at the size of the interface text.
  The font is used by the console, the Output panel, the script editor and the bytecode viewer. A change takes effect
  in script views opened from then on, and in the console and Output panel after a restart.


.. _preferences-shortcuts:

Shortcuts
---------

This page lists the commands of Phonometrica and of the :ref:`plugins <page-plugins>` that are loaded, with their keyboard shortcuts. The
commands are grouped by the type of view in which they work: those of the main window work everywhere.

.. screenshot:: shortcuts
   :alt: The Shortcuts page of the Preferences dialog

To find a command, type part of its name, or a shortcut such as ``Ctrl+K``, in the search field. The name of a plugin displays all its
commands. The shortcuts that you changed are in bold.

To change the shortcut of a command:

1. Select the command in the list.
2. Click in the field below the list and press the new key, for example ``Ctrl+J``.
3. If the key already belongs to another command, a message gives its name. Click **Reassign** to use the key all the same: the other
   command then has no shortcut.
4. Click **OK**. The new shortcuts work immediately.

**Remove** leaves the command without a shortcut, and **Default** gives it its original one. **Default shortcuts**, at the top of the page,
does the same for all the commands.

A command has a single shortcut. Two commands can have the same one if they work in different types of view: ``F5``, for example, displays
a spectrum in a sound view and starts the debugger in a script. The keys that are used to type, to move or to edit text, such as ``Space``,
``Escape``, the arrows or ``Ctrl+C``, cannot be shortcuts, nor can those that open the menus, such as ``Alt+F``.


.. _settings-folder:

Location of the settings
------------------------

Phonometrica stores its settings in a folder of your user account, whose location depends on the system:

- Linux: ``~/.config/phonometrica``
- macOS: ``~/Library/Application Support/Phonometrica``
- Windows: ``%APPDATA%\Phonometrica``

The folders ``.config``, ``Library`` and ``AppData`` are usually hidden. To open the folder on Windows, type its address in the
address bar of the file explorer; on macOS, use ``Go > Go to Folder...`` in the Finder.

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - File or folder
     - Content
   * - ``settings.phon``
     - The preferences, the shortcuts that you changed, the layout of the main window, the list of recent projects, the parameters of the acoustic analyses and the
       last choices made in the dialogs, such as the model used for transcription
   * - ``pronunciations.dict``
     - The pronunciations that you added for the :ref:`alignment <alignment-unknown-words>`, unless you chose another file
   * - ``Plugins``
     - The :ref:`plugins <page-plugins>` that you installed
   * - ``Scripts``
     - The scripts that are executed each time Phonometrica starts
   * - ``Recovery``
     - Copies of the unsaved changes (see :ref:`crash-recovery`)

The models for transcription, alignment and tagging are stored in a folder called ``Models``. It is in the same place on macOS, but not on
Linux and Windows (see :ref:`alignment-model`).

**Backup and transfer.** To keep your settings or to use them on another computer, close Phonometrica and copy this folder. It must be
noted that ``settings.phon`` contains the full paths of files, such as those of the models and of Praat: if they are different
on the other computer, choose these files again.

**Default settings.** **Reset to defaults** only applies to the options of the **Preferences** dialog. To reset all the settings, close
Phonometrica, then rename or delete ``settings.phon``: a new file is created the next time you start the program. Your projects,
plugins and scripts are not affected.

Do not modify ``settings.phon`` while Phonometrica is open, since the program would overwrite your changes. If the file cannot be
read, the default settings are used instead.

.. note::

   If you used a version older than 1.0, the last choices made in the dialogs and the layout of the main window are
   imported from their former location the first time you start Phonometrica, or after ``settings.phon`` has been deleted.
