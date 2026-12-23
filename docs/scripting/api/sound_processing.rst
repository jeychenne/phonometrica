Signal processing
=================

The functions on this page work on the samples of a sound, which are obtained with :func:`get_samples`. They can be used to implement a measurement that Phonometrica does not offer, or to create stimuli, which are saved with :func:`write_sound`. For common operations such as filtering or resampling,
use the functions that :ref:`write a modified copy <modified-copies>` of a sound.

A signal is an :doc:`array <array>` with one dimension. If it contains a missing value, an error occurs, except in :func:`median_filter`. The calculations apply to all the samples at once, for example ``samples * 0.5`` or ``a + b``.

The following script adds a white noise to a sound, with a signal-to-noise ratio of 10 dB:

.. code:: phon

   var sound = get_sounds()[1]
   var x = get_samples(sound, 1)
   var noise = Array([2 * random() - 1 for value in x])

   var ratio = sum(x * x) / sum(noise * noise)
   noise = noise * sqrt(ratio / 10 ^ (10 / 10))
   write_sound(x + noise, sound.sample_rate, "/home/ana/noisy.wav")


Creation of a sound
-------------------

.. function:: write_sound(samples as Array, sample_rate as Number, path as String [, options as Table])
              write_sound(channels as List, sample_rate as Number, path as String [, options as Table])

Writes samples to a new sound file and returns the sound, which is not added to the project. The extension of ``path`` determines the format, as for the other :ref:`functions that write a sound <modified-copies>`.

An array with one dimension gives a mono sound. For several channels, use a list that contains one array per channel, all of the same length, or an array with one row per sample and one column per channel:

.. code:: phon

   var left = get_samples(sound1, 1)
   var right = get_samples(sound2, 1)
   write_sound([left, right], sound1.sample_rate, "/home/ana/stereo.wav")

.. list-table::
   :header-rows: 1
   :widths: 25 75

   * - Option
     - Value
   * - ``bit_depth``
     - Number of bits per sample: 16 (the default), 24 or, for a WAV file only, 32. This option does not apply to compressed formats (OGG and MP3).
   * - ``overwrite``
     - ``true`` to replace a file that belongs to the project, which is an error by default

Samples must be between -1 and 1. Those that exceed these limits are clipped, and a warning is displayed in the console. With a bit depth of 32, they are kept as they are.


Windows and pre-emphasis
------------------------

.. function:: window_function(type as String, n as Integer)

Returns a window of ``n`` values, by which a signal of the same length can be multiplied before its analysis. The type is ``"gaussian"``, ``"hann"``, ``"hamming"``, ``"blackman"``, ``"bartlett"``, ``"kaiser"`` or ``"rectangular"``.

------------

.. function:: preemphasis(samples as Array, sample_rate as Number, frequency as Number)

Returns the signal with a pre-emphasis of 6 dB per octave above ``frequency``. Each sample is reduced by a proportion of the previous one, *x*\ :sub:`i` − *a* *x*\ :sub:`i−1`, where *a* is exp(−2π × frequency / sample rate). The first sample is not modified.


Linear prediction
-----------------

.. function:: get_lpc_coefficients(samples as Array, order as Integer)

Returns the coefficients of the linear prediction, which are calculated with Burg's method, as in the measurement of formants. The array contains ``order + 1`` values: 1, *a*\ :sub:`1`, *a*\ :sub:`2`, etc., such that the predicted value of *x*\ :sub:`i` is −(*a*\ :sub:`1` *x*\ :sub:`i−1` + *a*\ :sub:`2` *x*\ :sub:`i−2` + ...). The values are missing
if the signal cannot be analyzed, for example if it is silent.

------------

.. function:: get_formants(coefficients as Array, sample_rate as Number)

Returns the resonances that correspond to LPC coefficients, by increasing frequency. As in the measurement of the formants of a :doc:`sound <sound>`, each row contains the frequency and the bandwidth of a resonance. However, all the resonances are returned, including those that a measurement of formants would leave out because of their very low or very high frequency.

.. code:: phon

   var x = preemphasis(get_samples(sound, 1, 0.5, 0.525), sound.sample_rate, 50)
   x = x * window_function("gaussian", len(x))
   var coefficients = get_lpc_coefficients(x, 12)
   print(get_formants(coefficients, sound.sample_rate))

In this example, the sound should first be converted with :func:`resample` to twice the maximum frequency of the formants, since the analysis covers all the frequencies up to half the sample rate.


Fourier transform
-----------------

.. function:: fft(samples as Array [, n as Integer])

Returns the Fourier transform of a signal, to which zeros are added if its length is less than ``n``. The result is a ``Table`` with the arrays ``real`` and ``imag``, and with ``length``, the number of samples that were transformed. Only the frequencies from 0 to half the sample rate are given, since the others are symmetric:
the value number *k* corresponds to the frequency (*k* − 1) × sample rate / ``length``.

The values are not divided by the number of samples. To obtain a spectrum in dB, :func:`get_spectrum` is simpler.

.. code:: phon

   var spectrum = fft(x)
   var amplitude = sqrt(spectrum["real"] ^ 2 + spectrum["imag"] ^ 2)

------------

.. function:: inverse_fft(spectrum as Table)

Returns the signal that corresponds to a Fourier transform: ``inverse_fft(fft(x))`` is ``x``. The table has the same keys as the result of :func:`fft`, whose arrays can be modified. The following script removes all the frequencies above 1000 Hz:

.. code:: phon

   var spectrum = fft(x)
   var last = to_int(1000 * spectrum["length"] / sound.sample_rate) + 1
   for i = last + 1 to len(spectrum["real"]) do
       spectrum["real"][i] = 0
       spectrum["imag"][i] = 0
   end
   var filtered = inverse_fft(spectrum)


Comparison and smoothing
------------------------

.. function:: cross_correlation(x as Array, y as Array [, options as Table])

Compares two signals with all the possible lags between them. The result is a ``Table`` with two arrays: ``lags``, in samples, and ``values``. A positive lag means that ``x`` is late with respect to ``y``. If the two arguments are the same signal, the result is its autocorrelation.

.. code:: phon

   var result = cross_correlation(x, y)
   var best = 1
   for i, value in result["values"] do
       if value > result["values"][best] then
           best = i
       end
   end
   print("Lag: {result["lags"][best] / sound.sample_rate} s")

.. list-table::
   :header-rows: 1
   :widths: 25 75

   * - Option
     - Value
   * - ``max_lag``
     - Largest lag in both directions, in samples. By default, all the lags are calculated.
   * - ``normalize``
     - ``false`` to obtain the sum of the products. By default, it is divided so that the values are between -1 and 1, and 1 represents identical signals.

This function must not be confused with :func:`correlation`, which is a statistical test.

------------

.. function:: median_filter(x as Array, n as Integer)

Replaces each value with the median of the ``n`` values around it, where ``n`` is an odd number. This removes isolated errors from a contour, such as octave jumps. Fewer values are used at both ends. Missing values are left out and remain missing, so that voiceless stretches are preserved:

.. code:: phon

   var contour = get_pitch_contour(sound, 1, 0, sound.duration)
   var smooth = median_filter(contour["values"], 5)
