.. title:: Spectrogram, pitch and formant display
.. meta::
   :description: Display the waveform, spectrogram, pitch, formants and intensity of a recording in Phonometrica, listen to it and measure it.

.. _sound-view:

Sound views
===========

A sound view displays a recording and lets you listen to it, navigate through it and measure it. To open one, double-click a sound
in the file manager. Annotations are opened in a similar view, which also contains layers (see :ref:`sound_annot`): everything on this page applies to both.

.. screenshot:: sound
   :alt: A sound view with the waveform, the spectrogram and its formant tracks, the pitch and the intensity

   A sound view, with a portion of the signal selected.

From top to bottom, the view contains a toolbar, an overview of the whole file and the plots of the part that is currently visible.
By default, the first 10 seconds of the recording are displayed.

A sound is loaded into memory as a whole when it is opened. One hour of a mono recording sampled at 44.1 kHz takes about 0.6 GB,
and twice as much in stereo. If a recording is too long for the memory of your computer, reduce its sample rate (see
:ref:`process-sound`) or divide it into several files (see :ref:`sound-file-operations`). A rate of 16 or 22.05 kHz is sufficient for most
analyses of speech.

Playback
--------

Press ``Space`` to play the selection or, if there is no selection, the visible part of the signal. Press it again to pause, then to
resume. Press ``Escape`` to stop. The toolbar contains the corresponding buttons: |play| plays the visible part, |playsel| the
selection, and |stop| stops playback. You can also click the selection in the time axis, above the plots, to play it.

.. _playback-speed:

Playback speed
~~~~~~~~~~~~~~

The button next to |stop| displays the current speed (``1×`` is the normal speed). Click it to choose a speed between 50% and 150%, or press
``Ctrl+[`` to slow down and ``Ctrl+]`` to speed up. The pitch of the voice does not change. A slower speed is useful when you transcribe
fast or overlapping speech.

The speed applies to all the views until you quit Phonometrica. It has no effect on the measurements or on the files.

Navigation
----------

.. list-table::
   :header-rows: 1
   :widths: 42 58

   * - Operation
     - Commands
   * - Move backward or forward
     - |backward| and |forward|, the arrow keys, or the mouse wheel
   * - Zoom in or out
     - |zoomin| and |zoomout|, ``+`` and ``-``, or ``Ctrl`` and the mouse wheel
   * - Zoom to the selection
     - |zoomsel|, or a click with the middle button of the mouse
   * - Display the whole file
     - |zoomall|
   * - Display a precise time or interval
     - **Go to time...** and **Select window** in the ``⋯`` menu

The **overview** also lets you navigate. The visible part is highlighted: drag it to move, or drag its edges to resize it. Click
elsewhere to center the view on this point, or drag the mouse to display the corresponding part of the recording.

Selection
---------

Click a plot to place the **cursor**, or drag the mouse to **select** a portion of the signal. To adjust a selection, drag one of its edges.
To remove it, click a plot with the right button of the mouse. The selection is described in the **Selection** tab of the
:ref:`inspector <inspector>`, which also measures it.

To move the cursor to the nearest point where the waveform crosses zero, press ``Ctrl+0``, or choose **Move to nearest zero crossing** in
the ``⋯`` menu. If a portion of the signal is selected, both of its edges are moved. Sounds that are cut at a zero crossing do
not produce a click when they are played.

.. _mouse-tracking:

With the button |mouse|, a crosshair follows the pointer and indicates the corresponding time and value: an amplitude, a frequency, a
pitch or an intensity, depending on the plot. The value is also displayed in the status bar.

Plots
-----

Use the **Display** menu to choose the plots that are displayed. If the sound has several channels, the submenu **Channels** lets you
display their average or each channel separately.

The settings of the plots are in the **Signal** tab of the inspector (**Display > Signal settings...**). They apply to all the
sounds, and to the measurements made in the view. It is therefore important to check that they are appropriate for the voice that you are
studying, especially the maximum frequency of the formants and the pitch range.

Waveform
~~~~~~~~

The submenu **Waveform scaling** determines the range of the vertical axis. With **Local scaling** (the default), it depends on the
highest amplitude in the visible part, so that it changes as you move. With **Global scaling**, it depends on the highest amplitude in the
file. With **Fixed**, it always ranges from -1 to +1.

Spectrogram
~~~~~~~~~~~

In the spectrogram, the darker a point, the higher the intensity at this time and frequency.

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Setting
     - Effect
   * - **Spectrogram type**
     - The length of the analysis window. A **wide-band** spectrogram (5 ms) shows the formants and the glottal pulses, a **narrow-band** one
       (25 ms) the individual harmonics. You can also choose another length.
   * - **Frequency range**
     - The highest frequency displayed (5000 Hz by default).
   * - **Window type**
     - The shape of the analysis window.
   * - **Pre-emphasis threshold**
     - Frequencies above this value are amplified, since the energy of speech decreases with frequency. With 0, the spectrum is not modified.
   * - **Dynamic range**
     - The difference between the highest intensity and the intensity that is displayed in white. A lower value gives a higher
       contrast.

Formants
~~~~~~~~

Formants are drawn over the spectrogram, which must therefore be visible. They are measured with the same method as in Praat (*To
Formant (burg)*), so that both programs yield the same values at the same times.

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Setting
     - Effect
   * - **Number of visible formants**
     - The number of formants that are displayed and measured (4 by default).
   * - **Maximum frequency**
     - The highest frequency in which formants are looked for. As a rule of thumb, use 5000 Hz for male voices and 5500 Hz (the default) for
       female voices.
   * - **Window length**
     - The duration of the analysis window (25 ms by default).
   * - **LPC order**
     - The number of prediction coefficients, normally twice the number of formants expected below the maximum frequency. The default is 10,
       i.e. five formants.
   * - **Time step**
     - The time between two measurements.

If the dots do not follow the dark bands of the spectrogram, adjust the maximum frequency first. If two formants are merged, such as F1 and
F2 in [o], a higher order may separate them; conversely, a lower order may remove spurious formants.

.. _pitch-track:

Pitch
~~~~~

Pitch is displayed in a separate track by default. With **Display > Pitch placement > Over the spectrogram**, it is drawn over the spectrogram
instead, where it has its own scale: the bottom corresponds to the minimum pitch, and the top to the maximum pitch.

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Setting
     - Effect
   * - **Method**
     - The algorithm: **Praat** [BOE1993]_ (the default), **REAPER** [TAL2014]_, **SWIPE** [CAM2007]_, **Harvest** [MOR2017]_ or **RAPT**
       [TAL1995]_.
   * - **Minimum pitch**, **Maximum pitch**
     - The range in which pitch is looked for (70 to 500 Hz by default).
   * - **Time step**
     - The time between two measurements.
   * - **Voicing threshold**
     - The higher the threshold, the fewer frames are considered voiced. Its scale depends on the method.

The default range is wide. If the contour contains sudden jumps of an octave, a range that is closer to the voice of the speaker usually
solves the problem, for example 75 to 300 Hz for a male voice and 100 to 500 Hz for a female voice.

.. _praat-pitch-settings:

Additional settings of the Praat method
^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^

The Praat method first looks for several **candidates** in each frame: the frequencies at which the signal best repeats itself, and the possibility that the frame is unvoiced.
Each voiced candidate has a strength, which is close to 1 if the signal is perfectly periodic and close to 0 if it is noise. The strength of the unvoiced candidate is the voicing threshold (0.45 by default), and is higher in quiet frames.
The method then chooses the sequence of candidates that has the highest total strength over the whole contour, once the costs below have been subtracted. A cost is therefore a penalty,
on the same scale as the strengths.

The default values are suitable for most recordings. Adjust the pitch range first, and modify these settings only if errors remain. They are the same as those of the command *To Pitch (ac)* in Praat.

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Setting
     - Effect
   * - **Silence threshold**
     - Frames whose amplitude is below approximately this proportion of the highest amplitude in the file are considered silent, and therefore unvoiced. With 0.03, the
       default value, the limit is 3% of the highest amplitude. Increase it if pitch is detected in the background noise; decrease it if quiet voiced
       sounds are missing, for example at the end of utterances or if the file contains a much louder noise.
   * - **Octave cost**
     - A signal that repeats itself every 5 ms also does so every 10 ms: a voice at 200 Hz thus has an equally strong candidate at 100 Hz. To choose between
       them, this cost is subtracted from a candidate for each octave between its frequency and the maximum pitch, which favors high candidates (0.01 by default).
       Increase it if the contour is an octave too low; decrease it if it is an octave too high.
   * - **Octave-jump cost**
     - The penalty for a jump of one octave between two consecutive voiced frames (0.35 by default). It is proportional to the size of the jump in octaves. Increase it if
       the contour contains sudden jumps; decrease it if real, rapid changes of pitch are missed.
   * - **Voiced/unvoiced cost**
     - The penalty for each transition between a voiced and an unvoiced frame (0.14 by default). Increase it if the contour is interrupted by short gaps, or
       contains isolated voiced frames; decrease it if short voiceless sounds are treated as voiced, or short voiced sounds as voiceless.
   * - **Very accurate**
     - Analyzes each frame with a Gaussian window that lasts 6 periods of the minimum pitch (86 ms at 70 Hz), instead of a Hanning window that lasts 3 periods (43 ms). The frequency
       is more accurate if the voice is stable, but rapid changes are smoothed and the calculation is slower. The option is disabled by default.

The octave-jump cost and the voiced/unvoiced cost are defined for a time step of 10 ms, and are adapted automatically to other time steps.

Intensity
~~~~~~~~~

Intensity is measured as in Praat (*To Intensity...*), so that the values can be compared.

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Setting
     - Effect
   * - **Minimum intensity**, **Maximum intensity**
     - The range of the vertical axis (50 to 100 dB by default).
   * - **Minimum pitch**
     - Determines the length of the analysis window, which lasts 6.4 periods of this pitch (85 ms at 75 Hz, the default). It should not be higher
       than the lowest pitch of the speaker: otherwise, the contour follows the individual glottal pulses.
   * - **Time step**
     - The time between two measurements. If the field is empty, it is calculated from the minimum pitch (about 11 ms at 75 Hz).

Glottal pulses
~~~~~~~~~~~~~~

**Display > Glottal pulses** draws a short vertical line at each glottal pulse of the voiced parts of the waveform. These are the pulses
used in the :ref:`voice report <voice-report>`, so that you can check them before you interpret jitter and shimmer.

.. _sound-recording:

Recording
---------

To record a sound, choose ``Speech > Record sound...`` or click the microphone in the menu bar. Select the input device, the sample rate
and the number of channels, choose the file in which the sound will be saved, then click **Record**. The bar displays the level of the
signal while you speak. Click **Stop** when you have finished: the sound is added to the project, unless you untick **Add to project after recording**.

On macOS, the system asks whether Phonometrica may use the microphone the first time that you record a sound. If you refuse, the recordings are
silent, and the window indicates that there is no signal. To change your answer, open **System Settings**, choose **Privacy & Security**, then
**Microphone**, and turn Phonometrica on.

.. seealso::

   - :ref:`acoustic-measurements` in a view, and :ref:`acoustic-queries` to measure a whole corpus
   - :ref:`figure-export` to make a figure of the signal
   - :ref:`process-sound`, such as resampling, filtering or the removal of hum
   - :ref:`sound-file-operations`, such as extraction and concatenation

.. |play| image:: ../icons/play.svg
    :height: 16px
    :width: 16px

.. |playsel| image:: ../icons/play-selection.svg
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

.. |zoomsel| image:: ../icons/zoom-selection.svg
    :height: 16px
    :width: 16px

.. |zoomall| image:: ../icons/zoom-all.svg
    :height: 16px
    :width: 16px

.. |mouse| image:: ../icons/crosshair.svg
    :height: 16px
    :width: 16px
