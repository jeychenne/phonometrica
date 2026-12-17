.. _queries:

Queries
=======


Phonometrica offers a number of features to search through annotated corpora and extract acoustic measurements.
Query features are available in the **Analysis** menu.


.. _text-queries:

Text queries
------------

To run a new text query, click on ``Analysis > Find in annotations...`` or use
the shortcut ``Ctrl+Shift+F``. This opens the query editor, which lets you search
through all the annotations in your corpus.

The editor has two columns. On the left, you say what to search for (and, for acoustic queries, how to measure
it); on the right, you choose which files to search in. Each column scrolls on its own.

Files
~~~~~

The ``Annotations`` section, at the top of the right column, lists the annotation files of the project. You can
check files individually to restrict your query, or leave all files unchecked to search in all annotation files.

Search constraints
~~~~~~~~~~~~~~~~~~

The ``Search constraints`` section allows you to enter the text to search for. Each row is a **search constraint**.

Before the search field, the ``Layer`` field lets you choose the **layer** you want to search in. If it is
left empty (or set to ``0``), Phonometrica will search in all layers of the selected files. You can restrict
the search to a particular layer by typing its index. Alternatively, you can type a **layer name pattern**
(a regular expression): Phonometrica will then search in any layer whose name matches the pattern.

The selector next to the layer field sets how the search text is matched against the labels: ``equals``
(the whole label must be identical to the text), ``contains`` (the default: the text appears anywhere in the
label) or ``matches`` (the text is a regular expression). The search is case-insensitive by default. To
perform a case-sensitive search, check the ``Aa`` box.

Concordances from a simple query follow the **KWIC** (Key Word In Context) model, which means that a match
is extracted along with its left and right context. The length of the context window can be adjusted in the
preferences. When the context window extends beyond a single event, Phonometrica joins text from adjacent
events using a separator (one space by default, configurable in the ``Separator`` field).


Metadata filters
~~~~~~~~~~~~~~~~

If your project has properties, the ``File properties`` section of the right column has a filter for each
property category, one below the other: a list of checkboxes for a text property, a comparison for a numeric
property, and a choice of *true* or *false* for a Boolean property. The search engine filters files based on the
conditions you specify:

- **Within** a category, Phonometrica uses the Boolean **OR** operator: a file matches if it has any of the checked labels.
- **Across** categories, Phonometrica uses the Boolean **AND** operator: a file must match all categories.

The ``Description`` filter, at the top of the ``Annotations`` section, filters files based on their
**description** (including or excluding files that contain a specific string, or match a pattern).


Saving and editing queries
~~~~~~~~~~~~~~~~~~~~~~~~~~

You can **save** a query for later reuse using the ``Save`` or ``Save as...`` buttons in the query editor.
Saved queries are stored as ``.phon-query`` files and appear in the project tree. To re-run or modify a
saved query, use ``Analysis > Edit last query...`` (``Ctrl+L``) or double-click on the query in the
project tree.

A query made with a coding protocol opens in the protocol's form again, with the values you checked in each field, the
name of the query, its file filters and its context: with ``Edit last query...``, and also when it was saved and you
double-click it in the project tree. The query file records the protocol's name and file: if the protocol cannot be
found (its plugin is not installed on another computer, for instance), the query opens in the text query editor, with
the regular expression that the protocol produced.

.. _protocol-queries:

Searching with a coding protocol
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

A :ref:`coding protocol <applying-coding-protocols>` describes a coding scheme, such as the schwa coding of the PFC
project. Searching with a protocol opens a form in which you tick the values you are looking for in each field of the
code, instead of writing a regular expression. ``Analysis > Find with coding protocol`` lists the protocols of the
project, then those of the installed plugins; ``Browse...`` opens a protocol file that is not in the project.

Coding protocols are stored in ``.phon-protocol`` files. Add them to a project like any other file: they are listed
in the ``Queries`` folder of the file manager, next to the queries, and a protocol saved from the protocol builder is
added there automatically. Double-click a protocol to search with it; choose ``Edit protocol...`` in its right-click
menu to change it in the protocol builder. A project that you share thus carries the protocols its queries were made
with.


.. _complex-queries:

Complex queries
---------------

A simple query searches for a pattern in one event (interval or instant) at a time. Sometimes, however,
you need to match text in several events **simultaneously** — for instance, to find a word on one layer
that is aligned with a particular part-of-speech tag on another layer. This is called a *complex query*.

Building a complex query
~~~~~~~~~~~~~~~~~~~~~~~~

Below the search constraints, two buttons (``+`` and ``-``) add a constraint at the end of the list and remove
the last one. Any query with more than one constraint is a complex query.

Each constraint except the first starts with a selector that specifies the **relation** between the previous
constraint and this one. Constraints are numbered (``#1``, ``#2``...) in the order in which they are applied:
each constraint filters the matches of the previous one.

To edit a complex query, use the ``⋮`` menu at the end of each constraint: it can **insert** a new constraint
above or below, **duplicate** the constraint, **move** it up or down, or **remove** it. You can also drag a
constraint by its handle (``⠿``, on the left) to a new position, or use the keyboard in the constraint that
has the focus: ``Alt+Up`` and ``Alt+Down`` move it, ``Alt+Insert`` inserts a new constraint below it and
``Alt+Delete`` removes it. A constraint keeps its relation when it is moved, and the **reference
constraint**, which selects the constraint used for context extraction and acoustic measurements, follows the
constraint it designates. Note that moving or inserting a constraint
changes the constraint that the next one relates to.

Phonometrica supports the following relations:


Alignment
^^^^^^^^^

Two events are **aligned** if they are on different layers and their start and end times coincide.

*Example*: to extract all nouns from a corpus with a word layer (layer 1) and a POS layer (layer 2) that
is aligned with the word layer: set ``NOUN`` as the search pattern for layer 1, choose ``is aligned with``,
set ``.+`` as the pattern for layer 2, and choose layer 2 as the display layer. Phonometrica will return
the words on layer 2 that are exactly aligned with a ``NOUN`` item on layer 1.


Left alignment
^^^^^^^^^^^^^^

Two events are **left-aligned** if they share their start time but not necessarily their
end time. This is useful for hierarchical structures where a larger unit starts at the same point
as a smaller unit.


Right alignment
^^^^^^^^^^^^^^^

Two events are **right-aligned** if they share their end time. This is the mirror of
left alignment.


Dominance
^^^^^^^^^

An event *a* **dominates** an event *b* if *a* and *b* are on different layers, the start time of *b*
is greater than or equal to that of *a*, and the end time of *b* is less than or equal to that of
*a*. Dominance relations encode hierarchical structures — for instance, a word dominating the syllables
it contains.


Strict dominance
^^^^^^^^^^^^^^^^

**Strict dominance** is like dominance, but requires that the times are *strictly* contained: the
start and end of the dominated event must fall strictly within those of the dominating event (not coinciding
with either of them). This is useful when you want to exclude cases where the inner event spans the
entire outer event.


Overlap
^^^^^^^

Two events on different layers **overlap** if they share a stretch of time of non-zero length: each one
starts before the other ends. Unlike dominance, either event may extend beyond the other on one or both
sides, so overlap includes dominance and alignment as special cases. Events that merely touch (one ends
exactly where the other starts) do not overlap. An instant overlaps an interval if it falls strictly
inside it; two instants never overlap.

*Example*: to find the syllables that are in contact with a laughter annotation, even if the laughter
starts or ends in the middle of a syllable, search for the laughter label on one layer and choose
``overlaps with`` for the syllable layer.


Precedence (precedes)
^^^^^^^^^^^^^^^^^^^^^

Two events are in a **precedence** relation if the first one immediately precedes the second on the same
layer (i.e. the end time of the first event equals the start time of the second). You can chain
multiple constraints with this relation to search for sequences of events.

*Example*: to find all ``DET + NOUN`` sequences on a POS layer (layer 1), with the result displayed from
a word layer (layer 2): set ``DET`` for the first constraint on layer 1, choose ``precedes``, and set
``NOUN`` for the second constraint on layer 1. The display layer should be set to layer 2. Phonometrica
will return the concatenated words from layer 2 that span the matched sequence on layer 1.


Subsequence (follows)
^^^^^^^^^^^^^^^^^^^^^

The **follows** relation is the reverse of precedence: the first event immediately follows the second.


Display layer
~~~~~~~~~~~~~

Complex queries do not use the KWIC model. Instead, you choose a **display layer** at the top of the
search editor. The text displayed in the result is the concatenation of all events on the display layer
within the time span defined by the matched constraints.


.. _acoustic-queries:

Acoustic queries
----------------

In addition to text queries, Phonometrica can extract acoustic measurements from your corpus. Acoustic queries
combine the text search infrastructure (constraints, metadata filters, file selection) with acoustic analysis
algorithms. The results are displayed in a concordance view with additional measurement columns.

All acoustic queries require that the annotation files being searched are bound to sound files.


.. _measurement-points:

Measurement points
~~~~~~~~~~~~~~~~~~

Formant, pitch, intensity and spectral shape queries share a **Measurement** setting, which decides where in
each matched event the measurements are taken:

- **Midpoint**: a single measurement at the temporal midpoint of the event.
- **N-point (%)**: one measurement at each of the percentages you list, separated by spaces (e.g. ``25 50 75``
  measures at a quarter, half and three quarters of the event's duration). Every match has the same number of
  points, so the results can be shown in **wide format** (one row per match, one group of columns per point, with
  an optional **average** of the points) or in **long format** (one row per point). You choose the format in the
  query editor and can switch between the two later from the concordance's Display settings menu.
- **Every (ms)**: measurements at a fixed interval, set in milliseconds (**5 ms** by default). Longer events get
  more points than shorter ones, so the number of points varies from one match to the next: the results are
  **always in long format**, and the wide/long toggle is not available for these concordances.

With **Every (ms)**, the points are spaced by exactly the step you set and **centred** in the event: an event of
duration *d* gets *d* / step points (rounded down), and the first and last points are at least half a step away from the start and
end of the event. For instance, a 102 ms vowel measured every 10 ms gets 10 points, the first one 6 ms after the start of
the vowel and the last one 6 ms before its end. An event shorter than one step gets a single point, at its midpoint,
so that no match disappears from the results. This step is unrelated to the **Time step** setting of pitch and
intensity analysis, which is the resolution of the analysis itself.

In long format, each row describes one point and starts with three columns:

- **Step**: the number of the point within its match, starting at 1.
- **Time (normalized)**: the position of the point in the event, from 0 (start) to 1 (end).
- **Time**: the absolute time of the point in seconds, when **Add measurement time** is checked.

They are followed by the measurements at that point. Values that apply to the whole match, such as the LPC
parameters chosen by automatic formant analysis or the parameters set by a per-property override, are repeated on
every row of the match.


Formant queries
~~~~~~~~~~~~~~~

To run a formant query, click on ``Analysis > Measure formants...``. The formant query editor extends the
text query editor with a panel for formant analysis settings:

- **Number of formants**: the maximum number of formants to extract (typically 3 or 4).
- **Maximum frequency**: the highest frequency below which formants are expected (e.g. 5000 Hz for male
  voices, 5500 Hz for female voices).
- **Window length**: the duration of the LPC analysis window (in seconds).
- **LPC order**: the number of prediction coefficients. By default, Phonometrica uses 2 × *number of formants* + 2.

Formant values are measured at the **midpoint** of the matched event, at **n points** given as percentages of
its duration, or **every n milliseconds** (see :ref:`measurement-points`).

.. _automatic-formants:

**Automatic parameter selection.** The analysis settings that suit a token depend on the speaker and on the vowel,
and a wrong maximum frequency typically makes LPC merge two formants or split one. In **Semi-parametric
(automatic)** mode, Phonometrica analyses each match with a range of settings and keeps the best analysis. The
settings are chosen once for each match, over the whole event, and all the measurement points of the match use them.
The selected **Max freq** and **LPC order** are added to the concordance for each match.

Phonometrica selects the settings with a reimplementation of Santiago Barreda's **Fast Track** method [BAR2021]_.
The event is analysed with Burg's method (5.5 formants, i.e. LPC order 11, frames every 2 ms) at several maximum
frequencies evenly spaced over the range: *Steps* sets how many. In each analysis, the track of each formant is
fitted with a smooth curve, a constant plus *Coefficients* cosine terms, and the analysis whose tracks stay closest
to their smooth curves (the smallest sum, over formants, of the mean absolute deviation in Hz) wins. As in Fast
Track, analyses that are implausible are ruled out: an F3 below 2000 Hz when F1 and F2 are less than 500 Hz apart
and, when 4 formants are measured, an F4 below 2900 Hz or within 500 Hz of F3 while F1 and F2 are less than 1500 Hz
apart. The selection uses the first 3 formants, or 4 if you measure 4 or more.

The **Range** menu fills in the range of maximum frequencies with Barreda's recommendations: 4500–6500 Hz for
speakers taller than 5'8" (173 cm), 5000–7000 Hz between 5'0" and 5'8" (152–173 cm), and 5500–7500 Hz for shorter
speakers and children. The default is the middle range, 5000–7000 Hz. **Values** chooses what is measured: *Smooth
tracks* (the default, as in Fast Track) reads the formants from the fitted curves of the winning analysis, while
*Raw LPC values* measures them with the winning maximum frequency. Bandwidths are always raw LPC values. Frames are
placed from the start to the end of the event, as Fast Track does on vowels extracted with its default 25 ms buffer.

.. note:: **Choosing the range of maximum frequencies**

   The range is the setting that matters most for the quality of the results, and a wider range is **not** safer.
   It must include the right analysis for each token, but it should exclude analyses that are badly wrong: with a
   maximum frequency much too low or much too high for a voice, LPC can produce formant tracks that are perfectly
   smooth, and that look like another vowel produced by another type of speaker. Since Fast Track judges analyses
   by their smoothness, it cannot tell such an analysis from the right one. Barreda (2021) warns that "maximum-formant
   settings that are very inappropriate for a given sound can result in analyses that are extremely inaccurate, and
   yet very difficult to distinguish from a good formant-track". In his evaluation on the vowels of Hillenbrand et al.
   (1995), using one range for adult men (4800–6600 Hz) and another for the other speakers (5500–7300 Hz), instead of
   4800–7300 Hz for everyone, substantially reduced the errors [BAR2021]_.

   Barreda's advice, from the paper and from the `Fast Track wiki
   <https://github.com/santiagobarreda/FastTrack/wiki/Getting-a-good-analysis>`_:

   - Choose the range from the speaker's size, which determines the length of the vocal tract, using the presets of
     the **Range** menu. They correspond roughly to adult men, adult women (and teenagers), and children, but it is
     height rather than sex that matters: men and women of the same height need about the same range. There is a lot
     of variation within each group, so individual voices may need adjustments.
   - When a corpus contains different types of speakers, do not use one wide range for all of them. Give each group,
     or each speaker if you have enough tokens per speaker, its own range with **Adjust maximum frequency by
     property** (for instance with a property recording the speaker's sex, height or name).
   - Check the results speaker by speaker. The **Max freq** column of the concordance shows the maximum frequency
     selected for each match. If wrong measurements often come with the lowest maximum frequencies of the range, the
     range should be raised; if they often come with the highest ones, it should be lowered.

     Phonometrica helps with this check: after a Fast Track query, it lists the files (assuming one speaker per
     file) in which at least 5 matches were measured and at least a quarter of them got the lowest, or the highest,
     maximum frequency of their range. Such a pile-up suggests that the range does not suit the speaker. Look at
     these matches: if their formants are wrong, the range reaches too far in that direction and should be moved
     away from it; if they look right, the best value may lie beyond the range, which should be extended in that
     direction.
   - High front vowels, whose F3 and F4 are high, tend to need higher maximum frequencies than other vowels.

   Studies that use Fast Track typically report Barreda's ranges by sex (4500–6500 Hz for men and 5000–7000 Hz for
   women) or the ranges of his paper (4800–6600 Hz for men), with the tracks checked and the range adjusted for
   individual speakers when needed.

When **parameter overrides** by property are enabled (for instance by speaker gender), the range of maximum
frequencies can be set separately for each level of the property, which is how Fast Track is meant to be used when
speakers differ in size.

Optionally, you can include **bandwidth** columns in the output. Formant values stored in Hertz can be
converted to **ERB** or **Bark** scales on the fly using the Scales menu in the concordance toolbar
(see :ref:`concordance-view`).


Pitch queries
~~~~~~~~~~~~~

To run a pitch query, click on ``Analysis > Measure pitch...``. The pitch query editor adds a panel for
pitch analysis settings:

- **Algorithm**: Phonometrica supports five pitch tracking algorithms: **Praat (raw autocorrelation)** [BOE1993]_
  (the default), **Harvest** [MOR2017]_, **RAPT** [TAL1995]_, **REAPER** [TAL2014]_, and **SWIPE** [CAM2007]_.
  Harvest, RAPT, REAPER and SWIPE are provided by the Speech Signal Processing Toolkit (SPTK); Praat is a dedicated
  port of the algorithm used by the eponymous program. See :ref:`sound-view` for references. The Praat algorithm
  is also the engine used internally for voice quality analysis (see :ref:`voice-report`), so F0 and
  jitter/shimmer measurements on the same interval are always derived from a single, consistent set of voicing
  decisions.
- **Minimum pitch** and **Maximum pitch**: the expected pitch range.
- **Voicing threshold**: sensitivity to voicing detection. The valid range and default value depend on the
  selected algorithm (for example, 0.0–1.0 with default 0.45 for Praat, 0.2–0.5 with default 0.3 for SWIPE,
  −0.5–1.6 with default 0.9 for REAPER); the editor updates the default automatically when you change algorithm.
- **Time step**: determines the temporal resolution of the pitch track.

When **Praat** is selected, four additional parameters are revealed, corresponding to Praat's ``To Pitch (ac)`` command:

- **Silence threshold** (default 0.03): frames below this relative amplitude are treated as silent.
- **Octave cost** (default 0.01): favors higher-frequency candidates during path selection.
- **Octave-jump cost** (default 0.35): penalty for an octave jump between adjacent frames.
- **Voiced/unvoiced cost** (default 0.14): penalty for a voiced↔unvoiced transition.

Like formant queries, pitch can be measured at the midpoint, at n points, or every n milliseconds (see
:ref:`measurement-points`). Pitch values in Hertz can be converted to **semitones** (relative to a reference) or
to **ERB rate** via the Scales menu.


.. _intensity-queries:

Intensity queries
~~~~~~~~~~~~~~~~~

To run an intensity query, click on ``Analysis > Measure intensity...``. Intensity is computed as in Praat's
``To Intensity...``. The query editor adds a **Minimum pitch** setting, which sets the analysis window (6.4 /
*minimum pitch* seconds): lower values give smoother values, but should not exceed the lowest pitch of the voices you
measure. A new query starts from the minimum pitch of the intensity settings (75 Hz by default), so that its values
match the intensity track shown in sound and annotation views. To compare with Praat's ``To Intensity...`` command,
whose default is 100 Hz, set the same value in both. The setting is saved with the query; queries saved by
Phonometrica 0.9.11 or earlier use 75 Hz.

Intensity can be measured at the midpoint, at n points, or every n milliseconds (see :ref:`measurement-points`).


Spectral shape queries
~~~~~~~~~~~~~~~~~~~~~~

**Spectral shape** queries measure the shape of the spectral distribution: the four spectral moments, widely used in
phonetics for the analysis of fricatives and other obstruents, and spectral flatness, which tells noise from
harmonic structure. To run a spectral shape query, click on ``Analysis > Measure spectral shape...``.

Phonometrica computes four spectral moments from the power spectrum, treating the spectrum as a
probability distribution over frequency:

- **Centre of gravity** (COG, 1st moment): the mean frequency, weighted by spectral power.
- **Spread** (2nd moment): the standard deviation of the distribution, reflecting how dispersed
  the energy is around the COG.
- **Skewness** (3rd moment): the asymmetry of the distribution. Positive skewness indicates more
  energy below the COG; negative skewness indicates more energy above it.
- **Kurtosis** (4th moment, excess): the peakedness of the distribution relative to a Gaussian.
  Positive kurtosis indicates a sharper spectral peak; negative kurtosis indicates a flatter distribution.

It also computes **spectral flatness** (also known as Wiener entropy), the ratio of the geometric mean to the
arithmetic mean of the power in the frequency range. The ratio lies between 0 and 1, and is 1 for a perfectly flat
spectrum; it decreases as the energy concentrates in fewer frequencies: noise (frication, aspiration) scores close to
1, whereas harmonics and formants (vowels, approximants) score much lower. It is useful, for instance, to distinguish
fricative from approximant realisations of a consonant. Flatness can be reported in two ways:

- **in dB** (the default): 10 log\ :sub:`10` of the ratio, from 0 dB down. Voiced sounds, whose ratios are crowded
  near 0, are spread out on this scale, which suits a linear (Gaussian) model.
- **as a ratio**, between 0 and 1, for instance for a beta regression (``"beta"`` family of :func:`fit`).

In bioacoustics (e.g. Sound Analysis Pro), *Wiener entropy* often denotes the natural logarithm of the ratio, which is
the value in dB divided by 4.343. Two properties should be kept in mind:

- The spectrum of a single window is a noisy estimate: even for perfect white noise, each frequency bin fluctuates
  around the true level, and the expected flatness of one window is about -2.5 dB (a ratio of 0.56) rather than 0 dB. Averaging several
  frames (see **Frames** below) brings it closer to 0 dB. Values are therefore comparable only when they were measured
  with the same settings.
- When the signal is weak, the spectrum is dominated by background noise, which is flat: a faint approximant may
  then look like a fricative. Consider checking the intensity of such tokens.

The spectral shape query editor extends the text query editor with a panel for analysis settings:

- **Window duration**: the length of the analysis window (in seconds). The default is 25 ms, which
  is typical for fricative analysis.
- **Window type**: the shape of the window function applied before the FFT (Gaussian by default).
- **Frames**: the number of analysis windows whose power spectra are averaged (Welch's method). The windows overlap
  by half and are centred together on the measurement point, so that *n* frames span *window* × (*n* + 1) / 2: with
  a 25 ms window, 3 frames span 50 ms. Averaging makes all the measures less noisy, flatness in particular, at the
  cost of a longer stretch of signal. The default, 1, is a single window.
- **Keep frames inside the interval** (on by default): the frames never extend beyond the matched interval. When a
  measurement point is too close to a boundary of the interval, the frames are moved inside the interval (the measure
  time reported is that of the point). An interval shorter than the frames (*window* × (*n* + 1) / 2) is not measured
  and its values are missing; a message says how many intervals were too short. Off, the frames are always centred on
  the measurement point and include the neighbouring sounds when they extend beyond the interval, as in queries saved
  by earlier versions. The number of frames and the window stay the same for every interval: with fewer frames,
  flatness is biased downwards (see above), and with shorter windows the frequency resolution changes, so that short
  intervals would differ from long ones for that reason alone.
- **Min frequency** and **Max frequency**: the frequency range over which the moments are computed.
  By default, the full range from 0 Hz to the Nyquist frequency is used. You can restrict the range
  to focus on a particular spectral region (e.g. 1000–11025 Hz to exclude low-frequency voicing energy).
- **Pre-emphasis**: a 6 dB/octave high-pass filter that compensates for the spectral tilt of voiced
  sounds. Enabled by default with a threshold of 50 Hz. Pre-emphasis changes the shape of the spectrum, and thus
  flatness too: white noise is no longer flat once pre-emphasised.
- **Output**: checkboxes let you select which measures to include in the concordance: COG, Spread, Skewness,
  Kurtosis and Flatness. All five are enabled by default. Next to Flatness, choose its scale: **dB** (the default)
  or **ratio (0-1)**. Queries saved by earlier versions, which had no flatness, keep their columns.

Like other acoustic queries, spectral shape can be measured at the **midpoint** of the matched event,
at **n points** given as percentages, or **every n milliseconds** (see :ref:`measurement-points`).


.. _voice-quality-queries:

Voice quality queries
~~~~~~~~~~~~~~~~~~~~~

**Voice quality** measures characterise glottal-source perturbation and noise — jitter (period
perturbation), shimmer (amplitude perturbation), harmonics-to-noise ratio, and the spectral balance
of the first two harmonics (H1–H2). They are widely used
in phoniatric and clinical work as well as in studies of voice register, breathiness, and creak.
To run a voice quality query, click on ``Analysis > Measure voice quality...``.

The kernel is the same one that powers the interactive *Voice report* (``F9`` in the sound view) and
the :func:`get_voice_report` scripting function — a single Praat-style autocorrelation pitch
tracker [BOE1993]_ pass drives pulse derivation (Praat's ``Sound & Pitch: To PointProcess (cc)``
algorithm), the jitter and shimmer families, the voicing fraction, mean F0, and HNR. Reported
values match Praat's "Voice report" for cross-checking, except the voicing fraction, which is that of the
pitch contour. See :ref:`voice-report` for the definition of each measure and the filtering rules
(out-of-range periods, 1.3× period-ratio cap, 1.6× amplitude-ratio cap for shimmer).

The voice quality query editor extends the text query editor with one analysis settings panel:

- **F0 range** (default 75–600 Hz): bounds the pitch tracker's periodicity search and the period filter
  applied to jitter and shimmer aggregates. Narrow the range for higher- or lower-pitched material.
- **Measurements**: 17 checkboxes split into three logical columns — *pulses, voicing, F0 and
  harmonics* (number of pulses, voicing fraction as a percentage, mean period in ms, mean F0 in Hz,
  H1–H2 and H1*–H2* in dB), *jitter family* (local, local absolute in µs, RAP, PPQ5, DDP, all as
  percentages except the absolute), and *shimmer family + HNR* (local, local in dB, APQ3, APQ5,
  APQ11, HNR in dB).
- **Formants for H1*–H2*** (ceiling in Hz, LPC order, window in seconds): the formant analysis that
  gives F1 and F2 for the correction of H1*–H2*. A new query starts from your formant settings; the
  values are saved with the query, so that it gives the same results whatever your settings are when
  it is run again. The row is only active when H1*–H2* is checked.

Three preset buttons sit below the grid:

- **Select essentials**: checks the most commonly reported measures — *Number of pulses*, *Voicing*,
  *Mean F0*, *Jitter local*, *Shimmer local*, and *HNR*. This is the default when the dialog opens.
- **Select all**: checks all 17 measures.
- **Select none**: unchecks them all, so that you can pick just the few you need.

**H1–H2** is the difference between the amplitudes of the first two harmonics, and **H1*–H2*** the
same difference corrected for the boost of F1 and F2, which makes vowels comparable (see :ref:`h1h2`
for how they are measured, and how they compare with Praat's). In a query, both are averaged over
the voiced frames of the matched interval, taken every 10 ms, keeping only the frames whose analysis
window lies inside the interval; the pitch tracker uses the query's F0 range, including the values
of a per-property override. They are off by default. When only H1–H2 and H1*–H2* are selected, the
voice report is not computed at all, which makes the query faster.

Unlike formant, pitch, intensity, and spectral shape queries, voice quality is **always measured
over the entire matched interval** — there is no midpoint, n-point or fixed-step option. Jitter, shimmer, and HNR
all require a span of samples wide enough to detect multiple glottal pulses; a single time-point makes
no sense for these measures.

For the same reason, voice quality queries cannot measure **instant** annotations (targets where
``start_time == end_time``). When a query produces one or more matches whose reference target is an
instant, Phonometrica leaves the corresponding measurement cells blank and shows a single warning
dialog after the search completes, reporting the number of skipped matches. The non-instant matches
in the same batch are unaffected.

Each measurement is stored in the concordance in the same unit shown in the GUI Voice report
(milliseconds for period, percent for the relative jitter and shimmer measures and voicing fraction,
microseconds for absolute jitter, decibels for ``Shimmer (dB)`` and HNR, Hz for mean F0, and an
integer for the pulse count), so a CSV export is immediately readable without per-column unit
conversion. Column headers in the concordance mirror Praat's naming: ``Pulses``, ``Voicing(%)``,
``Period(ms)``, ``F0(Hz)``, ``Jitter(%)``, ``Jitter(µs)``, ``RAP(%)``, ``PPQ5(%)``, ``DDP(%)``,
``Shimmer(%)``, ``Shimmer(dB)``, ``APQ3(%)``, ``APQ5(%)``, ``APQ11(%)``, ``HNR(dB)``, followed by
``H1-H2(dB)`` and ``H1*-H2*(dB)`` when they are selected.


References
----------

.. [BIR2001] Bird, Steven & Mark Liberman. 2001. A Formal Framework for Linguistic Annotation. *Speech Communication* 33(1–2). 23–60.

.. [CAM2007] Camacho, Arturo. 2007. SWIPE: A sawtooth waveform inspired pitch estimator for speech and music. PhD dissertation, University of Florida Gainesville.

.. [BOE1993] Boersma, Paul. 1993. Accurate short-term analysis of the fundamental frequency and the harmonics-to-noise ratio of a sampled sound. *Proceedings of the Institute of Phonetic Sciences, University of Amsterdam* 17. 97–110.

.. [MOR2017] Morise, Masanori. 2017. Harvest: A high-performance fundamental frequency estimator from speech signals. *Proceedings of INTERSPEECH 2017*, 2321–2325.

.. [TAL1995] Talkin, David. 1995. A robust algorithm for pitch tracking (RAPT). In W. B. Kleijn & K. K. Paliwal (eds.), *Speech Coding and Synthesis*, 495–518. Amsterdam: Elsevier.

.. [TAL2014] Talkin, David. 2014. REAPER: Robust Epoch And Pitch EstimatoR. Software, Google. https://github.com/google/REAPER.

.. [BAR2021] Barreda, Santiago. 2021. Fast Track: fast (nearly) automatic formant-tracking using Praat. *Linguistics Vanguard* 7(1). https://doi.org/10.1515/lingvan-2020-0051. Software: https://github.com/santiagobarreda/FastTrack.

.. [WEE2015] Weenink, David. 2015. Improved formant frequency measurements of short segments. *Proceedings of the 18th International Congress of Phonetic Sciences*. Glasgow: University of Glasgow.
