.. _transcribe-audio:

Transcription
=============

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
------

.. screenshot:: transcribe
   :alt: The sound, the model, the language, the number of speakers and the detection of pauses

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
them (see :ref:`Hesitations <transcribe-hesitations>`).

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
------------------------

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
-------------------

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
------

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
------------------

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
----------------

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
