.. title:: Sound processing: resampling, filters, hum removal
.. meta::
   :description: Resample, filter and convert recordings, convert them to mono, change their amplitude, and remove hum and DC offset, for one or several files.

.. _process-sound:

Sound processing
================

The commands of the submenu **Process sound** create a modified copy of a sound, for example at another sample rate or without the hum of the electric network. The original file is not modified. The new sound is added to the
project, just after the original one, and opened in a new view. If you process several sounds at once, the new sounds are not opened.

If you save the new sound in another folder of your disk, it is added to the corresponding folder of the project, or at the end of the corpus if there is none.

.. list-table::
   :header-rows: 1
   :widths: 35 65

   * - Command
     - Result
   * - **Resample...**
     - A sound at another sample rate
   * - **Convert to mono...**
     - The average of the channels, or only one of them
   * - **Remove DC offset and hum...**
     - A sound that is centered on zero, without the hum of the electric network
   * - **Filter...**
     - A sound without some of its frequencies
   * - **Change amplitude...**
     - A louder or softer sound
   * - **Convert format...**
     - The same sound in another file format

The submenu is available in the menu **Speech**, in the menu **…** of the toolbar of sound and annotation views, and in the context menu of the file manager. If you select several sounds in the file manager, they are all
processed with the same settings.

To hide names and other personal information in a recording, see :ref:`anonymize`. To cut or join sounds, see :ref:`sound-file-operations`.

Settings
--------

All the commands open the same window, in which the corresponding section is already ticked. For **Convert format...**, no section is ticked: simply choose the format of the output. You can tick other sections to apply several operations at once. The line at the bottom summarizes the operations.

.. screenshot:: process-sound
   :alt: The dialog, with sections for the channels, the restoration, the filter, the sample rate, the amplitude and the output file

   Resampling a sound to 16 kHz.

The operations are applied in the following order. If the sample rate is reduced, however, the hum is removed and the filter is applied after the conversion. Their frequencies must therefore be below half the new rate.

**Channels**
   Calculates the average of the channels, or keeps only one of them. This section is not available if the sound is already mono.

**Restoration**
   Corrects two frequent defects of recordings: the :ref:`DC offset <remove-dc-offset>` and the :ref:`hum <remove-hum>` of the electric network.

**Filter**
   Removes a range of frequencies. A *low-pass* filter keeps the frequencies below the cutoff frequency, a *high-pass* filter those above it,
   a *band-pass* filter those inside a band, and a *band-stop* filter those outside it. For example, a high-pass filter at 60 Hz removes
   low-frequency noise. The plot shows the effect of the filter at each frequency. See :ref:`filter-settings`.

**Sample rate**
   Converts the sound to another sample rate. Frequencies above half the new rate are removed.

**Amplitude**
   Makes the sound louder or softer: by a number of decibels, up to a given peak, or to a given mean intensity. The last option is
   useful to give the same intensity to all the stimuli of an experiment, for instance 70 dB. Peak and intensity correspond to *Scale peak...* and
   *Scale intensity...* in Praat.

**Output**
   The name and the format of the new file: WAV, AIFF, FLAC, Ogg Vorbis or, if it is available on your system, MP3. The default name indicates the operations, e.g. ``speaker_16k_mono.wav``. If you process several sounds, choose
   the folder instead: the files are named automatically.

The processed sound has the same duration as the original one, and the signal is not delayed. Annotations of the original
sound can therefore be used with the new one.

If a sound becomes too loud, its highest peaks are clipped, and Phonometrica indicates the number of samples that are affected. In this case, choose
a lower level.

.. _remove-dc-offset:

DC offset
---------

The DC offset is a constant value added to the signal, which is then no longer centered on zero. It generally comes from the recording equipment. It is not audible in itself, but it can cause clicks where a sound is
cut or joined to another one, and it reduces the level that the sound can reach without being clipped.

The option **Remove the DC offset** subtracts from each channel its mean over the whole sound. The rest of the signal is not modified. If the offset varies in the course of the recording, use a high-pass filter instead.

.. _remove-hum:

Hum
---

The hum comes from the electric network. It generally has harmonics, i.e. multiples of the frequency of the network, which depends on the country where the recording was made:

.. list-table::
   :header-rows: 1
   :widths: 20 80

   * - Frequency
     - Regions
   * - 60 Hz
     - Most of the Americas, South Korea, Taiwan, the Philippines and Saudi Arabia
   * - 50 or 60 Hz
     - Japan, depending on the region
   * - 50 Hz
     - Most other countries

The filter removes a narrow band around the frequency of the network and around each of its harmonics, up to the frequency that you choose. The
attenuation is at least 60 dB within 1 Hz of the harmonic and 6 dB at 3 Hz. Beyond 5 Hz, the signal is not modified. The limit is 1000 Hz by
default. If you can still hear a buzz, choose a higher one. If the hum has few harmonics, a lower limit preserves the voice better.

.. warning::

   The filter also removes the parts of the voice that are in these bands, i.e. up to a fifth of the frequencies below the limit. We do not
   recommend making acoustic measurements on the result, since pitch, intensity and voice quality can all be affected. Use the original sound for
   measurements, and the new one for listening and transcription.

The filter needs about half a second of signal on each side of a point. Some of the hum may therefore remain at the beginning and at the end of
the file. For this reason, it is better to process a long recording before you cut it into short files.

.. _filter-settings:

Filter settings
---------------

The **cutoff frequency** is in the middle of the transition between the frequencies that are kept and those that are removed. At this
frequency, the gain is -6 dB, i.e. half the amplitude. The **transition width** determines the sharpness of the filter (100 Hz by default, or less if
the cutoff frequency is low). The **stopband attenuation** is the minimum attenuation of the frequencies that are removed (80 dB by default).

The filters are linear-phase FIR filters designed with the Kaiser window method [OPP2010]_. All frequencies are delayed by the same
amount, for which Phonometrica compensates exactly. As a result, rapid events such as bursts are not distorted, unlike with the
recursive filters used in some programs.

.. seealso::

   :ref:`modified-copies`, for the corresponding functions in scripts

References
----------

.. [OPP2010] Oppenheim, Alan V. & Ronald W. Schafer. 2010. *Discrete-time signal processing*, 3rd edn. Upper Saddle River, NJ: Pearson. (Section 7.6, the Kaiser window filter design method.)
