.. _phonetize-transcription:

Phonetization
=============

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

.. screenshot:: phonetize
   :alt: The annotations, the layer to convert, the source of the pronunciations and the new layer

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
