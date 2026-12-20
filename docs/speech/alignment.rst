.. _align-transcription:

Alignment
=========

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
------

.. screenshot:: align
   :alt: The annotations, the layer to align, the pronunciations, the acoustic model and the layers to create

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
----------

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
-------------------------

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
------

The word and phone layers cover the whole sound. Pauses, and the stretches of sound outside
the aligned intervals, are empty intervals. Words that the dictionary splits (*l'homme*) are
separate intervals in the word layer; words pronounced by espeak-ng are not split, nor are
words labelled from an orthographic layer.

Intervals that cannot be aligned (for instance because they are too short for their
transcription, or contain unknown words) are left empty and listed in a message at the end,
with their time.

.. _alignment-model:

The acoustic model
------------------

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
--------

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
