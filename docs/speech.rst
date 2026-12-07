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
just need the intervals, which you can then fill from a text file (see
:ref:`fill-intervals`), by hand or with a script. **Transcribe audio** is the tool of
choice when you need both the intervals and the text in one step and a rough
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


.. _transcribe-audio:

Transcribe audio
----------------

**Transcribe audio** runs automatic speech recognition on a sound and produces an
annotation whose intervals contain the recognized text. Transcription is powered by the
whisper.cpp port of OpenAI's Whisper model and runs entirely on your machine on the CPU.
The model file is not bundled with Phonometrica: the dialog downloads it the first time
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

Phonometrica does not bundle a model. Click **Download...** next to the **Model** field and
choose a model: Phonometrica downloads it from Hugging Face, where the whisper.cpp project
publishes OpenAI's models in the ``ggml`` format
(https://huggingface.co/ggerganov/whisper.cpp/tree/main), checks that the file is intact and
fills in the field. ``base`` (148 MB) is a good first download; ``large-v3-turbo-q5_0``
(574 MB) is close to the most accurate model, ``large-v3`` (3.1 GB), and much faster. Models
already downloaded are marked with a check mark in the menu. They are stored in the same
``Models`` folder as the forced-alignment model (see :ref:`alignment-model`), with a file
holding their license (MIT). You can also download a model yourself and select it with
**Browse...**. Phonometrica remembers your choice between sessions. Models fine-tuned for a
particular language or speech style can also be used once converted to the ``ggml`` format
(see :ref:`whisper-other-models`).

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
speech a word belongs to, while the anchors themselves come from pause detection, which is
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
can also move anchors by dragging them.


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


.. _align-transcription:

Align transcription
-------------------

**Align transcription** (forced alignment) takes intervals that contain a transcription and
finds where each word and each phone was said. It produces a word layer and a phone layer,
whose anchors are placed on the sound, and optionally a layer of instants marking the phones
that are most likely to be wrong, so that you can check them first.

Alignment runs on your machine, on the CPU, with a multilingual phone recognizer (a wav2vec2
model fine-tuned to recognize phones in IPA). The same model works for any language: you only
need a way to turn the transcription into phones, which is either a pronunciation dictionary
or a phonemic transcription.

There are two entry points:

- In an annotation, ``Manage layers > Align transcription...`` aligns one interval layer of
  that annotation. The new layers are added at the end of the annotation, and can be removed
  with **Undo**.
- ``Speech > Align transcriptions...`` aligns a layer with the same name in several
  annotations of the project at once. Annotations that are open in a view are updated in the
  view; the others are changed in memory and, if you check **Save the annotations that are
  not open**, saved.

Each interval of the source layer is aligned on its own: the intervals of a transcription
layer (for instance one per utterance, as produced by :ref:`Transcribe audio
<transcribe-audio>` with pauses) are exactly what alignment needs. Empty intervals are
ignored. Intervals longer than 30 seconds are processed in overlapping windows, which works
but is less accurate, so split long intervals first if you can.


Dialog
~~~~~~

**Layer to align**: the interval layer whose intervals hold the transcription (in batch
mode, its name, which must be the same in every annotation).

**Transcription is**:

- **Orthographic, with a pronunciation dictionary**: words are looked up in a dictionary in
  the plain-text format of the Montreal Forced Aligner (MFA): one word per line, followed by
  its phones separated by spaces, optionally with probability columns between the two, as in
  the dictionaries distributed by MFA for many languages
  (https://mfa-models.readthedocs.io/en/latest/dictionary/index.html, CC BY 4.0). A word may
  have several pronunciations (one line each); the aligner picks the one that best matches
  the sound, taking the probability of each pronunciation into account. In the dictionary,
  phones must be separated by spaces (``p ə t i``). Punctuation separates words, even without
  a space (*affaire,euh* is two words), case does not matter, and words missing from the
  dictionary are split after an apostrophe (*l'homme* is looked up as *l'* and *homme*) or at
  hyphens.
- **Phonemic**: the transcription is written in IPA, with spaces between words, as in
  ``lə pəti ʃa``. Each letter, with the diacritics and modifier letters that follow it, is a
  phone; use a tie bar to join two letters into one phone (``t͡ʃ``). Stress marks and
  syllable dots are ignored.

In both cases, a phone in parentheses is optional: ``p(ə)ti`` lets the aligner decide
whether the schwa was said. This is also how to handle liaison consonants, as in
``pəti(t)``.

**Dictionary** and **Your entries**: the pronunciation dictionary, and a second file where
the pronunciations you type for unknown words are saved. Entries in the second file take
precedence over the dictionary.

**Model**: the acoustic model, in GGUF format (see :ref:`alignment-model`). Click
**Download...** to get the recommended model, or **Browse...** to use a file you already have.
Phonometrica remembers it between sessions.

**Word layer**, **Phone layer**: names of the layers to create.

**Detect pauses between words**: allow pauses between words. The acoustic model cannot tell a
pause from the end of a sound, so pauses are found from the intensity: a stretch between two
words is a pause if it is quieter than the recording's noise floor plus a fifth of the range
between its noise floor and its speech level, and lasts at least 120 ms. Both levels are
measured on the whole recording, so that pauses are also found in noisy recordings, where
they may be only 10 dB quieter than speech. The edges of a pause are placed where the
intensity drops and rises again. Without this option, pauses are shared between the phones
on either side of them.

**Refine boundaries at spectral changes**: the model works with frames of 20 ms. When this
option is on (the default), each boundary is then moved to the point where the spectrum
changes most within 50 ms of it, which makes boundaries noticeably more precise (see
:ref:`alignment-accuracy`).

**Mark phones to check, below confidence**: create an instant layer (``check`` by default)
with one instant on each phone whose confidence is below the threshold. The confidence of a
phone is the (geometric) average of the probability that the model gives to it over its
frames, between 0 and 1. The instant's label is the phone followed by its confidence. The
default threshold, 0.001, marks about one phone in ten. Confidence is only a weak indicator
of errors: on the benchmark described below, a third of the marked phones had a boundary
more than 50 ms away from the human one, against a quarter of the other phones. Use it to
decide where to start checking, not to skip checking.


Unknown words and symbols
~~~~~~~~~~~~~~~~~~~~~~~~~

Before aligning, Phonometrica checks every interval. Words missing from the dictionary are
listed in a dialog where you can type their pronunciation, in IPA, with or without spaces
between phones; the dialog lists the symbols the model knows. Pronunciations you enter are
saved in **Your entries** if **Remember these pronunciations** is checked. Intervals with
words you leave empty are not aligned, and are listed at the end.

Phone symbols the model does not know are reported in the same way. This includes symbols
that some dictionaries use for things that are not phones, such as ``fp`` (filled pause),
``sp`` or ``spn`` in dictionaries made for SPPAS or MFA: replace them with phones, for
instance ``œ``, ``ø`` or ``ə`` for French *euh* (one line per variant). A few common symbols
that the model lacks are replaced by the closest one it has: for instance ``ʀ`` by ``ʁ``,
``ɥ`` by ``y``, and a plain ``g`` by the IPA ``ɡ``. Length marks and diacritics the model does
not know are dropped. The phone layer always shows the symbols of your transcription or
dictionary, not those of the model.


Output
~~~~~~

The word and phone layers cover the whole sound. Pauses, and the stretches of sound outside
the aligned intervals, are empty intervals. Words that the dictionary splits (*l'homme*) are
separate intervals in the word layer.

Intervals that cannot be aligned (for instance because they are too short for their
transcription, or contain unknown words) are left empty and listed in a message at the end,
with their time.


.. _alignment-model:

The acoustic model
~~~~~~~~~~~~~~~~~~

Phonometrica does not bundle the model, which is too large to ship with the program. The
recommended model is Meta's ``wav2vec2-xlsr-53-espeak-cv-ft`` (`source
<https://huggingface.co/facebook/wav2vec2-xlsr-53-espeak-cv-ft>`_, Apache 2.0 license), a
multilingual phone recognizer fine-tuned on Common Voice with phones transcribed in IPA by
espeak.

The easiest way to get it is the **Download...** button next to the **Model** field: it
downloads a copy converted for Phonometrica (about 660 MB), checks that the file is intact
and fills in the field. The model only needs to be downloaded once. It is stored in the
``Models`` folder of your user data folder:

- Linux: ``~/.local/share/phonometrica/Models``
- macOS: ``~/Library/Application Support/Phonometrica/Models``
- Windows: ``%LOCALAPPDATA%\Phonometrica\Models``

You can cancel the download at any time; the next download resumes where it stopped (the
partial file ends in ``.part``, and you can delete it to reclaim the space). The model is
distributed under the Apache License 2.0: the file
``wav2vec2-xlsr-53-espeak-cv-ft-f16-LICENSE.txt`` saved next to it contains the license, the
source of the model and a notice of the changes made (conversion of the weights to GGUF with
16-bit numbers).

You can also convert the model yourself with the script ``tools/convert_wav2vec2.py`` from
Phonometrica's source code, which requires Python with PyTorch and ``transformers`` (only for
the conversion):

.. code-block:: bash

    python tools/convert_wav2vec2.py facebook/wav2vec2-xlsr-53-espeak-cv-ft \
        wav2vec2-xlsr-53-espeak-f16.gguf --type f16 --license apache-2.0

``f16`` (about 660 MB) gives the same results as the original model. Smaller types (``q8_0``,
375 MB; ``q5_0``, 260 MB; ``q4_0``, 220 MB) are not faster on the CPU and change the model's
output noticeably, so they are not recommended. Other wav2vec2 models fine-tuned for
phone recognition with CTC can be converted the same way.

Alignment takes about an eighth of the duration of the speech on a recent 8-core computer.


.. _alignment-accuracy:

Accuracy
~~~~~~~~

On 12 recordings of spontaneous Quebec French (about 9,400 phones aligned by hand by two
annotators), with the same phone sequence as the Montreal Forced Aligner, the share of
phone boundaries within 20 ms of the human ones was 62% against one annotator and 53%
against the other, compared with 49% and 46% for MFA with its French model, and 61% between
the two annotators themselves. Within 50 ms, the figures are 85% and 79% (MFA: 74% and 70%).
These settings were chosen on the same recordings, so expect somewhat lower figures on other
data, and check the result on a sample of yours. The benchmark script is
``tools/align_benchmark.py``.

Pauses were measured on part of the Seoul Corpus (Korean read and spontaneous speech, aligned
automatically): 92% of the pauses between words were found, 87% after adding noise 20 dB below
the speech, and 76% with noise 10 dB below it. Without pause detection, the phones on either
side of a pause run into it, by about 200 ms before it and 130 ms after it.

Boundaries next to pauses, and between sounds that are acoustically similar (a vowel and a
glide, two vowels), are the least reliable. The phones marked for checking are a good place
to start.
