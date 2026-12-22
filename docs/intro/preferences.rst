.. _preferences:

Preferences
===========

The **Preferences** dialog lets you customize Phonometrica's behavior. To open it, go to
``Edit > Preferences...`` (on Windows and Linux) or ``Phonometrica > Preferences...`` (on macOS).

The options are grouped in four pages, listed on the left of the dialog: General, Measurement, Statistics and
Appearance. Within a page, related options are grouped in sections. The dialog reopens on the page you last used.
Changes are applied when you click **OK**. **Reset to defaults**, at the bottom, sets every option, on all the pages,
back to its default value (you can still click **Cancel** to keep your settings).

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

**Project**

- **Automatically save project on exit**: when checked, Phonometrica saves the project and all
  modified files automatically when you quit, without asking for confirmation. Disabled by default.
  Independently of this option, unsaved changes are kept in case Phonometrica does not close properly (see
  :ref:`crash-recovery`).

**Scripts**

- **Activate syntax hints in script views by default**: when checked, the script editor and the console
  suggest names as you type, and the editor shows the parameters of functions and the description of names (see
  :ref:`script-completion`). Enabled by default. Each script view can switch them on and off in its **View** menu.
- **Run "debug" statements in scripts**: when unchecked, the ``debug`` statements of all scripts are skipped. This
  applies to scripts compiled after the change. Enabled by default.

**Speech recognition**

- **Show whisper transcription logs in output panel**: when checked, the messages of the speech recognition engine
  are shown in the Output panel during automatic transcription. Disabled by default.

**Praat integration**

- **Path to Praat**: the file system path to the Praat executable on your computer. Phonometrica
  needs this to use the "Open in Praat" feature (see :ref:`praat-integration`). Click **Browse...**
  to locate the Praat executable on your system. On macOS, Phonometrica automatically detects Praat
  if it is installed in the ``/Applications`` folder; on Windows, Phonometrica checks the default
  installation directory. If Praat is installed elsewhere, you need to set the path manually.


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

**Colours**

- **Theme**: **Light**, **Dark**, or **Follow system** (the default), which follows the light or dark mode of your
  operating system, also when it changes while Phonometrica is running.
- **Accent colour**: the colour of selections, of the play button and of other highlights. Choose one of the
  presets, or **Custom...** to pick any colour. **Automatic** uses amber (on macOS, the accent colour of the system).
- **Spectrogram colours**: the colour map of spectrograms. **Automatic** follows the theme; **Ice**, **Grey** and
  **Magma** are always used, whatever the theme.

**Code font**

- **Font of the console, the Output panel and scripts**: select a monospaced font from those available on your system
  and set its size. By default, Phonometrica uses its bundled JetBrains Mono font at the size of the interface text.
  The font is used by the console, the Output panel, the script editor and the bytecode viewer. A change takes effect
  in script views opened from then on, and in the console and Output panel after a restart.
