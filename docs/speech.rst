.. _speech-menu:

Speech
======

The ``Speech`` menu groups tools that process the speech signal itself to help populate or
enrich annotations. It contains these commands:

- **Find silences**, which detects speech regions in a sound and builds an annotation with
  alternating silence and speech intervals, optionally filled with the lines of a text file.
- **Transcribe audio**, which runs automatic speech recognition on a sound and builds an
  annotation whose intervals contain the recognized text.
- **Tag transcriptions**, which gives each word of an orthographic transcription its part of
  speech, lemma and morphological features (see :ref:`tag-parts-of-speech`).
- **Phonetize transcriptions**, which converts orthographic transcriptions into phonemic
  ones in IPA (see :ref:`phonetize-transcription`).
- **Align transcriptions**, which finds where each word and phone was said (see
  :ref:`align-transcription`), and can give each aligned word the tags of the first command.
- **Anonymize**, which hides parts of recordings, such as names, by writing copies of the
  sounds and annotations in which they are silenced, bleeped or muffled (see :ref:`anonymize`).

The commands that work on a sound (**Find silences** and **Transcribe audio**) are also in the
**Speech** submenu of a sound's context menu in the file manager, where they open with that sound
selected, and in the "…" (more commands) menu in the toolbar of sound and annotation views, where
they open with the sound of the view. Likewise, the **Speech** submenu of an annotation's context
menu tags, phonetizes or aligns the annotations selected in the file manager.

The first two tools produce a new annotation that is opened in a new tab in the viewer. The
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
project. To analyze the sound of an open sound or annotation view, choose **Find silences...** in
the "…" menu of its toolbar: the dialog opens with that sound selected. From an annotation view too,
the result is a new annotation.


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
project. To transcribe the sound of an open sound or annotation view, choose **Transcribe audio...**
in the "…" menu of its toolbar: the dialog opens with that sound selected. From an annotation view
too, the result is a new annotation.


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

**Keep hesitations** (on by default): write fillers such as *euh* or *um* where Whisper hears
them (see :ref:`transcribe-hesitations`).

**Layer name**: the label given to the transcription layer in the output annotation. The
default is ``transcription``. With several speakers, it is the start of the name of each
speaker's layer (``transcription - Speaker 1``, ``transcription - Speaker 2``...), as shown
under the field.

**Number of speakers**: with 2 or more, the speech is attributed to that many speakers and
each speaker gets a transcription layer (see :ref:`transcribe-speakers`). Speaker separation
needs the speech regions, so pause detection and **Split transcription at pauses** are then
always on. It also needs a speaker model: the first time, click **Download...** in the
**Speaker model** row that appears below.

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


.. _transcribe-speakers:

Separating speakers
~~~~~~~~~~~~~~~~~~~

When a recording has several speakers, as in an interview or a conversation, set **Number
of speakers** to the number of people who speak in it. Transcribe audio then gives each
speaker a transcription layer of their own: in the layer of a speaker, each stretch in which
that speaker talks is an interval with the words they said, each stretch in which another
speaker talks is an empty interval, and pauses get the silence label. All the layers have
the same anchors, so that they line up in the annotation editor. In a corpus in which only
one speaker is analysed (the interviewee, say), you can then work on that speaker's layer
alone: tag it, phonetize it or align it, and leave the other layers aside or delete them.

The speakers are told apart by their voices. Each stretch of speech is cut into windows of
1.5 seconds (every 0.75 seconds); a speaker model computes a "voice print" of each window,
and the windows are grouped into as many speakers as you asked for, so that the windows of
each group sound alike. Each 10 ms of speech then goes to the speaker of the windows around
it, and a change of speaker shorter than half a second is ignored. Each word recognised by
Whisper goes to the speaker who was talking at its midpoint, as words go to stretches of
speech when splitting at pauses (see :ref:`transcribe-pauses`).

**The number of speakers must be right.** Phonometrica does not count the speakers: it
always finds as many as you asked for. With too many, the speech of one person is split
between two layers; with too few, two people end up in the same layer. Count only the people
who actually speak in the recording, even if a third person can be heard for a few words.

**Speaker numbers.** Speakers are numbered by decreasing speaking time: ``Speaker 1`` is
the one who speaks most. In an interview, this is usually the interviewee, so that the layer
you are interested in is the first one; the status bar shows the speaking time of each
speaker when transcription ends. This is a rule of thumb, not an identification: check who
is who in each file, all the more in free conversations, where the interviewer may speak as
much as the person interviewed. Numbers do not refer to the same people from one file to the
next.

**Where it goes wrong.** Most errors come from:

- overlapping speech: when two people speak at the same time, the stretch is given to one of
  them only, together with the words recognised in it;
- short interventions inside the other speaker's turn, such as backchannels (*mm*, *oui*,
  *d'accord*), which are often too short to be told apart and stay with the main speaker;
- similar voices (for instance two speakers of the same sex and age, recorded with the same
  microphone), and changes of speaker without a pause, whose boundary may be off by a few
  tenths of a second.

Review the speaker layers as you review the text: move the anchors between speakers when
needed, and move words that ended up in the wrong layer.

**How well it works.** On 61 conversations of the PFC corpus (*Phonologie du français
contemporain*), about 12 hours with 2 to 4 speakers each, about 1 % of the speech time was
given to the wrong speaker, leaving out overlapping speech and the quarter of a second around
each change of speaker: 0.7 % with 2 speakers, 1.6 % with 3 and 2.7 % with 4. 98.5 % of
the words recognised by Whisper were placed in the layer of the person who said them. Turns
interrupted by backchannels are much harder: when they are counted as well, the share of
speech time given to the wrong speaker rises to about 10 %. The interviewee was ``Speaker 1`` in 86 % of the recordings (97 %
of those with 2 speakers).

**Speaker model and speed.** The speaker model is WeSpeaker's ResNet34 model, trained on the
VoxCeleb data and released under the Apache 2.0 license; Phonometrica downloads it (27 MB)
into the same ``Models`` folder as the other models, with its license. Separating speakers
runs on the CPU after Whisper and adds about 15 % to the time of a transcription with the
``large-v3-turbo-q5_0`` model (about 35 seconds for an 18-minute conversation on a recent
8-core computer); the progress bar shows it as the last 10 %.


Output
~~~~~~

Transcribe audio creates a new annotation with a transcription layer (one per speaker with
several speakers, ``Speaker 1`` first), and a speech/silence layer if requested, after the
transcription layers. All layers cover the whole sound: stretches with no recognized speech
are empty intervals (or silence intervals when splitting at pauses).

Without pause detection, Whisper produces one interval per segment, an utterance-like unit
that typically spans several words to several seconds.

.. _transcribe-numbers:

Numbers and symbols are written in words, so that the transcription can be tagged for parts
of speech and aligned with the sound. Whisper writes numbers with digits (``en 1977``), which
do not say how they were pronounced. Phonometrica lists the ways each number can be said in
the language of the transcription and in its regional variants, using the rules of the
Unicode Common Locale Data Repository (CLDR): for ``1977`` in French, *mille neuf cent
soixante-dix-sept* or *dix-neuf-cent soixante-dix-sept*, and *septante-sept* in Belgium and
Switzerland. Whisper then chooses the reading that best matches the audio, in context. Ordinals
are among the readings (``4e`` becomes *quatrième*), and so is a digit-by-digit reading for
numbers written with a leading zero or with five digits or more (``06`` can become *zéro six*).
Symbols are not written at all: Whisper writes *pour cent* rather than ``%`` and *euros*
rather than ``€``. This adds little to the time of the transcription. CLDR has rules for 78
languages, including all the major ones; in a language without rules (Basque, Galician, Urdu,
Bengali and most other languages of India, for instance), numbers are left as Whisper wrote them.

For the same reason, the only punctuation marks are the comma, the full stop and the question
mark (and their equivalents in other scripts, such as ``。`` and ``؟``), together with apostrophes
and hyphens inside words (*l'homme*, *peut-être*). Whisper writes a full stop or a comma where it
would have written an ellipsis, an exclamation mark or a colon, and it writes no quotation marks,
brackets or dashes. In Greek, the question mark is the semicolon, as in Greek spelling.

.. _transcribe-hesitations:

Whisper was trained on transcriptions that leave out hesitations and tidy up repetitions, and on
its own it hardly ever writes *euh* or *um*. Phonometrica gives Whisper, before each 30-second
window, a few words of spoken language, as if they had just been said. With **Keep hesitations**
(on by default), these words include fillers, and filler words are made more likely when Whisper
writes: it then writes fillers where it hears them, as well as more of the repetitions (*je, je
pense*) and discourse words (*quoi*, *you know*). With the option off, the words it is given
have no fillers: Whisper writes none, but still keeps more of the repetitions and discourse
words than it would on its own.

In both cases, the transcription is closer to what was said. On a 10-minute interview of the
PFC corpus in French, the proportion of words that differ from the reference transcription fell
from 25 % to 23 % with the option off and 21 % with it on. With the option on, Whisper wrote as
many *euh* as the reference has; about half of them are exactly where the transcriber put one,
and most of the others are a word away or in places the transcriber did not mark. On 5 minutes
of the Buckeye corpus in English, the proportion fell from 18 % to 16 % in both cases.

The option is available in English, French, German, Spanish, Italian, Portuguese and Dutch, but
it was only measured in French and English. In other languages, Whisper writes as it would on
its own. The fillers are written as Whisper spells them (*euh*, *um*, *uh*, *äh*...). With
``Auto-detect``, the language is detected before the transcription starts, which adds the time
of one 30-second window.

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
- **Background**: the transcription runs in the background, and its progress is shown in the
  status bar: you can keep working in the meantime, including in the sound that is being
  transcribed. Other heavy tasks, such as a formant query on many files, can run at the same
  time, but each slows the other down. When the transcription is complete, the annotation opens
  in a new tab, without leaving the current one; **Show** in the status bar takes you to it. If a
  dialog is open, or a script or a query is running, the annotation opens once they are done.
- **One at a time**: only one sound can be transcribed at a time.
- **Cancellation**: click the cross next to the progress bar. It can take a few seconds with a
  large model. Cancelling leaves the project untouched; no annotation is created. Phonometrica asks
  before it cancels a transcription because you quit or close the project.
- **Logs**: Whisper's diagnostic messages can be shown in the output panel by turning on
  the corresponding option in the preferences.
- **Numbers**: a number is written in words from the digits Whisper wrote, so Whisper's
  mistakes remain (for instance ``72 ou 73`` for *soixante, douze ou treize* becomes
  *soixante-douze ou soixante-treize*). Letters attached to a number that are not part of
  an ordinal are kept as a word of their own (``14h30`` may become *quatorze h trente*), and
  Roman numerals are left as Whisper wrote them.


.. _tag-parts-of-speech:

Tag parts of speech
-------------------

**Tag parts of speech** gives each word of an orthographic transcription its part of speech,
its lemma and, if you ask for them, its morphological features (gender, number, tense...). Each
is written to a new interval layer with the same intervals as the transcription (``pos``,
``lemma`` and ``morph`` by default). The tagger is made for transcriptions of spontaneous
speech: it was trained on transcribed conversations, interviews and narratives, without
punctuation and without sentences, and it handles hesitations (*euh*), repetitions and
truncated words.

There are two entry points: ``Manage layers > Tag parts of speech...`` in an
annotation, which tags one interval layer of that annotation (the focused one is preselected;
the new layers are added at the end of the annotation and can be removed with **Undo**), and
``Speech > Tag transcriptions...`` for a layer with the same name in several annotations of the
project. Tagging runs in the background, with a progress bar and a **Cancel** button.

The words of the layer are split as for alignment: spaces and punctuation separate words, and
punctuation is ignored. Apostrophes and hyphens stay inside words, so that the new layers have
exactly one item per word, separated by spaces. This means that you can tag the word layer
produced by :ref:`Align transcription <align-transcription>` (one word per interval) as well as
a layer of utterances (several words per interval). Empty intervals, and intervals without any
word, stay empty. The intervals of a layer are read in order as one text, so that each word is
tagged in its context, across interval boundaries.

Parts of speech
~~~~~~~~~~~~~~~

The tags are the universal parts of speech of `Universal Dependencies
<https://universaldependencies.org/u/pos/>`_:

==========  ================================================================
Tag         Part of speech
==========  ================================================================
``ADJ``     adjective (*grand*, *première*)
``ADP``     preposition (*de*, *à*, *pour*)
``ADV``     adverb (*pas*, *très*, *là*)
``AUX``     auxiliary verb (*être*, *avoir* in compound tenses and the passive)
``CCONJ``   coordinating conjunction (*et*, *mais*, *ou*)
``DET``     determiner (*le*, *un*, *ce*, *mon*)
``INTJ``    interjection, including hesitations and discourse markers (*euh*, *ben*, *bon*)
``NOUN``    common noun
``NUM``     numeral (*deux*, *1789*)
``PART``    particle (not produced by the French model)
``PRON``    pronoun (*je*, *se*, *qui*, *ça*)
``PROPN``   proper noun
``PUNCT``   punctuation (never produced: punctuation is ignored)
``SCONJ``   subordinating conjunction (*que*, *si*, *parce que*)
``SYM``     symbol (not produced by the French model)
``VERB``    verb
``X``       other (foreign or unanalysable words)
==========  ================================================================

Some words are made of several units, which are tagged separately and whose labels are joined
with ``+``:

- an elided form and the next word: *l'homme* is ``DET+NOUN``, *qu'il* is ``SCONJ+PRON``,
  *jusqu'à* is ``ADP+ADP``;
- a verb and a following pronoun or adverb: *est-ce* is ``AUX+PRON``, *a-t-il* is
  ``AUX+PRON``, *ce moment-là* gives ``NOUN+ADV`` for *moment-là*;
- a contraction of a preposition and an article: *du* and *au* are ``ADP+DET``, *auquel* is
  ``ADP+PRON``. *des* is ``ADP+DET`` when it stands for *de les* and ``DET`` when it is the
  plural of *un*.

Lexicalised forms are tagged as one word: *aujourd'hui*, *quelqu'un*, *c'est-à-dire*,
*peut-être*, *là-bas*, *celui-là*, *dix-huit*. Lemmas and features are joined in the same way
(*du* has the lemma ``de+le``; a part without features is written ``_``), so that an item never
contains a space. To find a tag wherever it is in an item, search for a regular expression such
as ``(^|\+)NOUN($|\+)``.

Lemmas follow the conventions of the French treebanks the tagger was trained on: verbs have
their infinitive (*suis* → ``être``), nouns and adjectives their masculine singular, and
personal pronouns their strong form (*je* and *me* → ``moi``, *il* → ``lui``, *se* → ``soi``).
The features are those of Universal Dependencies (for instance
``Gender=Fem|Number=Sing`` or ``Mood=Ind|Number=Sing|Person=3|Tense=Pres|VerbForm=Fin``).

Tagging comes first in the menus because alignment can use it: to have the tags of each word in
time, tag the transcription, then align it with **Tag the words with** (see
:ref:`align-transcription`): the word layer then comes with layers such
as ``words-pos`` and ``words-lemma``, with one interval per word. This also works when you
align a phonemic layer made by :ref:`Phonetize transcription <phonetize-transcription>` from
the tagged layer. You can also tag a word layer that is already aligned (one word per
interval).

Example: to find the nouns of a corpus aligned this way, build a :ref:`complex query
<complex-queries>` with the pattern ``(^|\+)NOUN($|\+)`` as a regular expression on the
``words-pos`` layer, then the relation ``is aligned with`` and the pattern ``.+`` on the
``words`` layer, which you choose as the display layer.

The model
~~~~~~~~~

The tagger runs on your machine, on the CPU. Its model is not bundled with Phonometrica: the
**Download...** button next to the **Model** field downloads it (about 220 MB) into the
``Models`` folder of your user data folder (see :ref:`alignment-model`), checks that the file is
intact and fills in the field. It only needs to be downloaded once; a model file that is already
in the folder is used directly.

The French model is `CamemBERTv2 <https://huggingface.co/almanach/camembertv2-base>`_ (Antoun et
al. 2024, MIT license), a language model trained on French text, fine-tuned by the Phonometrica
project on two treebanks of spoken French from Universal Dependencies, `Rhapsodie
<https://universaldependencies.org/treebanks/fr_rhapsodie/>`_ and `ParisStories
<https://universaldependencies.org/treebanks/fr_parisstories/>`_ (about 51,000 words of
transcribed speech, CC BY-SA 4.0 license). For lemmas, it also has a list of the words of
the written French treebank `GSD <https://universaldependencies.org/treebanks/fr_gsd/>`_ (about
400,000 words of news, blogs, reviews and Wikipedia, CC BY-SA 4.0 license) with their lemmas,
which it uses for words that do not occur in the spoken treebanks. The model is distributed under
the Creative Commons Attribution-ShareAlike 4.0 license: the file
``tagger-fr-camembertv2-v1-f16-LICENSE.txt`` saved next to it contains the license and the source
of the model. It is converted from the trained
network by the script ``tools/convert_tagger.py`` of Phonometrica's source code, and trained
by ``tools/train_tagger.py``.

Tagging 10,000 words takes about 12 seconds on a recent 8-core computer, and about 250 MB of
memory.

Limits
~~~~~~

- Only French is available.
- The tagger reads the text only: pauses, durations and speaker changes are not used.
- Punctuation is ignored. It is not needed, and the tagger does not use it when there is some.
- Truncated words are tagged as they are written. The training data marks them with a final
  ``~`` (*recons~*); written otherwise, they may get the tag of a complete word.
- Words are used as they are written, capital letters included. Corpus markup (*xx*,
  ``<laugh>``, speaker codes) is tagged like any other word: remove it first if you can.
- The lemmas are less reliable than the parts of speech (see below). A word that occurs in the
  training data with the same part of speech gets the lemma it has there, and so does, failing
  that, a word of the written treebank GSD (proper nouns, numbers and foreign words excepted).
  For other words the tagger works out the lemma from the ending of the word, and for irregular
  verbs and feminine adjectives it can produce forms that are not words (*paraissent* →
  *paraisser*). Check them before relying on them.

Accuracy
~~~~~~~~

On the test parts of the two treebanks, which the model did not see during training, the
share of words (or parts of words) that receive the right label is:

=====================  ==========  ==========  ==========
Test set               UPOS        Lemma       Features
=====================  ==========  ==========  ==========
Rhapsodie              98.4%       98.7%       94.8%
ParisStories           98.4%       99.2%       94.5%
=====================  ==========  ==========  ==========

The most frequent errors on parts of speech are between ``VERB`` and ``AUX`` (*être* and
*avoir*), between ``NOUN`` and ``PROPN`` or ``ADJ``, and between ``ADV`` and the other short
invariable words (``ADP``, ``SCONJ``).
Expect lower figures on speech that differs from the training data (other regions or
registers, other transcription conventions).

The same tagging is available to scripts with the ``tag_layer`` function (see the
``Annotation`` type in the scripting reference).


.. _phonetize-transcription:

Phonetize transcription
-----------------------

**Phonetize transcription** converts an orthographic transcription into a phonemic one, in
IPA, in a new interval layer with the same intervals (``ipa`` by default). This is
grapheme-to-phoneme conversion. Its purpose is to let you check and correct the
pronunciations before aligning: once the IPA layer says what was actually said (a dropped
schwa, a liaison, a regional vowel), align it with :ref:`Align transcription
<align-transcription>` as a **Phonemic** transcription, with the orthographic layer as
**Word labels**. This is usually more accurate than
aligning the orthographic layer directly, since the aligner then follows your phones instead
of choosing among the pronunciations of a dictionary.

There are two entry points, as for alignment: ``Manage layers > Phonetize transcription...``
in an annotation (the new layer is added at the end and can be removed with **Undo**), and
``Speech > Phonetize transcriptions...`` for a layer with the same name in several
annotations of the project.

Words are converted with:

- **Pronunciation dictionary**: a dictionary in MFA format (see :ref:`align-transcription`).
  When a word has several pronunciations, the most likely one is used; optional phones in
  parentheses are kept. If **Pronounce words missing from the dictionary with espeak-ng** is
  checked, words missing from the dictionary are pronounced by espeak-ng in the chosen
  **Language** (which is greyed out otherwise).
- **espeak-ng (no dictionary)**: every word is pronounced by espeak-ng in the chosen
  **Language**.

In both cases, **Your entries** (the file where the alignment dialog saves the
pronunciations you type) take precedence. The dictionary, your entries and the language are
shared with the alignment dialog. No acoustic model is needed.

In the new layer, words are separated by spaces and the phones of a word are written
without spaces. There is exactly one IPA word for each orthographic word (*l'homme* gives
``lɔm``), so that the orthographic words can label the word layer when the IPA layer is
aligned (see **Word labels** in :ref:`align-transcription`). Words pronounced by espeak-ng are
pronounced in context, and the liaison consonants it inserts are written in parentheses, as
optional phones (``le(z) ami``). A phone made of several letters is written with a tie bar between them
(``d͡ʒ``, ``a͡ɪ``, ``t͡s``), so that the aligner reads it back as one phone; keep the tie bars
when you edit the layer, or remove them to have the letters aligned as separate phones.
Stress marks are not written. Words that cannot be converted (missing from the dictionary,
with no language chosen) are copied between asterisks, as in ``*xx2*``: correct them, or
delete them, before aligning, since the aligner reports ``*`` as an unknown symbol.

The same conversion is available to scripts with the ``phonetize`` function (see the
``Annotation`` type in the scripting reference).


.. _align-transcription:

Align transcription
-------------------

**Align transcription** (forced alignment) takes intervals that contain a transcription and
finds where each word and each phone was said. It produces a word layer and a phone layer,
whose anchors are placed on the sound, and optionally a layer of instants marking the phones
that are most likely to be wrong, so that you can check them first.

Alignment runs on your machine, on the CPU, with a multilingual phone recognizer (a wav2vec2
model fine-tuned to recognize phones in IPA). The same model works for any language: you only
need a way to turn the transcription into phones, which is a pronunciation dictionary,
espeak-ng (a program that pronounces text in about a hundred languages, built into
Phonometrica), or a phonemic transcription.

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
  hyphens. **Missing words** says what happens to the words that are still missing:
  **Type their pronunciation** (the default), **Suggest a pronunciation with espeak-ng, to
  check** (espeak-ng fills in the unknown-words dialog in the chosen **Language**, and you
  correct its suggestions before alignment starts), or **Pronounce them with espeak-ng**
  (without asking). See :ref:`below <alignment-unknown-words>`.
- **Orthographic, pronounced by espeak-ng (no dictionary)**: every word is pronounced by
  `espeak-ng <https://github.com/espeak-ng/espeak-ng>`_ in the chosen **Language**, except the
  words in **Your entries**. Use it when there is no dictionary for the language, or to get
  started quickly. The words of each interval are pronounced together, so that espeak-ng
  applies its rules across words: elision, reduced function words (English *a* is [ɐ], not
  [eɪ]), single-letter words (French *y*, Russian *в*, which espeak-ng would read on their own
  as the names of the letters), and liaison. Each word may be aligned with its form in context
  or its form on its own (*le* [lə] or [l]...), and the liaison consonants espeak-ng inserts
  are optional, since they are often not pronounced in speech. Otherwise, espeak-ng gives the
  standard pronunciation (for French, that of France), reads numbers and abbreviations
  (*123*, *Mme*), and spells out some hesitations and letter sequences (*hm*, *mm*, *xxx*):
  check the phone layer, and put the pronunciations you want in **Your entries**, which take
  precedence (see :ref:`alignment-accuracy`).
- **Phonemic**: the transcription is written in IPA, with spaces between words, as in
  ``lə pəti ʃa``. Each letter, with the diacritics and modifier letters that follow it, is a
  phone; use a tie bar to join two letters into one phone (``t͡ʃ``). If the model does not
  know a tied phone as a whole, its letters are aligned in sequence. Stress marks and
  syllable dots are ignored. A layer made by :ref:`Phonetize transcription
  <phonetize-transcription>` is in this format.

In both cases, a phone in parentheses is optional: ``p(ə)ti`` lets the aligner decide
whether the schwa was said. This is also how to handle liaison consonants, as in
``pəti(t)``. The aligner leans towards keeping optional phones: left to itself, the
acoustic model drops them too readily, since an absent phone needs no evidence. On the
recordings described in :ref:`alignment-accuracy`, with optional schwas, liaison consonants
and word-final liquids, the annotators kept about 47% of them; the model kept 29% without
this bias, and 39% with it, and its choices then agreed with one annotator about as well as
the two annotators agreed with each other (Cohen's kappa 0.66 and 0.44 against them, 0.56
between them). These are spontaneous Quebec French recordings, and the bias was chosen on
them: varieties where schwa is usually pronounced, such as Southern French, have not been
measured.

**Language**: the language in which espeak-ng pronounces words (about a hundred languages and
varieties, such as *French (France)* or *English (America)*). It is used without a dictionary,
and with one if **Missing words** are suggested or pronounced by espeak-ng; otherwise (the
default) it is greyed out. The acoustic model itself is the same for every language. The first time, the language of your
system is selected.

**Dictionary** and **Your entries**: the pronunciation dictionary, and a second file where
the pronunciations you type for unknown words are saved. Entries in the second file take
precedence over the dictionary, and both take precedence over espeak-ng.

**Word labels** (phonemic transcriptions only): an orthographic layer whose words label the
word layer, instead of the IPA words. For each interval, the orthographic words of the
intervals whose middle falls inside it are matched with the IPA words in order; if their
numbers differ, the interval keeps its IPA words and is listed at the end. A layer made by
:ref:`Phonetize transcription <phonetize-transcription>` always matches the layer it was made
from (one IPA word per orthographic word), as long as you do not add or remove words when
correcting it. This gives orthographic words and checked phones from the same alignment.

**Model**: the acoustic model, in GGUF format (see :ref:`alignment-model`). Click
**Download...** to get the recommended model, or **Browse...** to use a file you already have.
Phonometrica remembers it between sessions.

**Phone map**: an optional file that says which symbols of the acoustic model each phone of the
transcription is aligned with (see :ref:`alignment-phone-map`). When the dictionary has one next
to it, with the same name and the extension ``.phonemap``, it is filled in when you choose the
dictionary. Clear the field to align every phone with the model's own symbol.

**Word layer**, **Phone layer**: names of the layers to create.

**Tag the words with**: names of layers, separated by spaces, that have one item per word of
the transcription, such as the ``pos``, ``lemma`` and ``morph`` layers made by :ref:`Tag parts
of speech <tag-parts-of-speech>` from the orthographic layer. For each of them, a layer with
the same intervals as the word layer is added after it (``words-pos``, ``words-lemma``...), in
which each word has its item: its part of speech, its lemma... For each interval, the items of
the intervals whose middle falls inside it are matched with the words of the transcription in
order. If their numbers differ, the words of that interval are left without tags, and the
interval is listed at the end. When a word missing from the dictionary is aligned as several
parts (*l'ancien* as *l'* and *ancien*), each part gets its part of the item if the item has
as many parts (``DET+ADJ`` gives ``DET`` and ``ADJ``), and the whole item otherwise
(*dix-neuf*, ``NUM``, gives ``NUM`` to *dix* and to *neuf*). This works for orthographic and
phonemic transcriptions alike: a layer made by :ref:`Phonetize transcription
<phonetize-transcription>` has the intervals of the layer it was made from, so the tags of that
layer match it too. The option is on the first time if the annotation has one of these
layers. If the annotation lacks a layer named there, the dialog says so under the option and
asks before aligning without it; in batch mode, the annotations that lack one are listed at the
end, and the others are tagged.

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


.. _alignment-phone-map:

Phone maps
~~~~~~~~~~

The acoustic model knows each phone through what it heard in its training data, and some
phones of a language or variety it was not trained on are better matched by another of its
symbols than by their own. With the default model, for example, the long and often diphthongised
vowel of Quebec French *fête* (written ɜ in some dictionaries) is matched worst by the model's
ɜ and ɛː, and best by its *a* and its diphthong *aɪ*. A phone map changes the symbols a phone is
aligned with, without changing the transcription: the phone layer keeps the dictionary's
labels.

A phone map is a text file in UTF-8 with one line per phone: the phone, a tab (or spaces),
then one or more sequences of model symbols separated by ``|``:

.. code-block:: text

    # Quebec French with wav2vec2-xlsr-53-espeak-cv-ft
    ɜ	a | aɪ | ɛ
    ɑ	a | ɑ

When a phone has several sequences, each occurrence is aligned with the one that fits the
sound best: here an ɜ may be aligned with *a*, *aɪ* or *ɛ*, and is labelled ɜ in every case. A
sequence may have several symbols (``ɜ  a ɛ`` aligns ɜ as an *a* followed by an *ɛ*), and a
phone map may also give symbols to a phone that the model does not know at all. Lines that
start with ``#`` are comments. Phonometrica reports the lines whose symbols the model does not
know, with their number.

A phone map is tuned to one acoustic model and one variety: keep it next to the dictionary it
was made for, with the same name and the extension ``.phonemap``, so that it is used with that
dictionary in the dialog and in scripts. It applies to every kind of transcription, including
phonemic ones and the words pronounced by espeak-ng.

To find which symbols fit a phone, compare how well the model accepts words with each candidate
symbol in place of the phone, on recordings of the variety: the scripts used for the Quebec
French example compare the CTC likelihood of each candidate on word lists read by 20 speakers.


.. _alignment-unknown-words:

Unknown words and symbols
~~~~~~~~~~~~~~~~~~~~~~~~~

Before aligning, Phonometrica checks every interval. Words missing from the dictionary are
listed in a dialog where you can type their pronunciation, in IPA, with or without spaces
between phones; the dialog lists the symbols the model knows. With **Missing words** set to
**Suggest a pronunciation with espeak-ng, to check**, the dialog is filled in with
espeak-ng's pronunciations, a first transcription that you correct where needed.
Pronunciations in the dialog are saved in **Your entries** if **Remember these
pronunciations** is checked, so that you are not asked again. Intervals with words you leave
empty are not aligned, and are listed at the end. When espeak-ng pronounces missing words
without asking, or without a dictionary, the dialog only appears for words that espeak-ng
cannot pronounce at all.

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
separate intervals in the word layer; words pronounced by espeak-ng are not split, nor are
words labelled from an orthographic layer.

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

With espeak-ng (*French (France)*) instead of the dictionary, on the same recordings and on the
utterances that both could align, the share of boundaries within 20 ms was 61.9% and 53.1%
(dictionary: 61.2% and 53.2%; MFA: 49.2% and 47.2%), and the phones were slightly closer to
those of the annotators (21% and 15% of them differ, against 22% and 16% with the dictionary),
thanks to the pronunciation of each interval in context, with variants: espeak-ng's standard
French did about as well as the dictionary on this Quebec French.
The utterances with words missing from the dictionary (11% and 17% of them), which only
espeak-ng could align, scored 58% and 50% when they contained no marker of unintelligible
speech, but much worse when they did: markers such as *xx* or *xx2* are spelled out by
espeak-ng as letters (*iks iks*), and nothing in the sound matches them. Remove such markers
from the transcription before aligning, or give them a pronunciation in **Your entries**. No
English data was measured.

Pauses were measured on part of the Seoul Corpus (Korean read and spontaneous speech, aligned
automatically): 92% of the pauses between words were found, 87% after adding noise 20 dB below
the speech, and 76% with noise 10 dB below it. Without pause detection, the phones on either
side of a pause run into it, by about 200 ms before it and 130 ms after it.

Boundaries next to pauses, and between sounds that are acoustically similar (a vowel and a
glide, two vowels), are the least reliable. The phones marked for checking are a good place
to start.


.. _anonymize:

Anonymizing recordings
----------------------

Recordings often contain personal information (names, places, phone numbers) that must be
hidden before they are shared. **Anonymize** writes a copy of a sound in which chosen parts are
replaced, together with a copy of its annotation bound to the new sound, in which the labels of
these parts can be replaced too. The copies are named after their source with a suffix
(``_anon`` by default, e.g. ``interview_anon.wav`` and ``interview_anon.TextGrid``) and added to
the project next to it. The source files are not modified.

The command is in three places:

- the "…" (more commands) menu of sound and annotation views anonymizes the sound of the view;
- ``Speech > Anonymize...`` does the same for the current view, and when no sound is shown, offers
  every annotation of the project bound to a sound, which you can untick;
- right-clicking one or several annotations in the file manager anonymizes them (each must be bound
  to its sound).

Parts to anonymize
~~~~~~~~~~~~~~~~~~

The parts are either:

- **the selection** of the view, for a quick job: select the name in the view (clicking an interval
  selects it), then choose **Anonymize...**;
- **the intervals of a layer whose label** is not empty, is a given text, contains it, or matches a
  regular expression. This is the way to anonymize several parts at once, and many files in a batch:
  mark the parts to hide in a layer of their own (for instance a layer named ``anon``, with an
  interval labelled ``x`` over each name), or use the labels of an existing layer (such as words
  transcribed between angle brackets, with the regular expression ``^<.*>$``). For several
  annotations, the layer is found by its name; the files that do not have it, or in which no label
  matches, are skipped, and the dialog says so. A layer named after anonymization (e.g. ``anon``)
  is chosen by default.

Keeping the marks in a layer also documents what was anonymized: the layer is copied unchanged into
the anonymized annotation.

Replacement
~~~~~~~~~~~

Each part can be replaced by:

- **silence**;
- **a tone** (the usual "beep"): a pure tone, by default at 1000 Hz and -20 dB below full scale;
- **a formula** of ``t``, the time in seconds from the start of the sound, and ``x``, the original
  sample (between -1 and 1), with the functions and constants of :ref:`transform` (including
  ``sin``, ``cos`` and ``tan``). For instance ``0.05 * sin(2*pi*500*t)`` is a soft 500 Hz tone,
  ``0.05 * (sin(2*pi*440*t) + sin(2*pi*660*t))`` a chord, and ``x * sin(2*pi*30*t)`` modulates
  the original signal;
- **the low-pass filtered signal**: only the frequencies below the cutoff (400 Hz by default) are
  kept, with the same linear-phase filters as :ref:`process-sound`. This classic technique keeps
  the melody, rhythm and loudness of speech, which can still be studied, but makes the words
  unintelligible. Listen to the result: if a word can still be made out, lower the cutoff.

To avoid clicks, the replacement fades in over a few milliseconds (5 ms by default) just before each
part and fades out just after it, with raised-cosine ramps: the whole part is always replaced, and
the original signal is untouched outside the parts and their fades. Parts that are closer than two
fades are merged. The sample rate, the channels (all of which are anonymized) and the bit depth of
the source are kept, and so is its duration, so that the annotation stays aligned with the new
sound.

Labels
~~~~~~

The labels of the anonymized parts may reveal as much as the sound (the transcription of a name, for
instance). When a copy of the annotation is written, you can keep them, replace the labels of the
events that lie **inside** the parts (the default), or replace those of the events that
**overlap** them, even partly, with a text of your choice (``xxx`` by default). Empty labels are
left alone, and so is the layer that marks the parts. Note that a longer interval, such as a whole
sentence that contains a name, only lies partly in a part: either choose the second option, which
replaces its whole label, or edit it by hand in the copy.

Always listen to the anonymized sound, and check the annotation, before you share them.

