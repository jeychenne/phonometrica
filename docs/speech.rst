.. _speech-menu:

Speech
======

The ``Speech`` menu groups tools that process the speech signal itself to help populate or
enrich annotations. It contains two commands:

- **Find silences**, which detects speech regions in a sound and builds an annotation with
  alternating silence and speech intervals, optionally filled with the lines of a text file.
- **Transcribe audio**, which runs automatic speech recognition on a sound and builds an
  annotation whose intervals contain the recognized text.

Both tools produce a new annotation that is opened in a new tab in the viewer. The
annotation is bound to the source sound but is not saved yet. The first time you save it
(``Ctrl+S``), Phonometrica asks where to save it, suggesting a file named after the sound
(for instance ``g1f01lst.phon-annot`` for ``g1f01lst.flac``) in the sound's folder, and
adds the annotation to the current project.

The two tools are complementary. **Find silences** is the tool of choice when you
already know what was said (for example, a word list read from a prompt sheet) and you
just need interval boundaries, which you can then fill from a text file (see
:ref:`fill-intervals`), by hand or with a script. **Transcribe audio** is the tool of
choice when you need both the boundaries and the text in one step and a rough
transcription is enough to start from.

Both tools rely on the same :ref:`pause detection <pause-detection>` settings: a choice
made in one dialog carries over to the other.

All processing runs locally on your computer. No data is sent over the network by either
tool.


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
on most recordings with its default settings and places boundaries precisely at the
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
  was said and only need the boundaries around each item;
- cleaning up long recordings where you want to discard silent stretches before running
  further analyses;
- giving yourself a rough segmentation of a long interview that you will refine manually.

Open the dialog from ``Speech > Find silences...``. The sound must be in the current
project.


Dialog
~~~~~~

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
boundaries before filling the layer (see :ref:`fill-intervals`). The ``?`` button next to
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

The resulting annotation is a regular Phonometrica annotation. You can edit the
boundaries by dragging anchors, split or merge intervals, fill in text, change labels,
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
   in the preview, fix the boundaries in the editor (add an anchor where a boundary was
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
  already been filled, so you can fill it again after fixing some boundaries.
- **Empty intervals**: intervals with no text.

Below these options, Phonometrica shows the number of lines and the number of intervals to
fill, and says whether they match. The preview table lists each interval with its start and
end time, its current text and the line it will receive. When the numbers do not match,
look for the first row where the text no longer fits the interval: this is usually where a
boundary was missed or a noise was detected as speech. Double-click a row to show that
interval in the editor.

**Fill** puts the lines into the intervals. When the numbers do not match, the button reads
**Fill anyway**: extra lines are not used, and extra intervals are left unchanged. Filling is
a single step that can be undone with ``Ctrl+Z``.


.. _transcribe-audio:

Transcribe audio
----------------

**Transcribe audio** runs automatic speech recognition on a sound and produces an
annotation whose intervals contain the recognized text. Transcription is powered by the
whisper.cpp port of OpenAI's Whisper model and runs entirely on your machine on the CPU.
The model file is not bundled with Phonometrica and must be downloaded separately
(see below).

Open the dialog from ``Speech > Transcribe audio...``. The sound must be in the current
project.


Dialog
~~~~~~

**Sound file**: the sound from the current project to transcribe.

**Model**: the path to a Whisper model file in ``ggml`` format. Whisper models come in
several sizes (``tiny``, ``base``, ``small``, ``medium``, ``large``), each offering a
different speed/quality trade-off. The ``base`` model is a reasonable starting point for
clean recordings in a well-resourced language such as English or French; for more
demanding material (noisy audio, conversation, less-resourced languages) you will likely
want ``small`` or larger models, at the cost of much longer processing times.

Phonometrica does not bundle a model. The dialog provides a link to the official
``ggml``-format models hosted on Hugging Face
(https://huggingface.co/ggerganov/whisper.cpp/tree/main): ``ggml-base.bin`` is a good
first download. Once you have a model file on disk, point the ``Model`` field at it;
Phonometrica remembers your choice between sessions. Models fine-tuned for a particular
language or speech style can also be used once converted to the ``ggml`` format (see
:ref:`whisper-other-models`).

**Language**: the language of the recording. Leaving this at ``Auto-detect`` lets Whisper
guess from the first seconds of audio; this usually works but can be wrong on short or
ambiguous material. If you know the language, select it explicitly: this is faster and
more reliable.

**Layer name**: the label given to the transcription layer in the output annotation. The
default is ``transcription``.

**Detect pauses**: when checked, Phonometrica finds the stretches of speech and the pauses
between them, using the :ref:`pause detection <pause-detection>` settings shown in this
section (see :ref:`transcribe-pauses`). The section also contains two options:

- **Split transcription at pauses** (on by default): give the transcription one interval
  per stretch of speech between two pauses, instead of one interval per Whisper segment.
- **Add a speech/silence layer named**: add a second layer (named ``pauses`` by default)
  marking the stretches of speech and the pauses, with the speech and silence labels of
  the pause detection settings.


.. _transcribe-pauses:

Transcription and pauses
~~~~~~~~~~~~~~~~~~~~~~~~

Whisper divides its output into segments of its own, which often run over several pauses
and can span 10 seconds or more: in a word list, a single segment can contain a dozen
words. With **Detect pauses** and **Split transcription at pauses**, each word recognized by
Whisper is placed in the stretch of speech in which it was said, and each interval of the
transcription contains the words said between two pauses. For a word list, this yields one
word per interval; for conversation, it yields inter-pausal units, whose length you can
control with the **Minimum pause** setting. Whisper's own word timings are rough (they are
often off by a few hundred milliseconds), but they are good enough to tell which stretch of
speech a word belongs to, while the boundaries themselves come from pause detection, which is
much more precise. Stretches of speech in which no word was recognized are left empty, and
pauses receive the silence label.

The two detection methods are used differently:

- With **Speech detection (Silero)**, only the stretches of speech are passed to Whisper,
  which reduces the text that Whisper sometimes invents during long pauses and speeds up
  recordings with a lot of silence.
- With **Intensity threshold**, Whisper transcribes the whole recording, and the detected
  pauses are only used to split the transcription and to build the speech/silence layer.
  Use this method if Silero misses speech in your recording.


Output
~~~~~~

Transcribe audio creates a new annotation with a transcription layer, and a speech/silence
layer if requested. Both layers cover the whole sound: stretches with no recognized speech
are empty intervals (or silence intervals when splitting at pauses).

Without pause detection, Whisper produces one interval per segment, an utterance-like unit
that typically spans several words to several seconds.

The transcription is a good starting point for further work but should not be relied on
verbatim. Whisper can hallucinate, drop short utterances, insert filler words that were
not said, or misrecognize proper names and technical vocabulary. Review the resulting
annotation and correct mistakes by clicking on each interval and editing the text. You
can also adjust the boundaries by dragging anchors.


.. _whisper-other-models:

Using other models
~~~~~~~~~~~~~~~~~~

Any Whisper model in the ``ggml`` format used by whisper.cpp can be loaded, including
models fine-tuned for a language or a type of speech, such as conversational French. Such
models are usually published on Hugging Face in the ``transformers`` format and must be
converted first with the ``convert-h5-to-ggml.py`` script of whisper.cpp
(https://github.com/ggml-org/whisper.cpp/tree/master/models), which requires Python with
PyTorch and ``transformers``, and the ``mel_filters.npz`` file of OpenAI's Whisper
repository. The converted model can then be quantized with whisper.cpp's
``whisper-quantize`` tool (for example to ``q5_0``) to make it about three times smaller
and somewhat faster. Check the license of fine-tuned models: some are restricted to
non-commercial use.

Fine-tuned models are not always better for every task. A model fine-tuned on conversation
may follow the transcription conventions of its training corpus (for instance numbers
written in words and hesitations transcribed) and tends to do much better on spontaneous
speech, but it may do worse on isolated words. Some fine-tuned models also produce poorer
word timings, so that splitting the transcription at pauses places more words in the wrong
interval. Try a model on a sample of your data before transcribing a whole corpus.


Tips and caveats
~~~~~~~~~~~~~~~~

- **First run is slower**: loading the model and running the first inference is
  noticeably slower than subsequent runs in the same session, because Phonometrica
  keeps the model in memory and reuses it for the rest of the session.
- **Long files**: Whisper is designed around 30-second chunks internally, but this is
  handled automatically: you can transcribe files of arbitrary length. Expect
  processing to take a fraction of the duration of the recording with the ``base``
  model on a modern computer, and up to about the duration of the recording or more with
  ``large`` models.
- **Cancellation**: the progress dialog has a **Cancel** button. Cancelling leaves the
  project untouched; no annotation is created.
- **Logs**: Whisper's diagnostic messages can be shown in the output panel by turning on
  the corresponding option in the preferences.
