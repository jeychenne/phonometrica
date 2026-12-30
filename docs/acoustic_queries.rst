.. title:: Automatic measurement of formants, pitch and voice quality
.. meta::
   :description: Measure the formants, pitch, intensity, spectral shape or voice quality of all the vowels or words of a corpus with a single query.

.. _acoustic-queries:

Acoustic queries
================

An acoustic query searches the annotations as a :ref:`text query <text-queries>` does, and measures the signal of each match. The
measurements are added as columns to the concordance. There are five kinds of acoustic queries, in the **Analysis** menu:

.. list-table::
   :header-rows: 1
   :widths: 34 66

   * - Command
     - Measurements
   * - **Measure formants...**
     - The frequencies of the formants, and optionally their bandwidths
   * - **Measure pitch...**
     - The fundamental frequency (f0)
   * - **Measure intensity...**
     - The intensity, in dB
   * - **Measure spectral shape...**
     - The spectral moments and the spectral flatness
   * - **Measure voice quality...**
     - Jitter, shimmer, the harmonics-to-noise ratio and H1–H2

1. Choose a command, and describe the events that you want to measure as in a text query.
2. Adjust the settings of the analysis.
3. Choose the points at which the signal is measured.
4. Click **Search**.

The annotations must be associated with a sound (see :ref:`sound_annot`). If the query has several constraints, the **reference constraint** determines the
event that is measured.

A query has its own settings, which are saved with it, so that it yields the same results if you run it again. In particular, the pitch range and the
settings of the formants are not those of the **Signal** tab of the :ref:`inspector <inspector>`: if you adjusted the pitch range to a speaker in this tab, enter it in the query too.

.. screenshot:: query-formants
   :alt: The query editor with the settings of the formant analysis

   A formant query, in which the settings are adjusted automatically to each vowel.

.. _measurement-points:

Measurement points
------------------

Except for voice quality, which is always measured over the whole event, you can choose the points at which the event is measured:

- **Midpoint**: a single measurement in the middle of the event.
- **N-point (%)**: measurements at given percentages of the duration of the event. For example, ``25 50 75`` measures it at a quarter, half and
  three quarters of its duration.
- **Every (ms)**: measurements at regular intervals, every 5 ms by default. The number of points depends on the duration of the event.

With several points, the concordance has two possible formats:

- In **wide** format, each match has one row, and there is a group of columns for each point. You can also add the average of the points.
- In **long** format, each point has its own row. The column **Step** indicates the number of the point, and **Time (normalized)** its position in the event,
  from 0 to 1. This is the format that statistical models of trajectories require (see :ref:`stat-generalized-additive-models`).

With percentages, you can switch from one format to the other in the **Display** menu of the concordance. Measurements at regular intervals are always
in long format. **Add measurement time** adds the time of each point in the file.

.. note::

   Points at regular intervals are centered in the event: a vowel of 102 ms that is measured every 10 ms has 10 points, from 6 ms after its start to 6 ms
   before its end. An event that is shorter than the interval is measured at its midpoint.

.. _setting-by-speaker:

Settings adjusted to the speakers
---------------------------------

The appropriate settings often depend on the speaker. If the annotations of your project have a :ref:`property <properties>` that identifies the speakers, or groups of
speakers such as men and women, you can enter different settings for each value of this property, within the same query: open the section **Adjust maximum frequency by
property** (formants), **Adjust pitch range by property** (pitch) or **Adjust F0 range by property** (voice quality). An empty cell means that the general setting is
used. The setting of each match can be displayed in the concordance. The same settings are available in a script (see :ref:`query-overrides`).

.. _formant-queries:

Formants
--------

In the mode **Manual**, all the events are analyzed with the same settings, which you choose yourself:

- **Number of formants**: the number of formants that you want to measure, usually 3 or 4.
- **Max frequency**: the upper limit of the analysis, for example 5000 Hz for a male voice and 5500 Hz for a female voice.
- **LPC order**: the number of prediction coefficients. As a rule, it is twice the expected number of formants below the maximum frequency.
- **Window size**: the duration of the analysis window (25 ms by default).

You can add the bandwidths of the formants, and their values in ERB or in Bark.

.. _automatic-formants:

Semi-automatic settings
~~~~~~~~~~~~~~~~~~~~~~~

No single maximum frequency is suitable for all speakers and all vowels: if it is wrong, the analysis tends to produce tracking errors, such as merging two formants or missing one. In the mode
**Semi-automatic (Fast Track)**, you choose a range of maximum frequencies. Phonometrica then analyzes each event with several frequencies of this range and selects the one that yields the smoothest formant tracks. This is
the method of Fast Track [BAR2021]_. The maximum frequency that was selected is added to the concordance.

- **Range** determines the range of maximum frequencies according to the size of the speaker.
- **Steps** is the number of maximum frequencies that are compared.
- **Coefficients** determines the flexibility of the curves that are fitted to the tracks. Higher values follow faster movements.
- **Values** determines the values that are reported: those of the fitted curves (**Smooth tracks**) or those of the selected analysis (**Raw LPC values**).

The settings are selected once for each event, and apply to all its measurement points.

.. _formant-range:

Range of maximum frequencies
~~~~~~~~~~~~~~~~~~~~~~~~~~~~

The range is the most important setting, and a wider range is not safer. If the maximum frequency is far too low or too high for a voice, the tracks can be perfectly
smooth and nevertheless wrong. In Barreda's evaluation, using two different ranges for men and for the other speakers yielded substantially fewer errors than
a single wide range [BAR2021]_. We therefore recommend the following procedure:

1. Choose the range according to the height of the speakers: 4500–6500 Hz above 173 cm, 5000–7000 Hz between 152 and 173 cm, and 5500–7500 Hz for shorter
   speakers and children.
2. If the speakers differ in height, give each group its own range (see :ref:`setting-by-speaker`).
3. Check the results of each speaker, in particular the plot of F1 and F2 and the column **Max freq**. If many matches in a file have the lowest or the highest
   frequency of the range, Phonometrica displays a warning after the query. If these formants are wrong, move the range away from this limit. If
   they are correct, extend the range in this direction.
4. In a publication, report the ranges that you used.

High front vowels tend to require higher maximum frequencies than the others. The `wiki of Fast Track
<https://github.com/santiagobarreda/FastTrack/wiki/Getting-a-good-analysis>`_ contains further advice.

Calculation
~~~~~~~~~~~

The event is analyzed with Burg's method (5.5 formants, i.e. an LPC order of 11, with a frame every 2 ms) at each maximum frequency. Each track is modeled by a constant and a
sum of cosines, and the selected analysis is the one with the smallest total mean absolute deviation, in Hz, from these curves. The comparison is based on the first three
formants, or on four if you measure at least four.

As in Fast Track, implausible analyses are excluded: those in which F3 is below 2000 Hz although F1 and F2 are less than 500 Hz apart and, if four formants are measured,
those in which F4 is below 2900 Hz, and those in which F4 is less than 500 Hz from F3 although F1 and F2 are less than 1500 Hz apart. Bandwidths are always those of the LPC analysis.

.. _pitch-queries:

Pitch
-----

.. screenshot:: query-pitch
   :alt: The query editor with the algorithm, the pitch range and the voicing threshold

The most important settings are the **minimum** and the **maximum pitch**, which should be adjusted to the speaker (see :ref:`pitch-track`). Their initial values are
75 and 600 Hz, whereas those of the sound view are 70 and 500 Hz: use the same range in both to obtain the same values. **Time step** is the interval between two frames. If the event is not voiced at the
measurement point, the value is missing.

The default algorithm is Praat's autocorrelation method [BOE1993]_. The others are Harvest [MOR2017]_, RAPT [TAL1995]_, REAPER [TAL2014]_ and SWIPE
[CAM2007]_. Each of them has its own scale for the **voicing threshold**, whose default value is updated when you change the algorithm. Praat's
algorithm has additional settings (**Silence threshold**, **Octave cost**, **Octave-jump cost**, **Voiced/unvoiced cost** and **Very accurate**), which are described in :ref:`praat-pitch-settings`.

You can add the values in semitones, relative to the frequency that you enter, and in ERB. To use a different reference for women and men, or the median of each speaker, convert the values
in the concordance (see :ref:`semitones`).

.. _intensity-queries:

Intensity
---------

.. screenshot:: query-intensity
   :alt: The query editor with the settings of the intensity measurement

Intensity is calculated as in Praat. The **minimum pitch** determines the duration of the analysis window, which is 6.4 divided by this frequency: lower values yield
smoother curves. It should not exceed the lowest pitch of the speakers.

The initial value is that of the intensity settings of the sound view (75 Hz by default). Since the default value of Praat's command **To Intensity...** is 100 Hz, use the same value in both programs if you want to
compare them.

.. _spectral-shape-queries:

Spectral shape
--------------

.. screenshot:: query-shape
   :alt: The query editor with the window, the frequency range and the measures of spectral shape

A spectral shape query measures the center of gravity, the spread, the skewness, the kurtosis and the flatness of the spectrum. These measures, which are defined
in the page on :ref:`acoustic measurements <spectral-moments>`, are especially useful for fricatives and stop bursts. They depend on all the following settings, which you should
report along with your results:

- **Window** and **Window type**: the duration and the shape of the analysis window.
- **Frames**: the number of windows whose spectra are averaged. The windows overlap by half, so that 3 windows of 25 ms cover 50 ms. Several windows
  yield more stable values, but require a longer portion of signal.
- **Keep frames inside the interval**: the neighboring sounds are never included. If the event is too short for the windows, it is not measured, and a message
  indicates the number of such events.
- **Min freq** and **Max freq**: the range of frequencies. For example, a minimum of 1000 Hz excludes most of the energy of voicing. A maximum of 0 stands for
  the highest frequency of the recording.
- **Pre-emphasis**: raises high frequencies by 6 dB per octave above the given frequency.

Flatness
~~~~~~~~

Flatness is reported either in dB or as a ratio between 0 and 1. The scale in dB is usually preferable in a linear model, whereas the ratio is suitable
for a beta regression. Two properties must be kept in mind:

- Flatness is underestimated if there is only one window: its expected value is then about −2.5 dB for a white noise, instead of 0 dB. You should therefore only
  compare values that were obtained with the same settings.
- If the signal is weak, the background noise, which is relatively flat, dominates the spectrum. A faint approximant may then look like a fricative. Check the intensity of such
  tokens.

.. _voice-quality-queries:

Voice quality
-------------

.. screenshot:: query-voice
   :alt: The query editor with the pitch range and the list of voice quality measures

A voice quality query provides the measures of the :ref:`voice report <voice-report>`, which are calculated over the whole event. The button **Select essentials** ticks the most
common ones: the number of pulses, the proportion of voicing, the mean f0, the local jitter, the local shimmer and the harmonics-to-noise ratio (HNR).

- **F0 range** should be adjusted to the speaker: a range that is too wide yields more errors in the detection of glottal pulses, and therefore affects jitter and shimmer.
- **Formants for H1*–H2*** contains the settings of the formant analysis that the correction of H1–H2 requires (see :ref:`h1h2`).

H1–H2 and H1*–H2* are averaged over the voiced frames of the event, every 10 ms. If the event is too short to contain a whole analysis window, they are
measured at its midpoint. An instant has no duration and thus cannot be measured: its cells are left empty, and
a message indicates the number of such matches.

The algorithms and the values are those of Praat's voice report, except for the proportion of voiced frames (see :ref:`voice-report`).

References
----------

The works on pitch are in the :ref:`references of the page on acoustic measurements <sound-references>`.

.. [BAR2021] Barreda, Santiago. 2021. Fast Track: fast (nearly) automatic formant-tracking using Praat. *Linguistics Vanguard* 7(1). https://doi.org/10.1515/lingvan-2020-0051. Software: https://github.com/santiagobarreda/FastTrack.
