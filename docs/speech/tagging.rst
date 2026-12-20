.. _tag-parts-of-speech:

Parts of speech
===============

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

.. screenshot:: tag
   :alt: The annotations, the layer to tag, the model and the layers to create

The words of the layer are split as for alignment: spaces and punctuation separate words, and
punctuation is ignored. Apostrophes and hyphens stay inside words, so that the new layers have
exactly one item per word, separated by spaces. This means that you can tag the word layer
produced by :ref:`Align transcription <align-transcription>` (one word per interval) as well as
a layer of utterances (several words per interval). Empty intervals, and intervals without any
word, stay empty. The intervals of a layer are read in order as one text, so that each word is
tagged in its context, across interval boundaries.

Parts of speech
---------------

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
---------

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
------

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
--------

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
