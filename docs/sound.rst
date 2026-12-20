.. _sound-view:

Sound visualization and analysis
================================

Phonometrica offers a dedicated environment for speech visualization and analysis. To visualize a sound file, you need to open it in a **sound view**. 
To open a sound view, double-click on a sound file in the file manager, or right-click on it and choose ``View file`` from the context menu. 
When it is opened, the sound view will display the first 10 seconds of the sound file, or the whole sound file if it is shorter than that.

.. screenshot:: sound
   :alt: A sound view with the waveform, the spectrogram and its formant tracks, the pitch and the intensity

   A sound view, with a stretch of speech selected.


Structure of sound views
------------------------

Toolbar
~~~~~~~

The toolbar is located at the top of the sound view and provides a number of buttons which can execute actions or display menus. 

Wavebar
~~~~~~~

The **wave bar** is located at the bottom of the sound view: it shows a simplified waveform of the whole sound file, and indicates
which part of the file is currently selected. You can select any portion of the wave bar to zoom in on a portion of the
sound file: The other plots (waveform, pitch track and intensity track) will be adjusted to display the portion you
have selected. You can also use the mouse wheel over the wave bar and scroll it up or down to shift the selected window
left or right, respectively.

Waveform
~~~~~~~~

The waveform displays a two-dimensional representation of the sound, with time on the *x* axis 
and amplitude on the *y* axis. The waveform is always present and cannot be hidden. 

The **Display > Waveform scaling** submenu in the toolbar lets you choose the range of amplitudes used to display the
waveform. By default, Phonometrica uses **local scaling**, based on the largest magnitude in the current window. As a
result, the scale changes every time the window changes. If you prefer a scale that stays the same, choose **global
scaling**, based on the largest magnitude in the whole sound file, or **fixed** scaling, from -1 to +1 (the largest
possible magnitude).


Spectrogram
~~~~~~~~~~~

A spectrogram offers a three-dimensional representation of the signal, with time on the *x* axis, frequency on the
*y* axis and intensity as shades of grey (the darker it is, the higher the intensity is). The appearance of the
spectrogram can be adjusted by changing the following settings, in the **Spectrogram** section of the **Signal** tab of
the :ref:`inspector <inspector>` (**Display > Signal settings...** in the toolbar opens it). Changes apply right away:

* ``spectrogram type``: the type of spectrogram is determined by the duration of the analysis window.
  A **wide-band spectrogram** is obtained with a short analysis window (5 ms by default): this type of spectrogram has good
  time resolution, which allows us to see individual glottal pulses as vertical striation lines, but it has poor frequency resolution. A **narrow-band spectrogram** uses a long analysis window (25 ms by default): it has poor time resolution but good frequency resolution, which allows us to see individual harmonics as thin horizontal bands. You can choose a custom window length
  (in milliseconds) if the default choices don't fit your needs.
* ``frequency range``: the range of frequencies that is displayed. If this value is higher than the Nyquist frequency for
  a given file (i.e. half its sampling frequency), Phonometrica will use the Nyquist frequency instead of this setting.
* ``dynamic range``: this value determines the degree of contrast in the spectrogram. All values that are less than
  *max_dB − dynamic_range* are displayed in white, where *max_dB* is the highest intensity in the current window.
* ``window type``: this parameter indicates the shape of the window that is applied to a segment of the sound file before
  calculating its Fast Fourier Transform.
* ``pre-emphasis threshold``: threshold of the high-pass pre-emphasis filter. The amplitude of the frequencies above this
  threshold will be increased. This value is plugged into the following equation: :math:`y[n] = x[n] - \exp(-2 \pi f \frac{1}{F_s}) x[n-1]`,
  where :math:`f` is the pre-emphasis threshold and :math:`F_s` is the sampling rate.

You can show or hide the spectrogram using the ``Show spectrogram`` command in the spectrogram menu.


Formant tracks
~~~~~~~~~~~~~~

Formant tracks are overlaid over the spectrogram, so the spectrogram must be visible to be able to display formants. By default,
Phonometrica shows the first 4 formants (F1, F2, F3, F4), if they are defined. Phonometrica's formant tracking algorithm is based
on Linear Predictive Coding (LPC). As in Praat's ``To Formant (burg)``, the sound is resampled at twice the maximum
frequency with Praat's anti-aliasing filter and interpolation, pre-emphasised from 50 Hz and analysed in a Gaussian
window, and the LPC coefficients are estimated with Burg's method, so that formant frequencies and bandwidths agree
with Praat's when they are measured at the same time. The **Formants** section of the inspector's **Signal** tab (see :ref:`inspector`)
allows you to adjust the formant tracking algorithm's parameters:

* ``number of formants``: the maximum number of formants to extract and display over the spectrogram.
* ``maximum frequency``: the highest frequency below which formants are expected to be found. For
  vowel analysis, a good rule of thumb is to use 5000 Hz for male voices and 5500 Hz for female voices.
* ``maximum bandwidth``: candidate formants whose bandwidth exceeds this threshold (400 Hz by default) will be discarded. If you don't
  want this behavior, set this value to a high value such as ``maximum frequency``.
* ``window length``: the duration (in seconds) of the analysis window used to calculate prediction coefficients.
* ``LPC order``: the number of prediction coefficients used for LPC analysis. By default, Phonometrica applies the following
  formula:  :math:`LPC\ order = 2n + 2`, where *n* is the expected number of formants.

.. _pitch-track:

Pitch track
~~~~~~~~~~~

The pitch track is a two-dimensional representation of the sound which shows how pitch (measured in Hertz) changes over time. Phonometrica supports five pitch
tracking algorithms: **Praat (raw autocorrelation)** [BOE1993]_ (the default), **Harvest** [MOR2017]_, **RAPT** [TAL1995]_, **REAPER** [TAL2014]_, and **SWIPE** [CAM2007]_.
Harvest, RAPT, REAPER and SWIPE come from the Speech Signal Processing Toolkit (SPTK); Praat is a dedicated port of the algorithm used by the eponymous program.
The Praat algorithm is what Phonometrica also uses internally for voice quality analysis (see :ref:`voice-report`), so F0 and jitter/shimmer measurements
on the same interval are always derived from a single, consistent set of voicing decisions.

The **Pitch** section of the inspector's **Signal** tab (see :ref:`inspector`) allows you to choose the algorithm and adjust its parameters:

* ``method``: the pitch tracking algorithm to use (Praat, Harvest, RAPT, REAPER, or SWIPE).
* ``minimum pitch``: the lowest pitch value expected to be found in the sound.
* ``maximum pitch``: the highest pitch value expected to be found in the sound.
* ``time step``: this determines the number of points used to estimate pitch in the current window.
* ``voicing threshold``: sensitivity of the algorithm to voicing detection. The valid range and default value depend on the chosen method (for example, 0.0–1.0 with default 0.45 for Praat, 0.2–0.5 with default 0.3 for SWIPE, −0.5–1.6 with default 0.9 for REAPER).

When **Praat** is selected, four additional parameters are exposed, matching Praat's ``To Pitch (ac)`` command:

* ``silence threshold`` (default 0.03): frames below this relative amplitude are treated as silent. As in Praat, the
  amplitude is relative to the loudest point of the whole channel, not of the part of the file being analysed, so a
  frame is voiced or not whatever part of the file is displayed or measured.
* ``octave cost`` (default 0.01): favors higher-frequency candidates during path selection.
* ``octave-jump cost`` (default 0.35): penalty for an octave jump between adjacent frames.
* ``voiced/unvoiced cost`` (default 0.14): penalty for a voiced↔unvoiced transition.

You can show or hide the pitch with **Display > Pitch** in the toolbar. The **Display > Pitch placement** submenu lets you
choose where it is drawn:

* ``Separate track`` (the default): the pitch has a plot of its own, below the spectrogram.
* ``Over the spectrogram``: the pitch contour is drawn over the spectrogram, which leaves more room for the other plots.
  The contour has its own scale: the bottom of the spectrogram is the minimum pitch and its top the maximum pitch of the
  pitch settings, whatever the frequency range of the spectrogram. This range is shown to the left of the spectrogram,
  and the status bar gives both the frequency and the pitch under the pointer.

When pitch is measured at a time point (in the view, in a query or with :func:`get_pitch` in a script), it is tracked
over 0.2 s of signal on each side of the point, with an analysis frame centred on it, so that the voicing decision and
the choice between octave candidates take the neighbouring frames into account, as when Praat analyses a whole
recording.

The pitch is always shown in one place only. If you choose ``Over the spectrogram`` and hide the spectrogram, the pitch
is drawn in a separate track until the spectrogram is shown again. A figure exported from the view (see :ref:`figure-export`)
starts with the same placement.

Intensity track
~~~~~~~~~~~~~~~

The intensity track is a two-dimensional representation of the sound which shows how intensity (measured in decibels) changes over time. The **Intensity**
section of the inspector's **Signal** tab (see :ref:`inspector`) allows you to adjust intensity settings:

* ``minimum intensity``: the lowest intensity value expected to be found in the sound.
* ``maximum intensity``: the highest intensity value expected to be found in the sound.
* ``minimum pitch`` (default 75 Hz): sets the length of the analysis window, as in Praat. The window lasts
  6.4 / *minimum pitch* seconds (85 ms at 75 Hz) and averages the signal over about half that time. Lower values give a
  smoother contour; they should not exceed the lowest pitch of the voice, otherwise the contour shows the individual
  glottal pulses.
* ``time step``: the time between two measurements. Leave it empty for an automatic step of 0.8 / *minimum pitch*
  (about 11 ms at 75 Hz).

Intensity is computed as in Praat's ``To Intensity...`` command, so values can be compared with Praat's: the mean of
the signal is subtracted in each window, and the squared signal is averaged with a Kaiser window. The minimum pitch also applies to the
``Get intensity`` and ``Get mean intensity`` commands and to the scripting functions :func:`get_intensity` and
:func:`get_mean_intensity`, so that measurements match the track you see. New intensity queries start from it too, but
each query keeps its own value (see :ref:`intensity-queries`).

You can show or hide the intensity track using the ``Show intensity`` command in the intensity menu.


Voice quality
~~~~~~~~~~~~~

The voice quality menu |voice| in the toolbar gives access to perturbation measures of a voiced
signal. Two commands are available:

* ``Show glottal pulses`` overlays the glottal pulses on top of each waveform. Pulses inside voiced
  regions are drawn as short vertical ticks. Pulses are derived from the Praat-style pitch contour
  using the same algorithm as Praat's ``Sound & Pitch: To PointProcess (cc)``: in each voiced
  stretch, the first pulse is the extremum nearest to its middle, and the others are found period by
  period, backwards and forwards, where the waveform is most similar to that of the previous pulse
  (cross-correlation over one period). These are the pulses that the voice report uses, with the pitch
  settings. They do not depend on the part of the sound that is displayed.
* ``Get voice report`` (shortcut ``F9``) computes a full voice-quality report — jitter, shimmer and
  harmonics-to-noise ratio — over the current selection. See :ref:`voice-report` below.

All voice-quality measures use the pitch settings. The pitch range (``minimum pitch`` / ``maximum pitch``, 70–500 Hz
by default) bounds the periodicity search and the periods that jitter and shimmer keep. When the Praat method is
selected, the voicing threshold, the silence threshold, the three costs and the Gaussian window are those of the
settings too, so that the measures agree with the displayed pitch contour about which frames are voiced. The measures
always use the Praat tracker with a time step of 0.01 s: with another method, they use Praat's default thresholds and
costs, and may disagree with the displayed contour.


How to use sound views
----------------------


Playing a sound
~~~~~~~~~~~~~~~

The quickest way to play a sound is the space bar: it plays the selection if there is one, otherwise the whole window.
Press it again to pause, and once more to resume; ``Escape`` stops playing. You can also click the selection in the time axis, the strip with the times above the plots:
when the mouse is over the selection, it darkens and shows a play button; click it to play the selection from its
start, and click again to stop (as with the bar above the selection in Praat). Clicking the time axis outside the
selection removes the selection.

The play button |play| of the toolbar plays the whole window, and the play selection button |playsel| plays the
selection. Once playing has started, a moving cursor will track the approximate time which is currently being played.
The button will turn into a pause button |pause|, which allows you to pause (and then later resume) playing. When
playing is paused, the space bar resumes it, unless the selection or the window has changed since, in which case it
plays them from the start. You can also stop playing using the stop button |stop| or ``Escape``.


.. _playback-speed:

Playback speed
~~~~~~~~~~~~~~

The speed button, next to the stop button, shows the playback speed (``1×`` at normal speed). Playing more slowly helps
when transcribing fast or overlapping speech; playing faster helps to skim through a recording. Click the button to
choose a speed between 50% and 150%, or use ``Ctrl+[`` (slower) and ``Ctrl+]`` (faster), also while the sound is
playing. The pitch does not change: voices sound as they are, only slower or faster.

When the speed is not normal, the button is tinted, so that you always know. The cursor follows the sound in the
recording, so it also moves more slowly at a slower speed. The speed is the same in all sound and annotation views, and
is kept until you change it or quit Phonometrica (it always starts at normal speed). It only affects playback, not
measurements or files.


Changing the current window
~~~~~~~~~~~~~~~~~~~~~~~~~~~

Phonometrica offers a number of ways to navigate through the file, using the wavebar, the navigation buttons in the toolbar, or the mouse.

First, you can select any part of the wavebar to display it as the current window. If you would like to keep the same window size and shift the sound left or right, you can hover
the mouse over the wavebar and use the scroll wheel: scrolling down will shift the current window forward, and scrolling up will shift it backward. The same scroll-wheel
shortcut also works directly over the waveform, spectrogram, pitch, intensity and annotation layers: a plain scroll pans the view left or right, while ``Ctrl+scroll``
(``Cmd+scroll`` on macOS) zooms in or out around the time under the cursor.

Once you have selected a portion of the file, you can change it using the toolbar's buttons. The forward |forward| and backward |backward| buttons will shift the current window by 
a small amount, right or left, respectively. You can also zoom in |zoomin| or zoom out |zoomout| on the 
current window, which allows you to view the sound file with varying degrees of detail. If you would like to zoom in on a specific part of the current window, click where you would 
like your selection to start, and drag the mouse until the end of the selection. To adjust a selection, move the mouse
over its start or its end in the waveform, spectrogram, pitch or intensity plot: the cursor becomes a double arrow, and
you can drag that edge while the other one stays in place (as with the edges of the visible window in the wave bar).
Pressing anywhere else starts a new selection. You can change the current window to this selection by clicking on the
``Zoom to selection`` button |zoomsel|, or by clicking on the middle button of the mouse (i.e. the scroll wheel): the
window then starts and ends exactly where the selection does.

Finally, the ``View whole file`` button |zoomall| allows you to set the current window to the whole file, and the ``Select window`` button |select| allows you to select a specific 
part of the sound file by setting its start and end points manually.

The ``Move cursor to nearest zero crossing`` button |zerocross| (shortcut ``Ctrl+0``, ``Cmd+0`` on macOS) moves the cursor to the nearest point where the
waveform crosses zero. If there is a selection, both its start and its end are moved to their nearest zero crossing. Cutting or annotating a sound at a zero
crossing avoids audible clicks when the sound is played or extracted. The crossing is searched in the channel displayed by the waveform: the average of all
channels if it is shown, otherwise the first visible channel. The time of a crossing is interpolated between the two samples on either side of it.
If both edges of a short selection reach the same crossing, the selection becomes a cursor at that crossing. If the signal never changes sign (for
instance in digital silence), Phonometrica tells you so and leaves the cursor where it is.

.. note::

   Phonometrica places the first sample of a sound at time 0, whereas Praat places it at the middle of the first
   sampling period. The zero crossings found by both programs are the same, but the times reported by Praat are
   half a sample later (about 0.03 ms at 16 kHz).


Acoustic measurements
~~~~~~~~~~~~~~~~~~~~~

**Mouse tracking** shows where the pointer is in the plots. It is switched on and off with the ``Track mouse position``
button |mouse| in the toolbar, which is highlighted while tracking is on; your choice is remembered. With mouse tracking, a
crosshair follows the pointer whenever you move the mouse over one of the sound plots:

* a vertical line across all the plots, with the time under the pointer in a label at the top;
* a horizontal line across the plot under the pointer, with the value at that height in a label next to the plot's
  axis, on the left: an amplitude in the waveform, a frequency in the spectrogram, a pitch in the pitch track and an
  intensity in the intensity track. When the pitch is drawn over the spectrogram, which has its own scale (see
  :ref:`pitch-track`), the pitch at that height is given at the right end of the line, in the colour of the pitch
  contour.

The value under the pointer is also shown in the status bar, whether tracking is on or not.

If you click on the left button anywhere in one of the sound plots, a **persistent cursor** will be displayed. (You can
remove the persistent cursor by clicking on the right button.)

Once a persistent cursor is visible, you can perform acoustic measurements by using the dedicated commands. These commands will print their output in the console:

* The ``Get pitch`` command in the pitch menu |pitch| prints the pitch under the cursor.
* The ``Get intensity`` command in the intensity menu |intensity| prints the intensity under the cursor.
* The ``Get formants`` command in the formants menu |formants| prints the value of the visible formants, as well as their respective bandwidth, under the cursor.
* The ``Get spectral shape`` command in the spectrogram menu |spectrogram| prints the centre of gravity, spread, skewness, kurtosis and flatness at the cursor position (see :ref:`spectral-moments`).
* The ``Get voice report`` command in the voice quality menu |voice| computes jitter, shimmer and HNR over a *time-span* selection (see :ref:`voice-report`). Unlike the other commands, it requires a span, not a cursor.
* The ``Get spectral level...`` command in the ``Measure`` menu prints the level of the spectrum at a frequency you enter (see :ref:`spectral-level`).
* The ``Get H1–H2`` and ``Get mean H1–H2`` commands in the ``Measure`` menu print the difference between the first two harmonics, raw and corrected for the formants (see :ref:`h1h2`).

Note that for these commands to work, the corresponding plot must be visible (e.g. the pitch plot must be visible if you want to measure pitch).


.. _spectral-slice:

Spectral slice
~~~~~~~~~~~~~~

Phonometrica can display a **spectral slice** (power spectrum) at the current cursor position. This is similar to
Praat's "View spectral slice" feature. To view a spectral slice, place a persistent cursor on the sound (by clicking
with mouse tracking enabled) and then choose ``View spectral slice`` from the spectrogram menu |spectrogram| in the toolbar.

A new window will open showing the power spectrum as a frequency-versus-power line plot. The spectral slice
supports three display modes:

* **FFT only**: the traditional power spectrum computed via Fast Fourier Transform (shown as a blue curve).
* **LPC only**: a smooth spectral envelope derived from LPC analysis (shown as a red curve).
* **FFT + LPC**: both the FFT spectrum and the LPC envelope superimposed.

You can hover over the plot to read frequency and power values at the cursor position. The spectral slice
can be exported to **PNG**, **PDF**, or **SVG** using the toolbar buttons in the spectrum window.


.. _spectral-moments:

Spectral shape
~~~~~~~~~~~~~~

Phonometrica can compute the **spectral moments** (centre of gravity, spread, skewness, and kurtosis) and the
**spectral flatness** at the current cursor position or within a selected time span. The four moments characterize
the shape of the spectral energy distribution and are commonly used in phonetics for the analysis of fricatives and
other obstruents; flatness tells noise from harmonic structure.

To compute them, place a persistent cursor on the sound (or select a portion of the signal)
and choose ``Get spectral shape`` from the spectrogram menu |spectrogram| in the toolbar. If a time span
is selected, the entire selection is used as the analysis window. If only a cursor is placed, Phonometrica
prompts you for a window duration (default: 25 ms) and centres the window around the cursor.

The analysis uses the spectrogram settings for the window type, pre-emphasis, and frequency range. The
results are printed in the output panel:

- **COG** (centre of gravity): the mean frequency in Hz.
- **Spread**: the standard deviation of the spectral distribution in Hz.
- **Skewness**: the asymmetry of the distribution (dimensionless).
- **Kurtosis**: the peakedness relative to a Gaussian (excess kurtosis, dimensionless).
- **Flatness** (Wiener entropy): the ratio of the geometric mean to the arithmetic mean of the power, in dB and as the
  ratio itself (between 0 and 1). It is 0 dB (a ratio of 1) for a flat spectrum and lower for a peaky one (see the
  spectral shape queries for its interpretation).

The analysis uses a single window. To extract these measures systematically from a corpus, or to average several
frames, use a spectral shape query (see :ref:`acoustic-queries`).


.. _spectral-level:

Spectral level
~~~~~~~~~~~~~~

The ``Get spectral level...`` command in the ``Measure`` menu prints the level (in dB) of the spectrum at a given
frequency, for instance to measure the amplitude of a harmonic or of a formant peak. Phonometrica asks for the
frequency and, if only a cursor is placed, for the duration of the analysis window (25 ms by default), which is centred
on the cursor. If a time span is selected, the selection is the analysis window. The values you enter are kept for the
next measurement.

The spectrum is the one shown by ``View FFT spectrum`` (``F5``, see :ref:`spectral-slice`) for the same window: it uses
the window type and the pre-emphasis of the spectrogram settings, and the level is read on the same scale, so it lies
on the curve of the spectrum view. The level is computed exactly at the frequency you enter, not at the nearest point
of the FFT. Keep in mind that pre-emphasis raises high frequencies: to compare levels across frequencies on the
spectrum of the signal itself, set the pre-emphasis to 0 in the spectrogram settings, or use the scripting function
:func:`get_spectral_level`, which lets you choose it.


.. _h1h2:

H1–H2
~~~~~

H1–H2 is the difference, in dB, between the amplitudes of the first two harmonics (H1 at f0, H2 at 2 × f0). It is a
widely used correlate of phonation type: breathy voice tends to have a strong first harmonic and a high H1–H2, creaky
voice a low one [HAN1997]_. Choose ``Get H1–H2`` in the ``Measure`` menu to measure it at the cursor (or at the middle
of the selection), or ``Get mean H1–H2`` to average it over the selection (or the visible window if there is no
selection). The results are printed in the output panel.

f0 comes from the pitch tracker, with the pitch settings. H1 and H2 are the highest points of the spectrum within 10 %
of f0 and of 2 × f0, in a Hann window lasting four pitch periods centred on the measurement time, without
pre-emphasis. They are given in dB relative to a sine of amplitude 1, so that only their difference matters. The mean
is taken over frames spaced by the time step of the pitch settings, keeping only the voiced frames whose analysis
window lies entirely inside the selection, so that the neighbouring sounds (e.g. the consonants around a vowel) do not
count; the report says how many frames were used. A selection too short to hold one window is measured at its middle.

Praat (since version 6.4.33) reports H1–H2 in its voice report, measured differently: on each glottal period, between
two pulses, with a rectangular window of exactly one period. On steady voiced stretches both methods give values within
a few tenths of a dB of each other, and their means over a vowel are close; they are not identical, since the periods
Praat measures are not the frames Phonometrica measures.

Raw H1–H2 also depends on the vowel, since a low F1 raises H2 (and to a lesser extent H1). Phonometrica therefore also
reports the **corrected** values H1* and H2* and their difference H1*–H2*, following Iseli & Alwan [ISE2004]_
[ISE2007]_, as in VoiceSauce [SHU2011]_: each formant is modelled as a resonator with unit gain at 0 Hz, and its gain at
the frequency of the harmonic is subtracted from the harmonic's amplitude. F1 and F2 and their bandwidths come from the
formant tracker, with the formant settings, and are printed with the result. The correction is only as reliable as
these formants: check them before using corrected values (in high voices, the formant tracker may take a harmonic for
F1). When the formants cannot be measured, only the raw values are given.

H1–H2 and H1*–H2* are also available from the scripting engine through :func:`get_h1h2`, :func:`get_h1h2_corrected`,
their ``get_mean_`` counterparts and :func:`get_harmonic_amplitudes`; see the :ref:`Sound API <sound-type>` page.


Figures
~~~~~~~

To make a figure of the sound for a publication or a presentation, choose ``Export figure...`` in the ``⋯`` menu
(``Ctrl+Shift+E``). See :ref:`figure-export`.


.. _voice-report:

Voice report
~~~~~~~~~~~~

The **voice report** is a one-shot summary of voice-quality measures over a selected time span.
It mirrors Praat's "Voice report" so values can be cross-checked against Praat. To compute it,
select a portion of the signal that contains continuous voiced speech (e.g. a single sustained
vowel), then choose ``Get voice report`` from the voice quality menu |voice| in the toolbar, or
press ``F9``. A single-point cursor is not enough — jitter, shimmer and HNR all require a span.

The report uses the pitch settings. Its first line states the pitch range, and the next one the settings of the Praat
tracker that differ from Praat's defaults, if any. Jitter and shimmer depend on the range, so report it with your
results. To reproduce the default values of Praat's *Voice report* command, set the range to 75–600 Hz and keep the
default values of the other settings. The :func:`get_voice_report` function and voice quality queries do not read
these settings: they use Praat's defaults, with 75–600 Hz unless you specify another range.

The report contains four blocks per visible channel:

- **Pulses**: the number of glottal pulses derived from the Praat-style pitch contour in voiced
  regions of the selection, together with the mean period. Pulses are placed as Praat's
  ``Sound & Pitch: To PointProcess (cc)`` does (see above). As in Praat's voice report, an interval
  counts as a period if it lies between 0.8 / maximum pitch and 1.25 / minimum pitch and is not
  more than 1.3 times as long or as short as both of its neighbours.
- **Voicing**: the fraction of analysed frames that are voiced in the report's pitch contour, the one from which
  its pulses, mean F0 and HNR derive. This is not ``1 − fraction of locally unvoiced frames`` in Praat's
  voice report, which can be higher: Praat counts a frame as locally voiced as soon as one of its pitch
  candidates is strong enough, even if the pitch contour is unvoiced there.
- **Pitch**: the mean of the Praat pitch contour over the selection, i.e. Praat's "Mean pitch". As in
  Praat, the contour is interpolated between frames, up to the exact ends of the selection, and its
  unvoiced parts are left out. The mean will differ slightly from ``1/mean_period`` in general
  (arithmetic mean over the contour vs. harmonic mean over consecutive in-range pulses).
- **Jitter**: five period-perturbation measures.

  - *Local*: mean absolute difference between consecutive periods, normalised by the mean
    period (a relative measure, printed as a percentage).
  - *Local, absolute*: mean absolute difference between consecutive periods, in microseconds.
  - *RAP*: relative average perturbation over a 3-period window.
  - *PPQ5*: period perturbation quotient over a 5-period window.
  - *DDP*: difference of differences of periods (= 3 × RAP by construction).
- **Shimmer**: five amplitude-perturbation measures, defined analogously to the jitter family
  on the amplitude at each glottal pulse: as in Praat, the RMS of the signal in a Hann window
  extending 0.2 period on each side of the pulse.

  - *Local*: relative mean absolute amplitude difference (percentage).
  - *Local, in dB*: mean absolute difference of consecutive amplitudes in decibels.
  - *APQ3*, *APQ5*, *APQ11*: amplitude perturbation quotient over a 3-, 5- or 11-period window.
- **HNR**: harmonics-to-noise ratio, in dB, averaged over the selection in the same way as the
  pitch contour. Derived from the
  normalised autocorrelation strength of the Praat-style pitch tracker [BOE1993]_:
  :math:`\mathrm{HNR}_{\mathrm{dB}} = 10\,\log_{10} \frac{r}{1 - r}`, where :math:`r` is the
  per-frame chosen-path strength.

Each measure displays ``(undefined)`` when there are too few valid pulses or no voiced frames
to compute it.

Jitter and shimmer reject periods that fall outside the pitch range, pairs whose period ratio
exceeds 1.3, and (for shimmer) pairs whose amplitude ratio exceeds 1.6. These filters match
Praat's defaults; they are essential on real speech because a single misplaced pulse —
typically at a voicing boundary — would otherwise dominate the aggregate. The voiced stretches that
the selection touches are always analysed in full, even beyond the selection, as when Praat
analyses the whole recording: the position of every pulse depends on the middle of its stretch. The
reported measures are still restricted to the selected interval.

The same computation is also available from the scripting engine through the
:func:`get_voice_report` function, which returns a ``Table`` whose keys mirror the fields in
the printed report; see the :ref:`Sound API <sound-type>` page.

To extract voice quality measures systematically from a corpus, use a voice quality query
(see :ref:`acoustic-queries`).


.. _sound-file-operations:

Sound file operations
---------------------

Phonometrica lets you transform sound files as files: pulling out a time range, concatenating
several sounds end-to-end, and processing them (resampling, conversion to mono, filtering, change of
amplitude, conversion to another format). These operations produce a **new** sound file on disk and add it to the current
project; the source is never modified. They are accessible from the context menu in the file manager,
and processing is also available from ``Speech > Process sound`` and from the "…" menu of sound and
annotation views. To hide parts of a recording, such as names, see :ref:`anonymize`.

Extract slice
~~~~~~~~~~~~~

Right-click a sound and choose **Extract slice...**. The dialog has plain text fields for the start
and end times in seconds and a format selector (WAV, AIFF, FLAC, or OGG). Sample rate and channel
count are preserved. Data is streamed through libsndfile, so extracting a 10-second slice from a
multi-hour recording is fast and memory-light.

This same dialog appears, with additional options, when you right-click an annotation that is
bound to a sound — in that case you can extract the sound, the annotation, or both, and the "both"
mode automatically binds the new annotation to the new sound (see :ref:`annotation-file-operations`).

Concatenate sounds
~~~~~~~~~~~~~~~~~~

To glue sounds end-to-end, multi-select two or more sounds in the file manager, right-click, and
choose **Concatenate sounds...**. The dialog shows the sources in a list you can reorder by drag
and drop, plus an output path and format selector.

All sources must share the same **sample rate** and **channel count**. Any mismatch is reported
in red at the top of the dialog and the operation is blocked until you cancel — resampling the
inputs to a common rate is a separate step you need to do beforehand (a future version may offer
resample-on-concatenate). The output keeps the common rate and channel count, with the chosen
container format. Data is streamed frame by frame so the cost is linear in the total duration.

.. _process-sound:

Processing sounds: resampling, mono, filters, amplitude
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

Resampling, conversion to mono, filtering, change of amplitude and format conversion share one dialog,
**Process sound**. It is opened by the commands of a **Process sound** submenu (**Resample...**,
**Convert to mono...**, **Filter...**, **Change amplitude...**, **Convert format...**); each command ticks the matching section of the dialog, and you can tick the others to do
several things at once (e.g. resample to 16 kHz, convert to mono and filter in one go). The submenu is in three places:

.. screenshot:: process-sound
   :alt: The dialog, with sections for the channels, the filter, the sample rate, the amplitude and the output file

   Resampling a sound to 16 kHz.

- ``Speech > Process sound`` processes the sound of the current view, or lets you choose a sound of the project;
- the "…" (more commands) menu in the toolbar of sound and annotation views processes the sound of the view;
- right-clicking a sound in the file manager processes that sound. If you select several sounds, they are all
  processed with the same settings, and you choose the folder in which the new files are written.

The command palette (``Ctrl+K``) finds them too: type "filter", "mono", "amplitude" or "resample".

The new files are named after their source and the processing, e.g. ``speaker_16k_mono_bp80-8000.wav`` (16 kHz,
mono, band-pass 80–8000 Hz), and are added to the project in the folder of their source. The bit depth of the source is
kept when the output format allows it.

The dialog has four sections, applied in this order:

**Channels**
   Mixes all the channels into one (their average), or keeps only one of them. This section is disabled when the sound
   is already mono.

**Filter**
   Applies a **low-pass** (keep the frequencies below the cutoff), **high-pass** (keep those above it), **band-pass**
   (keep those inside a band) or **band-stop** filter (remove those inside a band). Typical uses are a high-pass filter
   at 50–80 Hz to remove rumble, a band-stop filter around 50 or 60 Hz to remove mains hum, or a low-pass filter before
   measurements that should ignore high frequencies. A plot shows the response of the filter as you change the
   settings: its gain in dB, on a logarithmic frequency axis, with the cutoff frequencies and the required attenuation
   as dashed lines.

   - The **cutoff frequency** lies in the middle of the transition band, where the gain is -6 dB (half the amplitude).
   - The **transition width** is the width of the band over which the gain goes from the passband to the stopband. By
     default it is 100 Hz (Praat's default smoothing for its band filters), narrowed when needed so that it fits (for a
     50 Hz high-pass filter, it is 50 Hz). A narrower band gives a sharper filter, but a longer one.
   - The **stopband attenuation** is the minimum attenuation, in dB, of the frequencies that are removed (80 dB by
     default; a 16-bit recording has a dynamic range of about 96 dB).

**Sample rate**
   Changes the sample rate, with the same high-quality resampler (r8brain) that Phonometrica uses for its analyses.
   Lowering the sample rate removes everything above the new Nyquist frequency (half the sample rate) first, so that
   nothing is aliased.

**Amplitude**
   Makes the sound louder or softer, in one of three ways:

   - **Change the level by** a number of decibels: +6 dB doubles the amplitude, -6 dB halves it.
   - **Scale the peak to** a level in dB relative to full scale (dB FS): the highest sample of the result reaches it.
     -1 dB FS (an amplitude of 0.89) leaves a little headroom; this is Praat's ``Scale peak...``.
   - **Scale the intensity to** a level in dB, as Praat's ``Scale intensity...`` does: the average intensity of the
     result, computed from the mean of the squared samples of all the channels with the samples taken to be in
     pascals (relative to 2·10⁻⁵ Pa), is set to that value. This gives several sounds the same loudness, e.g. 70 dB
     for perception experiments.

   The level is measured on the result of the other steps (after mixing, filtering and resampling), which takes a
   second pass over the sound. Raising the level can push peaks beyond full scale: see below. The files are named
   e.g. ``speaker_+6dB.wav``, ``speaker_peak-1dB.wav`` or ``speaker_int70dB.wav``.

The processed sound covers exactly the same time span as the source, with the same number of samples (or the
corresponding number at the new sample rate): the filters and the resampler do not delay the signal, so annotations of
the source remain aligned with the processed sound and can be bound to it.

Filters run at the lower of the two sample rates: before resampling when the sample rate goes up, after it when it
goes down. Their frequencies must therefore lie below the Nyquist frequency of the new sample rate; the dialog tells
you when they do not.

Filtering can make some peaks higher than they were in the source (removing a strong low-frequency component, for
instance, or the ringing of a sharp filter), and so can raising the level. If the result goes beyond full scale, the samples are clipped and
Phonometrica tells you how many were affected. When the source is a 32-bit floating-point WAV file and the output is
WAV, the output keeps these samples instead.

How the filters work
^^^^^^^^^^^^^^^^^^^^

The filters are linear-phase FIR (finite impulse response) filters designed with the Kaiser window method
[OPP2010]_: the number of taps and the shape of the window follow from the transition width and the attenuation.
Linear phase means that all the frequencies are delayed by the same amount, which Phonometrica compensates exactly:
the filtered signal is neither delayed nor distorted in time, unlike with the recursive (IIR) filters such as
Butterworth filters that some programs use, which shift the frequencies near the cutoff by different amounts and blur
transients such as bursts. The filters are applied by fast convolution (FFT), so that even very sharp filters, with
tens of thousands of taps, are fast. The signal is taken to be silent outside the file: the first and last few
milliseconds (half the length of the filter, which the dialog shows) are a mix of the signal and this silence.


.. _sound-references:

References
----------

.. [BOE1993] Boersma, Paul. 1993. Accurate short-term analysis of the fundamental frequency and the harmonics-to-noise ratio of a sampled sound. *Proceedings of the Institute of Phonetic Sciences, University of Amsterdam* 17. 97–110.

.. [OPP2010] Oppenheim, Alan V. & Ronald W. Schafer. 2010. *Discrete-time signal processing*, 3rd edn. Upper Saddle River, NJ: Pearson. (Section 7.6, the Kaiser window filter design method.)

.. [HAN1997] Hanson, Helen M. 1997. Glottal characteristics of female speakers: Acoustic correlates. *Journal of the Acoustical Society of America* 101(1). 466–481.

.. [ISE2004] Iseli, Markus & Abeer Alwan. 2004. An improved correction formula for the estimation of harmonic magnitudes and its application to open quotient estimation. *Proceedings of ICASSP 2004*, vol. 1, 669–672.

.. [ISE2007] Iseli, Markus, Yen-Liang Shue & Abeer Alwan. 2007. Age, sex, and vowel dependencies of acoustic measures related to the voice source. *Journal of the Acoustical Society of America* 121(4). 2283–2295.

.. [SHU2011] Shue, Yen-Liang, Patricia Keating, Chad Vicenik & Kristine Yu. 2011. VoiceSauce: A program for voice analysis. *Proceedings of the 17th International Congress of Phonetic Sciences*, 1846–1849.

.. [CAM2007] Camacho, Arturo. 2007. SWIPE: A sawtooth waveform inspired pitch estimator for speech and music. PhD dissertation, University of Florida Gainesville.

.. [MOR2017] Morise, Masanori. 2017. Harvest: A high-performance fundamental frequency estimator from speech signals. *Proceedings of INTERSPEECH 2017*, 2321–2325.

.. [TAL1995] Talkin, David. 1995. A robust algorithm for pitch tracking (RAPT). In W. B. Kleijn & K. K. Paliwal (eds.), *Speech Coding and Synthesis*, 495–518. Amsterdam: Elsevier.

.. [TAL2014] Talkin, David. 2014. REAPER: Robust Epoch And Pitch EstimatoR. Software, Google. https://github.com/google/REAPER.




.. |waveform| image:: ../icons/waveform.svg
    :height: 16px
    :width: 16px

.. |spectrogram| image:: ../icons/spectrum.svg
    :height: 16px
    :width: 16px

.. |pitch| image:: ../icons/pitch.svg
    :height: 16px
    :width: 16px    

.. |intensity| image:: ../icons/ear.svg
    :height: 16px
    :width: 16px

.. |formants| image:: ../icons/waves.svg
    :height: 16px
    :width: 16px

.. |voice| image:: ../icons/voice.svg
    :height: 16px
    :width: 16px

.. |play| image:: ../icons/play.svg
    :height: 16px
    :width: 16px

.. |playsel| image:: ../icons/play-selection.svg
    :height: 16px
    :width: 16px

.. |pause| image:: ../icons/pause.svg
    :height: 16px
    :width: 16px

.. |stop| image:: ../icons/square.svg
    :height: 16px
    :width: 16px

.. |forward| image:: ../icons/arrow-right.svg
    :height: 16px
    :width: 16px

.. |backward| image:: ../icons/arrow-left.svg
    :height: 16px
    :width: 16px

.. |zoomin| image:: ../icons/zoom-in.svg
    :height: 16px
    :width: 16px

.. |zoomout| image:: ../icons/zoom-out.svg
    :height: 16px
    :width: 16px

.. |zoomsel| image:: ../icons/minimize.svg
    :height: 16px
    :width: 16px

.. |zoomall| image:: ../icons/maximize.svg
    :height: 16px
    :width: 16px

.. |select| image:: ../icons/select-window.svg
    :height: 16px
    :width: 16px

.. |zerocross| image:: ../icons/zero-crossing.svg
    :height: 16px
    :width: 16px

.. |mouse| image:: ../icons/crosshair.svg
    :height: 16px
    :width: 16px
