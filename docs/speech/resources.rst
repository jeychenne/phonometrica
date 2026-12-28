.. _dictionaries-and-models:

Dictionaries and models
=======================

The speech tools need models, which are not supplied with Phonometrica because of their size, and can use pronunciation dictionaries. This page explains how to install them, then how to create and distribute your own.

.. _install-resources:

Installation
------------

In the windows of the menu **Speech**, a button **Download...** is displayed next to each resource that can be downloaded:

.. list-table::
   :header-rows: 1
   :widths: 30 38 32

   * - Resource
     - Window
     - Size
   * - :ref:`Transcription model <whisper-models>`
     - **Transcribe audio**
     - Depends on the model
   * - :ref:`Speaker model <transcribe-speakers>`
     - **Transcribe audio**, for several speakers
     - 27 MB
   * - :ref:`Acoustic model <alignment-model>`
     - **Align transcriptions**
     - 660 MB
   * - :ref:`Pronunciation dictionary <pronunciation-dictionaries>`
     - **Align transcriptions** and **Phonetize transcriptions**
     - A few MB
   * - :ref:`Tagging model <tagging-models>`
     - **Tag transcriptions**
     - 225 MB

An Internet connection is only necessary for the download. If you interrupt the download of a model, it will resume from the same point.

Dictionaries
~~~~~~~~~~~~

1. Choose ``Speech > Align transcriptions...`` or ``Speech > Phonetize transcriptions...``.
2. Click **Download...** next to **Dictionary**. The window displays the available plugins, and the dictionaries that each of them contains.
3. Select a plugin and click **Download**. All its dictionaries are installed.
4. Choose a dictionary in the list **Dictionary**.

Tagging models
~~~~~~~~~~~~~~

1. Choose ``Speech > Tag transcriptions...``.
2. Click **Download...** next to **Model**.
3. Select a plugin and click **Download**. The plugin is installed, then the file of the model is downloaded.

If a plugin contains several models, the files of the others are only downloaded when you use them.

Other sources
~~~~~~~~~~~~~

- **Plugins that are not in the list**: choose ``Tools > Plugins > Install plugin from GitHub...`` and enter the address of the plugin, or ``Tools > Plugins > Install plugin from ZIP...`` if you received a file. Its dictionaries and models are then displayed in the windows of the menu **Speech**.
- **Files**: click **Browse...** to use a dictionary or a model that is not in a plugin.

Updates and removal
~~~~~~~~~~~~~~~~~~~

Dictionaries and tagging models are :ref:`updated, disabled and uninstalled <page-plugins>` like the other plugins. The dictionaries and the models of a disabled plugin are not in the lists of the windows of the menu **Speech**. If you had chosen one of them, it is selected again when you enable the plugin, unless you chose another one in the meantime. A :ref:`script <speech-tools-scripting>` that does not name a dictionary or a model uses the last one that you chose: if its plugin is disabled, the script stops with an error. The files of the models are in the :ref:`folder Models <alignment-model>`: they remain there when you uninstall a plugin, and you can delete them if you need the space.

Computers without an Internet connection
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

On another computer, download the plugin: on its GitHub page, choose ``Code > Download ZIP``. Install this file with ``Tools > Plugins > Install plugin from ZIP...``. For a model, also copy its file into the folder ``Models`` of the first computer, without changing its name.

.. _create-dictionary:

.. _plugin-dictionaries:

Creation of a dictionary
------------------------

**1. Write the dictionary.** It is a text file in UTF-8 with the extension ``.dict``. Each line contains a word, a tab, and its phonemes in IPA, separated by spaces (see :ref:`pronunciation-dictionaries` for variants and weights):

.. code-block:: text

   chat	ʃ a
   petit	p ə t i
   petit	p t i

**2. Test it.** In ``Speech > Align transcriptions...``, select your file with **Browse...** and align an annotation. Phonometrica displays the words that are missing from the dictionary and the symbols that the acoustic model does not know. If a phoneme is often misplaced, you can associate it with another symbol in a :ref:`phone map <alignment-phone-map>`.

You can use the dictionary in this way without going further. To distribute it, or to select it by its name, place it in a plugin.

**3. Create a plugin.** Choose ``Tools > Plugins > New plugin...``, enter a name, and tick **Folder for pronunciation dictionaries**. Copy the dictionary into the folder ``Dictionaries`` of the plugin, with its phone map if it has one. Both files must have the same name, except for the extension. If there are several dictionaries, we recommend placing each of them in its own
folder, with a file that describes its conventions and another one that contains its license.

**4. Describe the dictionary** in the file ``description.phon`` of the plugin. If the plugin does not need any command, delete the key ``actions`` and the example script.

.. code:: phon

    {
        "name": "French lexicons",
        "version": "1.0",
        "dictionaries": [
            {
                "id": "lexicon-french",
                "name": "French (standard)",
                "file": "lexicon-french/french.dict",
                "language": "fr-fr",
                "license": "CC BY-SA 4.0",
                "citation": ["First reference", "Second reference"]
            }
        ]
    }

.. list-table::
   :header-rows: 1
   :widths: 25 75

   * - Key
     - Content
   * - ``id``
     - Name of the dictionary in scripts (mandatory). It may contain letters, digits, ``-`` and ``_``, must start with a letter, and must be different from those of the other dictionaries.
   * - ``name``
     - Name in the list of dictionaries, by default the ``id``
   * - ``file``
     - Path of the file in the folder ``Dictionaries``, with forward slashes (mandatory)
   * - ``description``
     - Short description, such as the variety and the number of words
   * - ``language``
     - Language of espeak-ng for the words that are not in the dictionary, such as ``"fr-fr"``
   * - ``license``
     - License of the dictionary. It is mandatory to build a ZIP file.
   * - ``citation``
     - Reference to cite, or list of references

The dictionary is displayed in the list the next time you open the window. In a script, use its ``id``, as in ``align(annot, "transcription", dictionary = "lexicon-french")``. The function :func:`get_dictionaries` returns the list of the installed dictionaries.

**5. Distribute the plugin** (see :ref:`below <distribute-resources>`).

.. _create-tagging-model:

.. _plugin-models:

Creation of a tagging model
---------------------------

You can train a model on your own annotated data, for example to adapt it to a variety of French or to the conventions of a corpus. This requires Python and some practice of the command line. The instructions below are for French. The English model was trained with the same scripts and the option ``--language en``, which does not accept other corpora yet; another language would require changes to the scripts.

**1. Prepare the data.** The corpora must be in the `CoNLL-U <https://universaldependencies.org/format.html>`_ format, with the parts of speech, the lemmas and the features of Universal Dependencies. Each corpus is divided into three files, for the training (``train``), the choice of the settings (``dev``) and the final evaluation (``test``). Download the
treebanks that we used from the website of Universal Dependencies, and organize the folder as follows:

.. code-block:: text

   treebanks/
       rhapsodie/fr_rhapsodie-ud-train.conllu    (also -dev and -test)
       parisstories/fr_parisstories-ud-train.conllu
       gsd/fr_gsd-ud-train.conllu
       mycorpus/fr_mycorpus-ud-train.conllu

Each sentence must have the lines ``# text = ...`` and ``# sent_id = ...``. The identifier consists of the name of the recording, a hyphen and a number, as in ``interview1-12``. Our model was trained on about 51,000 words; since your corpus is added to the same treebanks, it can be smaller.

**2. Train the model.** Download the `source code <https://github.com/jeychenne/phonometrica>`_ of Phonometrica, and install the necessary packages:

.. code-block:: bash

   pip install torch transformers huggingface_hub gguf numpy

Then start the training from the folder of the source code. The option ``--treebank`` gives a short name to your corpus and indicates the beginning of the path of its files:

.. code-block:: bash

   python tools/train_tagger.py --data treebanks --out mymodel \
       --treebank mycorpus=mycorpus/fr_mycorpus \
       --train rhap:train ps:train mycorpus:train \
       --eval rhap:test ps:test mycorpus:test

The language model CamemBERTv2 is downloaded the first time. Without a graphics card, the training of our model took about a quarter of an hour. The file ``mymodel/results.json`` contains the percentage of correct parts of speech (``upos``), features (``feats``) and lemmas (``lemma``) in each corpus.

**3. Convert it** to the format of Phonometrica:

.. code-block:: bash

   python tools/convert_tagger.py mymodel/model.pt \
       tagger-mycorpus-v1-f16.gguf --name tagger-mycorpus-v1

**4. Test it.** In ``Speech > Tag transcriptions...``, select the file with **Browse...**, and check the result on transcriptions that were not used for the training.

**5. Publish the file.** A model is too large to be placed in a plugin: the plugin only contains its address. Create a public repository on GitHub, create a release in it, and add the ``.gguf`` file to the release. Right-click the file on the page of the release to copy its address.

**6. Create a plugin** with ``Tools > Plugins > New plugin...``, and describe the model in ``description.phon``:

.. code:: phon

    {
        "name": "French tagger",
        "version": "1.0",
        "models": [
            {
                "id": "tagger-french",
                "type": "tagging",
                "name": "French (spoken)",
                "url": "https://github.com/jeychenne/models/releases/download/tagger-v1/tagger-fr-camembertv2-v1-f16.gguf",
                "size": 225033760,
                "sha256": "04b354b317f7a8d7fad6f22f38c8f9d4bb947ae34f813b554c85ed413e43b485",
                "license": "CC BY-SA 4.0",
                "citation": ["First reference", "Second reference"]
            }
        ]
    }

The keys ``id``, ``name``, ``description``, ``license`` and ``citation`` have the same meaning as for a dictionary. The others are the following:

.. list-table::
   :header-rows: 1
   :widths: 25 75

   * - Key
     - Content
   * - ``type``
     - Purpose of the model (mandatory). The only type is currently ``"tagging"``.
   * - ``url``
     - Address of the file (mandatory). It must start with ``https://`` and end with the name of a ``.gguf`` file, which consists of letters without accents, digits, ``-``, ``_`` and ``.``.
   * - ``size``
     - Size of the file in bytes (mandatory)
   * - ``sha256``
     - SHA-256 checksum of the file (mandatory)
   * - ``language``
     - Code of the language, such as ``"fr"``

The following commands give the checksum of a file:

.. list-table::
   :header-rows: 1
   :widths: 25 75

   * - System
     - Command
   * - Linux
     - ``sha256sum tagger-mycorpus-v1-f16.gguf``
   * - macOS
     - ``shasum -a 256 tagger-mycorpus-v1-f16.gguf``
   * - Windows
     - ``certutil -hashfile tagger-mycorpus-v1-f16.gguf SHA256``

The model is displayed in the list the next time you open the window, and its file is downloaded and verified when you use it. In a script, use its ``id``, as in ``tag_layer(annot, "transcription", model = "tagger-french")``. The function :func:`get_tagging_models` returns the list of the installed models.

If you publish a new version of the model, give another name to its file, and do not delete the previous one: the previous version of the plugin still needs it.

**7. Distribute the plugin** (see below).

.. _distribute-resources:

Distribution
------------

Before you distribute a dictionary or a model, verify that the licenses of your sources allow it. The treebanks of the French model, for example, are distributed under the CC BY-SA 4.0 license, so a model that is trained on them must have the same license. Each dictionary or model of a plugin has its own license and its own references, which are displayed by the link **License and citation**.

- To share a file, choose ``Tools > Plugins > Build plugin ZIP...``, which also checks the description, the dictionaries and the licenses.
- To let users receive your updates, :ref:`publish the plugin on GitHub <plugin-github>`.

The plugin can then be installed from its address or from the ZIP file. The windows **Download...** only display the plugins that we know: to add yours, open an issue on `GitHub <https://github.com/jeychenne/phonometrica/issues>`_.
