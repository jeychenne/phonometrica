.. title:: Part-of-speech tagging of spoken French and English
.. meta::
   :description: Add the part of speech, the lemma and the morphological features of each word to transcriptions of spoken French and English.

.. _tag-parts-of-speech:

Parts of speech
===============

Phonometrica can give each word of a transcription in French or English its part of speech, its lemma and its morphological features. You can then, for example, compare the pronunciation of nouns and function words, or find
all the forms of a verb. The models were trained on spontaneous speech, so they can process hesitations, repetitions and utterances without punctuation.

1. In an annotation, choose ``Manage layers > Tag parts of speech...``. To process several annotations, choose ``Speech > Tag transcriptions...``, or select them in the file manager and use their context
   menu.
2. Select the **layer to tag**, which must contain an orthographic transcription.
3. The first time, click **Download...** next to **Model**, select **French tagger** or **English tagger** and click **Download** (about 220 MB each). See :ref:`install-resources` for the other methods.
4. Choose the information that you need, and click **Tag**. The morphological features are not ticked by default.

If you process several annotations, those that are not open are only saved if you tick **Save the annotations that are not open**; otherwise, remember to save the project.

.. screenshot:: tag
   :alt: The annotations, the layer to tag, the model and the layers to create

Each type of information is written in a new layer, which has the same intervals as the transcription:

.. list-table::
   :header-rows: 1
   :widths: 30 22 48

   * - Information
     - Default layer
     - Example for *les petites maisons*
   * - **Part of speech**
     - ``pos``
     - ``DET ADJ NOUN``
   * - **Lemma**
     - ``lemma``
     - ``le petit maison``
   * - **Morphological features**
     - ``morph``
     - ``Gender=Fem|Number=Plur`` for *maisons*

There is always one item per word, and the items are separated by spaces. Punctuation is ignored.

.. _tags-and-alignment:

Tags in an aligned corpus
-------------------------

To obtain the part of speech of each aligned word, tag the transcription first, then :ref:`align <align-transcription>` it with the option **Tag the words with**. The layer ``words-pos`` then has the same intervals as the
layer ``words``.

A :ref:`complex query <complex-queries>` can combine these layers. To find all the nouns, for example, enter the following constraints, and choose 1 as the **reference constraint**:

1. in the layer ``words``, the text matches ``.+``;
2. the event **is aligned with** an event of the layer ``words-pos`` that matches ``(^|\+)NOUN($|\+)``.

This regular expression also finds words that consist of several units, such as ``DET+NOUN`` (see below).

Tags
----

The tags are the `universal parts of speech <https://universaldependencies.org/u/pos/>`_ of the project Universal Dependencies:

.. list-table::
   :header-rows: 1
   :widths: 18 82

   * - Tag
     - Part of speech
   * - ``ADJ``
     - Adjective (*grand*, *première*; *big*, *first*)
   * - ``ADP``
     - Preposition (*de*, *à*, *pour*; *of*, *to*, *for*)
   * - ``ADV``
     - Adverb (*pas*, *très*, *là*; *very*, *here*, *really*)
   * - ``AUX``
     - Auxiliary: *être* and *avoir* in compound tenses and in the passive; *be* (also as a copula), *have*, *do* and modal verbs in English
   * - ``CCONJ``
     - Coordinating conjunction (*et*, *mais*, *ou*; *and*, *but*, *or*)
   * - ``DET``
     - Determiner (*le*, *un*, *ce*, *mon*; *the*, *a*, *this*)
   * - ``INTJ``
     - Interjection, including hesitations and discourse markers (*euh*, *ben*, *bon*; *um*, *well*, *like*)
   * - ``NOUN``
     - Common noun
   * - ``NUM``
     - Numeral (*deux*; *two*)
   * - ``PART``
     - Particle, only in English: *not*, *to* before an infinitive, and the possessive *'s*
   * - ``PRON``
     - Pronoun (*je*, *se*, *qui*, *ça*; *I*, *that*, *who*, and possessives such as *my*)
   * - ``PROPN``
     - Proper noun
   * - ``SCONJ``
     - Subordinating conjunction (*que*, *si*; *that*, *if*, *because*)
   * - ``VERB``
     - Verb
   * - ``X``
     - Other, for example foreign words

Words with several units
~~~~~~~~~~~~~~~~~~~~~~~~

Some words contain several units, whose tags, lemmas and features are joined by ``+``. In French:

- elisions: *l'homme* is ``DET+NOUN``, *qu'il* is ``SCONJ+PRON``;
- verbs followed by a pronoun: *est-ce* is ``AUX+PRON``;
- contractions: *du* is ``ADP+DET``, with the lemma ``de+le``. *Des* is ``ADP+DET`` if it stands for *de les*, and ``DET`` if it is the plural of *un*.

Fixed expressions such as *aujourd'hui*, *peut-être* and *c'est-à-dire* are a single unit.

In English:

- contractions: *it's* is ``PRON+AUX``, with the lemma ``it+be``, *don't* is ``AUX+PART``, and *gonna* is ``VERB+PART``, with the lemma ``go+to``;
- possessives: *children's* is ``NOUN+PART``;
- compounds with a hyphen: *twenty-five* is ``NUM+NUM``, and *well-known* is ``ADV+VERB``. Words with a prefix, such as *co-worker*, are a single unit.

Lemmas
~~~~~~

In French, the lemma is the infinitive of a verb, and the masculine singular of a noun or an adjective. Personal pronouns have the lemma of their strong form: ``moi`` for *je* and *me*, ``lui`` for *il*.

In English, it is the infinitive of a verb, the singular of a noun, and the positive form of an adjective or an adverb: ``good`` for *better*, ``person`` for *people*. Personal pronouns have the lemma of their subject form (``I`` for *me*), but possessives are their own lemma (``my``).

Accuracy
--------

The models were evaluated on recordings that were not used for their training. The first two corpora are in French, and the others, which are genres of the corpus GUM, are in English:

.. list-table:: Correct tags
   :header-rows: 1
   :widths: 34 22 22 22

   * - Corpus
     - Part of speech
     - Lemma
     - Features
   * - Rhapsodie
     - 98.4%
     - 98.7%
     - 94.8%
   * - ParisStories
     - 98.4%
     - 99.2%
     - 94.5%
   * - GUM, conversations
     - 96.4%
     - 98.7%
     - 94.4%
   * - GUM, vlogs
     - 97.1%
     - 98.9%
     - 96.2%
   * - GUM, court hearings
     - 96.9%
     - 97.4%
     - 96.4%
   * - GUM, podcasts
     - 97.5%
     - 98.6%
     - 95.4%

The results may be less accurate in other varieties or with other transcription conventions. In French, the most frequent errors are confusions between ``VERB`` and ``AUX``, and between ``NOUN`` and ``PROPN`` or ``ADJ``. Lemmas are less
reliable for words that do not occur in the training data: *paraissent* may for example become *paraisser*. Finally, codes such as *xxx* are tagged as if they were words, so remove them first.

The English model is a first version, evaluated on only two recordings per genre. It is slightly less accurate for transcriptions without capital letters (96.2% of correct parts of speech, instead of 97.0%), and less accurate for the speech of children. Its most frequent errors are confusions between ``ADV`` and ``INTJ`` (*so*, *now*), ``ADP`` and ``ADV`` (*up*, *out*), and ``NOUN`` and ``PROPN``. When *'s* stands for *has*, as in *it's been raining*, its lemma is often ``be`` instead of ``have``. Finally, write *you know* rather than *y'know*, which is not recognized.

.. _tagging-models:

Models
------

The list **Model** contains the models that are installed. Two models are currently available:

.. list-table::
   :header-rows: 1
   :widths: 25 25 50

   * - Model
     - Name in scripts
     - Content
   * - French (spoken)
     - ``tagger-french``
     - Parts of speech, lemmas and morphological features for spontaneous speech (225 MB)
   * - English (spoken)
     - ``tagger-english``
     - The same information, for spontaneous speech in English (220 MB)

The link **License and citation** displays the license of the selected model and the references that you should cite if you use it in a publication. The models are described by :ref:`plugins <page-plugins>`, which are updated and uninstalled in the same way as the others, and you
can :ref:`create your own <create-tagging-model>`. Uninstalling such a plugin does not delete the file of the model, which is stored in the :ref:`folder Models <alignment-model>`. To use another file in the same format, click **Browse...**.

The French model is based on `CamemBERTv2 <https://huggingface.co/almanach/camembertv2-base>`_ (Antoun et al. 2024). We trained it on two corpora of spoken French from Universal Dependencies, `Rhapsodie
<https://universaldependencies.org/treebanks/fr_rhapsodie/>`_ and `ParisStories <https://universaldependencies.org/treebanks/fr_parisstories/>`_ (about 51,000 words). The words of the written corpus `GSD
<https://universaldependencies.org/treebanks/fr_gsd/>`_ are also used to find the lemmas. The model is distributed under the Creative Commons Attribution-ShareAlike 4.0 license.

The English model is based on `BERT <https://huggingface.co/google-bert/bert-base-cased>`_ (Devlin et al. 2019). We trained it on the conversations, vlogs and court hearings of `GUM <https://universaldependencies.org/treebanks/en_gum/>`_ (about 32,000 words) and on the `English Web Treebank <https://universaldependencies.org/treebanks/en_ewt/>`_ (about 179,000 words). It is distributed under the same license.

.. seealso::

   The function :func:`tag_layer` performs the same operation in a script.
