.. title:: Automatic transcription with Whisper
.. meta::
   :description: Transcribe recordings with Whisper on your own computer, with one layer per speaker, and obtain a time-aligned annotation that you can correct.

.. _transcribe-audio:

Transcription
=============

Phonometrica can transcribe a recording automatically with `Whisper <https://github.com/openai/whisper>`_, the speech recognition model of OpenAI. The result is a new annotation, whose intervals
contain the recognized text. The transcription must be corrected, but this usually takes much less time than transcribing from scratch. The recording is processed on your computer and is never sent
over the network.

1. Choose ``Speech > Transcribe audio...`` and select the **sound file**. You can also use the context menu of a sound in the file manager, or the menu **…** in the toolbar of a sound view.
2. Choose a **model**. The first time, click **Download...** (see :ref:`below <whisper-models>`).
3. Select the **language**. The list contains the most common ones; for the others, use **Auto-detect**, or indicate the language in a script (see :func:`transcribe`). **Auto-detect** relies on the beginning of the recording, and can be wrong if the latter is short.
4. If there are several speakers, enter their **number** (see :ref:`transcribe-speakers`).
5. Tick **Detect pauses** to obtain one interval per stretch of speech (see :ref:`transcribe-pauses`).
6. If necessary, change the name of the new layer in **Layer name** (``transcription`` by default).
7. Click **OK**.

.. screenshot:: transcribe
   :alt: The sound, the model, the language, the number of speakers and the detection of pauses

The transcription runs in the background, and you can continue to work in the meantime. Its progress is displayed in the status bar, where you can also cancel it. The annotation then opens in a new
tab, in the background: click **Show** in the status bar to display it. It is not saved yet: press ``Ctrl+S`` to save it and add it to the project.

.. _whisper-models:

Choice of a model
-----------------

Larger models make fewer errors but are slower. We recommend the following ones:

.. list-table::
   :header-rows: 1
   :widths: 30 15 55

   * - Model
     - Size
     - Use
   * - ``base``
     - 148 MB
     - First trials, and clear recordings in a widely spoken language
   * - ``large-v3-turbo-q5_0``
     - 574 MB
     - Most recordings: its results are close to those of the best model, and it is much faster
   * - ``large-v3``
     - 3.1 GB
     - Difficult recordings, or languages for which the other models make too many errors

With ``base``, a transcription takes a fraction of the duration of the recording. With the largest models, it can take as long as the recording or longer.

Models are only downloaded once, and are stored in the :ref:`folder Models <alignment-model>`.

.. _transcribe-pauses:

Intervals and pauses
--------------------

By default, the intervals are the segments of Whisper. They often contain several pauses, and can last more than 10 seconds. If you tick **Detect pauses** and **Split transcription at pauses**, each interval
corresponds to the speech between two pauses instead. A word list is thus divided into words, and a conversation into inter-pausal units, which is the best starting point for an
:ref:`alignment <align-transcription>`. Intervals in which no word was recognized remain empty.

The settings are those of :ref:`pause detection <pause-detection>`. Increase the **minimum pause** to obtain longer units. The choice of the method also has an influence on the transcription:

- with **Speech detection (Silero)**, Whisper only processes the stretches of speech. It is faster, and prevents Whisper from inventing text during long pauses;
- with **Intensity threshold**, Whisper processes the whole recording. Use this method if the first one misses some of the speech.

**Add a speech/silence layer named** adds a second layer, which indicates the stretches of speech and the pauses.

.. _transcribe-speakers:

Several speakers
----------------

If you enter a **number of speakers** (up to 8), each speaker has their own transcription layer, for example *transcription - Speaker 1* and *transcription - Speaker 2*. All the layers have the same
anchors, and an interval is empty if another speaker is talking. You can then tag or align the layer of a single speaker, for example that of the interviewee.

This requires a small additional model (27 MB): click **Download...** next to **Speaker model**. The detection of pauses is always on in this case.

Speakers are distinguished by their voice, then numbered by speaking time: *Speaker 1* is the one who speaks most, usually the interviewee (in 86% of the recordings of the corpus mentioned below). Numbers do not represent the same person from one
recording to another, so check each file.

The number of speakers must be correct, since Phonometrica always finds as many speakers as you indicate. Count all the people who speak, even for a short time. The most frequent errors are
the following:

- If two people speak at the same time, the words are attributed to only one of them.
- Short interventions such as *mm* or *d'accord* are often attributed to the main speaker.
- Similar voices may be confused.

On 61 French conversations of the PFC corpus, with 2 to 4 speakers, 98.5% of the recognized words were attributed to the right speaker.

Spelling conventions
--------------------

The text is written in a form that is suitable for :ref:`tagging <tag-parts-of-speech>` and :ref:`alignment <align-transcription>`.

.. _transcribe-hesitations:

Hesitations
~~~~~~~~~~~

Whisper tends to omit hesitations and repetitions. With the option **Keep hesitations**, which is on by default, it writes *euh* or *um* if it hears them, as well as more repetitions and discourse markers. The
option is available in English, French, German, Spanish, Italian, Portuguese and Dutch, but it was only evaluated in French and English.

.. _transcribe-numbers:

Numbers and punctuation
~~~~~~~~~~~~~~~~~~~~~~~

Numbers are written in words. If there are several readings, including regional ones, the one that best matches the sound is chosen: depending on the recording, *1977* is written *mille neuf cent
soixante-dix-sept*, *dix-neuf-cent soixante-dix-sept* or, for a Belgian or Swiss speaker, *mille neuf cent septante-sept*. Symbols are also written in words, such as *pour cent* for %. This is possible in 64 of the languages that Whisper recognizes. In the others,
for example Basque or Bengali, numbers remain in digits. Roman numerals are never converted.

The only punctuation marks are the comma, the period and the question mark, in addition to the apostrophes and hyphens that are part of a word.

Correction
----------

A transcription must always be checked. Pay particular attention to the following points:

- Whisper may invent text, especially in silences and noise.
- It may omit short utterances and repetitions, or correct the syntax of the speaker.
- Proper nouns and technical terms are often wrong.

As an illustration, 21% of the words differed from a manual transcription in a ten-minute interview in French, and 16% in five minutes of English conversation.

Click an interval and press ``Enter`` to correct its text (see :ref:`sound_annot`).

.. _whisper-other-models:

Other models
------------

You can use any Whisper model in the ``ggml`` format, for example a model that was trained on a particular language or on conversations: click **Browse...** and select the file. Most of these models
are published in another format on `Hugging Face <https://huggingface.co>`_. To convert them, use the script ``convert-h5-to-ggml.py`` of the project `whisper.cpp
<https://github.com/ggml-org/whisper.cpp/tree/master/models>`_, which requires Python. Check their license too, since some of them exclude commercial use.

A specialized model is not necessarily better: it may, for example, be less accurate on isolated words, or locate words less precisely in time. Test it on a sample of your recordings first.
