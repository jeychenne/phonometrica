.. title:: Acoustic measurements: formants, pitch, intensity
.. meta::
   :description: Measure formants, pitch, intensity, spectral shape and voice quality in Phonometrica, with a description of the method used for each measurement.

.. _acoustic-measurements:

Acoustic measurements
=====================

The **Measure** menu of :ref:`sound <sound-view>` and :ref:`annotation views <sound_annot>` measures the signal at the cursor, or over the
selection. The results are displayed in the **Output** tab of the utilities, at the bottom of the window, from which they can be copied.

This page presents these commands, and the way in which each measurement is calculated. To measure many events at once, use an
:ref:`acoustic query <acoustic-queries>` instead. For a comparison of the results with those of Praat, see :ref:`benchmarks-acoustics`.

Pitch, formants and intensity
-----------------------------

.. list-table::
   :header-rows: 1
   :widths: 30 35 35

   * - Measurement
     - At one point
     - Mean
   * - Formants and bandwidths
     - **Get formants** (``F6``)
     - **Get mean formants** (``Shift+F6``)
   * - Pitch
     - **Get pitch** (``F7``)
     - **Get mean pitch** (``Shift+F7``)
   * - Intensity
     - **Get intensity** (``F8``)
     - **Get mean intensity** (``Shift+F8``)

The commands of the first column measure the signal at the cursor or, if a portion is selected, at its midpoint. Those of the second column
calculate the mean over the selection or, if there is none, over the visible part of the signal. If the sound has several channels, each
visible channel is measured.

The measurements are based on the settings of the **Signal** tab of the inspector (see :ref:`sound-view`). Pitch is *undefined* where the
signal is not voiced.

.. _spectral-slice:

Spectrum
--------

Place the cursor, or select a portion of the signal, then choose one of the following commands:

- **View FFT spectrum** (``F5``) displays the power spectrum, in which the harmonics of a voiced sound are visible;
- **View LPC spectrum** displays the spectral envelope, whose peaks correspond to the formants;
- **View FFT & LPC spectrum** (``Shift+F5``) displays both.

The frequency and the power under the pointer are displayed at the bottom of the window. The spectrum can be saved as a PDF, SVG, PNG or TIFF
file. The type of the window and the pre-emphasis are those of the spectrogram.

.. _spectral-level:

Spectral level
~~~~~~~~~~~~~~

**Get spectral level...** indicates the level of the spectrum, in dB, at the frequency that you enter, for example the frequency of
a harmonic or of a formant. If there is no selection, you also have to enter the duration of the window, which is centered on the cursor (25 ms by
default).

The level is the one that **View FFT spectrum** displays. It therefore includes pre-emphasis, which raises high frequencies: if you
want to compare the levels of two different frequencies, set the pre-emphasis of the spectrogram to 0 first.

.. _spectral-moments:

Spectral shape
--------------

**Get spectral shape** describes the distribution of the energy in the spectrum, which is particularly useful for fricatives and stop
bursts:

.. list-table::
   :header-rows: 1
   :widths: 25 75

   * - Measure
     - Interpretation
   * - Center of gravity
     - The mean frequency, in Hz. It is higher for [s] than for [ʃ].
   * - Spread
     - The standard deviation of the distribution, in Hz.
   * - Skewness
     - The asymmetry of the distribution. It is positive if the energy is concentrated in low frequencies.
   * - Kurtosis
     - The peakedness of the distribution. It is 0 for a normal distribution, and positive for a sharper peak.
   * - Flatness
     - The ratio of the geometric mean to the arithmetic mean of the power, in dB and as a proportion. It is close to 0 dB for a noise
       and much lower for a harmonic sound.

The whole selection is analyzed as a single window. If there is only a cursor, you have to enter the duration of the window. The type of the
window, the pre-emphasis and the frequency range are those of the spectrogram, and all of them affect the results: report them along with your
measurements. :ref:`Spectral shape queries <spectral-shape-queries>` can also average several windows.

.. _h1h2:

H1–H2
-----

H1–H2 is the difference between the amplitudes of the first two harmonics, in dB. It is related to phonation: it tends to be high in breathy
voice and low in creaky voice [HAN1997]_. **Get H1–H2** measures it at the cursor or at the midpoint of the selection, and **Get mean
H1–H2** calculates its mean over the selection.

Two values are displayed. The **raw** value (H1–H2) also depends on the vowel, because a low F1 raises the amplitude of the harmonics that are
close to it. The **corrected** value (H1*–H2*) removes the estimated effect of F1 and F2, so that different vowels can be compared. It is only
reliable if the formants are: check them in the spectrogram first, especially in high voices, where a harmonic may be mistaken for F1.

Calculation
~~~~~~~~~~~

The harmonics are the highest points of the spectrum within 10% of f0 and of twice f0, in a Hann window that lasts four periods, without pre-emphasis. The
mean includes the voiced frames whose window is entirely in the selection, so that the neighboring sounds are excluded; the report indicates
their number. If the selection is too short to contain a whole window, the value is measured at its midpoint, with a window that extends beyond the selection.

The correction is that of Iseli and Alwan [ISE2004]_ [ISE2007]_, which is also used in VoiceSauce [SHU2011]_: each formant is modeled as a resonator, whose
gain at the frequency of the harmonic is subtracted from its amplitude.

The values may differ slightly from those of Praat, which measures each glottal period separately rather than fixed frames. On steady vowels, the
difference is of a few tenths of a dB.

.. _voice-report:

Voice report
------------

**Get voice report** (``F9``) summarizes the voice quality of the selection, as the command of the same name does in Praat. Select a portion of
continuous voicing, ideally a sustained vowel.

.. list-table::
   :header-rows: 1
   :widths: 25 75

   * - Section
     - Content
   * - Pulses
     - The number of glottal pulses and the mean period.
   * - Voicing
     - The proportion of voiced frames. If it is low, the other measures are not reliable.
   * - Pitch
     - The mean f0.
   * - Jitter
     - The irregularity of the periods: local (in % and in microseconds), RAP, PPQ5 and DDP.
   * - Shimmer
     - The irregularity of the amplitudes: local (in % and in dB), APQ3, APQ5 and APQ11.
   * - Harmonics-to-noise ratio
     - The proportion of periodic energy, in dB. The lower the value, the noisier the voice.

A measure is *undefined* if there are too few periods to calculate it.

Pitch range
~~~~~~~~~~~

Jitter and shimmer depend on the pitch range, since periods outside this range are ignored. The first line of the report indicates the range:
include it when you report your results.

The voice report uses the pitch settings of the **Signal** tab, whose default range is 70 to 500 Hz. By contrast, Praat uses 75 to 600 Hz by default, as do
:ref:`voice quality queries <voice-quality-queries>` and the function :func:`get_voice_report`. Set the same range if you want to
compare the results.

Calculation
~~~~~~~~~~~

The measures are calculated with the algorithms of Praat, so that both programs can be compared:

- **Pitch** is measured with the Praat method [BOE1993]_ and a time step of 10 ms. If another method is selected in the settings, the report uses
  the default settings of Praat except for the range, and says so.
- **Pulses** are placed as in *To PointProcess (cc)*. The voiced parts that the selection touches are analyzed in full, even outside the
  selection, because the position of each pulse depends on the whole voiced part. The measures themselves are restricted to the selection.
- **Periods** are valid if they are between 0.8 times the shortest and 1.25 times the longest period of the pitch range. Consecutive periods whose
  ratio exceeds 1.3 are ignored and, for shimmer, so are consecutive amplitudes whose ratio exceeds 1.6. A single misplaced pulse
  would otherwise have a large effect on the results.
- **The harmonics-to-noise ratio** is calculated from the strength :math:`r` of the autocorrelation in each voiced frame, as
  :math:`10\,\log_{10} \frac{r}{1 - r}`.

The proportion of voiced frames may be lower than in Praat, which also counts frames that contain a strong pitch candidate even if the pitch
contour is unvoiced.

.. note::

   Phonometrica places the first sample of a sound at time 0, and Praat at the middle of the first sampling period. Times may therefore
   differ by half a sample (about 0.03 ms at 16 kHz).

.. _sound-references:

References
----------

.. [BOE1993] Boersma, Paul. 1993. Accurate short-term analysis of the fundamental frequency and the harmonics-to-noise ratio of a sampled sound. *Proceedings of the Institute of Phonetic Sciences, University of Amsterdam* 17. 97–110.

.. [HAN1997] Hanson, Helen M. 1997. Glottal characteristics of female speakers: Acoustic correlates. *Journal of the Acoustical Society of America* 101(1). 466–481.

.. [ISE2004] Iseli, Markus & Abeer Alwan. 2004. An improved correction formula for the estimation of harmonic magnitudes and its application to open quotient estimation. *Proceedings of ICASSP 2004*, vol. 1, 669–672.

.. [ISE2007] Iseli, Markus, Yen-Liang Shue & Abeer Alwan. 2007. Age, sex, and vowel dependencies of acoustic measures related to the voice source. *Journal of the Acoustical Society of America* 121(4). 2283–2295.

.. [SHU2011] Shue, Yen-Liang, Patricia Keating, Chad Vicenik & Kristine Yu. 2011. VoiceSauce: A program for voice analysis. *Proceedings of the 17th International Congress of Phonetic Sciences*, 1846–1849.

.. [CAM2007] Camacho, Arturo. 2007. SWIPE: A sawtooth waveform inspired pitch estimator for speech and music. PhD dissertation, University of Florida Gainesville.

.. [MOR2017] Morise, Masanori. 2017. Harvest: A high-performance fundamental frequency estimator from speech signals. *Proceedings of INTERSPEECH 2017*, 2321–2325.

.. [TAL1995] Talkin, David. 1995. A robust algorithm for pitch tracking (RAPT). In W. B. Kleijn & K. K. Paliwal (eds.), *Speech Coding and Synthesis*, 495–518. Amsterdam: Elsevier.

.. [TAL2014] Talkin, David. 2014. REAPER: Robust Epoch And Pitch EstimatoR. Software, Google. https://github.com/google/REAPER.
