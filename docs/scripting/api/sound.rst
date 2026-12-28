.. _sound-type:

Sounds
======

A ``Sound`` represents a sound file. The functions on this page measure sounds, with the same methods as the :ref:`sound view <sound-view>`, and create modified copies of them.

The following script measures the mean pitch and the formants of a stretch of sound:

.. code:: phon

   var sound = get_sounds()[1]

   var f0 = get_mean_pitch(sound, 1, 12.5, 12.7, min_pitch = 75, max_pitch = 400)
   var formants = get_mean_formants(sound, 1, 12.5, 12.7, max_frequency = 5500)
   print("F0 = {round(f0)} Hz, F1 = {round(formants[1, 1])} Hz, F2 = {round(formants[2, 1])} Hz")

The second argument of the measurement functions is the channel. Channels are numbered from 1, and 0 represents the average of all the channels. Times are in seconds, and frequencies in Hertz. A measurement that is not possible, for example the jitter of a voiceless
sound, has the value ``nan``, which can be detected with :func:`is_nan`:

.. code:: phon

   var sound = get_sounds()[1]
   var h1h2 = get_h1h2(sound, 1, 12.6)
   if is_nan(h1h2) then
       print("undefined")
   end

.. note::

   Options that are not given have the value that is set in the :ref:`preferences <preferences>`. If your results must be reproducible on another computer, indicate them explicitly, or call :func:`reset_settings` at the beginning of the script.


Access to sounds
----------------

.. function:: get_sounds()

Returns the list of the sounds in the project.

------------

.. function:: get_sound(path as String)

Returns the sound of the project whose path is ``path``, or ``null`` if it is not in the project. To open a file in all cases, use :func:`load`. The sound that is associated with an annotation is in its field ``sound``.

Fields
~~~~~~

.. list-table::
   :widths: 25 75

   * - ``path``
     - Path of the file
   * - ``duration``
     - Duration in seconds
   * - ``sample_rate``
     - Sample rate in Hertz
   * - ``nchannel``
     - Number of channels

------------

.. function:: get_samples(sound as Sound, channel as Integer [, t1 as Number, t2 as Number])

Returns the samples of a channel, or of a part of it, as an ``Array`` of numbers between -1 and 1. They can be analyzed or modified with the functions for :doc:`signal processing <sound_processing>`, and saved with :func:`write_sound`.


Pitch
-----

.. function:: get_pitch(sound as Sound, channel as Integer, time as Number [, options as Table])

Returns F0 at a given time, or ``nan`` if the sound is voiceless.

------------

.. function:: get_mean_pitch(sound as Sound, channel as Integer, t1 as Number, t2 as Number [, options as Table])

Returns the mean F0 of the voiced frames between two times, or ``nan`` if there are none.

------------

.. function:: get_pitch_contour(sound as Sound, channel as Integer, t1 as Number, t2 as Number [, options as Table])

Returns the pitch contour between two times. The result is a ``Table`` with two arrays: ``times``, and ``values``, in which ``nan`` indicates a voiceless frame. If you need many values, this function is much faster than repeated calls of :func:`get_pitch`.

.. code:: phon

   var sound = get_sounds()[1]
   var contour = get_pitch_contour(sound, 1, 12, 13, min_pitch = 75, max_pitch = 400)
   var times = contour["times"]
   var values = contour["values"]
   for i = 1 to len(times) do
       if values[i] > 0 then
           print(times[i], values[i])
       end
   end

The three functions have the following options, which are described in :ref:`pitch-track`:

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Option
     - Value
   * - ``method``
     - ``"praat"`` (the default), ``"harvest"``, ``"rapt"``, ``"reaper"`` or ``"swipe"``
   * - ``min_pitch``, ``max_pitch``
     - Limits of F0
   * - ``time_step``
     - Interval between two frames, in seconds (not for :func:`get_pitch`)
   * - ``threshold``
     - Voicing threshold
   * - ``silence_threshold``
     - Proportion of the highest amplitude below which a frame is unvoiced
   * - ``octave_cost``
     - Preference for high candidates, per octave
   * - ``octave_jump_cost``
     - Penalty for a jump of one octave between two frames
   * - ``voicing_cost``
     - Penalty for a transition between voiced and unvoiced frames
   * - ``use_gaussian``
     - ``true`` for the option **Very accurate**, which uses a longer window
   * - ``context``
     - Only for :func:`get_pitch`: duration of the signal that is analyzed on each side, in seconds (0.2 by default). With 0, the measurement is faster but less reliable.

The options from ``silence_threshold`` to ``use_gaussian`` only apply to Praat's method, and are explained in :ref:`praat-pitch-settings`. If they are omitted, the values of the pitch settings of the sound view are used.

------------

.. function:: get_glottal_pulses(sound as Sound, channel as Integer, t1 as Number, t2 as Number [, options as Table])

Returns the times of the glottal pulses in an ``Array``. The options are ``f0_min`` and ``f0_max``, as for :func:`get_voice_report`.


Formants
--------

.. function:: get_formants(sound as Sound, channel as Integer, time as Number [, options as Table])

Returns the formants at a given time, as an ``Array`` with one row per formant. The first column contains the frequencies, and the second the bandwidths: F1 is at position ``[1, 1]``, F2 at ``[2, 1]``, and the bandwidth of F1 at ``[1, 2]``.

------------

.. function:: get_mean_formants(sound as Sound, channel as Integer, t1 as Number, t2 as Number [, options as Table])

Returns the mean formants between two times, in an ``Array`` with the same structure.

------------

.. function:: get_formant_track(sound as Sound, channel as Integer, t1 as Number, t2 as Number [, options as Table])

Returns the formants measured at regular intervals between two times, as a ``Table``. The keys ``times``, ``F1``, ``F2``... and ``B1``, ``B2``... (bandwidths) contain one ``Array`` each, and ``ceiling`` is the maximum frequency that was used.

.. code:: phon

   var sound = get_sounds()[1]
   var track = get_formant_track(sound, 1, 12.5, 12.7, time_step = 0.01, automatic = true)
   print("ceiling: {track["ceiling"]} Hz")
   for i = 1 to len(track["times"]) do
       print(track["times"][i], track["F1"][i], track["F2"][i])
   end

.. list-table:: Options
   :header-rows: 1
   :widths: 32 68

   * - Option
     - Value
   * - ``nformant``
     - Number of formants
   * - ``max_frequency``
     - Maximum frequency (the *ceiling*), in general 5000 Hz for men and 5500 Hz for women
   * - ``window_size``
     - Duration of the analysis window, in seconds
   * - ``lpc_order``
     - Order of the LPC analysis, in general twice the number of formants
   * - ``time_step``
     - Interval between two frames, in seconds (except for :func:`get_formants`, which measures a single point)

For :func:`get_mean_formants` and :func:`get_formant_track`, the maximum frequency can also be chosen automatically with the :ref:`Fast Track <automatic-formants>` method:

.. list-table::
   :header-rows: 1
   :widths: 32 68

   * - Option
     - Value
   * - ``automatic``
     - ``true`` to use Fast Track, in which case ``max_frequency`` and ``lpc_order`` cannot be given
   * - ``max_freq_low``, ``max_freq_high``
     - Lowest and highest maximum frequencies to try (5000 and 7000 Hz)
   * - ``fast_track_steps``
     - Number of frequencies to try (20)
   * - ``fast_track_coefficients``
     - Complexity of the curve that is fitted to each formant (5)
   * - ``fast_track_smooth``
     - ``false`` to obtain the raw measurements instead of the smooth curves


Intensity
---------

.. function:: get_intensity(sound as Sound, channel as Integer, time as Number [, options as Table])

Returns the intensity at a given time, in dB, as in Praat.

------------

.. function:: get_mean_intensity(sound as Sound, channel as Integer, t1 as Number, t2 as Number [, options as Table])

Returns the mean intensity between two times. The mean is calculated on the energy, and not on the values in decibels, as Praat does by default.

------------

.. function:: get_intensity_contour(sound as Sound, channel as Integer, t1 as Number, t2 as Number [, options as Table])

Returns the intensity contour as a ``Table`` with two arrays, ``times`` and ``values``.

The option ``min_pitch`` determines the duration of the analysis window, which is equal to 6.4 divided by this value. The last two functions also have an option ``time_step``, in seconds.


Voice quality
-------------

.. function:: get_voice_report(sound as Sound, channel as Integer, t1 as Number, t2 as Number [, options as Table])

Returns the measures of the :ref:`voice report <voice-report>` as a ``Table``. The options ``f0_min`` and ``f0_max`` are the limits of F0 (75 and 600 Hz by default).

.. code:: phon

   var sound = get_sounds()[1]
   var report = get_voice_report(sound, 1, 12.5, 12.7)
   print("Local jitter: {100 * report["jitter_local"]}%")
   print("HNR: {report["hnr"]} dB")

.. list-table::
   :header-rows: 1
   :widths: 40 60

   * - Key
     - Content
   * - ``num_pulses``
     - Number of glottal pulses
   * - ``mean_period``
     - Mean period, in seconds
   * - ``mean_f0``
     - Mean F0
   * - ``voiced_frame_fraction``
     - Proportion of voiced frames, between 0 and 1
   * - ``jitter_local``, ``jitter_rap``, ``jitter_ppq5``, ``jitter_ddp``
     - Measures of jitter, as proportions
   * - ``jitter_local_abs``
     - Absolute jitter, in seconds
   * - ``shimmer_local``, ``shimmer_apq3``, ``shimmer_apq5``, ``shimmer_apq11``
     - Measures of shimmer, as proportions
   * - ``shimmer_local_db``
     - Local shimmer, in dB
   * - ``hnr``
     - Harmonics-to-noise ratio, in dB

------------

.. function:: get_h1h2(sound as Sound, channel as Integer, time as Number [, options as Table])
              get_mean_h1h2(sound as Sound, channel as Integer, t1 as Number, t2 as Number [, options as Table])

Return H1–H2, i.e. the difference in dB between the amplitudes of the first two harmonics [HAN1997]_, at a given time or on average between two times.

------------

.. function:: get_h1h2_corrected(sound as Sound, channel as Integer, time as Number [, options as Table])
              get_mean_h1h2_corrected(sound as Sound, channel as Integer, t1 as Number, t2 as Number [, options as Table])

Return H1*–H2*, i.e. H1–H2 corrected for the effect of the first two formants. Use these functions to compare different vowels, and verify that the formants are correct, since the correction depends on them.

The options of these functions are the following:

.. list-table::
   :header-rows: 1
   :widths: 36 64

   * - Option
     - Value
   * - ``periods``
     - Duration of the analysis window, in number of periods (4 by default)
   * - ``method``, ``min_pitch``, ``max_pitch``, ``threshold``
     - Measurement of F0, as for :func:`get_pitch`
   * - ``nyquist``, ``window_size``, ``lpc_order``
     - Measurement of the formants, as for :func:`get_formants`. Here, ``nyquist`` is the maximum frequency.
   * - ``time_step``
     - For the means: interval between two measurements, in seconds

------------

.. function:: get_harmonic_amplitudes(sound as Sound, channel as Integer, time as Number [, options as Table])
              get_mean_harmonic_amplitudes(sound as Sound, channel as Integer, t1 as Number, t2 as Number [, options as Table])

Return all the values from which H1–H2 is calculated, as a ``Table``. The options are the same as above.

.. list-table::
   :header-rows: 1
   :widths: 36 64

   * - Key
     - Content
   * - ``f0``
     - Fundamental frequency
   * - ``h1``, ``h2``, ``h1h2``
     - Amplitudes of the first two harmonics and their difference, in dB
   * - ``h1_frequency``, ``h2_frequency``
     - Frequencies of the two harmonics
   * - ``f1``, ``b1``, ``f2``, ``b2``
     - Frequencies and bandwidths of the formants that are used for the correction
   * - ``h1_corrected``, ``h2_corrected``, ``h1h2_corrected``
     - Corrected values
   * - ``voiced_frames``
     - Number of voiced frames that were measured


Spectrum
--------

.. function:: get_spectrum(sound as Sound, channel as Integer, t1 as Number, t2 as Number [, options as Table])

Returns the :ref:`spectrum <spectral-slice>` of the signal between two times, as a ``Spectrum``.

.. code:: phon

   var sound = get_sounds()[1]
   var spectrum = get_spectrum(sound, 1, 12.55, 12.60, max_frequency = 5000)
   for i = 1 to spectrum.bin_count do
       print(spectrum.frequencies[i], spectrum.levels[i])
   end

.. list-table::
   :header-rows: 1
   :widths: 25 75

   * - Option
     - Value
   * - ``window_type``
     - ``"Gaussian"`` (the default), ``"Hann"``, ``"Hamming"``, ``"Blackman"``, ``"Bartlett"``, ``"Kaiser"`` or ``"Rectangular"``
   * - ``preemphasis``
     - Frequency from which high frequencies are amplified (50 Hz by default), or 0 for none
   * - ``max_frequency``
     - Highest frequency, or 0 for half the sample rate (the default)
   * - ``zero_padding``
     - Multiplication of the number of points of the spectrum (2 by default)
   * - ``dynamic_range``
     - Range of the levels below the peak, in dB (70 by default)
   * - ``lpc_order``
     - Order of the LPC envelope, or 0 for none (the default)

The result has the following fields:

.. list-table::
   :header-rows: 1
   :widths: 36 64

   * - Field
     - Content
   * - ``bin_count``
     - Number of points
   * - ``frequencies``, ``levels``
     - Frequency and level (in dB) of each point
   * - ``has_lpc``, ``lpc_order``, ``lpc_levels``
     - Presence, order and levels of the LPC envelope
   * - ``peak_dB``, ``floor_dB``
     - Highest and lowest levels
   * - ``bandwidth``
     - Frequency resolution
   * - ``max_frequency``, ``sample_rate``
     - Highest frequency, and sample rate of the sound
   * - ``start_time``, ``end_time``
     - Limits of the analysis window
   * - ``path``
     - Path of the file, if the spectrum was read from a file

------------

.. function:: get_spectral_level(sound as Sound, channel as Integer, time as Number, frequency as Number [, options as Table])
              get_spectral_level(sound as Sound, channel as Integer, t1 as Number, t2 as Number, frequency as Number [, options as Table])

Returns the level of the spectrum at a given frequency, in dB, around a time or between two times. The options are ``window_size`` (0.025 s by default, with a single time), ``window_type`` and ``preemphasis``. Use ``preemphasis = 0`` to measure the original signal. To measure a
harmonic, the window must contain several periods.

------------

.. function:: get_spectral_moments(sound as Sound, channel as Integer, time as Number, window as Number, min_freq as Number, max_freq as Number [, options as Table])

Returns the spectral moments around a given time, between two frequencies. ``window`` is the duration of the analysis window, in seconds, and 0 for ``max_freq`` represents half the sample rate. The keys of the result are ``cog`` (center of gravity), ``spread`` (standard deviation), ``skewness`` and
``kurtosis``.

.. code:: phon

   var sound = get_sounds()[1]
   var moments = get_spectral_moments(sound, 1, 12.6, 0.025, 1000, 10000, frames = 3)
   print("Center of gravity: {moments["cog"]} Hz")

.. list-table::
   :header-rows: 1
   :widths: 25 75

   * - Option
     - Value
   * - ``frames``
     - Number of windows, which overlap by half, whose spectra are averaged (1 by default). A higher number reduces the random variation of noises such as fricatives.
   * - ``window_type``
     - Type of window (``"Gaussian"`` by default)
   * - ``preemphasis``
     - Frequency of the pre-emphasis (50 Hz by default), or 0 for none

------------

.. function:: get_spectral_flatness(sound as Sound, channel as Integer, time as Number, window as Number, min_freq as Number, max_freq as Number [, options as Table])

Returns the spectral flatness, which is close to 0 dB for a noise and much lower for a harmonic sound. The arguments and the options are those of :func:`get_spectral_moments`. With ``scale = "linear"``, the result is a ratio between 0 and 1 instead of a value in dB.

Several windows should be averaged (option ``frames``): with a single one, even a white noise has a flatness of about -2.5 dB.

------------

.. function:: get_spectrogram(sound as Sound, channel as Integer, t1 as Number, t2 as Number [, options as Table])

Returns the spectrogram between two times as a ``Table``, with the arrays ``times``, ``frequencies`` and ``levels``. The latter contains the levels in dB, with one row per time and one column per frequency.

The options are ``time_step`` (0.002 s by default), ``window_size`` (for example 0.005 s for a wideband spectrogram and 0.03 s for a narrowband one), ``max_frequency``, ``preemphasis`` and ``window_type``.

------------

.. function:: get_zero_crossing(sound as Sound, channel as Integer, time as Number)

Returns the time of the zero crossing that is closest to ``time``.


.. _modified-copies:

Modified copies
---------------

The following functions write a new sound file and return it, except :func:`convert`, which returns nothing. The original is not modified, and the new sound is not added to the project: use ``phon.project.add_file(path)`` for this purpose.

The extension of ``path`` determines the format: ``.wav``, ``.aiff``, ``.flac``, ``.ogg`` or ``.mp3`` (if it is available on your system). Samples that exceed the maximum amplitude are clipped, and a warning is displayed in the console.

.. code:: phon

   # Mono file at 16 kHz, without low-frequency noise
   var sound = get_sounds()[1]
   var mono = convert_to_mono(sound, "/home/ana/mono.wav")
   var filtered = high_pass_filter(mono, 60, "/home/ana/filtered.wav")
   resample(filtered, 16000, "/home/ana/final.wav")

.. function:: extract_slice(sound as Sound, t_start as Number, t_end as Number, path as String)

Extracts the part between two times.

------------

.. function:: concatenate(sounds as List, path as String)

Places several sounds one after the other. They must have the same sample rate and the same number of channels.

------------

.. function:: convert(sound as Sound, format as String, path as String [, options as Table])

Converts a sound to another format: ``"wav"``, ``"aiff"``, ``"flac"``, ``"ogg"`` or ``"mp3"``. Here, the extension of ``path`` is not taken into account. The option ``sample_rate`` also modifies the sample rate.

------------

.. function:: resample(sound as Sound, sample_rate as Number, path as String)

Modifies the sample rate.

------------

.. function:: convert_to_mono(sound as Sound, path as String)

Averages the channels.

------------

.. function:: extract_channel(sound as Sound, channel as Integer, path as String)

Extracts one channel.

------------

.. function:: low_pass_filter(sound as Sound, cutoff as Number, path as String [, options as Table])
              high_pass_filter(sound as Sound, cutoff as Number, path as String [, options as Table])
              band_pass_filter(sound as Sound, f1 as Number, f2 as Number, path as String [, options as Table])
              band_stop_filter(sound as Sound, f1 as Number, f2 as Number, path as String [, options as Table])

Filter a sound (see :ref:`process-sound`). A low-pass filter keeps the frequencies below ``cutoff``, and a high-pass filter those above it. A band-pass filter keeps the frequencies between ``f1`` and ``f2``, and a band-stop filter removes them. To remove the hum of the electric network, use :func:`remove_hum`.

The option ``transition`` is the width of the transition between the two zones, in Hertz (100 at most by default), and ``attenuation`` the reduction of the frequencies that are removed, in dB (80 by default).

------------

.. function:: remove_dc_offset(sound as Sound, path as String)

Centers the signal on zero, by subtracting from each channel its mean over the whole sound (see :ref:`remove-dc-offset`).

------------

.. function:: remove_hum(sound as Sound, frequency as Number, path as String [, options as Table])

Removes the hum of the electric network and its harmonics (see :ref:`remove-hum`). The value of ``frequency`` is 50 or 60 Hz, depending on the country. For example, ``remove_hum(sound, 60, path, max_frequency = 2000)`` removes 60 Hz and its multiples up to 2000 Hz.

The option ``max_frequency`` is the frequency above which the harmonics are no longer removed, in Hertz (1000 by default).

------------

.. function:: change_level(sound as Sound, db as Number, path as String)

Amplifies the sound by ``db`` decibels, or attenuates it if the value is negative.

------------

.. function:: scale_peak(sound as Sound, peak as Number, path as String)

Modifies the level so that the highest amplitude is ``peak``, between 0 and 1, for example 0.99.

------------

.. function:: scale_intensity(sound as Sound, db as Number, path as String)

Modifies the level so that the mean intensity is ``db``, as in Praat. This is useful to give several stimuli the same intensity.


Current view
------------

The following functions concern the sound view or the annotation view that is currently displayed. They are only available in the application and are mainly intended for :ref:`plugins <page-plugins>`.

.. function:: get_current_sound()

Returns the sound of the current view, or ``null``.

------------

.. function:: get_selection()
              get_window()

Return the limits of the selection, or of the visible part of the sound, as a list ``[start, end]``. The result is ``null`` if there is none.

------------

.. function:: get_selection_duration()
              get_window_duration()

Return the duration of the selection (0 if there is none) or of the visible part.

------------

.. function:: set_selection(t1 as Number, t2 as Number)

Selects a part of the sound, and displays it if necessary.

------------

.. function:: get_visible_channels()

Returns the list of the visible channels, or ``[0]`` if the view displays their average.

------------

.. function:: get_current_layer()

Returns the number of the active layer, or ``null``.

------------

.. function:: get_selected_event()

Returns the selected event, as a ``Table`` with the keys ``layer``, ``event``, ``start``, ``end`` and ``text``, or ``null``.

------------

.. function:: play(sound as Sound [, t1 as Number, t2 as Number] [, options as Table])

Plays a sound or a part of it. With ``wait = true``, the script only continues at the end of the sound.

------------

.. function:: view(document as Document [, options as Table])

Opens a file of the project, or a concordance that was not saved yet, in a view. For a sound or an annotation, the options ``t1`` and ``t2`` select a part of it, and ``layer`` activates a layer. (For a plot, see :ref:`plotting`.)

The following script can be used in a plugin to go to the next label that ends with a question mark:

.. code:: phon

   var annot = get_current_annotation()
   var layer = get_current_layer()
   var selected = get_selected_event()
   var position = if selected then selected["end"] else 0 end

   for i = 1 to get_event_count(annot, layer) do
       if get_event_start(annot, layer, i) >= position and ends_with(get_event_text(annot, layer, i), "?") then
           view(annot, layer = layer, t1 = get_event_start(annot, layer, i), t2 = get_event_end(annot, layer, i))
           break
       end
   end

------------

.. function:: report_pitch(time as Number)
              report_mean_pitch(t1 as Number, t2 as Number)
              report_formants(time as Number)
              report_mean_formants(t1 as Number, t2 as Number)
              report_intensity(time as Number)
              report_mean_intensity(t1 as Number, t2 as Number)

Display a measurement of the sound in the current view, with the settings of this view.


Figures
-------

.. function:: export_figure(sound as Sound, path as String [, options as Table])
              export_figure(annot as Annotation, path as String [, options as Table])

Creates a :ref:`figure <figure-export>` of a sound or of an annotation, in the format that corresponds to the extension: ``.pdf``, ``.svg``, ``.png`` or ``.tif``. By default, the figure contains the waveform, the spectrogram and all the layers. The following
script exports one figure per annotation:

.. code:: phon

   for annot in get_annotations() do
       var name = strip_extension(get_base_name(annot.path))
       export_figure(annot, "/home/ana/{name}.pdf", t1 = 12.4, t2 = 13.1, layers = [1, 2], formants = true, width = 8.5, height = 7)
   end

.. list-table:: Content
   :header-rows: 1
   :widths: 30 70

   * - Option
     - Value
   * - ``t1``, ``t2``
     - Limits of the figure
   * - ``panels``
     - List of the plots, from top to bottom: ``"waveform"``, ``"spectrogram"``, ``"pitch"`` and ``"intensity"``
   * - ``channel``
     - Channel (1 by default), or 0 for the average
   * - ``layers``
     - List of the numbers of the layers
   * - ``formants``
     - ``true`` to draw the formants on the spectrogram
   * - ``pitch_overlay``
     - ``true`` to draw the pitch on the spectrogram
   * - ``pitch_scale``
     - ``"linear"`` (the default), ``"log"`` or ``"semitones"``
   * - ``pitch_dots``
     - ``true`` to represent the pitch by dots instead of a line
   * - ``pulses``
     - ``true`` to draw the glottal pulses on the waveform

.. list-table:: Layers
   :header-rows: 1
   :widths: 30 70

   * - Option
     - Value
   * - ``project``
     - ``false`` to avoid drawing the anchors across the plots
   * - ``continuous``
     - ``true`` to draw each anchor as a single line from the top to its layer
   * - ``anchor_style``, ``anchor_width``
     - Style of the lines, ``"dash"`` (the default), ``"dot"`` or ``"solid"``, and their width in points
   * - ``layer_names``
     - ``false`` to hide the names of the layers
   * - ``layer_height``
     - Height of a layer with respect to that of a plot (0.35 by default)

.. list-table:: Appearance
   :header-rows: 1
   :widths: 30 70

   * - Option
     - Value
   * - ``width``, ``height``
     - Size in centimeters (16 × 10 by default)
   * - ``title``
     - Title above the figure
   * - ``font``, ``font_size``
     - Font and its size in points (Noto Sans and 10 by default)
   * - ``color``
     - ``true`` for a figure in color instead of grayscale
   * - ``y_labels``, ``time_labels``
     - ``"ticks"`` (the default), or ``"ends"`` to label only the ends of the axes
   * - ``relative_time``
     - ``true`` to start the time axis at 0
   * - ``dpi``
     - Resolution of images and spectrograms (300 by default)

This function is only available in the application.


.. _frequency-conversion:

Conversion of frequencies
-------------------------

The following functions convert a frequency in Hertz to another scale, or the reverse. They accept a number or an ``Array``. The result is ``nan`` for a frequency that has no value on the scale (below zero, or zero in semitones).

.. list-table::
   :header-rows: 1
   :widths: 48 52

   * - Functions
     - Scale
   * - ``hertz_to_bark(f)``, ``bark_to_hertz(z)``
     - Bark [TRA1990]_
   * - ``hertz_to_erb(f)``, ``erb_to_hertz(e)``
     - ERB [GLA1990]_
   * - ``hertz_to_mel(f)``, ``mel_to_hertz(mel)``
     - Mel
   * - ``hertz_to_semitones(f [, ref])``, ``semitones_to_hertz(st [, ref])``
     - Semitones with respect to ``ref`` (100 Hz by default)

.. code:: phon

   print(hertz_to_bark(500))
   print(hertz_to_semitones(@[100, 200], 100))

To convert the columns of a concordance or of a dataset, with a reference for each group or for each speaker, see :func:`hertz_to_semitones`.


References
----------

.. [GLA1990] Glasberg, Brian R & Brian C.J Moore. 1990. Derivation of auditory filter shapes from notched-noise data. *Hearing Research* 47(1–2). 103–138.

.. [TRA1990] Traunmüller, Hartmut. 1990. Analytical expressions for the tonotopic sensory scale. *The Journal of the Acoustical Society of America* 88(1). 97–100.
