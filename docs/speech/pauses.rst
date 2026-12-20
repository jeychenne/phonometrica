.. _pauses:

Pauses and word lists
=====================

These tools find the pauses of a recording, and fill the intervals between them with a list of words or sentences that you
already have.

.. _pause-detection:

Pause detection
---------------

Pause detection finds the stretches of speech in a recording and the pauses between them.
It is what **Find silences** does, and it can also be used by **Transcribe audio** (see
:ref:`transcribe-pauses`). Two methods are available.

Methods
~~~~~~~

**Speech detection (Silero)** is the default. It uses Silero VAD, a small neural network
trained to tell speech from non-speech, which is shipped with Phonometrica. It works well
on most recordings with its default settings and places anchors precisely at the
onset and offset of speech. It is the better choice for clean recordings, whether read
speech or conversation. Its weakness is heavily processed audio: on some recordings that
have gone through noise reduction, it can miss most of the speech. When it finds speech in
less than 20% of a recording, Phonometrica warns you and suggests lowering the speech
threshold or switching to the intensity method. This method is only available in builds of
Phonometrica that include transcription support.

**Intensity threshold** is a Praat-style detector based on the intensity of the signal. It
computes the short-term energy of the signal in 25 ms frames with a 10 ms hop, takes the
peak frame energy across the whole file as the reference level, and classifies each frame
as silent or speech by thresholding against that peak. Two smoothing passes then clean up
the result: short silent stretches inside a speech region are absorbed back into the
speech (so that a word is not split on a plosive closure), and short isolated speech
stretches are dropped (so that isolated clicks, coughs or taps are not treated as speech).
Finally, every detected speech region is padded on both sides and overlapping regions are
merged. This detector does not distinguish speech from other sounds: it trusts the dynamic
range of the recording, and its threshold usually needs adjusting for each recording. On
the other hand, it copes with processed audio on which Silero fails.

Settings
~~~~~~~~

**Method**: ``Speech detection (Silero)`` or ``Intensity threshold``. The settings below
depend on the method.

Settings of the Silero method:

- **Speech threshold** (default 0.50): the probability above which a frame counts as
  speech. Lower it if speech is being missed; raise it if noises are detected as speech.
- **Minimum pause** (default 100 ms): silences shorter than this do not end a stretch of
  speech. Raise it (to 200 ms or more) to obtain longer stretches between pauses, for
  example inter-pausal units in conversation.
- **Minimum speech** (default 250 ms): stretches of speech shorter than this are ignored.
  Lower it to keep short backchannels such as *mh* or *oui*.
- **Padding** (default 30 ms): extra audio kept on each side of every stretch of speech.

Settings of the intensity method:

- **Silence threshold** (default -25 dB): the level below the peak short-term power at or
  below which a frame is considered silent, as in Praat's ``To TextGrid (silences)``
  command. More negative values are more lenient (more audio counts as speech); less
  negative values are stricter (more audio counts as silence). For a recording with
  background noise close to the level of speech, try values between -20 and -15 dB.
- **Minimum pause** (default 0.20 s): the shortest silent stretch that separates two
  speech regions. Shorter silences are absorbed into the surrounding speech. Raise it if
  words are split in two; lower it if neighbouring words are merged.
- **Minimum speech** (default 0.10 s): the shortest isolated speech region to keep. Shorter
  runs are treated as noise and discarded.
- **Padding** (default 0.10 s): how much audio to keep on either side of each detected
  speech region, so that plosive bursts and final offsets are not clipped.

Labels, common to both methods:

- **Speech label** (default ``speech``): the text put in each speech interval. Leave it
  empty when you plan to fill in each interval by hand.
- **Silence label** (empty by default): the text put in each silence interval, for example
  ``#`` or ``_``. Leave it empty for unlabeled silences.

.. _find-silences:

Find silences
-------------

**Find silences** splits the audio into alternating silence and speech regions and
produces an annotation layer that reflects that segmentation. It is a convenient first
step for a number of workflows, including:

- annotating a read word list or a controlled elicitation recording, where you know what
  was said and only need an interval around each item;
- cleaning up long recordings where you want to discard silent stretches before running
  further analyses;
- giving yourself a rough segmentation of a long interview that you will refine manually.

Open the dialog from ``Speech > Find silences...``. The sound must be in the current
project. To analyze the sound of an open sound or annotation view, choose **Find silences...** in
the "…" menu of its toolbar: the dialog opens with that sound selected. From an annotation view too,
the result is a new annotation.

Dialog
~~~~~~

.. screenshot:: find-silences
   :alt: The sound, the name of the layer, the settings of the pause detection and the optional text file

**Sound file**: the sound from the current project to analyze.

**Layer name**: the label given to the interval layer in the output annotation. The
default is ``silences``.

**Pause detection**: the detection method, its settings and the interval labels (see
:ref:`pause-detection`).

**Fill speech intervals (optional)**: a text file with one word or sentence per line.
Each line goes into the next speech interval, in order. If the number of lines matches the
number of speech intervals, the layer is filled right away; you can undo this in the
annotation editor. Otherwise, the layer is left unfilled and Phonometrica offers to show
you the alignment of the lines with the intervals, so that you can check and fix the
anchors before filling the layer (see :ref:`fill-intervals`). The ``?`` button next to
the field summarizes this.

Output
~~~~~~

Find silences creates a new annotation with a single interval layer. The layer covers
the full duration of the sound: a leading silence interval (if the first speech region
does not start at 0), then a speech interval for each detected region, separated by
silence intervals, then a trailing silence interval (if the last speech region does not
end at the sound's duration). When nothing is detected as speech, for example on a
completely silent recording, the layer contains a single silence interval covering the
whole sound.

The resulting annotation is a regular Phonometrica annotation. You can move
anchors by dragging them, split or merge intervals, fill in text, change labels,
export the result to a Praat TextGrid, or run any of the query and extraction tools on
it. See :ref:`sound_annot` for details.

Typical workflow: annotating a word list
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

1. Add the sound file for your word list recording to the project, and prepare a text
   file with the words in the order in which they were read, one per line.
2. Run ``Speech > Find silences...`` with the default settings, and choose the text file
   under **Fill speech intervals**.
3. If the number of speech intervals matches the number of words, the layer is filled.
   Check it anyway: a missed word and a noise detected as speech cancel each other out,
   in which case the words are shifted between the two. Use the preview of
   :ref:`fill-intervals` or listen to the intervals around the place where the words stop
   fitting.
4. If the numbers do not match, look for the first word that no longer fits its interval
   in the preview, fix the anchors in the editor (add an anchor where one was
   missed, remove the anchors around an interval that is not a word), then fill the layer
   again from ``Manage layers > Fill intervals from text...``.

If the detector splits words in two, raise the **Minimum pause**; if it merges
neighbouring words, lower it. With the Silero method, lower the **Speech threshold** if
words are missed; with the intensity method, make the **Silence threshold** more negative.

.. _fill-intervals:

Fill intervals from text
------------------------

The annotation editor can fill the intervals of a layer with the lines of a text file, one
line per interval, in order. Select the layer by clicking on it (this is not necessary if
the annotation has a single layer), then choose ``Fill intervals from text...`` in the
``Manage layers`` menu of the toolbar.

**Text file**: a plain text file with one item per line. Lines are trimmed of surrounding
white space. With **Skip empty lines** (the default), blank lines are ignored. The last file
used is remembered.

**Intervals to fill**: which intervals of the layer receive the lines.

- **Intervals labelled**: intervals whose text is exactly the given label, for example the
  ``speech`` intervals created by **Find silences**. This is selected by default when the
  layer contains intervals with your speech label.
- **All intervals except those labelled**: every interval except those with the given
  label, for example all intervals except the silences. This also works on a layer that has
  already been filled, so you can fill it again after fixing some anchors.
- **Empty intervals**: intervals with no text.

Below these options, Phonometrica shows the number of lines and the number of intervals to
fill, and says whether they match. The preview table lists each interval with its start and
end time, its current text and the line it will receive. When the numbers do not match,
look for the first row where the text no longer fits the interval: this is usually where an
anchor was missed or a noise was detected as speech. Double-click a row to show that
interval in the editor.

**Fill** puts the lines into the intervals. When the numbers do not match, the button reads
**Fill anyway**: extra lines are not used, and extra intervals are left unchanged. Filling is
a single step that can be undone with ``Ctrl+Z``.
