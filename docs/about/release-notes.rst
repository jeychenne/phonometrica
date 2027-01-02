Release notes
-------------

1.2.0 (03/01/2027)
~~~~~~~~~~~~~~~~~~

- **Excel files.** Datasets, imported columns and metadata can be read from Excel workbooks (``.xlsx``), and data tables can be exported to them. Excel is now the default format for new datasets and exports; CSV can be chosen instead in the preferences. See :ref:`xlsx-files`.

- **Plots.** Vowel charts can show density contours, the movement of diphthongs and changes across generations. New options include ridgelines, rates as a function of a numeric variable, equal weight for every speaker, logarithmic and semitone axes, and panels by two variables. The data can be displayed behind the predictions of a model. The manual has a new section with a gallery of plots: see :ref:`plots`.

- **Bayesian models.** LOO-IC is no longer too low in linear, negative binomial, beta and Student *t* models if the data contain outliers, and it is more accurate in logistic and count models with random effects. Linear, logistic and Poisson models with many correlated random effects (e.g. several random slopes per speaker) can now be fitted reliably (see :ref:`bayesian-range`). In linear, logistic and Poisson models without random effects, R² and the residuals now take the priors into account. In the logistic and Poisson models of this kind, the credible intervals are no longer too narrow for a rare category in datasets of more than 5,000 observations, the means are more accurate if the response never occurs in a category, and very large datasets need much less memory. A new warning indicates that the default priors are not suitable for strongly correlated predictors (see :ref:`prior-correlated-predictors`).

- **Model comparison.** Phonometrica now asks before it refits models by maximum likelihood to compare them, since this can take time. Comparing a GAM loaded from a saved analysis no longer closes the application. See :ref:`compare-reml`.

- **Regular expressions and Unicode.** Some matches were missed in queries, coding protocols and scripts, for example with ``\w+`` followed by a diacritic, such as the tilde of a nasal vowel. Texts now follow version 18.0 of the Unicode standard, with new phonetic letters and diacritics.

- **Metadata.** Codes such as ``007`` are no longer rejected when they are imported from a CSV file into a category that contains texts. Exporting metadata no longer replaces an existing file without asking.

- **Scripting.** Scripts can simulate data, for example to estimate the power of an experiment (see :ref:`random-numbers`), and use the random effects, posterior draws and linear combinations of coefficients of a model (see :ref:`statistics-type`). Parts of a data table can be selected with square brackets, as in ``data[1:100, ["Vowel", "F1"]]`` (see :ref:`table-brackets`), and values changed with ``set_cell()`` are now saved with the project. The script editor closes brackets and quotation marks automatically (see :ref:`script-editing`).

1.1.0 (29/12/2026)
~~~~~~~~~~~~~~~~~~

- **Speech tools for English.** Transcriptions in English can now be tagged with parts of speech, lemmas and morphological features. A pronunciation dictionary for American English, adapted from the CMU Pronouncing Dictionary, is available for forced alignment. Both are installed as plugins. See :ref:`tag-parts-of-speech` and :ref:`pronunciation-dictionaries`.

- **Pitch in semitones.** Pitch can be converted to semitones with a different reference for each group (e.g. women and men), or relative to the median of each speaker. See :ref:`semitones`.

- **Sound processing.** Removal of hum and of the DC offset, in one or several files. See :ref:`remove-hum`.

- **Mixed models.** Linear models with several random slopes, and models with thousands of speakers, are fitted much faster. Logistic and count models with few observations per speaker can be fitted more accurately with adaptive quadrature. See :ref:`adaptive-quadrature`.

- **Analyses.** Variance inflation factors show whether predictors are too strongly correlated (see :ref:`stat-collinearity`). Variables can be transformed directly from the list of variables. New warnings indicate results that may be imprecise.

- **Changes in statistical results.** Some results differ from those of version 1.0.0. The AIC and BIC of GAMs now match those of mgcv. In Bayesian models, means on the response scale are now posterior means, and some mixed models are more accurate, especially with few observations per speaker. Scaled residuals take the estimated random effects into account by default. Models that should not be compared are no longer tested against each other. The R² of models with an offset and AR(1) models with missing values have been corrected.

- **Plugins.** A plugin manager enables, disables, reloads and uninstalls plugins. Plugins can add commands to other menus and to the views, and create commands when they are loaded. See :ref:`manage-plugins` and :ref:`plugin-commands`.

- **Keyboard shortcuts.** The shortcuts of the commands, including those of plugins, can be changed in the preferences. See :ref:`preferences-shortcuts`.

- **Queries.** The name of a layer must now match entirely: a query on *word* no longer searches the layer *keyword*. All types of queries use the default context set in the preferences. **Save as...** keeps the original query in the project.

- **Data tables.** Changes to a cell and columns added by a coding protocol can be undone.

- **Scripting.** The scripting engine is more reliable, and faster with large arrays and long texts. In regular expressions, accented letters and IPA symbols are now recognized as letters. The conversion from ERB to hertz has been corrected. ``remove_path()`` now only deletes a folder that is not empty with the option ``recursive = true``, the comparisons ``<=`` and ``>=`` are now false if one of the values is ``nan``, and ``return``, ``break`` and ``continue`` cannot leave a ``finally`` block.

- **Manual.** The manual has been revised, with new pictures. It now explains how Bayesian models are estimated (see :ref:`bayesian-mcmc-and-inla`), and compares the results of Phonometrica with those of Praat and R (see :ref:`benchmarks`).

1.0.0 (25/12/2026)
~~~~~~~~~~~~~~~~~~

- **Speech tools.** Forced alignment of words and phonemes, conversion of transcriptions to IPA with espeak-ng (about a hundred languages and varieties) or a pronunciation dictionary, and part-of-speech tagging for French. Automatic transcription can create one layer per speaker. All processing is done locally.

- **Anonymization.** Parts of a recording can be replaced with silence, a tone or low-pass filtered speech, in one file or several. The result is saved as a copy.

- **Interface.** Improved interface with light and dark themes, an inspector panel and a command palette (``Ctrl+K``). Sound and annotation views are drawn faster.

- **Annotation.** Validation of labels against a coding protocol, comparison of two layers (Cohen's kappa, differences between boundaries), import and export of ELAN labels and times, and annotations without a sound file.

- **Acoustic analysis.** H1–H2 and H1\*–H2\*, spectral flatness, and display of pitch over the spectrogram. Pitch and voice report measurements follow Praat's algorithms.

- **Sound processing.** Resampling, filtering, channel extraction, conversion to mono and level adjustment, for one or several files.

- **Figures.** Export of sound and annotation views, and of statistical plots, as PDF, SVG, PNG or TIFF.

- **Statistics.** Faster model fitting, more accurate results for complex models, a larger test suite that compares the results with R and Stan, and new features for all types of models.

- **Scripting and plugins.** Script editor with completion, error checking and a debugger. Scripts can create and run queries. Plugins can be created with the plugin builder, and installed and updated from GitHub.

- **Projects.** Recovery of unsaved changes after a crash, and relinking of missing files.

0.9.12 (02/12/2026)
~~~~~~~~~~~~~~~~~~~

**Generalized additive models (GAMs)**

- Gaussian GAMs can now model **autocorrelated residuals** (AR(1)), as R's ``mgcv::bam()`` does, which is needed for trajectories such as formants or f0 measured every few milliseconds. ρ can be fixed or estimated by Phonometrica. Each trajectory is a series: series are identified by a column, by a column marking the first row of each series, or, in a long-format concordance, by the matches themselves. The settings are in the new **AR(1) residuals** panel under the formula bar, or in the ``rho``, ``series``, ``ar_start`` and ``time`` options of ``fit()``. A new **Residual ACF** plot in the Diagnostics tab helps choose ρ and check the fit, and **Export to R** writes the corresponding ``bam()`` call. See :ref:`ar1-residuals`.
- New **tensor product smooths** ``te(x, z)``, which model a smooth function of two or more numeric variables at once, such as an interaction between time and duration in a formant trajectory. They are the same as R's ``mgcv::te(..., bs = "cr")``, with one smoothing parameter per variable, so that variables measured in different units need no rescaling. ``k`` can be set for all variables (``k=6``) or for each one (``k=c(8, 5)``; 5 by default), and ``by=`` gives one surface per level of a factor. See :ref:`tensor-smooths`.
- New **tensor product interactions** ``ti(x, z)``, which leave out the main effects of their variables, as mgcv's ``ti()``. With ``s(x) + s(z) + ti(x, z)``, the main effects and the interaction are separate terms with their own tests in the summary, so you can ask whether the two variables interact. Three-way decompositions (``ti(x, y, z)`` alongside the two-way terms) work too.
- ``te()`` and ``ti()`` terms work everywhere smooth terms do: predictions, Bayesian GAMs, saved analyses and **Export to R**. A formula that repeats part of a ``te()`` term, such as ``s(x) + te(x, z)``, is now refused with an explanation, since the two terms would overlap.
- The **Effects** tab can now show a **surface**: choose a second numeric predictor in the new **Second axis** option to see the prediction over both variables as a colour map with contour lines, with the observed data as dots so that you can see where the surface extrapolates. With **By**, there is one panel per level, all on the same colour scale. Models with a ``te()`` or ``ti()`` term open on their surface. See :ref:`effects-gam`.
- In the variable list, **Add as smooth** now also offers ``te()`` and ``ti()`` terms with a second variable, each with an optional by-variable. Terms that the new one would overlap with are removed from the formula.
- **By-factor smooths** added from the variable list now also add the factor itself as a fixed effect when the formula lacks it. By-factor smooths are centred, so the factor is needed to give each level its own mean.
- GAMs now select their smoothness more accurately when a smooth is close to a straight line, by solving the model as mgcv does rather than through equations that lose precision in this case. Results only change for such smooths: their smoothing parameter can move along the range where it no longer matters (EDF ≈ 1), and in models with several smooths the selection can land on a slightly better optimum.
- In scripts, ``smooth_log_lambda`` lists one smoothing parameter per variable of a ``te()`` or ``ti()`` term, and ``smoothing_score`` now also reports the REML criterion of non-Gaussian GAMs.

**Exploratory data analysis**

- The **Boxplot** plot type can now show a single numeric variable, such as a duration, without a categorical X: select the variable in X or in Y and leave the other one empty. **Group** splits the box into side-by-side boxes and **Facet** into panels, and the summary table gives the variable's statistics.
- Boxplots can mark the **mean** of each box with a red diamond (**Means** option).
- Columns that contain only 0s and 1s are now accepted as categorical variables by the plot types that need one: the X of a bar chart, a boxplot or a proportion plot, and both variables of a heatmap. **Auto** still treats them as numeric.

**Intensity**

- Improved intensity tracking: intensity is now computed as in Praat's ``To Intensity...``, and gives the same values to within 0.01 dB.

**Queries**

- Search constraints can now be **inserted, duplicated, moved and removed** anywhere in a complex query, from the ``⋮`` menu of each constraint, by dragging its handle, or with the keyboard (``Alt+Up``/``Alt+Down``, ``Alt+Insert``, ``Alt+Delete``). Relations and the reference constraint follow the constraints they belong to. See :ref:`complex-queries`.
- New **overlaps with** relation, which matches events that share a stretch of time, even if either one extends beyond the other.

**Concordances**

- The new **Import columns** button adds columns from a CSV file to a concordance (see :ref:`import-columns`). The file's lines can be matched with the concordance's rows in three ways: **by ID**, through a column of unique identifiers present in both; **by line**, in order; or **by key lookup**, where each row looks up a value such as its word in the file, so that properties from a lexicon (frequency, neighborhood density, etc.) can be added to every occurrence of each word. The dialog previews the file, guesses its separator, lets you choose and rename the columns to import, and tells you how many rows were matched before importing. Missing values can be left empty, set to ``nan`` or to a value of your choice, or reported as an error.

**Annotation views**

- Annotation labels and the IPA panel now use a font suited to phonetic transcriptions (Charis SIL, Doulos SIL or Gentium when installed), so that combining diacritics such as the nasal tilde are displayed correctly.

**Speech**

- **Find silences** can now use a neural speech detector (Silero VAD, shipped with Phonometrica), which is the new default and usually needs no tuning. The intensity method is still available for heavily processed recordings, and its default minimum pause is now 0.20 s. Both dialogs share the same settings, including the speech and silence labels. See :ref:`pause-detection`.
- New **Fill intervals from text** command (``Manage layers`` menu of the annotation editor), which fills a layer with the lines of a text file and previews the alignment before filling. Find silences can also fill the speech intervals directly. See :ref:`fill-intervals`.
- **Transcribe audio** can detect pauses: silences are skipped, the transcription can be split at pauses (one word per interval for a word list), and a speech/silence layer can be added. See :ref:`transcribe-pauses`.
- Transcription uses whisper.cpp 1.9.6, which is about 1.5 times faster.
- Help buttons in these dialogs open the relevant section of the documentation.

**Fixes**

- The intensity track was drawn 16 ms too early when the view started at the beginning of the file, and drifted with time in files sampled at 22.05 kHz or 11.025 kHz (about 23 ms over 10 s), because the step between measurements was rounded to a whole number of samples.
- Adding a term from the variable list of an analysis to a formula ending in ``+`` (e.g. ``y ~ vowel +``) produced ``+ +``.
- Undoing the addition of a column to a concordance (e.g. a metric column or a recoded column) could move filter rules to the wrong column.
- The **dominates** relation also matched events that only touched the dominating event or extended beyond its boundaries, and missed points lying exactly on its right boundary.
- In the concordance of a complex query, choosing any target but the first one to view, play or bookmark a match, or to open it in Praat, used the previous target instead. The concordance now also starts on the query's reference constraint rather than on the first target.
- Saving a project no longer resets the folders expanded or collapsed in the file manager, and clearing the file manager's search filter restores the previous view.
- Development versions are now notified when the release they lead up to is published.
- Annotations created by Find silences or Transcribe audio were not added to the project when saved. The save dialog now also suggests the sound's name and folder.
- Transcription layers now cover the whole sound, without gaps between intervals.

0.9.11 (23/11/2026)
~~~~~~~~~~~~~~~~~~~

**Generalized additive models (GAMs)**

- Smooth terms now match R's **mgcv**: ``s(x)`` builds exactly the same spline and penalty as mgcv's ``s(x, bs = "cr")``, and smoothing parameters are on the same scale, so the two programs' results can be compared directly. The validation suite now checks GAMs of every family against mgcv, and the documentation no longer describes them as a preview.
- **Poisson and binomial GAMs** choose their smoothness as mgcv does, with a separate smoothing parameter for each smooth term. They were often too smooth before.
- **REML** can now be used to select the smoothness of any GAM, from the **Method** option in the Analysis view's fitting options or with ``{"fit_method": "REML"}`` in scripts.
- **Significance tests of smooth terms** now give the same statistics and *p*-values as mgcv's ``summary.gam`` (Wood's 2013 tests for splines and random-effect smooths).
- **By-factor smooths** (``s(x, by=group)``) and **random-effect smooths** (``bs=re``) can now be used with ``predict()`` and plotted in the **Effects** tab, with one curve per level. A new ``re_smooths`` option of ``predict()`` chooses which random-effect smooths to include.
- **Export to R** now handles GAMs: it writes an ``mgcv::gam()`` script that refits the model and prints both sets of estimates side by side.
- **Negative binomial, beta and Student t GAMs** now fit the right model: their extra parameter (θ, φ, or σ and ν) is estimated together with the smooths, as in mgcv. It used to be fixed, and beta and Student t GAMs did not use their own likelihood.
- Random slopes written as ``s(group, by=x, bs=re)`` no longer force the slopes to average zero, as in mgcv.
- Predictions beyond the range of the data continue the curve as a straight line instead of leveling off.
- The model summary states how the smoothness was selected (GCV, UBRE or REML), and the table of smooth terms shows χ² rather than *F* for non-Gaussian models.

**Bayesian models**

- Bayesian GAMs with more than one parametric term reported wrong posterior standard deviations, and binomial GAMs could collapse to an extreme intercept. Both are fixed, and Bayesian GAMs now select their smoothness by REML.
- In Bayesian Student t models, the credible interval for ν now reflects the skewness of its posterior and agrees much more closely with Stan when the data are close to Gaussian.

**Fixes**

- AIC and BIC of Gaussian GAMs were 2 units too low (the residual variance was not counted as a parameter).

0.9.10 (21/11/2026)
~~~~~~~~~~~~~~~~~~~

**Formant measurement**

- Automatic formant measurement now uses **Fast Track**, a reimplementation of Santiago Barreda's method (Barreda 2021). Each match is analysed at a range of maximum frequencies; the analysis whose formant tracks are best captured by smooth curves wins, and formants are read from those curves (or, optionally, measured with the winning setting). See :ref:`automatic parameter selection <automatic-formants>`.
- Fast Track replaces **Weenink's method** and the method labelled **Optimal**, which are no longer offered for new queries. Queries saved with either still run with the method they were saved with.
- The range of maximum frequencies now **defaults to 5000–7000 Hz**, and the editor offers Barreda's recommended ranges by speaker height. A range can also be set for each level of a property, such as gender or speaker. A new note in the documentation explains how to choose the range: a wider range is not safer.
- After a query, Phonometrica lists the files in which **many matches got the lowest or highest maximum frequency** of the range, a sign that the range does not suit the speaker.

**Acoustic queries**

- Formant, pitch, intensity and spectral moments queries can now measure **at a fixed step** (*Every (ms)*, 5 ms by default) in addition to the midpoint and n points. The points are centred in each event, so their number depends on the event's duration; the results are always shown in long format, with the position of each point in the event and, optionally, its absolute time. See :ref:`measurement-points`.

**Concordances and datasets**

- **Column names must now be unique.** Renaming, adding (recode, transform, vowel normalization, coding protocols, scripts), duplicating and merging columns are refused with an error when they would create a second column with the same name. For instance, a coding protocol with a field named *Left context* can no longer be applied to a concordance that shows the left context; the fields of the PFC schwa protocol have been renamed *Left* and *Right* accordingly. A CSV file whose header repeats a column name cannot be opened as a dataset.
- Concordances only show columns for the **properties that their files actually use**, instead of one column per property in the project. The columns follow changes to the files' properties and to the matches, and the same columns are exported.
- **Duplicating a dataset column** now asks for the name of the copy.

**Sound and annotation views**

- New **Move cursor to nearest zero crossing** button (``Ctrl+0``), which moves the cursor, or both edges of the selection, to the nearest point where the waveform crosses zero. Combined with the dashed cursor line shown on annotation layers, it lets you place boundaries exactly at zero crossings.

**Analysis**

- The summary table below exploratory plots now follows the plot's **Facet** and **Group** variables, with one row per panel and group (each box of a box plot, each overlaid histogram, each scatter group...). The box plot summary also reports the **quartiles** (Q1 and Q3).
- Export frequentist analyses to R.

**Fixes**

- **Opening a match in Praat** failed with *No Sound #-1 selected*: the script sent to Praat opened the recording as a LongSound but then looked for a Sound.
- In the long format of a concordance, **Delete row(s)** and **Create subset** acted on the wrong matches.
- Improved compatibility with older versions of macOS.
- Improved accuracy of Student-t regression for complex mixed effects models
- Fixed a crash when trying to open a file whose path contains corrupted accented characters.

0.9.9 (16/11/2026)
~~~~~~~~~~~~~~~~~~

**Fixes**

- Playback now works with **Bluetooth headphones** and other output devices: Phonometrica negotiates a sample rate the device accepts instead of assuming one, and reports an error if none is available.
- Moving an anchor on an **instant layer** no longer turns the instant into an interval.
- Selecting a sound file that is **missing or unreadable** no longer crashes the application; it is reported instead.
- The spectrogram frequency range now **defaults to 5000 Hz**, and pitch tracking now **defaults to the Praat algorithm**.
- In concordance views, opening a match in split view keeps **at most two panes**: the annotation on the right is updated in place instead of adding more panes.
- CSV export of a concordance now lets you **choose the field separator** (comma, semicolon or tab), so a comma inside an annotation no longer spills into the neighbouring context column.

**Interface**

- The file manager now has **Expand all / Collapse all** buttons, and *Collapse all* folds the whole tree rather than only the top level.
- Property value lists in the query editors **widen to fit the longest value**, with the full value shown on hover.


0.9.8 (09/09/2026)
~~~~~~~~~~~~~~~~~~

**Changes/new features**

- **Phonometrica's scripting engine has been rewritten from the ground up, and the language has changed.** This is by far the largest change in this release, and it is a **breaking** one: scripts written for earlier versions may not run unmodified.
- **Queries now run on several threads.** Both the text scan and the acoustic measurement of matches are distributed over a pool of worker threads. Parallel execution is on by default. The thread count and the number of files below which a query stays serial live in the ``query`` settings category; they are not exposed in the Preferences dialog in this release.
- The query editors now share a **single progress dialog with two progress bars**, one for reading files and one for the work done on them.
- **Phonometrica can check for a new version**, on startup and on demand from **Help ▸ Check for Updates...**. The automatic check can be disabled in **Preferences**.

**Fixes**

- **Pitch measurements were read 5 ms too early.** ``Sound::get_pitch`` interpolates the pitch contour returned by the tracker to obtain a value at the requested time; the index arithmetic was off by one, so it evaluated the contour half an analysis frame before the requested time (a full frame for time points near the start or end of a file). Because it is a shift in time rather than a scaling, the size of the correction depends on how fast F0 is moving: measurements on steady pitch move by a fraction of a hertz, while measurements taken during a rapid rise or fall move by a few hertz, in the direction of the movement. Verified against a synthetic F0 sweep, where the corrected code now recovers the true value exactly for the default Praat tracker. **Pitch values will differ slightly from previous releases**; measurements on moving pitch are the ones that change appreciably.
- The same arithmetic read outside the pitch contour for time points at the very start or end of a file, which aborted debug builds and read unallocated memory in release builds.
- **Preferences could be silently reset.** The settings file was read by executing it as a script, so a preference whose value contained a brace — ``last_directory`` is whatever directory you last opened a file from — was either altered silently or made the whole file unparsable, at which point every preference reverted to its default without a word. Settings are now parsed as data, and nothing in the file is executed.


0.9.7 (30/05/2026)
~~~~~~~~~~~~~~~~~~

**Queries**

- New **Within event** context option in all query editors: extracts the text to the left and right of the match inside the matched interval/instant only, without spanning neighbouring events.
- Numeric **property filters** now support half-open ranges (``a ≤ x < b`` and ``a < x ≤ b``), in addition to the existing closed and open ranges.
- Constraints that select an annotation layer **by name** now match every layer whose name matches the pattern (logical OR), rather than only the first.

**Fixes**

- Fixed a crash in multi-constraint queries when a constraint's target layer is selected by name and the file has no matching layer.


0.9.6 (21/05/2026)
~~~~~~~~~~~~~~~~~~

**Acoustic queries**

- **Per-property parameter overrides** for formant, pitch, and voice quality queries. Each editor now has an inline disclosure panel: choose a metadata property (typically *Gender*, but any property works) and the query looks up that property on every annotation, applying the parameters you assign to each level instead of the global settings. For **formant queries** the override is the frequency ceiling in manual mode, or the search-range bounds in automatic (Weenink) mode; for **pitch queries** it is the pitch range (minimum/maximum F0); for **voice quality queries** it is the F0 range. While the panel is expanded, the corresponding global fields are disabled to make clear that the per-level table is in control. Files whose property value is missing or matches no row in the table silently fall back to the global defaults, and ``execute()`` prints a single warning at the start of measurement listing the uncovered levels. When an override is active, the concordance carries trailing per-match columns recording the parameters actually used — a *Max freq* column for manual formant queries, *Min pitch* / *Max pitch* columns for pitch queries — so the provenance of every measurement stays visible in the exported table. This replaces the previous practice of running a separate query per gender and merging the concordances by hand.

**Pitch tracking and voice quality**

- **Praat raw autocorrelation is now the default pitch algorithm**, replacing REAPER as the default in the pitch settings dialog, the pitch query editor, and new project defaults. REAPER, RAPT, SWIPE and Harvest are still selectable as non-default pitch algorithms. The default voicing threshold changes from ``0.9`` (REAPER) to ``0.45`` (Praat); existing saved settings, queries, and project files carrying ``method = reaper`` continue to work and use REAPER, only the default for new state changes.
- **Voice quality analysis now uses Praat-derived pulses**, replacing the previous REAPER-based pulse detector. Pulses are produced from the Praat-style pitch contour using the same algorithm as Praat's ``Sound & Pitch: To PointProcess (cc)``: each voiced run is walked forward at intervals of the local period (1/F0) and each predicted pulse time is snapped to the nearest local signal extremum within a quarter-period window. The pitch tracker is run only once per voice report or voice quality query, and the same voicing decisions drive pulse derivation, jitter, shimmer, voicing fraction, mean F0, and HNR — there is no longer any possibility of disagreement between the algorithm that produces pulses and the one that produces voicing/HNR. Reported numbers will shift slightly from previous releases and now match Praat's *Voice report* on the same recording.
- **Short selections no longer produce 0 pulses / NaN measures.** The voice report and voice quality query automatically pad the analysis window around the selected interval so the pitch tracker has enough Viterbi neighbourhood to commit to its voicing decisions on intervals shorter than the analysis window (≲ 50 ms). Reported measures are still restricted to the original selection.

**Scripting**

- **Reference classes are now declared** ``ref class T`` instead of ``class ref T``, for consistency with the rest of the grammar (the ``ref`` modifier now precedes the keyword it qualifies, as elsewhere in the language). This is a breaking change: existing scripts that declare reference classes with the old ``class ref T`` form must be updated.
- **Runtime errors and warnings raised during script or console execution are now reported in the console**, rendered in red, with the console tab raised automatically so failures are not missed when output is directed elsewhere.

**General**

- Save buttons in the formant, pitch, intensity, spectral-moments, voice-quality, protocol, and text query editors are now always enabled, rather than being disabled until the query is considered complete.

**macOS**

- Fixed the layout of the analysis view's exploratory-data-analysis tab: the *Add to data…* button no longer has its label elided, and the variable combo boxes no longer inflate the tab's minimum width past what a 15" screen can grant.


0.9.5 (18/05/2026)
~~~~~~~~~~~~~~~~~~

**Sound and annotation views**

- **Mouse-wheel navigation** now follows the convention used by recent versions of Praat and wavesurfer.js: a plain scroll over the waveform, spectrogram, pitch track, intensity track, or annotation layers pans the visible window left (scroll up) or right (scroll down). Zooming has been remapped to ``Ctrl+Scroll`` (``Cmd+Scroll`` on macOS), which still zooms around the time under the cursor. The wave bar's pan-on-scroll behaviour is unchanged.
- **Annotation file operations** in the file manager context menu: *Duplicate*, *Extract layers...*, *Extract slice...*, *Merge annotations...*, and *Concatenate annotations...*. Each produces a new file on disk and adds it to the project, inheriting properties, description, and (where preserved) sound binding from the source(s). Merge requires matching durations within 1 ms; concatenate accepts per-source explicit durations for unbound inputs. The new annotation keeps the source's format by default (native ``.phon-annot`` or Praat TextGrid), with a selector when sources disagree.
- **Sound file operations**: *Extract slice...* (single sound or as the sound side of an annotation slice) and *Concatenate sounds...*. Concatenation is strict-mode (matching sample rate and channel count); resample-on-concatenate is planned. Output format (WAV, AIFF, FLAC, OGG) is selectable.
- *Extract slice...* on a bound annotation offers three modes — annotation only, sound only, or both; the *both* mode binds the new annotation to the new sound automatically.

**Acoustic queries**

- **Voice quality query** (``Analysis > Measure voice quality...``): batch-mode equivalent of the interactive *Voice report* (``F9`` in the sound view). Runs a text search and then computes jitter, shimmer, HNR, voicing fraction and pulse-summary measures on each matched interval. The dialog exposes the F0 range and a 15-checkbox grid for selecting which measures appear as concordance columns, with *Select essentials* (pulses, voicing, mean F0, jitter local, shimmer local, HNR) and *Select all* presets. Measurements are stored in display units (ms, %, µs, dB, Hz, integer pulses) so CSV exports are immediately readable. Voice quality is whole-interval only — there is no midpoint or n-point option — and instant targets are skipped with a single summary warning. Headers mirror Praat's naming.

**Scripting**

- **List comprehensions** for building lists in expression form: ``[expr foreach var in coll]``, with optional ``if cond`` filter and ``if cond else other_expr`` conditional clauses. The two-variable form ``foreach k, v in coll`` supports tables and indexed iteration over lists. Lowered directly to a foreach-shaped loop over a hidden accumulator (no closure overhead).
- New globals matching the GUI operations: ``duplicate_annotation``, ``extract_layers``, ``merge_annotations``, ``extract_annotation_slice`` (two overloads), ``concatenate_annotations`` (two overloads), ``extract_sound_slice``, ``concatenate_sounds``. All return a fresh handle to a file written on disk; the caller decides whether to import it into the project.
- improved scripting editor: better error reporting, go to definition, auto-complete and call tips for locally defined symbols


0.9.4 (14/05/2026)
~~~~~~~~~~~~~~~~~~

**General**

- New **Fitting options** popup (gear icon next to the **Fit** button in the analysis view) gathers settings that apply to the next fit: default estimation type (frequentist / Bayesian), maximum optimizer iterations, and — for Gaussian linear mixed models — the choice between **ML** and **REML**.

**Statistical analysis**

- **Restricted maximum likelihood** is now available as an opt-in alternative to maximum likelihood for Gaussian linear mixed models.
- improvements to the statistical engine

**Exploratory data analysis**

- **Group** and **Facet** variables are now available across **all** EDA plot types (Histogram, Bar chart, Boxplot, Scatter, Formant chart). *Group* splits the data within each panel into colored subseries — overlaid translucent fills for histograms, dodged sub-bars for bar charts, side-by-side boxes for boxplots, and color (plus marker shape via *Style*) for scatter plots. *Facet* builds small multiples, one panel per level of a categorical variable; panels are laid out near-square with a four-column cap by default, overridable via the Customize dialog. Group and Facet combine freely.
- **Pool by** *(scatter and formant chart, with Group set)*: average X and Y values within each (group, pool) cell before plotting — for example, pool by speaker to obtain one point per speaker per vowel. This restores the pre-grouping behaviour of formant charts as an explicit, named option.
- **Style** *(scatter and formant chart, with Group set)*: encode a second categorical variable as marker shape (and confidence-ellipse line style), freeing colour to encode Group.
- New **Customize…** dialog for EDA plots gives access to the plot title, X / Y / legend titles, X and Y range overrides (with comma- or dot-decimal separators), and the per-row facet column count. Customizations persist across variable changes but reset automatically on plot-type change. A **Reset** button clears all customizations at once.
- The plot type can now be forced manually (Histogram / Bar chart / Boxplot / Scatter / Formant chart) instead of always being inferred from the selected variables, with an inline hint when the chosen variables don't fit the chosen plot type.

**Internal**

- New R-INLA-based validation suite (``test/statistics/bayesian/inla/``): four chapters of brinla reference fits (BLR / GLM / GLMM / GAM) with reference posteriors stored as JSON and matching ``.phon`` test scripts.
- New REML validation suite against ``lme4`` / ``glmmTMB`` reference fits.



0.9.3 (10/05/2026)
~~~~~~~~~~~~~~~~~~

**General**

- All plots in analysis views are now detachable into their own window.
- Save dialogs for analyses propose a default filename derived from the source data table.
- The user manual now opens in the system web browser instead of the embedded Qt help viewer; equation rendering in the documentation has been improved.

**Sound and annotation views**

- New audio recording capability (WAV PCM_16, unbounded duration), accessible from the main window.

**Statistical analysis**

- **Nested random effects** are now supported, in either of two equivalent forms: lme4-style slash sugar ``(1 | school/classroom)``, which expands at parse time to ``(1 | school) + (1 | classroom:school)``; and explicit bare-colon synthetic groups ``(1 | g1:g2)``, which build a grouping factor over the observed pairs of values. Slash sugar follows the lme4 convention with the inner factor on the left of the synthetic name; the bare-colon form preserves the order written. The right-click menu in the analysis view now offers an *Add as nested grouping factor in...* submenu listing existing grouping factors in the formula.
- **Predicted effects** for fixed-effects, mixed-effects, and Bayesian models. Mixed-effects predictions are available in both conditional and population-averaged forms.
- **Posterior predictive checks** for Bayesian models, with a residual-diagnostics tab using frequentist DHARMa-style p-values for cross-family consistency.
- **Refit model** action re-runs the fit with the current settings without reopening the analysis.
- Improved accuracy of frequentist Student-t (robust) regression: multi-start optimisation, exact-Hessian Laplace correction with Fisher-information fallback when the Hessian is non-positive-definite.
- Improved accuracy of Bayesian negative binomial models and of Bayesian robust regression in both fixed-only and mixed forms.
- Improved GAM accuracy. GAMs are now explicitly marked as **experimental** in the documentation pending further validation.
- Validation suites against ``glmmTMB`` (frequentist) and ``brms`` (Bayesian) reference fits for the negative binomial, Student-t, and Bayesian Gaussian families.
- EDA scatter plots: the *Regression line* option now stays available when a grouping variable is selected. With grouping, one OLS line is drawn per group, in the group's colour and clipped to that group's own x-range; it can be combined freely with the existing means and confidence ellipses.
- Clicking an observation in an EDA or residual-diagnostics plot opens the corresponding row in the source data table.

**Scripting**

- New ``get_script_path()`` builtin returning the absolute path of the currently-running script.
- Numeric literals can now be written in scientific notation (e.g. ``1.5e-3``).
- Syntactic sugar for named arguments: positional arguments are passed first, followed by ``key = value`` pairs that are collected into a single ``Table`` argument.
- Fixed compound assignment on ``Module`` fields (e.g. ``module.x += 1``).
- VM instruction format widened to 16-bit operands, raising the per-function limits on constants, locals, and arguments.

**Internal**

- Updated bundled r8brain resampler to the latest upstream version.



0.9.2 (04/05/2026)
~~~~~~~~~~~~~~~~~~

**General**

- Support for drag'n drop in a running instance
- Save dialogs propose the document's label as the default filename, falling back to ``untitled`` when no label has been set.

**Sound and annotation views**

- The mouse cursor is now tracked across linked sound plots while dragging an anchor on an annotation layer.

**Concordance views**

- The tab title now reliably shows the modified-state asterisk for all concordance edits — editing match text, editing the underlying annotation event, toggling the Wide/Long layout, and cell-level changes via undo/redo.
- Fixed a bug whereby filter rules could appear duplicated (sometimes many times over) after reopening a project, and where clearing a filter via the toolbar did not persist across reopens. Filter rules are now stored exclusively in the project file; existing concordance files with stale or duplicated rules are silently cleaned up the next time they are saved.
- Fixed row removal in concordances containing auxiliary columns.

**Statistical analysis**

- Improved accuracy and speed of binomial (logistic) regression, with further improvements to Bayesian logistic models that include random slopes.
- Improved accuracy of robust (Student-t) regression in both frequentist and Bayesian fits.
- Improved accuracy of Bayesian negative binomial models.
- Bayesian models now report a posterior summary for random-effect correlations.
- Random-slope terms can now contain interactions (e.g. ``(1 + x:y | g)``).
- Variables with parentheses in their names are now properly quoted in formulas; main effects and interactions are kept in shorthand form (e.g. ``x*y`` rather than ``x + y + x:y``) in formula summaries.
- Column-width formatting in model summary tables now adapts to the longest coefficient or hyperparameter name, so long names no longer push value columns out of alignment.

**Speech**

- Audio transcription no longer offers a translation option; transcription is performed in the source language only.

**Scripting**

- New ``try ... catch ... end`` block to catch errors to catch errors thrown by Phonometrica or by a user script with ``throw``.
- New Python-style triple-quoted string literals (``"""..."""`` and ``'''...'''``) for writing multi-line strings without manual concatenation. Line breaks and isolated occurrences of the delimiter are part of the content; the string is closed by three delimiter characters in a row. Escape sequences are processed as in single-line strings.
- Single-quoted and double-quoted strings now report a syntax error when a literal line break is encountered before the closing delimiter. The error message points to the triple-quoted form. This matches the behaviour of most mainstream scripting languages and is a one-time, intentional break in compatibility with previous versions.
- New ``get_column(datatable, name)`` to retrieve a column by name from a dataset or concordance, complementing the existing index-based form, as well as ``append(datatable, column, name)`` to add a column to a data table.
- Additional model-checking accessors exposed for analyses (fixed-effect inference, coefficient and hyperparameter names, hyperparameter posteriors, random-effects summaries).
- Documents (annotations, concordances, datasets, notes, scripts, sounds, spectra) are now explicitly non-clonable.


0.9.1 (24/04/2026)
~~~~~~~~~~~~~~~~~~~

This release features usability improvements and bug fixes.

**General**

- Settings dialogs for formants, pitch, intensity, and spectrograms are now non-modal: you can keep them open while interacting with the sound view and see parameter changes take effect immediately.
- macOS: fixed communication with Praat when launching files from the file manager, annotation views, and concordance views.
- macOS: toolbar separators in sound views are now drawn reliably, matching the appearance on other platforms.

**Sound and annotation views**

- Rewritten pitch-tracking algorithm (Praat backend) for improved accuracy and robustness across voice types, with additional parameters exposed in the pitch settings dialog.
- New keyboard shortcuts for acoustic measurements under the cursor or within a selection: ``F5`` / ``Shift+F5`` for FFT and FFT+LPC spectra; ``F6`` / ``Shift+F6`` for formants and mean formants; ``F7`` / ``Shift+F7`` for pitch and mean pitch; ``F8`` / ``Shift+F8`` for intensity and mean intensity.

**Concordance views**

- Base cells (match text and auxiliary columns) are now editable inline: double-click a cell, or use the column's context menu, to edit it in place. Edits participate in the undo/redo stack.
- New keyboard shortcuts in the concordance table: ``Space`` plays the selected match, ``Esc`` stops playback, and ``Ctrl+Return`` opens the match in its annotation.
- Protocol queries: split-field output (one column per protocol field in the concordance) is once again controlled by the coding protocol, matching the documented behaviour.
- Fixed a bug whereby imported concordance files were filed under the *Scripts* folder instead of *Concordances* in the project tree.
- Fixed serialization of ``NaN`` values in concordance and dataset files, which could prevent re-opening documents containing missing measurements.

**Bookmarks**

- Creating a bookmark from a concordance now opens a dedicated editor where you can set the bookmark's title and add free-form notes. The title is used as the label in the file manager.
- Bookmarks can now be created from annotation views: select an event on a focused layer and click the new bookmark button in the toolbar, or press ``Ctrl+B``. The selected event's text seeds the default title.
- Hovering over a bookmark in the file manager now displays a tooltip showing the file, the match (with KWIC context for concordance bookmarks, or the layer and time span for annotation-view bookmarks), and any notes you entered.

**Scripting**

- Fixed ``String::to_float()`` for a class of numeric strings that previously produced incorrect conversions or failed to parse.


0.9.0 (17/04/2026)
~~~~~~~~~~~~~~~~~~

This is a major release. Phonometrica has gained substantial new functionality for acoustic analysis, data exploration, and statistical modeling.

**General**

- New user interface based on Qt 6.
- Start view with quick-access buttons (Open Project, Add Files, New Annotation, Analyze Data, Documentation) and a recent projects list.
- Preferences dialog with three tabs (General, Measurement, Appearance): configure Praat path, default estimation method, query context settings, display precision, and monospaced font.
- IPA panel for inserting phonetic symbols into annotations and scripts.
- Output panel for script execution output, separate from the interactive console.
- Batch property editing: select multiple files in the file manager and edit their properties at once through the information panel, with a union property table showing coverage counts.
- File metadata (properties and descriptions) is now stored in the project file itself, instead of a separate SQLite database in the user's metadata folder, so that a project carries its metadata with it when it is copied or shared. Projects created with versions earlier than 0.9 cannot be opened.
- Context-sensitive help: each view has a Help button that links to the relevant documentation page.
- Research notes: create and edit rich-text notes (bold, italic, headings, lists) within your project, stored as HTML (``.phon-note``).
- Praat integration: configure the Praat path in preferences; "Open in Praat" from the file manager, annotation views, and concordance views; auto-detection of Praat on macOS and Windows.
- Bidirectional TextGrid ↔ native annotation conversion with property, description, and sound binding transfer.

**Sound visualization**

- Spectral slice (power spectrum): view the FFT and/or LPC spectral envelope at the cursor position; export to PNG, PDF, or SVG.
- Spectral moments: compute centre of gravity, spread, skewness, and kurtosis at the cursor position or within a selection.
- Plot export improvements: waveforms, spectrograms, pitch tracks, and other plots can be exported with Retina-quality rendering.

**Queries**

- New query relation types: *left alignment*, *right alignment*, *strict dominance*, *precedes*, and *follows*, in addition to the existing *alignment*, *dominance*, and *precedence*.
- **Formant queries**: extract formant measurements (F1–F5 and bandwidths) at the midpoint or as n-point averages; automatic formant selection using Weenink's method; on-the-fly ERB and Bark conversion.
- **Pitch queries**: extract pitch (F0) measurements using one of five algorithms (REAPER, Harvest, RAPT, SWIPE, Praat); semitone and ERB conversion.
- **Intensity queries**: extract intensity (dB) measurements at the midpoint or as n-point averages.
- **Spectral moments queries**: extract centre of gravity, spread, skewness, and kurtosis from the power spectrum; configurable window duration, window type, frequency range, and pre-emphasis.

**Concordance views**

- New concordance view with toolbar for playback, annotation viewing, bookmarking, editing, and CSV export.
- Set operations on concordances: union, intersection, and complement.
- Horizontal merge: add columns from another concordance or dataset.
- Column-level operations: rename, sort, recode (categorical), and transform (numeric).
- Filter bar: define filter rules on any column (text or numeric) with operators such as *equals*, *contains*, *matches regex*, *is one of*, comparison operators.
- Subset creation from filtered rows.
- Metric columns for outlier detection: z-score, modified z-score, Mahalanobis distance.
- Wide/long format toggle for n-point acoustic data.
- Scales menu for toggling ERB, Bark, and semitone columns.
- Vowel normalization: Lobanov, Nearey 1, Nearey 2, and Watt & Fabricius methods, accessible from concordance and dataset views.
- Target highlighting (bold red).
- Split view: option to open annotations beside the concordance.

**Dataset views**

- New dataset view for tabular data (CSV import).
- Same filtering, set operation, merge, recode, transform, and metric column features as concordance views.
- Column operations: rename, duplicate, move, delete.

**Statistical analysis**

- Analysis view: visual workspace for fitting, comparing, and diagnosing statistical models.
- Visual formula builder with right-click context menus on columns.
- Fixed-effects GLMs: Gaussian, binomial, Poisson, and negative binomial (NB2) regression.
- Beta regression (logit link) for proportion response variables.
- Student *t* regression (identity link) for robust estimation with heavy-tailed residuals; jointly estimates scale σ and degrees-of-freedom ν parameters.
- Mixed-effects models (LMM/GLMM): support for random intercepts and correlated random slopes; crossed random effects.
- Generalized additive models (GAM): support for penalized cubic regression splines, per-smooth GCV, by-variable smooths, EDF and F-statistics.
- Random intercepts and random slopes via ``s(group, bs=re)`` and ``s(group, by=x, bs=re)`` in GAMs.
- Model comparison: AIC/BIC table, pairwise likelihood ratio tests with automatic nestedness checking.
- Approximate Bayesian inference (INLA-style): data-dependent weakly informative priors, posterior summaries (mean, credible intervals, probability of direction), customizable priors.
- Bayesian model comparison: WAIC, PSIS-LOO-IC with Pareto *k* diagnostics, log Bayes factors.
- Estimated marginal means (EMMs) and pairwise contrasts with Holm/Bonferroni adjustment; emtrends mode for testing slopes across groups. Bayesian EMMs report credible intervals and probability of direction.
- Reference level setting for categorical variables.
- DHARMa-style simulation-based scaled residuals for all model families.
- Pseudo R² (Nakagawa & Schielzeth) for mixed-effects models.
- Diagnostic plots: residuals vs. fitted, Normal Q-Q, scaled residual plots with Kolmogorov–Smirnov, dispersion, and outlier tests.
- Exploratory data analysis (EDA): scatter plots, histograms with kernel density, grouped strip charts; confidence ellipses; formant chart mode (reversed axes); pooled means; regression lines; detachable plot window.
- Summary export to plain text, clipboard, and LaTeX.
- Analysis documents saved in XML format with full-precision coefficients.

**Column transformations**

- Transform dialog with real-time preview: apply mathematical formulas to create new numeric columns.
- Built-in phonetic scale functions: ``bark()``, ``erb()``, ``mel()``, ``st()``.
- Standard math functions: ``log()``, ``log10()``, ``log2()``, ``sqrt()``, ``abs()``, ``exp()``, ``pow()``, ``round()``, ``floor()``, ``ceil()``.

**Plugins**

- Plugin management from the GUI: install and uninstall plugins via the Plugins menu.
- Plugin actions appear as submenus in the Plugins menu.


0.8.0 (2020)
~~~~~~~~~~~~~

This is an internal development version that was not released publicly.

- new scripting engine
- faster hash table based on Robin Hood hashing
- save annotation in annotation view with ``Ctrl+S``


0.7.6 (18/05/2020)
~~~~~~~~~~~~~~~~~~~

- properties are now displayed in a table in the information panel
- better error reporting
- bug fixes

0.7.5 (09/11/2019)
~~~~~~~~~~~~~~~~~~~

- n-point average in formant analysis
- ability to remove rows in query views
- fix navigation with arrows in annotation views when some layers are hidden
- return empty label instead of crashing in formant analysis when intervals are misaligned
- ``get_selected_annotations()`` and ``get_selected_sounds()`` functions

0.7.4 (14/11/2019)
~~~~~~~~~~~~~~~~~~~

- robust sandwich variance estimator for Poisson regression
- fix project finalization when views are modified
- ``covrc()`` was renamed to ``cov()``
- ``Run script...`` is now in the ``Tools`` menu

0.7.3 (10/11/2019)
~~~~~~~~~~~~~~~~~~~

- ``poisson()`` function for Poisson regression
- negative numbers are now parsed correctly in ``String`` to ``Number`` conversion
- fix ``split()`` method in ``String`` type

0.7.2 (09/11/2019)
~~~~~~~~~~~~~~~~~~~

- ``lm()`` function for linear regression
- ``logit()`` function for logistic regression
- ``read_matrix()`` and ``write_matrix()`` functions to read/write a numeric array to/from a text file
- DFT now uses double precision
- ``slice()`` method to obtain a slice of an ``Array``

0.7.1 (07/11/2019)
~~~~~~~~~~~~~~~~~~~

- license is now GPL 3
- Gaussian window for spectrograms and LPC analysis
- improved LPC analysis
- experimental automatic formant selection using Weenink's method in formant queries

0.7.0 (05/11/2019)
~~~~~~~~~~~~~~~~~~~

- formant queries (``Analysis > Analyze formants...``)
- fix formant bandwidth estimation
- ``maximum bandwidth`` parameter in formant analysis
- fix path compression in project files

0.6.3 (02/11/2019)
~~~~~~~~~~~~~~~~~~~

- fix regression in ``report_formants()`` due to the new array indexing syntax
- documentation for the ``List`` type
- anchors are now only edited on the visible layers
- new statistical functions: ``covrc()`` (covariance) and ``corr()`` (Pearson's correlation coefficient)

0.6.2 (31/10/2019)
~~~~~~~~~~~~~~~~~~~

This release brings improvements to the scripting engine, statistical functions, and fixes a regression.

- new concatenation operator ``&``
- improved ``Array`` type
- the multiplication and division operators can now operate on two arrays, or on an array and a scalar value
- mathematical functions for numbers and arrays
- statistical functions: sum, mean, variance, standard deviation and hypothesis testing (chi-squared test, F-test, one-sample t-test, two sample independent t-test with or without equal variance)
- ``to_string()`` method for lists, arrays and objects
- comment/uncomment selection in script views
- bug fixes

0.6.1 (27/10/2019)
~~~~~~~~~~~~~~~~~~~

- improved LPC analysis
- scripting functions to convert between Hertz and bark, ERB units, mel and semitones (see :ref:`sound-type`). These functions accept a ``Number`` or an ``Array``.
- ``get_annotations()`` and ``get_sounds()`` now return a sorted list
- automatic indentation in script views

0.6.0 (25/10/2019)
~~~~~~~~~~~~~~~~~~~

This release brings more sound visualization and analysis options, as well as a number of enhancements and bug fixes.

- spectrogram in sound and annotation views
- LPC-based formant tracking
- waveform scaling using global, local or fixed magnitude
- intensity settings
- click on middle button (wheel) to zoom on the active selection
- user dialogs
- uninstall plugin (``Tools > uninstall plugin``)
- new resampler
- resample and/or convert sound to WAV, AIFF or FLAC
- Sound objects are now accessible from the scripting engine
- measure pitch, intensity and formants under the cursor
- show/hide layers in annotation views
- ``Export annotation(s) to plain text...`` (in ``File > Export``)
- updated documentation


0.5.2 (04/10/2019)
~~~~~~~~~~~~~~~~~~~

- new import dialog for metadata
- bug fixes


0.5.1 (29/09/2019)
~~~~~~~~~~~~~~~~~~~

-  new regular expression engine based on PCRE2
-  faster loading time for TextGrid annotations (~ 23%) thanks to the new regex engine


0.5.0 (27/09/2019)
~~~~~~~~~~~~~~~~~~~

-  new website at http://www.phonometrica-ling.org
-  create and edit annotations
-  scripting API to access the content of annotations
-  export metadata to CSV
-  bookmarks
-  fix initialization on Windows when the user's directory contains non-ASCII characters


0.4.1 (21/09/2019)
~~~~~~~~~~~~~~~~~~~

-  fix communication with Praat on Windows when the user's directory contains non-ASCII characters
-  better monospace font on Windows
-  improved preferences dialog


0.4.0 (20/09/2019)
~~~~~~~~~~~~~~~~~~~

This is the first functional version of Phonometrica. It brings the following features:

-  project management
-  native format for annotations based on annotation graphs
-  conversion between Praat TextGrids and Phonometrica annotations
-  typed properties (Boolean, numeric or textual)
-  query editor for single layer queries
-  query protocols
-  plugins


0.3.0 (30/08/2019)
~~~~~~~~~~~~~~~~~~~

-  initial implementation of annotation views


0.2.0 (17/03/2019)
~~~~~~~~~~~~~~~~~~~

-  project management, with support for metadata
-  script editor and scripting console
-  basic interaction with Praat
-  initial documentation
-  installers for Windows, macOS and Linux (Debian/Ubuntu)


0.1.0 (26/02/2019)
~~~~~~~~~~~~~~~~~~~

-  Scripting engine based on MuJS 1.0.5.


Phonometrica is partly based on Dolmen, developed and maintained by Julien Eychenne from 2010 to 2018. A python
proof-of-concept of Dolmen was sketched out in April/May 2010. Dolmen was a complete redesign of the PFC
platform (2006/2008), a concordancer implemented in Python and specifically written for the PFC project
(www.projet-pfc.net).
