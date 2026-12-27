.. _sound-file-operations:

Operations on files
===================

Phonometrica can extract, combine and transform sounds and annotations. These operations always create new files, which are added to the
project: the original files are not modified. They are available when you right-click one or more files in the file manager.

.. list-table::
   :header-rows: 1
   :widths: 34 18 48

   * - Command
     - Files
     - Result
   * - **Extract slice...**
     - 1 sound or annotation
     - A part of the file, between two times
   * - **Concatenate sounds...**, **Concatenate annotations...**
     - 2 or more
     - The files one after the other
   * - **Process sound**
     - 1 or more sounds
     - A sound that is resampled, converted to mono, filtered, louder or softer, or in another format
   * - **Duplicate**
     - 1 annotation
     - A copy, whose name ends in ``_copy``
   * - **Extract layers...**
     - 1 annotation
     - An annotation that only contains some of the layers
   * - **Merge annotations...**
     - 2 or more annotations
     - An annotation that contains the layers of all the files

To hide names and other personal information in a recording, see :ref:`anonymize`.

Extraction of a slice
---------------------

Enter the **start** and the **end** of the slice in seconds. If the file is an annotation that is associated with a sound, you can extract the
annotation, the sound, or both. In the latter case, the new annotation is associated with the new sound.

In the new annotation, times start at 0. By default, the intervals that cross the start or the end of the slice are shortened. If you
untick **Clip events that cross the start or end of the slice**, they are removed instead.

Concatenation
-------------

Select the files, right-click them and choose the command. Drag the files in the list to change their order.

**Sounds** must have the same sample rate and the same number of channels. If this is not the case, use **Process sound** first to
convert them.

**Annotations** must have the same number of layers, with the same types (intervals or instants) in the same order. The first one determines the names of the
layers. The times of each annotation are shifted by the duration of the previous ones; if an annotation is not associated with a sound, enter its
duration. The result is not associated with any sound: to do so, concatenate the sounds in the same order, then bind
the annotation to the new sound.

.. _process-sound:

Sound processing
----------------

The command **Process sound** is available in the file manager, in the **Speech** menu and in the ``⋯`` menu of sound and annotation views. It opens a
dialog in which several operations can be applied at once. If you select several sounds in the file manager, they are all processed with the same
settings.

.. screenshot:: process-sound
   :alt: The dialog, with sections for the channels, the restoration, the filter, the sample rate, the amplitude and the output file

   Resampling a sound to 16 kHz.

The operations are applied in the following order. If the sample rate is reduced, however, the filter is applied after the
conversion.

**Channels**
   Calculates the average of the channels, or keeps only one of them.

**Restoration**
   Corrects two frequent defects of recordings. The *DC offset* is a constant value added to the signal, which is then no longer centered on zero.
   The *hum* comes from the electric network. Its frequency is 50 or 60 Hz, depending on the country, and it generally has harmonics,
   i.e. multiples of this frequency. See :ref:`remove-hum`.

**Filter**
   Removes a range of frequencies. A *low-pass* filter keeps the frequencies below the cutoff frequency, a *high-pass* filter those above it,
   a *band-pass* filter those inside a band, and a *band-stop* filter those outside it. For example, a high-pass filter at 60 Hz removes
   low-frequency noise. The plot shows the effect of the filter at
   each frequency.

**Sample rate**
   Converts the sound to another sample rate. Frequencies above half the new rate are removed.

**Amplitude**
   Makes the sound louder or softer: by a number of decibels, up to a given peak, or to a given mean intensity. The last option is
   useful to give the same intensity to all the stimuli of an experiment, for instance 70 dB. Peak and intensity correspond to *Scale peak...* and
   *Scale intensity...* in Praat.

**Output**
   The format and the name of the new file. The default name indicates the operations, e.g. ``speaker_16k_mono.wav``.

The processed sound has the same duration as the original one, and the signal is not delayed. Annotations of the original
sound can therefore be used with the new one.

If a sound becomes too loud, its highest peaks are clipped, and Phonometrica indicates the number of samples that are affected. In this case, choose
a lower level.

.. _remove-hum:

Hum
~~~

The filter removes a narrow band around the frequency of the network and around each of its harmonics, up to the frequency that you choose. The
attenuation is at least 60 dB within 1 Hz of the harmonic and 6 dB at 3 Hz. Beyond 5 Hz, the signal is not modified. The limit is 1000 Hz by
default. If you can still hear a buzz, choose a higher one. If the hum has few harmonics, a lower limit preserves the voice better.

.. warning::

   The filter also removes the parts of the voice that are in these bands, i.e. up to a fifth of the frequencies below the limit. We do not
   recommend making acoustic measurements on the result, since pitch, intensity and voice quality can all be affected. Use the original sound for
   measurements, and the new one for listening and transcription.

The filter needs about half a second of signal on each side of a point. Some of the hum may therefore remain at the beginning and at the end of
the file. For this reason, it is better to process a long recording before you cut it into short files.

Filter settings
~~~~~~~~~~~~~~~

The **cutoff frequency** is in the middle of the transition between the frequencies that are kept and those that are removed. At this
frequency, the gain is -6 dB, i.e. half the amplitude. The **transition width** determines the sharpness of the filter (100 Hz by default, or less if
the cutoff frequency is low). The **stopband attenuation** is the minimum attenuation of the frequencies that are removed (80 dB by default).

The filters are linear-phase FIR filters designed with the Kaiser window method [OPP2010]_. All frequencies are delayed by the same
amount, for which Phonometrica compensates exactly. As a result, rapid events such as bursts are not distorted, unlike with the
recursive filters used in some programs.

.. _annotation-file-operations:

Annotations
-----------

The new annotations keep the properties and the description of the original ones. If several files are combined and have different values for the same
property, the value of the first file (or of the base, for a merge) is kept. The format is that of the original file; you can choose between a
Phonometrica annotation and a Praat TextGrid.

.. _extract-layers:

Extraction of layers
~~~~~~~~~~~~~~~~~~~~

Tick the layers that you want to keep in the new annotation, which is associated with the same sound. The command is also available in the menu of the
layers when the annotation is open, in which case your unsaved changes are included (see :ref:`merge-layers`).

Merge
~~~~~

Use this command if several people annotated different aspects of the same recording, for example words and phones in one file and parts of speech in
another. Choose the **base**, which determines the sound and the description of the new file, and untick the layers that you do not need. The layers of the other
annotations are added after those of the base. If several layers have the same name, a number is added to it.

All the annotations must have the same duration, within 1 ms.

References
----------

.. [OPP2010] Oppenheim, Alan V. & Ronald W. Schafer. 2010. *Discrete-time signal processing*, 3rd edn. Upper Saddle River, NJ: Pearson. (Section 7.6, the Kaiser window filter design method.)
