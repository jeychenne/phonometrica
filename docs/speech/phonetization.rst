.. title:: Phonetization: text to IPA
.. meta::
   :description: Convert orthographic transcriptions to IPA with pronunciation dictionaries or espeak-ng, and prepare them for forced alignment.

.. _phonetize-transcription:

Phonetization
=============

Phonetization converts an orthographic transcription into a phonemic one, in IPA. The result is a new layer with the same intervals, which is called ``ipa`` by default.

Its main purpose is to prepare an :ref:`alignment <align-transcription>`. Although an orthographic transcription can be aligned directly, a phonemic one can first be corrected, so that it corresponds to
the actual pronunciation: a deleted schwa, a liaison or a regional vowel, for example. The alignment is then usually more accurate.

1. In an annotation, choose ``Manage layers > Phonetize transcription...``. To process several annotations, choose ``Speech > Phonetize transcriptions...``, or select them in the file manager and use
   their context menu.
2. Select the **layer to convert**.
3. Choose a source for the pronunciations (see below), then click **Phonetize**.

If you process several annotations, those that are not open are only saved if you tick **Save the annotations that are not open**; otherwise, remember to save the project.

.. screenshot:: phonetize
   :alt: The annotations, the layer to convert, the source of the pronunciations and the new layer

.. _pronunciation-sources:

Sources of pronunciations
-------------------------

**Pronunciation dictionary**
   Words are looked up in a :ref:`dictionary <pronunciation-dictionaries>`, which you can download or select on your computer. If a word has several pronunciations, the most likely one is used. You can tick **Pronounce words missing from the dictionary
   with espeak-ng** and choose the **language**.

**espeak-ng (no dictionary)**
   All the words are pronounced by `espeak-ng <https://github.com/espeak-ng/espeak-ng>`_, a speech synthesizer that is included in Phonometrica and supports about 140 languages and varieties. It
   takes the neighboring words into account, for example for liaisons.

In both cases, the pronunciations in the file **Your entries** take precedence. These settings are shared with the alignment.

Conventions
-----------

The new layer contains one phonemic word for each orthographic word, so *l'homme* is written ``lɔm``. Keep this correspondence when you correct the layer: the orthographic words can then be displayed
in the alignment. The following conventions are used:

.. list-table::
   :header-rows: 1
   :widths: 25 75

   * - Example
     - Meaning
   * - ``lə pəti ʃa``
     - Words are separated by spaces, but phonemes are not.
   * - ``d͡ʒ``, ``a͡ɪ``
     - A tie bar joins two letters that represent a single phoneme. Without it, they are aligned as two phonemes.
   * - ``p(ə)ti``, ``le(z) ami``
     - A phoneme in parentheses is optional: the alignment determines whether it was pronounced.
   * - ``*xx2*``
     - This word could not be converted. Write its pronunciation, or delete it, before the alignment.

Stress is not indicated.

.. seealso::

   The function :func:`phonetize` performs the same conversion in a script.
