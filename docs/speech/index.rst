.. title:: Speech tools: transcription, alignment, tagging
.. meta::
   :description: Transcribe, phonetize, align, tag and anonymize speech recordings with automatic tools that run on your own computer.

.. _speech-menu:

Overview of the speech tools
============================

The speech tools automate the longest steps in the preparation of a corpus: segmentation, transcription, alignment and tagging. They can also improve a recording or convert it. They are in the menu **Speech**, which also contains the command to :ref:`record a sound <sound-recording>`.

.. list-table::
   :header-rows: 1
   :widths: 25 30 45

   * - Tool
     - Source
     - Result
   * - :ref:`Process sound <process-sound>`
     - One or several sounds
     - A copy that is resampled, converted to mono or to another format, filtered, without DC offset or hum, louder or softer
   * - :ref:`Find silences <find-silences>`
     - A sound
     - An annotation in which speech and pauses are separated
   * - :ref:`Transcribe audio <transcribe-audio>`
     - A sound
     - An annotation that contains the words, with one layer per speaker
   * - :ref:`Tag transcriptions <tag-parts-of-speech>`
     - A transcription in French or English
     - The part of speech and the lemma of each word
   * - :ref:`Phonetize transcriptions <phonetize-transcription>`
     - An orthographic transcription
     - A phonemic transcription, in IPA
   * - :ref:`Align transcriptions <align-transcription>`
     - A transcription and its sound
     - The position of each word and each phoneme
   * - :ref:`Anonymize <anonymize>`
     - A sound and its annotation
     - A copy in which names or other parts are hidden

Typical workflow
----------------

The tools can be combined. To obtain the vowels of an interview, for example:

1. **Transcribe** the recording with the option **Detect pauses**, and the number of speakers.
2. **Correct** the transcription. The quality of the following steps depends on it.
3. If the interview is in French or English, **tag** the transcription.
4. **Phonetize** it, and correct the pronunciations if necessary.
5. **Align** the phonemic layer, with the orthographic layer as **Word labels**.
6. Check the alignment, then measure the vowels with an :ref:`acoustic query <acoustic-queries>`.

If you already know the text, as in a word list, the first step can be replaced with :ref:`Find silences <find-silences>`, which can fill the intervals from a text file.

Access to the tools
-------------------

The menu **Speech** applies to the whole project: choose the sound or the annotations in the window that opens. You can also start from a file:

- in the file manager, right-click a sound, or one or several annotations, and open the submenu **Speech**. The commands **Process sound**, only for sounds, and **Anonymize...**, only for annotations, are in the context menu itself;
- in a sound or annotation view, use the menu **…** of the toolbar for the commands that apply to a sound;
- in an annotation view, use **Manage layers** for the commands that apply to a layer.

All the tools work on your computer: your recordings and annotations are never sent over the network. An Internet connection is only necessary to download the models and the dictionaries, once: see :ref:`dictionaries-and-models`.

.. _speech-requirements:

Requirements
------------

The models run on the processor of the computer. A graphics card is not used, even if the computer has one, so that the duration of a transcription mostly depends on the model that you choose (see :ref:`transcribe-audio`).

On a computer with an Intel or AMD processor, the models require the AVX2 instructions, which most processors have supported since 2013. On an older processor, the tools that rely on a model (transcription, speech detection with Silero, alignment, the separation of speakers and tagging) display an error message, and the rest of Phonometrica works normally. Macs with an Apple processor are not concerned.
