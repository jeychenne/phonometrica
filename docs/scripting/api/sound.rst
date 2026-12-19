.. _sound-type:

Sounds
======

This page documents the ``Sound`` type, which represents a sound file loaded in memory, and related functions. ``Sound`` is :ref:`non-clonable <clonability>`.


Functions
---------


.. function:: get_sounds()

Return a list of all the sounds in the current project.

------------

.. function:: get_sound(path)

Return the ``Sound`` object from the current project whose path is ``path``, or ``null`` if there is no such
sound. If the object exists but is not a sound, an error is thrown. The file must already be in the project:
:func:`load` opens a file whether or not it is (and adds it to the project).

------------

.. function:: get_current_sound()

Return the ``Sound`` object loaded in the current view, or ``null`` if the current view is neither an annotation view
nor a sound view.

------------

.. function:: get_window_duration()


Return the duration of the visible window in the current annotation or sound view.

------------

.. function:: get_selection_duration()

Return the duration of the selection in the current annotation or sound view, or 0 if there is no selection.

------------

.. function:: get_visible_channels()

Return a list of the visible channel indices in the current annotation or sound view. When the view shows the average of
all channels instead of the channels, the list is ``[0]``: the measurement functions below accept 0 as a channel and
analyse the average.

------------

.. function:: get_selection()

Return the selection of the current annotation or sound view as a list ``[start, end]`` (the same time twice after a
click), or ``null`` if nothing is selected or the current view shows no sound. Like the functions below, it is meant
for plugin actions, which run on what the user is looking at, and is only available in the application.

------------

.. function:: get_window()

Return the visible stretch of the current annotation or sound view as a list ``[start, end]``, or ``null``.

------------

.. function:: set_selection(t1 as Number, t2 as Number)

Select the stretch from ``t1`` to ``t2`` in the current annotation or sound view, moving the window to show it if
needed.

------------

.. function:: get_current_layer()

Return the number of the layer that has the focus in the current annotation view, or ``null``.

------------

.. function:: get_selected_event()

Return the event selected in the focused layer of the current annotation view, as a ``Table`` with ``layer`` and
``event`` (numbers from 1), ``start``, ``end`` and ``text``, or ``null``.

------------

.. function:: play(sound as Sound [, t1 as Number, t2 as Number] [, options as Table])

Plays a sound, or the stretch from ``t1`` to ``t2``. A new call stops the sound that is playing. The function returns
at once, unless the option ``wait`` is ``true``: it then returns when the sound ends, which suits listening tests.
Only available in the application.

------------

.. function:: view(doc as Document [, options as Table])

Open a document of the project in a view, as a double click in the file manager does (``open`` is a keyword; with a
plot, :func:`view` shows the plot). For a sound or an annotation, the options ``t1`` and ``t2`` select a stretch and
show it, and ``layer`` (by number or name) gives the focus to a layer of an annotation.

Example (a plugin action that goes to the next event whose label is marked with a question mark)::

   var annot = get_current_annotation()
   var k = get_current_layer()
   var ev = get_selected_event()
   var start = 0
   if ev != null then
       start = ev["end"]
   end
   for i = 1 to get_event_count(annot, k) do
       if get_event_start(annot, k, i) >= start and ends_with(get_event_text(annot, k, i), "?") then
           view(annot, layer = k, t1 = get_event_start(annot, k, i), t2 = get_event_end(annot, k, i))
           break
       end
   end


Structural transformations
--------------------------

These functions produce a **new** sound file on disk and return a fresh ``Sound`` handle (except
``convert``, which returns nothing). They do not modify the source and do not add the result to
the current project — call ``phon.project.add_file(path)`` if you want the new file in the project. For
:func:`extract` and :func:`concatenate`, the on-disk format is inferred from the output
path's extension (``.wav``, ``.aiff``, ``.flac``, ``.ogg``, or ``.mp3``). For ``convert``, the
format is passed explicitly as a string so you can write to a path whose extension doesn't match
the desired container, or write to an extensionless path. Data is streamed through libsndfile,
so even multi-hour files are processed in constant memory.

Support for ``.mp3`` (and equivalently the ``"mp3"`` format string) depends on the libsndfile
build Phonometrica was linked against. If your platform's libsndfile lacks MPEG support, any
attempt to write an MP3 raises a clear ``[I/O error]`` rather than silently producing a broken
file.


.. function:: extract(sound as Sound, t_start as Number, t_end as Number, path as String)

Extracts the samples in ``[t_start, t_end]`` (in seconds) from ``sound`` into a new sound file at
``path`` and returns the resulting ``Sound``. Times must satisfy ``0 <= t_start < t_end <=
duration``. Sample rate and channel count are preserved.

------------

.. function:: concatenate(sources as List, path as String)

Concatenates the sounds in ``sources`` end-to-end into a new sound file at ``path`` and returns
it. All sources must share the same sample rate and channel count; any mismatch raises an error
identifying the first offending file. The output keeps the common rate and channel count, with
the format determined by ``path``'s extension. (With a list of annotations, :func:`concatenate` concatenates
annotations: see :doc:`annotation`.)

------------

.. function:: convert(sound as Sound, format as String, path as String [, options as Table])

Writes ``sound`` to ``path`` in the given ``format``, optionally resampling to the option ``sample_rate``
(in Hz). When the option is omitted, the source's sample rate is preserved and the data
is streamed straight through libsndfile (a fast path that performs no resampling).

``format`` is a case-insensitive string. The recognised names are ``"wav"``, ``"aiff"`` (also
``"aif"``), ``"flac"``, ``"ogg"``, and ``"mp3"``. A leading dot is allowed, so ``".wav"`` and
``"wav"`` behave identically. Unknown names raise an ``[Argument error]``; names that are known
but unavailable in this libsndfile build raise an ``[I/O error]``.

Channel count is always preserved. When ``sample_rate`` is given, each channel is resampled
independently using the r8brain CDSPResampler24, so stereo (and any higher channel count) is
handled correctly. The output bit depth follows the source where the target container allows it:
PCM_24 stays PCM_24 for WAV/AIFF/FLAC, FLOAT stays FLOAT on WAV, and everything else falls back
to PCM_16; OGG always writes Vorbis and MP3 always writes Layer III.

``convert`` returns no value. If you want the new file to appear in the current project, call
``phon.project.add_file(path)`` after the conversion.

Examples::

   var s = get_current_sound()

   # Re-encode without changing the sample rate.
   convert(s, "flac", "/tmp/copy.flac")

   # Downsample to 16 kHz, write as a WAV.
   convert(s, "wav", "/tmp/16k.wav", sample_rate = 16000)

   # The format string takes precedence over the extension.
   convert(s, "flac", "/tmp/take_001.audio")

------------

.. function:: resample(sound as Sound, sample_rate as Number, path as String)

Writes ``sound`` to ``path`` at another sample rate (in Hz) and returns the new ``Sound``. The format follows the
extension of ``path``. Unlike ``convert``, it returns the new sound, and the channels are kept. The resampler (r8brain)
does not delay the signal: the new sound has the same duration as the source.

------------

.. function:: convert_to_mono(sound as Sound, path as String)

Writes the average of the channels of ``sound`` to ``path`` and returns the new, mono, ``Sound``.

------------

.. function:: extract_channel(sound as Sound, channel as Integer, path as String)

Writes channel ``channel`` (from 1) of ``sound`` to ``path`` and returns the new, mono, ``Sound``. It is an error if
the channel does not exist.

------------

.. function:: low_pass_filter(sound as Sound, cutoff as Number, path as String [, options as Table])
.. function:: high_pass_filter(sound as Sound, cutoff as Number, path as String [, options as Table])
.. function:: band_pass_filter(sound as Sound, f1 as Number, f2 as Number, path as String [, options as Table])
.. function:: band_stop_filter(sound as Sound, f1 as Number, f2 as Number, path as String [, options as Table])

Filters ``sound`` and writes the result to ``path`` (in the format given by its extension), and returns the new
``Sound``. A low-pass filter keeps the frequencies below ``cutoff`` and a high-pass filter those above it; a band-pass
filter keeps the frequencies between ``f1`` and ``f2`` and a band-stop filter removes them. Frequencies are in Hz and
must lie between 0 and the Nyquist frequency (half the sample rate).

The filters are linear-phase FIR filters (Kaiser window method) whose delay is compensated: the filtered sound is
aligned with the source and has the same duration (see :ref:`process-sound`). A cutoff frequency is the middle of the
transition band, where the gain is -6 dB. ``options`` (or named arguments) may contain:

- ``transition``: the width of the transition band(s), in Hz. By default 100 Hz, or less if that does not fit (e.g.
  50 Hz for a high-pass filter at 50 Hz). Narrower bands give sharper, longer filters.
- ``attenuation``: the minimum attenuation of the stopband(s), in dB (default: 80, between 20 and 150).

Samples beyond full scale after filtering are clipped (unless the output is a floating-point WAV file).

Examples::

   var s = get_current_sound()

   # Remove rumble below 60 Hz.
   var clean = high_pass_filter(s, 60, "/tmp/clean.wav")

   # Keep the telephone band, with sharper edges.
   var phone = band_pass_filter(s, 300, 3400, "/tmp/phone.wav", transition = 50)

   # Remove 50 Hz mains hum.
   var no_hum = band_stop_filter(s, 48, 52, "/tmp/no_hum.wav", {"transition": 2})

   # Prepare a recording for forced alignment: 16 kHz, mono.
   var mono = convert_to_mono(s, "/tmp/mono.wav")
   var ready = resample(mono, 16000, "/tmp/mono_16k.wav")

------------

.. function:: change_level(sound as Sound, db as Number, path as String)
.. function:: scale_peak(sound as Sound, peak as Number, path as String)
.. function:: scale_intensity(sound as Sound, db as Number, path as String)

Write a louder or softer copy of ``sound`` to ``path`` (in the format given by its extension) and return the new
``Sound``. ``change_level`` multiplies the signal by 10\ :sup:`db/20` (+6 dB doubles the amplitude). ``scale_peak``
scales it so that its highest absolute sample is ``peak`` (1 is full scale; Praat's ``Scale peak...``).
``scale_intensity`` scales it so that its average intensity is ``db`` dB, as Praat's ``Scale intensity...`` reckons
it: the mean of the squared samples of all the channels, relative to (2·10⁻⁵)². Samples beyond full scale are
clipped (unless the output is a floating-point WAV file). See :ref:`process-sound`.

Examples::

   var s = get_current_sound()
   var louder = change_level(s, 6, "/tmp/louder.wav")
   var normalized = scale_peak(s, 0.99, "/tmp/normalized.wav")
   var stimulus = scale_intensity(s, 70, "/tmp/stimulus.wav")

------------


Acoustic measurement
--------------------

.. function:: get_intensity(sound as Sound, channel as Integer, time as Number [, options as Table])

Returns the intensity (in dB) at the given time on the specified channel. Intensity is computed as in Praat's
``To Intensity...``, with a window of 6.4 / *min_pitch* seconds centred on ``time``. Near the edges of the file, the
part of the window that falls inside the file is used.

When the ``options`` table is omitted, the minimum pitch comes from your intensity settings (75 Hz by default).
Supported key (unknown keys raise an error):

* ``min_pitch`` (number): minimum pitch in Hz, which sets the window. Praat's ``To Intensity...`` uses 100 Hz by
  default.

Example::

   var snd = get_sounds()[1]
   var dB = get_intensity(snd, 1, 0.5, min_pitch = 100)


------------

.. function:: get_mean_intensity(sound as Sound, channel as Integer, t1 as Number, t2 as Number [, options as Table])

Returns the mean intensity (in dB) between ``t1`` and ``t2`` on the specified channel. As with Praat's default
averaging method ("energy"), the mean is taken over the power of the frames whose centre lies between ``t1`` and
``t2``, not over their dB values, so loud stretches weigh more than an average of decibels would give them.

Supported keys (keys you do not supply fall back to your intensity settings):

* ``min_pitch`` (number): minimum pitch in Hz, which sets the window.
* ``time_step`` (number): time between frames, in seconds; 0 (the default) means 0.8 / *min_pitch*.

------------

.. function:: get_intensity_contour(sound as Sound, channel as Integer, t1 as Number, t2 as Number [, options as Table])

Returns the intensity frames between ``t1`` and ``t2``, as a ``Table`` with the keys ``"times"`` and ``"values"`` (in
dB), one ``Array`` each, like :func:`get_pitch_contour`. The frames are those that :func:`get_mean_intensity` averages
over the same interval: they lie on a grid anchored at time 0, as in the sound view. The options are those of
:func:`get_mean_intensity`.

------------

.. function:: get_spectrogram(sound as Sound, channel as Integer, t1 as Number, t2 as Number [, options as Table])

Returns the spectrogram between ``t1`` and ``t2`` as data, analysed as in the sound view (same window, pre-emphasis and
power spectral density): a ``Table`` with ``"times"`` (an ``Array`` of the times of the frames, every ``time_step``
seconds from ``t1``), ``"frequencies"`` (an ``Array`` of the frequencies of the FFT bins, from 0 Hz to the ceiling) and
``"power"`` (a two-dimensional ``Array`` of levels in dB, one row per time and one column per frequency; NaN in the
rows whose analysis window does not fit in the file).

Supported keys of ``options`` (by default, your spectrogram settings):

* ``time_step`` (number): the time between frames, in seconds (0.002).
* ``window_size`` (number): the analysis window, in seconds (as in the settings; 5 ms gives a wideband spectrogram,
  30 ms a narrowband one).
* ``max_frequency`` (number): the ceiling, in Hz.
* ``preemphasis`` (number): the pre-emphasis threshold, in Hz (0 for none).
* ``window_type`` (string): ``"Gaussian"``, ``"Hann"``, ``"Hamming"``...

Example::

   var sg = get_spectrogram(snd, 1, 0.4, 0.6, window_size = 0.03)
   var power = sg["power"]
   print(nrow(power) & " frames, " & ncol(power) & " frequencies")

------------

.. function:: get_glottal_pulses(sound as Sound, channel as Integer, t1 as Number, t2 as Number [, options as Table])

Returns the times of the glottal pulses between ``t1`` and ``t2``, in an ``Array``: the pulses that
:func:`get_voice_report` uses (Praat's "To PointProcess (periodic, cc)"). The options ``f0_min`` and ``f0_max`` set the
pitch range (75 and 600 Hz by default), as for :func:`get_voice_report`.

------------

.. function:: get_zero_crossing(sound as Sound, channel as Integer, time as Number)

Returns the time of the zero crossing nearest to ``time`` in a channel (0 for the average of the channels), as the
views do when they move a boundary to a zero crossing. The time is interpolated between the two samples of opposite
sign, as in Praat. NaN if the signal never crosses zero (digital silence).

------------

.. function:: get_samples(sound as Sound, channel as Integer)
              get_samples(sound as Sound, channel as Integer, t1 as Number, t2 as Number)

Returns the samples of a channel (0 for the average of the channels), as numbers between -1 and 1, in an ``Array``:
the whole channel, or the samples from ``t1`` to ``t2``.


------------

.. function:: get_pitch(sound as Sound, channel as Integer, time as Number [, options as Table])

Returns the F0 value (in Hz) at the given time on the specified channel, or 0 if the sound is
unvoiced at that time. When the ``options`` table is omitted, all tracker settings come from your
current pitch-tracking preferences.

The pitch is tracked over 0.2 s of signal on each side of ``time`` (the ``context`` option), with an analysis frame
centred on ``time``, so that the voicing decision and the choice between octave candidates take the neighbouring
frames into account. With the default tracker, the silence threshold is relative to the loudest point of the whole
channel, as when Praat analyses a whole recording, so a quiet stretch is judged the same way whatever surrounds it.
Measured this way, F0 agrees with Praat's ``To Pitch (raw autocorrelation)`` on the whole sound.

Near the edges of the file, where no frame can be centred on ``time``, the value is read between the two nearest
frames as Praat does: it is never interpolated towards an unvoiced frame, the result is 0 if the nearer frame is
unvoiced, and the nearer frame's value if only the other one is.

The ``options`` table can be written as a literal (``{ "min_pitch": 80, "max_pitch": 400 }``) or
built up with the :ref:`named-argument syntax <named_arguments>`
(``min_pitch = 80, max_pitch = 400`` as trailing arguments). Both forms are exactly equivalent.
Validation is strict: any unknown key raises an error rather than being silently ignored, so a
typo like ``"min_picth"`` does not leave you wondering why your override had no effect. Keys you
do not supply fall back to your global pitch-tracking settings.

Supported keys:

* ``method`` (string): pitch tracker to use (one of ``"praat"`` (default), ``"harvest"``, ``"rapt"``, ``"reaper"``, ``"swipe"``).
* ``min_pitch`` (number): lower bound on the candidate F0, in Hz.
* ``max_pitch`` (number): upper bound on the candidate F0, in Hz.
* ``threshold`` (number): voicing threshold used by the tracker.
* ``octave_jump_cost`` (number): penalty applied to large frame-to-frame F0 jumps.
* ``voicing_cost`` (number): penalty controlling the voiced/unvoiced decision.
* ``silence_threshold`` (number): amplitude below which frames are treated as silent.
* ``octave_cost`` (number): bias toward higher candidates within each frame.
* ``use_gaussian`` (boolean): if ``true``, apply a Gaussian window to the analysis frames.
* ``context`` (number, ``get_pitch`` only): seconds of signal tracked on each side of ``time`` (default: 0.2). With 0,
  a single frame is analysed, which is faster but leaves octave errors and voicing decisions to that frame alone.

Example::

   var snd = get_sounds()[1]

   # Defaults from settings.
   var f0 = get_pitch(snd, 1, 0.5)

   # Override the search range. Named-argument form:
   var f0b = get_pitch(snd, 1, 0.5, min_pitch = 80, max_pitch = 400)

   # Same call, table-literal form:
   var f0c = get_pitch(snd, 1, 0.5, { "min_pitch": 80, "max_pitch": 400 })


------------

.. function:: get_mean_pitch(sound as Sound, channel as Integer, t1 as Number, t2 as Number [, options as Table])

Returns the mean F0 value (in Hz) between ``t1`` and ``t2`` on the specified channel, averaged over
the voiced frames in that interval. When the ``options`` table is omitted, all tracker settings
come from your current pitch-tracking preferences.

``options`` behaves exactly as for :func:`get_pitch`, with the same strict validation and the same
two equivalent call forms (table literal or :ref:`named arguments <named_arguments>`). All keys
listed for ``get_pitch`` are accepted, plus:

* ``time_step`` (number): frame step in seconds for the underlying pitch tracker.

Example::

   var snd = get_sounds()[1]

   var m = get_mean_pitch(snd, 1, 0.5, 1.2, min_pitch = 80, max_pitch = 400)


------------

.. function:: get_pitch_contour(sound as Sound, channel as Integer, t1 as Number, t2 as Number [, options as Table])

Tracks pitch over the whole stretch from ``t1`` to ``t2`` (clipped to the file) and returns its contour as a ``Table``
with two ``Array`` fields of the same length: ``times``, the centre of each analysis frame in seconds, and ``values``,
the F0 of each frame in Hz, or 0 where it is unvoiced. The stretch must be at least one analysis window long (3 / *min
pitch* seconds with the default tracker), or the arrays are empty.

The tracker sees the whole stretch: the voicing decisions and the choice between candidates (the Viterbi path) take
all its frames into account. With the default tracker, the silence threshold is relative to the loudest point of the
whole channel, as in :func:`get_pitch`. Over a whole file, this is what Praat's ``To Pitch`` does. To read many values
from one recording, track it once and read the contour, rather than calling :func:`get_pitch` for each point.

Frame *k* is centred at ``times[k]``: the first frame is centred half an analysis window after ``t1``, and the frames
are ``time_step`` apart (with the default tracker; the other trackers round the step to whole samples). Use ``times``
rather than computing times from the time step.

``options`` are those of :func:`get_mean_pitch`, including ``time_step``.

Example::

   var snd = get_sounds()[1]
   var c = get_pitch_contour(snd, 1, 0, snd.duration, min_pitch = 70, max_pitch = 500)
   var times = c["times"]
   var values = c["values"]
   for k = 1 to len(times) do
       if values[k] > 0 then
           print("{times[k]}\t{values[k]}")
       end
   end


------------

.. function:: get_formants(sound as Sound, channel as Integer, time as Number [, options as Table])

Returns an ``Array`` containing ``nformant`` rows and 2 columns. The first column contains formant
values (in Hertz), such that F1 is at index (1, 1), F2 is at index (2, 1), etc. The second column
contains the formants' bandwidths: F1's bandwidth is at index (1, 2), F2's bandwidth is at (2, 2),
etc.

The analysis frame is centred on ``time``; the sound around it is resampled at twice ``max_frequency`` as Praat's
``To Formant (burg)`` does (same anti-aliasing filter and interpolation), so that the values agree with Praat's frame
values at the same time. Praat reads a value between two of its frames, 6.25 ms apart by default, by linear
interpolation: bandwidths, which can change a lot from one frame to the next, then differ from those measured at the
time point itself.

When the ``options`` table is omitted, all analysis parameters come from your current formant
settings. As for :func:`get_pitch`, ``options`` can be written as a literal
(``{ "nformant": 5, "lpc_order": 12 }``) or with the
:ref:`named-argument syntax <named_arguments>`
(``nformant = 5, lpc_order = 12``). Unknown keys raise an error.

Supported keys:

* ``nformant`` (integer): number of formants to return.
* ``max_frequency`` (number): maximum frequency considered for the topmost formant (the ceiling), in Hz. A common
  choice is 5000 Hz for adult male voices and 5500 Hz for adult female voices. ``nyquist`` is an older name for the
  same option.
* ``window_size`` (number): analysis window duration, in seconds.
* ``lpc_order`` (integer): order of the LPC analysis.

Example::

   var snd = get_sounds()[1]

   # Defaults from settings.
   var f = get_formants(snd, 1, 0.5)

   # Female-voice band, 5 formants:
   var f2 = get_formants(snd, 1, 0.5, nformant = 5, max_frequency = 5500, lpc_order = 12)

The automatic ceiling needs an interval: see :func:`get_mean_formants` and :func:`get_formant_track`.

------------

.. function:: get_mean_formants(sound as Sound, channel as Integer, t1 as Number, t2 as Number [, options as Table])

Returns the mean formants between ``t1`` and ``t2``, in an ``Array`` of the same shape as :func:`get_formants`
(frequencies in the first column, bandwidths in the second). The formants are measured every ``time_step`` seconds from
``t1`` to ``t2``, as by :func:`get_formant_track`, and each formant is averaged over the frames where it is defined.

------------

.. function:: get_formant_track(sound as Sound, channel as Integer, t1 as Number, t2 as Number [, options as Table])

Returns the formants measured every ``time_step`` seconds from ``t1`` to ``t2``, as a ``Table`` with the keys
``"times"``, ``"F1"``, ``"F2"``... and ``"B1"``, ``"B2"``... (one ``Array`` each), and ``"ceiling"``, the ceiling
used. Each frame is measured as :func:`get_formants` measures it at that time; a frame whose analysis window does not
fit in the file is undefined (NaN).

Both functions take the options of :func:`get_formants`, and:

* ``time_step`` (number): the spacing of the frames, in seconds (by default, as in your formant settings).
* ``automatic`` (boolean): choose the ceiling with Fast Track over the interval, as the formant query does (``false``
  by default). ``max_frequency`` and ``lpc_order`` then do not apply.
* ``max_freq_low`` and ``max_freq_high`` (numbers): the lowest and highest ceilings tried, in Hz (5000 and 7000).
* ``fast_track_steps`` (integer): the number of ceilings tried (20).
* ``fast_track_coefficients`` (integer): the number of cosine terms in each formant's track (5).
* ``fast_track_smooth`` (boolean): take the frequencies of the formants that Fast Track models (F1 to F3, or F4)
  from its smooth tracks rather than from the raw analysis (``true``).

Example::

   var track = get_formant_track(snd, 1, 0.2, 0.4, automatic = true)
   print("ceiling: " & track["ceiling"] & " Hz")
   for i = 1 to len(track["times"]) do
       print(track["times"][i] & "\t" & track["F1"][i] & "\t" & track["F2"][i])
   end


------------

.. function:: get_voice_report(sound as Sound, channel as Integer, t1 as Number, t2 as Number [, options as Table])

Computes the full voice-quality battery (jitter, shimmer, harmonics-to-noise ratio, plus a pulse summary) over the half-open
time interval ``[t1, t2)`` on the specified channel, and returns the result as a ``Table``. When ``channel`` is 0, the per-frame
mean across channels is analysed (the "average" view).

When the ``options`` table is omitted, F0 search bounds default to 75 Hz and 600 Hz, matching Praat's voice-report defaults.
``options`` can be written as a literal (``{ "f0_min": 100, "f0_max": 500 }``) or with the
:ref:`named-argument syntax <named_arguments>` (``f0_min = 100, f0_max = 500``). Unknown keys raise an error.

Supported keys:

* ``f0_min`` (number): lower bound on the pitch tracker's periodicity search and the period filter, in Hz.
* ``f0_max`` (number): upper bound on the pitch tracker's periodicity search and the period filter, in Hz.

The returned table has 15 fields. ``num_pulses`` is the number of pulses derived from the Praat-style pitch contour
inside the selection. All other fields are ``Number`` values, and equal ``undefined`` (NaN) when there are not enough
valid pulses or voiced frames to compute the corresponding measure.

============================  =====================================================================================
Field                         Description
============================  =====================================================================================
``num_pulses``                Number of voiced pulses (integer).
``mean_period``               Mean period over in-range pulses, in seconds.
``voiced_frame_fraction``     Fraction of analysed frames classified as voiced, in [0, 1].
``mean_f0``                   Mean of the F0 contour over the voiced parts, in hertz (Praat's "Mean pitch").
``jitter_local``              Mean ``|T(i+1) − T(i)| / mean(T)``, dimensionless (multiply by 100 for "percent").
``jitter_local_abs``          Mean ``|T(i+1) − T(i)|`` in seconds.
``jitter_rap``                3-point relative average perturbation (dimensionless).
``jitter_ppq5``               5-point period perturbation quotient (dimensionless).
``jitter_ddp``                Difference of differences of periods, equal to ``3 × jitter_rap``.
``shimmer_local``             Relative shimmer (dimensionless).
``shimmer_local_db``          Mean ``|20 · log10(A(i+1)/A(i))|`` in decibels.
``shimmer_apq3``              3-point amplitude perturbation quotient (dimensionless).
``shimmer_apq5``              5-point amplitude perturbation quotient (dimensionless).
``shimmer_apq11``             11-point amplitude perturbation quotient (dimensionless).
``hnr``                       Harmonics-to-noise ratio, mean over the voiced parts, in decibels.
============================  =====================================================================================

Pulses, voicing decisions, mean F0 and HNR are all derived from a single pass of the Praat-style autocorrelation pitch
tracker [BOE1993]_ over the selection. Pulse times are produced by Praat's ``Sound & Pitch: To PointProcess (cc)``
algorithm: in each voiced stretch, the first pulse is the extremum nearest to its middle, and the others are found
period by period, backwards and forwards, where the waveform is most similar to that of the previous pulse
(cross-correlation over one period). Jitter and shimmer are computed as in Praat's voice report: periods between
0.8 / ``f0_max`` and 1.25 / ``f0_min``, period (1.3) and amplitude (1.6) ratio filters, and amplitudes measured as the
RMS in a Hann window of 0.2 period on each side of each pulse.

The report is the one that Praat gives when the pitch and the pulses are those of the whole recording. The voiced
stretches that the selection touches are analysed in full, however far they extend beyond it, because the position of
every pulse depends on the middle of its stretch; the pitch frames are placed as Praat places them in the whole
recording; and the silence and pulse thresholds are relative to the whole channel. The reported measures are still
restricted to ``[t1, t2)``; mean F0 and HNR are averages of the contours interpolated between frames, up to the exact
ends of the interval. Selecting the same interval always gives the same values, whereas extracting it to a new
sound first, in Praat or in Phonometrica, can change jitter and above all shimmer.

See :ref:`voice-report` in the sound view documentation for full definitions.

Example::

   var snd = get_sounds()[1]
   var r = get_voice_report(snd, 1, 0.5, 1.2)
   print("Pulses found: {r.num_pulses}")
   print("Local jitter: {100 * r.jitter_local} %")
   print("HNR: {r.hnr} dB")

When a measure is undefined (e.g. on an unvoiced selection), the corresponding field holds NaN and prints as ``nan`` (or
``undefined`` when serialised through JSON). A NaN field can be tested with the standard ``x != x`` idiom, since NaN
compares unequal to itself.

------------

.. function:: get_h1h2(sound as Sound, channel as Integer, time as Number [, options as Table])

Returns H1–H2, in dB: the difference between the amplitudes of the first two harmonics at ``time``, a common correlate
of phonation type (breathier voices have a stronger first harmonic) [HAN1997]_. Returns NaN (``undefined``) if the
sound is unvoiced at that time. An error is raised if the analysis window (a few pitch periods centred on ``time``) does
not fit in the file.

f0 comes from the pitch tracker (with the pitch settings, unless ``options`` overrides them), and H1 and H2 are the
highest points of the spectrum within 10 % of f0 and of 2 × f0. The spectrum is taken in a Hann window lasting
``periods`` pitch periods (4 by default), without pre-emphasis. The values are raw: they include the boost of the vocal
tract's resonances, which depends on the vowel. Use :func:`get_h1h2_corrected` to compare vowels.

When the ``options`` table is omitted, every parameter comes from your pitch and formant settings. As for
:func:`get_pitch`, ``options`` can be written as a literal (``{ "min_pitch": 100, "periods": 3 }``) or with the
:ref:`named-argument syntax <named_arguments>` (``min_pitch = 100, periods = 3``). Unknown keys raise an error.

Supported keys:

* ``method``, ``min_pitch``, ``max_pitch``, ``threshold``: the pitch tracker, as for :func:`get_pitch`.
* ``nyquist``, ``window_size``, ``lpc_order``: the formant tracker, as for :func:`get_formants` (used by the corrected
  measures only).
* ``periods`` (number): length of the analysis window, in pitch periods (at least 2; default 4).

Example::

   var snd = get_sounds()[1]
   var h = get_h1h2(snd, 1, 0.5)
   if h == h then
       print("H1-H2 = {h} dB")
   end

------------

.. function:: get_h1h2_corrected(sound as Sound, channel as Integer, time as Number [, options as Table])

Returns H1*–H2*, in dB: H1–H2 corrected for the boost of the first two formants, which makes values comparable across
vowels. Each harmonic's amplitude is lowered by the gain of F1 and F2 at its frequency, using the formula of Iseli &
Alwan [ISE2004]_ [ISE2007]_ (as in VoiceSauce [SHU2011]_): each formant is a digital resonator with unit gain at 0 Hz,
whose frequency and bandwidth are measured by the formant tracker at ``time``. Returns NaN if the sound is unvoiced or
if the formants cannot be measured. ``options`` are those of :func:`get_h1h2`.

The correction is only as good as the formants it is given: check that F1 and F2 are right (for instance with
:func:`get_harmonic_amplitudes`, which reports them) before relying on corrected values, especially for high voices,
where the formant tracker may mistake a harmonic for F1.

------------

.. function:: get_mean_h1h2(sound as Sound, channel as Integer, t1 as Number, t2 as Number [, options as Table])
              get_mean_h1h2_corrected(sound as Sound, channel as Integer, t1 as Number, t2 as Number [, options as Table])

Return the mean H1–H2 or H1*–H2* (dB) between ``t1`` and ``t2``: the measurement is taken every ``time_step`` seconds
from ``t1`` to ``t2``, and averaged over the voiced frames whose analysis window lies entirely inside ``[t1, t2]``, so
that what surrounds the interval (such as the consonants around a vowel) does not count. If the interval is too short
to hold a single window, it is measured at its midpoint. Returns NaN if no frame is voiced. ``options`` are those of
:func:`get_h1h2`, plus ``time_step`` (number, in seconds), which defaults to the time step of the pitch settings.

------------

.. function:: get_harmonic_amplitudes(sound as Sound, channel as Integer, time as Number [, options as Table])
              get_mean_harmonic_amplitudes(sound as Sound, channel as Integer, t1 as Number, t2 as Number [, options as Table])

Return all the values behind H1–H2 as a ``Table``, at a time point or averaged over an interval (each field over the
frames where it is defined). ``options`` are those of :func:`get_h1h2` (and of :func:`get_mean_h1h2` for the mean).
Undefined values are NaN.

============================  =====================================================================================
Field                         Description
============================  =====================================================================================
``f0``                        Fundamental frequency from the pitch tracker, in hertz.
``h1``, ``h2``                Amplitudes of the first two harmonics, in dB relative to a sine of amplitude 1 (a
                              component ``a · sin(2πft)`` measures ``20 · log10(a)``).
``h1h2``                      ``h1 − h2``, as returned by :func:`get_h1h2`.
``h1_frequency``              Frequency of the peak found near f0, in hertz.
``h2_frequency``              Frequency of the peak found near 2 × f0, in hertz.
``f1``, ``b1``                Frequency and bandwidth of F1 used for the correction, in hertz.
``f2``, ``b2``                Frequency and bandwidth of F2 used for the correction, in hertz.
``h1_corrected``              H1*: H1 minus the boost of F1 and F2 at ``h1_frequency``, in dB.
``h2_corrected``              H2*: H2 minus the boost of F1 and F2 at ``h2_frequency``, in dB.
``h1h2_corrected``            ``h1_corrected − h2_corrected``, as returned by :func:`get_h1h2_corrected`.
``voiced_frames``             Number of voiced frames that were measured (integer; 0 or 1 at a time point).
============================  =====================================================================================

Example::

   var snd = get_sounds()[1]
   var h = get_mean_harmonic_amplitudes(snd, 1, 0.45, 0.60, time_step = 0.005)
   var corrected = h["h1h2_corrected"]
   var f1 = h["f1"]
   print("H1*-H2* = {corrected} dB (F1 = {f1} Hz)")

------------

.. function:: export_figure(sound as Sound, path as String [, options as Table])
              export_figure(annot as Annotation, path as String [, options as Table])

Writes a publication figure of a sound, or of an annotation and the sound it is bound to, to the file ``path``. This is
the figure that the ``Export figure`` dialog makes (see :ref:`figure-export`), so that figures can be produced in batch.
``export_figure()`` also writes plots of data and models: see :ref:`plotting`.
The format is given by the extension of ``path``: ``.pdf`` and ``.svg`` give vector files, ``.png`` and ``.tif``/``.tiff``
give raster images (TIFF depends on your Qt installation). The analyses (spectrogram, pitch, intensity, formants) use
your current settings, as in the sound views.

Without options, the figure shows the waveform and the spectrogram of channel 1 over the whole file and, for an
annotation, all its layers, with their anchors drawn across the signal panels. The style does not depend on what
was last chosen in the dialog: a script makes the same figure on every machine. As for :func:`get_pitch`, ``options`` can
be written as a literal (``{ "t1": 1.2, "t2": 2.4, "formants": true }``) or with the
:ref:`named-argument syntax <named_arguments>` (``t1 = 1.2, t2 = 2.4, formants = true``). Unknown keys and invalid
values raise an error, and nothing is written.

Content:

* ``t1``, ``t2`` (numbers): time range, in seconds. Default: the whole file.
* ``panels`` (List of strings): signal panels from top to bottom, among ``"waveform"``, ``"spectrogram"``, ``"pitch"``
  and ``"intensity"``. Default: ``["waveform", "spectrogram"]``. An empty list draws only the layers.
* ``channel`` (integer): channel shown in the panels, or 0 for the average of all channels. Default: 1.
* ``layers`` (List of integers): layers of the annotation to show, from top to bottom. Default: all of them.
* ``formants`` (boolean): formant tracks as dots over the spectrogram.
* ``pitch_overlay`` (boolean): pitch contour over the spectrogram, with its own axis on the right.
* ``pulses`` (boolean): glottal pulses over the waveform.
* ``pitch_scale`` (string): ``"linear"`` (Hz, the default), ``"log"`` (Hz on a logarithmic axis) or ``"semitones"``
  (semitones re 100 Hz), for pitch panels and the pitch overlay.
* ``pitch_dots`` (boolean): draw pitch as one dot per analysis frame instead of a line.

Layers and anchors:

* ``project`` (boolean): draw the anchors of the layers across the signal panels. Default: ``true``.
* ``continuous`` (boolean): draw each anchor as one line from the top panel down to its layer.
* ``anchor_style`` (string): ``"dash"`` (default), ``"dot"`` or ``"solid"``.
* ``anchor_width`` (number): width of the anchor lines, in points (default: 0.5).
* ``layer_names`` (boolean): show the names of the layers. Default: ``true``.
* ``layer_height`` (number): height of a layer relative to a signal panel (default: 0.35).

Axes and style:

* ``y_labels``, ``time_labels`` (strings): ``"ticks"`` (default) or ``"ends"`` to label only the ends of the axes.
* ``relative_time`` (boolean): start the time axis at 0.
* ``width``, ``height`` (numbers): size of the figure, in centimetres (default: 16 × 10).
* ``font`` (string), ``font_size`` (number, in points): default Noto Sans, 10 pt.
* ``dpi`` (integer): resolution of PNG and TIFF files, and of the spectrogram in PDF and SVG files (default: 300).
* ``colour`` (boolean): colour instead of greyscale (``color`` is accepted too).
* ``title`` (string): a title above the figure.

Example::

   var annot = get_annotations()[1]

   # Waveform, spectrogram with formants, and the first two layers, for a journal column.
   export_figure(annot, "/home/me/figures/fig1.pdf", t1 = 12.4, t2 = 13.1, layers = [1, 2], formants = true, width = 8.5, height = 7)

   # Every annotation of the project as a PNG with a pitch panel, named after the annotation file.
   for a in get_annotations() do
       var name = strip_extension(get_base_name(a.path))
       export_figure(a, "/home/me/figures/" & name & ".png", { "panels": ["waveform", "pitch"], "pitch_scale": "semitones" })
   end


Spectrum, spectral level and spectral shape
-------------------------------------------

.. function:: get_spectrum(sound as Sound, channel as Integer, t1 as Number, t2 as Number [, options as Table])

Computes an FFT spectrum from the sound between ``t1`` and ``t2`` on the specified channel and returns a ``Spectrum`` object.
The resulting spectrum can be queried for its properties and values (see Fields below).

Supported keys of ``options`` (unknown keys raise an error):

* ``window_type`` (string): ``"Gaussian"`` (default), ``"Hann"``, ``"Hamming"``, ``"Blackman"``, ``"Bartlett"``,
  ``"Kaiser"`` or ``"Rectangular"``.
* ``zero_padding`` (integer): zero-padding factor (2 by default; 1 for none).
* ``preemphasis`` (number): pre-emphasis threshold, in Hz (50 by default; 0 for none).
* ``max_frequency`` (number): the highest frequency, in Hz (0, the default, for the Nyquist frequency).
* ``dynamic_range`` (number): the range below the peak, in dB (70 by default).
* ``lpc_order`` (integer): also compute the LPC envelope of that order (0, the default, for none).

Example::

   var snd = get_sounds()[1]
   var spec = get_spectrum(snd, 1, 0.5, 0.55)
   print(spec.bin_count)
   print(spec.bandwidth)

------------

.. function:: get_spectral_level(sound as Sound, channel as Integer, time as Number, frequency as Number [, options as Table])
              get_spectral_level(sound as Sound, channel as Integer, t1 as Number, t2 as Number, frequency as Number [, options as Table])

Returns the level of the spectrum at ``frequency`` (in Hz), in dB. With one time, the analysis window lasts
``window_size`` seconds (25 ms by default) and is centred on ``time``; with two times, the window is ``[t1, t2]``. A
window that runs past the start or the end of the file is clipped.

The spectrum is that of the FFT spectrum view (see :ref:`spectral-slice`): the window is pre-emphasised and weighted with
the window type of the spectrogram settings, and the level is the power spectral density, so the value lies on the
curve that the view draws for the same window. It is computed exactly at ``frequency`` rather than read from the
nearest FFT bin. Because of pre-emphasis, the levels of high frequencies are raised; pass ``preemphasis = 0`` to measure
the spectrum of the signal itself. An error is raised if ``frequency`` is negative or above the Nyquist frequency.

Supported keys of ``options`` (table literal or :ref:`named arguments <named_arguments>`; unknown keys raise an
error):

* ``window_size`` (number, with one time only): duration of the analysis window, in seconds.
* ``window_type`` (string): ``"Gaussian"``, ``"Hann"``, ``"Hamming"``, ``"Blackman"``, ``"Bartlett"``, ``"Kaiser"`` or
  ``"Rectangular"`` (case does not matter).
* ``preemphasis`` (number): pre-emphasis threshold, in Hz (0 = no pre-emphasis).

The level of a single frequency depends on the window and on what lies near it in the spectrum: to measure the amplitude
of a harmonic, measure at the harmonic's frequency with a window long enough to resolve the harmonics (several pitch
periods), or use :func:`get_harmonic_amplitudes` for the first two.

Example::

   var snd = get_sounds()[1]

   # Level at 1500 Hz in 25 ms around 0.5 s, with the spectrogram settings.
   var a = get_spectral_level(snd, 1, 0.5, 1500)

   # Same, without pre-emphasis, over an explicit window with a Hann window.
   var b = get_spectral_level(snd, 1, 0.48, 0.52, 1500, preemphasis = 0, window_type = "hann")

------------

.. function:: get_spectral_moments(sound as Sound, channel as Integer, time as Number, window as Number, min_freq as Number, max_freq as Number [, options as Table])

Computes the four spectral moments at the given time on the specified channel. ``window`` is the analysis
window duration (in seconds), and ``min_freq``/``max_freq`` define the frequency range (in Hz); a ``max_freq`` of 0
means the Nyquist frequency. A window that runs past the start or the end of the file is moved inside it.

Returns a ``Table`` with the following keys:

* ``cog``: centre of gravity (1st moment), in Hz
* ``spread``: standard deviation (2nd moment), in Hz
* ``skewness``: skewness (3rd moment), dimensionless
* ``kurtosis``: excess kurtosis (4th moment), dimensionless

Supported keys of ``options`` (table literal or :ref:`named arguments <named_arguments>`; unknown keys raise an
error). The defaults are those of the spectral shape query, not the spectrogram settings:

* ``window_type`` (string): ``"Gaussian"`` (default), ``"Hann"``, ``"Hamming"``, ``"Blackman"``, ``"Bartlett"``,
  ``"Kaiser"`` or ``"Rectangular"`` (case does not matter).
* ``preemphasis`` (number): pre-emphasis threshold, in Hz (default: 50; 0 = no pre-emphasis).
* ``frames`` (integer): number of analysis windows whose power spectra are averaged (Welch's method; default: 1).
  The windows last ``window`` seconds each, overlap by half and are centred together on ``time``, so that
  ``frames`` windows span ``window * (frames + 1) / 2`` seconds.

Example::

   var snd = get_sounds()[1]
   var m = get_spectral_moments(snd, 1, 0.5, 0.025, 1000, 10000)
   print("COG = " & m["cog"])
   print("Skewness = " & m["skewness"])

   # Average three 25 ms frames (50 ms of signal), without pre-emphasis.
   var m3 = get_spectral_moments(snd, 1, 0.5, 0.025, 1000, 10000, frames = 3, preemphasis = 0)

------------

.. function:: get_spectral_flatness(sound as Sound, channel as Integer, time as Number, window as Number, min_freq as Number, max_freq as Number [, options as Table])

Returns the spectral flatness (also known as Wiener entropy) at the given time on the specified channel: the ratio of
the geometric mean to the arithmetic mean of the power between ``min_freq`` and ``max_freq`` (in Hz; a ``max_freq``
of 0 means the Nyquist frequency). By default, the result is in dB, ``10 * log10(ratio)``; with ``scale = "linear"``,
it is the ratio itself, between 0 and 1. The arguments and the other options are those of
:func:`get_spectral_moments`, and the result is the ``Flatness`` column of a spectral shape query with the same
settings.

Supported keys of ``options``, in addition to those of :func:`get_spectral_moments`:

* ``scale`` (string): ``"dB"`` (default) or ``"linear"`` (case does not matter).

Flatness is 0 dB (a ratio of 1) for a perfectly flat spectrum and decreases as the energy concentrates in fewer
frequencies: noise (frication) scores close to 0 dB, harmonics and formants much lower. From a single window, even white noise has an expected flatness of about -2.5 dB, because
each frequency bin fluctuates around the true level; averaging frames (``frames`` option) brings it closer to 0 dB.
Pre-emphasis tilts the spectrum, and thus changes flatness as well.

An error is raised if ``time`` lies outside the file, if the window is too short to analyse or if the frequency range
is empty. The result is NaN if the range holds no power (digital silence).

Example::

   var snd = get_sounds()[1]

   # Flatness between 500 and 8000 Hz, five 25 ms frames averaged, without pre-emphasis.
   var sf = get_spectral_flatness(snd, 1, 0.5, 0.025, 500, 8000, frames = 5, preemphasis = 0)
   print("Flatness = {sf} dB")

   # The same, as a ratio between 0 and 1.
   var ratio = get_spectral_flatness(snd, 1, 0.5, 0.025, 500, 8000, frames = 5, preemphasis = 0, scale = "linear")


Reporting functions
-------------------

These convenience functions display acoustic measurements in the output panel for the sound loaded in the
current view. They are typically used from the console or from scripts attached to keyboard shortcuts. They are
implemented in the standard library (``speech_analysis``) on top of the measurement functions above, and are only
available when Phonometrica runs with its graphical interface.

.. function:: report_intensity(time as Number)

Displays the intensity at the given time in the current view.

------------

.. function:: report_mean_intensity(t1 as Number, t2 as Number)

Displays the mean intensity between ``t1`` and ``t2`` in the current view.

------------

.. function:: report_pitch(time as Number)

Displays the pitch at the given time in the current view.

------------

.. function:: report_mean_pitch(t1 as Number, t2 as Number)

Displays the mean pitch between ``t1`` and ``t2`` in the current view.

------------

.. function:: report_formants(time as Number)

Displays the values of the visible formants at the given time in the current view.

------------

.. function:: report_mean_formants(t1 as Number, t2 as Number)

Displays the mean formant values between ``t1`` and ``t2`` in the current view (see :func:`get_mean_formants`).


Frequency conversion
--------------------

.. function:: hertz_to_bark(f)

Converts frequency ``f`` (in Hertz) to bark. See [TRA1990]_.

Note: if ``f`` is an ``Array``, the conversion is applied to all the elements in the array.

------------

.. function:: bark_to_hertz(z)

Converts frequency ``z`` (in bark) to Hertz. See [TRA1990]_.

Note: if ``z`` is an ``Array``, the conversion is applied to all the elements in the array.

------------

.. function:: hertz_to_erb(f)

Converts frequency ``f`` (in Hertz) to ERB units. See [GLA1990]_.

Note: if ``f`` is an ``Array``, the conversion is applied to all the elements in the array.

------------

.. function:: erb_to_hertz(e)

Converts frequency ``e`` (in ERB units) to Hertz. See [GLA1990]_.

Note: if ``e`` is an ``Array``, the conversion is applied to all the elements in the array.

------------

.. function:: hertz_to_mel(f)

Converts frequency ``f`` (in Hertz) to mel.

Note: if ``f`` is an ``Array``, the conversion is applied to all the elements in the array.

------------

.. function:: mel_to_hertz(mel)

Converts frequency ``mel`` (in mel) to Hertz.

Note: if ``mel`` is an ``Array``, the conversion is applied to all the elements in the array.

------------

.. function:: hertz_to_semitones(f0 [, ref])

Converts frequency ``f0`` (in Hertz) to semitones, using ``ref`` as a reference frequency (in Hertz). If ``ref`` is not provided,
it is equal to 100 Hz.

Note: if ``f0`` is an ``Array``, the conversion is applied to all the elements in the array.

------------

.. function:: semitones_to_hertz(st [, ref])

Converts the number of semitones ``st`` to Hertz, using ``ref`` as a reference frequency (in Hertz). If ``ref`` is not provided,
it is equal to 100 Hz.

Note: if ``st`` is an ``Array``, the conversion is applied to all the elements in the array.


Sound fields
------------


.. attribute:: path

Returns the path of the sound file.

------------

.. attribute:: duration

Returns the duration of the file in seconds.

------------

.. attribute:: sample_rate

Returns the sample rate of the file in Hertz.

------------

.. attribute:: nchannel

Returns the number of channels in the file.


Spectrum fields
---------------

.. attribute:: path

Returns the path of the spectrum file, or an empty string for a spectrum computed on the fly with ``get_spectrum``.

------------

.. attribute:: bin_count

Returns the number of frequency bins in the spectrum.

------------

.. attribute:: sample_rate

Returns the sample rate (in Hz) of the sound from which the spectrum was computed.

------------

.. attribute:: bandwidth

Returns the bandwidth (frequency resolution) of the spectrum in Hz.

------------

.. attribute:: max_frequency

Returns the maximum frequency in the spectrum (in Hz).

------------

.. attribute:: start_time

Returns the start time (in seconds) of the analysis window.

------------

.. attribute:: end_time

Returns the end time (in seconds) of the analysis window.

------------

.. attribute:: peak_dB

Returns the peak power level in dB.

------------

.. attribute:: floor_dB

Returns the floor power level in dB.

------------

.. attribute:: lpc_order

Returns the LPC order used for spectral envelope estimation, or 0 if no LPC was computed.

------------

.. attribute:: has_lpc

Returns ``true`` if an LPC spectral envelope has been computed.

------------

.. attribute:: frequencies

Returns the frequency of each bin, in Hz, as an ``Array``.

------------

.. attribute:: levels

Returns the power in each bin, in dB, as an ``Array`` (on the bins of ``frequencies``).

------------

.. attribute:: lpc_levels

Returns the LPC envelope, in dB, on the same bins, as an ``Array`` (empty if no LPC envelope was computed).


------------

.. [GLA1990] Glasberg, Brian R & Brian C.J Moore. 1990. Derivation of auditory filter shapes from notched-noise data. *Hearing Research* 47(1–2). 103–138.

.. [TRA1990] Traunmüller, Hartmut. 1990. Analytical expressions for the tonotopic sensory scale. *The Journal of the Acoustical Society of America* 88(1). 97–100.
