.. title:: Forced alignment of words and phonemes
.. meta::
   :description: Align a transcription with the recording and obtain a layer of words and a layer of phonemes, in many languages, with a single acoustic model.

.. _align-transcription:

Alignment
=========

Alignment locates each word and each phoneme of a transcription in the recording (it is also called *forced alignment*). The result consists of a layer of words and a layer of phonemes, which can be
corrected, then measured with :ref:`acoustic queries <acoustic-queries>`.

The alignment is based on a neural network that recognizes the sounds of speech in many languages. The same model is thus used for all languages; you only need a way to convert the words into
phonemes. The recording is processed on your computer, and the alignment takes about an eighth of the duration of the speech on a recent computer.

Transcription
-------------

The transcription must be in a layer of intervals, each of which is aligned separately. Intervals that correspond to the speech between two pauses are ideal: an automatic
:ref:`transcription <transcribe-pauses>` can create them. Avoid intervals longer than 30 seconds, for which the alignment is less accurate.

The text must correspond to the words that were actually pronounced. Remove comments and codes such as *xxx*, since the alignment would look for them in the sound.

Procedure
---------

1. In an annotation, choose ``Manage layers > Align transcription...``. To process several annotations, choose ``Speech > Align transcriptions...``, or select them in the file manager and use their
   context menu.
2. Select the **layer to align**. If there are several annotations, the layer must have the same name in all of them.
3. Indicate the type of the **transcription** (see below).
4. The first time, click **Download...** in the section **Acoustic model** to obtain the :ref:`model <alignment-model>` (660 MB).
5. Click **Align**.

.. screenshot:: align
   :alt: The annotations, the layer to align, the pronunciations, the acoustic model and the layers to create

The new layers, called ``words`` and ``phones`` by default, are added after the existing ones. They cover the whole recording, and pauses are empty intervals. If an interval could not be aligned, it remains empty and a message indicates it at the end.

In an open annotation, you can undo the operation with ``Ctrl+Z``. If you process several annotations, those that are not open are only saved if
you tick **Save the annotations that are not open**; otherwise, remember to save the project.

Types of transcription
----------------------

.. list-table::
   :header-rows: 1
   :widths: 35 65

   * - Type
     - Use
   * - **Orthographic, with a pronunciation dictionary**
     - A dictionary is available for the language. It usually provides several pronunciations for a word, and the one that best matches the sound is chosen.
   * - **Orthographic, pronounced by espeak-ng**
     - There is no dictionary, or you want to obtain a first result quickly. About 140 languages and varieties are available.
   * - **Phonemic**
     - The transcription is in IPA: for example, you corrected the result of a :ref:`phonetization <phonetize-transcription>`. This is usually the most accurate method.

A phonemic transcription must follow the :ref:`conventions <phonetize-transcription>` of the phonetization: spaces between the words, tie bars, and parentheses around optional phonemes. To display orthographic
words instead of phonemic ones in the new layer, select the orthographic layer in **Word labels**. Both layers must have the same number of words in each interval.

.. _pronunciation-dictionaries:

Dictionaries
~~~~~~~~~~~~

The list **Dictionary** contains the dictionaries that are installed. To :ref:`install some <install-resources>`, click **Download...**, select a plugin and click **Download**: all its dictionaries are then added to the list. The plugins **French lexicons** and **English lexicons** contain the following ones:

.. list-table::
   :header-rows: 1
   :widths: 25 30 45

   * - Dictionary
     - Name in scripts
     - Content
   * - French (standard)
     - ``lexicon-french``
     - 170,000 words, with a single /a/ and four nasal vowels
   * - French (Southern)
     - ``lexicon-southern-french``
     - The same words with the *loi de position*, final schwas and nasal appendices
   * - English (American)
     - ``lexicon-american-english``
     - 150,000 words, with flaps and reduced forms as variants

When you select one of them, its language and its :ref:`phone map <alignment-phone-map>` are selected as well. The link **License and citation** displays its license and the references that you should cite if you use it in a publication.
These dictionaries are contained in :ref:`plugins <page-plugins>`: they are updated and uninstalled in the same way, and you can :ref:`create your own <create-dictionary>`.

To use a file instead, click **Browse...**. A dictionary is a text file in the format of the Montreal Forced Aligner (MFA). Each line contains a word and its phonemes in IPA, separated by spaces. A word with several pronunciations has several lines:

.. code-block:: text

   petit    p ə t i
   petit    p t i

A phoneme in parentheses is optional. This is an extension of the MFA format, which avoids listing all the combinations. The following line is thus sufficient for four pronunciations, /pətit/, /pəti/, /ptit/ and /pti/:

.. code-block:: text

   petit    p (ə) t i (t)

The two notations are not completely equivalent. Pronunciations on separate lines have the same weight by default, whereas the alignment slightly favors the presence of an optional phoneme, because it would otherwise be omitted too often. Do not
list a pronunciation that is already covered by parentheses, since this cancels the preference.

Dictionaries for many languages can be downloaded from the `website of the MFA <https://mfa-models.readthedocs.io/en/latest/dictionary/index.html>`_. Choose one whose symbols are in IPA.

A number between the word and its pronunciation is the weight of this pronunciation relative to the others.

Capital letters are ignored, and words that are not in the dictionary are divided at apostrophes and hyphens: *l'homme* can be found as *l'* and *homme*.

.. _alignment-unknown-words:

Missing words
~~~~~~~~~~~~~

If some words are not in the dictionary, the option **Missing words** offers three possibilities:

- **Type their pronunciation**: a window lists these words before the alignment, so that you can enter their pronunciation in IPA.
- **Suggest a pronunciation with espeak-ng, to check**: the same window already contains the pronunciations of espeak-ng, which you can correct.
- **Pronounce them with espeak-ng**: these pronunciations are used directly.

In the first two cases, tick **Remember these pronunciations** to save them in the file **Your entries**, which takes precedence over the dictionary and espeak-ng. If you leave a word empty, the intervals
that contain it are not aligned.

The window also lists the symbols that the model does not know. This is often the case of symbols such as ``spn`` or ``fp``, which represent noises or hesitations in some dictionaries: replace them with phonemes, for
example ``ø`` for French *euh*.

Result
------

**Detect pauses between words**
   Identifies the pauses between two words, based on the intensity. Without this option, a pause is divided between the phonemes that surround it.

**Refine boundaries at spectral changes**
   Moves each boundary to the nearest important change in the spectrum, within 50 ms. It is more accurate, and we recommend keeping this option.

**Mark phones to check, below confidence**
   Adds a layer of instants, which indicates the phonemes that the model recognized with the lowest confidence. With the default value, about one phoneme out of ten is marked.

.. _alignment-tags:

**Tag the words with**
   Adds the :ref:`parts of speech <tag-parts-of-speech>` and the lemmas to the aligned words. Enter the names of the layers that contain them, for example ``pos lemma``. The new layers, such as ``words-pos``,
   have the same intervals as the layer of words.

.. _alignment-accuracy:

Accuracy and correction
-----------------------

We compared the alignment with a manual one in 12 recordings of spontaneous Quebec French (about 9,400 phonemes), which two annotators had aligned independently:

.. list-table:: Boundaries close to those of each annotator
   :header-rows: 1
   :widths: 46 27 27

   * - Comparison
     - Within 20 ms
     - Within 50 ms
   * - Phonometrica
     - 62% and 53%
     - 85% and 79%
   * - Montreal Forced Aligner (French model)
     - 49% and 46%
     - 74% and 70%
   * - Between the two annotators
     - 61%
     -

The settings of the alignment were chosen on the same recordings, so the results may be slightly less accurate on other data. Pronunciations from espeak-ng gave similar results to those of a dictionary. No English
recordings were evaluated.

We recommend checking a sample of the alignment before any analysis, and correcting the phonemes that you want to measure. Pay particular attention to the following cases:

- boundaries next to a pause;
- boundaries between similar sounds, such as a vowel and a glide, or two vowels;
- optional phonemes, such as schwas and liaisons, whose presence is sometimes wrong;
- phonemes in the layer ``check``. Their confidence is only an indication, however: a third of them were misplaced by more than 50 ms, compared to a quarter of the others.

To measure the accuracy of the alignment on your own data, duplicate the layer of phonemes, correct the copy, and :ref:`compare the two layers <compare-layers>`.

.. _alignment-model:

Model
-----

The button **Download...** installs the recommended model, `wav2vec2-xlsr-53-espeak-cv-ft <https://huggingface.co/facebook/wav2vec2-xlsr-53-espeak-cv-ft>`_, which was published by Meta under the Apache 2.0 license. If you interrupt the
download, it will resume from the same point.

All the models that you download, including those for transcription and tagging, are stored with their license in the folder ``Models``:

- Linux: ``~/.local/share/phonometrica/Models``
- macOS: ``~/Library/Application Support/Phonometrica/Models``
- Windows: ``%LOCALAPPDATA%\Phonometrica\Models``

To use another wav2vec2 model for phoneme recognition, convert it with the script ``tools/convert_wav2vec2.py`` from the source code of Phonometrica, which requires Python. Keep the type ``f16``: smaller types are less accurate,
and not faster.

.. code-block:: bash

    python tools/convert_wav2vec2.py facebook/wav2vec2-xlsr-53-espeak-cv-ft \
        wav2vec2-xlsr-53-espeak-f16.gguf --type f16 --license apache-2.0

.. _alignment-phone-map:

Phone maps
----------

In some varieties, a phoneme is better recognized as a different symbol. For example, the long vowel of *fête* in Quebec French, which is often a diphthong, is closer to the *a* or *aɪ* of the model than to its *ɛː*. A **phone
map** indicates these correspondences. The new layers are not affected: they still contain the symbols of the transcription or the dictionary.

A phone map is a text file in UTF-8. Each line contains a phoneme, a tab, and one or several possible symbols separated by ``|``, the best of which is chosen for each occurrence:

.. code-block:: text

    # Quebec French
    ɜ	a | aɪ | ɛ
    ɑ	a | ɑ

Select this file in **Phone map**. If it has the same name as the dictionary, with the extension ``.phonemap``, it is selected automatically.

.. seealso::

   The function :func:`align` performs the same operation in a script.
