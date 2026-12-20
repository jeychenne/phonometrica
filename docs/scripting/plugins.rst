.. _page-plugins:

Plugins
=======

A plugin adds commands to Phonometrica, usually in the menu **Tools**, and may contain :ref:`coding protocols <applying-coding-protocols>`, :ref:`pronunciation dictionaries <pronunciation-dictionaries>` and :ref:`tagging models <tagging-models>`. This page first explains how to install plugins, then how to create one with :ref:`scripts <page-scripting>`.

Installation
------------

.. list-table::
   :header-rows: 1
   :widths: 45 55

   * - Command in ``Tools > Plugins``
     - Use
   * - **Install plugin from GitHub...**
     - Installs a plugin from the address of its page, such as ``https://github.com/jeychenne/PFC``
   * - **Install plugin from ZIP...**
     - Installs a plugin from a ZIP file
   * - **Check for plugin updates**
     - Searches for new versions of the plugins that were installed from GitHub
   * - **Uninstall plugin...**
     - Removes a plugin

.. warning::

   A plugin can read and modify the files on your computer. Only install plugins from people that you trust.

Phonometrica checks once a day whether there are new versions. If this is the case, a button in the status bar displays the changes and lets you install them or ignore them. You can turn off this check in the
:ref:`preferences <preferences>`.

Creation of a plugin
--------------------

A plugin is a folder with the following content. Only the description is mandatory:

.. list-table::
   :header-rows: 1
   :widths: 32 68

   * - File or folder
     - Content
   * - ``description.phon``
     - Name of the plugin and list of its commands
   * - ``Scripts``
     - Scripts that the commands execute, and their modules
   * - ``Protocols``
     - Coding protocols (``.phon-protocol``)
   * - ``Dictionaries``
     - :ref:`Pronunciation dictionaries <plugin-dictionaries>` (``.dict``) and their phone maps (``.phonemap``)
   * - ``Resources``
     - Any other files that the scripts need
   * - ``Documentation``
     - Help pages in Markdown (``.md``), and their images
   * - ``initialize.phon``
     - Script that is executed when the plugin is loaded
   * - ``finalize.phon``
     - Script that is executed when the plugin is unloaded, or when Phonometrica is closed

To start, choose ``Tools > Plugins > New plugin...``. Enter the name of the plugin, and tick the content that you need: the folders and files are created for you, with an example script and, if you want, a help page. The description and the script are then opened.

By default, the plugin is created in the folder ``Plugins`` of the user settings, and its commands are available at once. You can also choose another location, for instance if you keep your projects in the same folder. In this case, the plugin must be :ref:`installed from its ZIP file <plugin-zip>` before you can use
its commands.

.. _edit-plugin-files:

Modification of the files
~~~~~~~~~~~~~~~~~~~~~~~~~

The command ``Tools > Plugins > Edit plugin files...`` displays the files of a plugin. Double-click a file to open it, or click on **New script...** to add a script. If the plugin is in another location, such as a clone of its GitHub repository, choose it once with **Other folder...**: it will then remain in the list.

The files are opened in a tab, but they are not added to your project. The button **Run** executes a script in the same way as the command of the plugin, with the variables of ``initialize.phon``.

Description
~~~~~~~~~~~

The file ``description.phon`` contains a table:

.. code:: phon

    {
        "name": "My corpus tools",
        "version": "0.1",
        "description": "Tools for my corpus",

        "actions": [
            { "name": "Check labels", "target": "check_labels.phon", "shortcut": "Ctrl+Shift+L" },
            { "name": "Help", "target": "help.md" }
        ]
    }

Each action is a command in the menu of the plugin. Its ``target`` is a script in the folder ``Scripts``, or a :ref:`help page <plugin-pages>` in the folder ``Documentation``. The shortcut is optional. The other keys are the following:

.. list-table::
   :header-rows: 1
   :widths: 25 75

   * - Key
     - Value
   * - ``name``
     - Name of the plugin in the menu (mandatory)
   * - ``version``
     - From one to four numbers separated by periods, such as ``"0.5"`` or ``"1.2.3"``
   * - ``description``
     - Text of the command **About**. A long text can be divided into a list of strings.
   * - ``requires``
     - Oldest version of Phonometrica with which the plugin works, such as ``"1.0"``. The plugin is not loaded by older versions.
   * - ``repository``
     - Address of the plugin on GitHub, for the updates
   * - ``id``
     - Permanent identifier, by default the name of the folder. It may contain letters, digits, ``-`` and ``_``, and must start with a letter.

This file only contains data: it can have comments, but no variables, function calls or braces inside a text in double quotes (write ``\{`` or use single quotes).

Scripts
~~~~~~~

The scripts of a plugin are ordinary scripts, which can use all the functions of Phonometrica. The following one, for example, displays the empty labels of the annotation in the current view:

.. code:: phon

    var annot = get_current_annotation()

    if not annot then
        alert("Open an annotation first")
    else
        var n = 0
        for i = 1 to get_event_count(annot, 1) do
            if is_empty(get_event_text(annot, 1, i)) then
                n += 1
            end
        end
        info("{n} empty labels in the first layer")
    end

Scripts can share functions in a :ref:`module <modules>`, i.e. another file in the folder ``Scripts``. Since public functions are visible in all the plugins, declare them with ``local function`` in the scripts, and add a prefix to the names of those in a module.

Three functions are useful to locate the files of a plugin, whose argument is its name or its identifier:

- ``get_plugin_directory(plugin)``: the folder of the plugin;
- ``get_plugin_resource(plugin, file)``: the path of a file in the folder ``Resources``;
- ``get_plugin_version(plugin)``: its version.

.. _plugin-pages:

Help pages
~~~~~~~~~~

The help pages of a plugin are Markdown files in the folder ``Documentation``. A page is displayed in a tab, and cannot be modified by accident. It can contain tables, images and links:

.. code-block:: markdown

    # Schwa coding

    | Code | Meaning |
    | :--- | :------ |
    | `0`  | Absent  |
    | `1`  | Present |

    ![Example of a coded annotation](images/example.png)

    See also the [list of commands](commands.md).

The paths of the images and of the other pages are relative to the page. Images on the web are not downloaded: a link is displayed instead. To link to a section, add its title in lowercase, with hyphens instead of spaces, as in ``commands.md#check-labels``.

To modify a page of one of your plugins, click on **Edit**. The page is opened in the :ref:`notes <notes>` editor or, if it contains tables or images, which this editor cannot modify, in the text editor of your system. The page is updated when you save the file.

Testing
~~~~~~~

Modified scripts and modules are used the next time you execute a command. If you modify the description, the protocols or ``initialize.phon``, choose ``Tools > Plugins > Reload all plugins``. If a plugin contains an error, it appears in gray in the menu **Tools**, and
the message is displayed.

To disable a plugin temporarily, create an empty file called ``ignore.txt`` in its folder. If a user plugin has the same identifier as a plugin that is supplied with Phonometrica, it replaces the latter.

Publication
-----------

.. _plugin-zip:

ZIP file
~~~~~~~~

To share a plugin, choose ``Tools > Plugins > Build plugin ZIP...``. Phonometrica first checks the description, the files of the commands, the scripts, the protocols, the dictionaries and the models. If there is a problem, double-click it to open the file. The archive can then be installed with ``Tools > Plugins > Install plugin from ZIP...``.

Use this command rather than the archiver of your system, which may add other files to the archive or omit the folder of the plugin. Hidden files, such as the folder ``.git``, are left out.

If the plugin is not in the folder ``Plugins``, the option **Install the plugin from this file** replaces the version that is installed on your computer. This is also a way to test the plugin as your users will receive it.

GitHub
~~~~~~

To let users receive your updates automatically, publish it on GitHub:

1. Create a public repository whose root contains ``description.phon``.
2. Add the keys ``version`` and ``repository`` to the description.
3. For each new version, change ``version``, commit the changes, and create a tag with the same number:

   .. code-block:: bash

       git tag v0.5
       git push origin v0.5

4. If you create a release on GitHub for this tag, its text is displayed to the users before the update.

Tags that are not version numbers, such as ``v1.0-beta``, are ignored. You can use them for tests.

A plugin that was written for version 1.0 of Phonometrica will work with all the versions 1.x, as long as it only uses the functions that are documented in this manual. If a function must be removed, it will first display a warning during at least one
minor version.

.. _plugin-state:

Shared variables
----------------

The public variables of ``initialize.phon`` are available in all the scripts of the plugin, and keep their value until Phonometrica is closed. By contrast, the variables of a script are created again each time it is executed:

.. code:: phon

    # initialize.phon
    var count = 0

    # Scripts/count.phon
    count += 1
    print("This command was executed {count} times")

When the plugins are reloaded, these variables have their initial values again, and the instances of the classes of the plugin cannot be used anymore.

.. _plugin-events:

Reactions to events
-------------------

A plugin can execute a function when something happens in Phonometrica. Connect this function to an event in ``initialize.phon``:

.. code:: phon

    local function on_annotation_loaded(annot)
        print("Annotation added: {annot.path}")
    end

    connect(SIGNAL_ANNOTATION_LOADED, on_annotation_loaded)

.. list-table::
   :header-rows: 1
   :widths: 42 58

   * - Event
     - Cause
   * - ``SIGNAL_PROJECT_LOADED``
     - A project was opened (the argument is ``null``)
   * - ``SIGNAL_ANNOTATION_LOADED``, ``SIGNAL_SOUND_LOADED``, ``SIGNAL_DATASET_LOADED``, ``SIGNAL_SCRIPT_LOADED``
     - A file was added to the project
   * - ``SIGNAL_ANNOTATION_IMPORTED``, ``SIGNAL_SOUND_IMPORTED``
     - A file was imported

The argument of the function is the file. A plugin can also create its own events (see :doc:`api/signal`).

Startup scripts
~~~~~~~~~~~~~~~

If you only want to execute some code when Phonometrica starts, a plugin is not necessary: place a script in the folder ``Scripts`` of the user settings, next to the folder ``Plugins``.

.. _plugin-dictionaries:

Pronunciation dictionaries
--------------------------

A plugin can contain one or several :ref:`pronunciation dictionaries <pronunciation-dictionaries>`, with or without scripts. Once the plugin is installed, they appear in the windows for the alignment and the phonetization. Place the files in
the folder ``Dictionaries``, and describe them in ``description.phon``:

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
     - Name of the dictionary in scripts (mandatory). It follows the same rules as the identifier of a plugin, and must be different from those of the other dictionaries.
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

Each dictionary has its own license and its own references, since a plugin may contain dictionaries from different sources. If there are several, we recommend placing each of them in its own folder, with a file that contains its license and another one that describes its conventions. A :ref:`phone map <alignment-phone-map>` with the same name as the dictionary is used automatically.

In a script, a dictionary is selected with its ``id``, as in ``align(annot, "transcription", dictionary = "lexicon-french")``. The function :func:`get_dictionaries` returns the list of the dictionaries that are installed.

.. _plugin-models:

Tagging models
--------------

A plugin can also describe models for the :ref:`tagging of parts of speech <tag-parts-of-speech>`. The file of a model is too large to be placed in the plugin: publish it separately, for example in a release on GitHub, and indicate its address. Phonometrica downloads it
when the model is used for the first time, and verifies it.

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
     - SHA-256 checksum of the file (mandatory), given by the command ``sha256sum`` on Linux, ``shasum -a 256`` on macOS and ``certutil -hashfile`` on Windows
   * - ``language``
     - Code of the language, such as ``"fr"``

If you publish a new version of a model, give another name to its file, for example with a version number: the previous versions of the plugin can then still be used.

The model itself must be in the GGUF format, with the structure produced by the script ``tools/convert_tagger.py`` of the `source code <https://github.com/jeychenne/phonometrica>`_ of Phonometrica.

In a script, a model is selected with its ``id``, as in ``tag_layer(annot, "transcription", model = "tagger-french")``. The function :func:`get_tagging_models` returns the list of the models that are installed.

.. _protocol-format:

Coding protocols
----------------

The easiest way to create a :ref:`coding protocol <applying-coding-protocols>` is the command ``Tools > Build coding protocol...``. Save the result in the folder ``Protocols`` of the plugin: the protocol is then available in ``Analysis > Find with coding protocol``.

A protocol is a text file in the JSON format. The following one is a shorter version of the protocol for schwa in the `PFC project <http://www.projet-pfc.net>`_, in which the code *12*, for example, means that a schwa is present in the initial syllable of a word:

.. code-block:: json

    {
        "type": "coding_protocol",
        "name": "Schwa coding",
        "version": "0.1",
        "separator": "",
        "layer_index": 2,
        "fields_per_row": 3,
        "fields": [
            { "name": "Schwa", "match_all": "[0-2]",
              "values": [
                { "match": "0", "text": "Absent" },
                { "match": "1", "text": "Present" },
                { "match": "2", "text": "Uncertain" }
              ]
            },
            { "name": "Position", "match_all": "[1-4]",
              "values": [
                { "match": "1", "text": "Monosyllable" },
                { "match": "2", "text": "Initial syllable" },
                { "match": "3", "text": "Median syllable" },
                { "match": "4", "text": "Final syllable" }
              ]
            }
        ]
    }

.. list-table:: Keys of a protocol
   :header-rows: 1
   :widths: 27 73

   * - Key
     - Value
   * - ``type``
     - Always ``"coding_protocol"``
   * - ``name``, ``version``
     - Name in the menu, and optional version
   * - ``separator``
     - Text between the fields of a code, for example ``"_"`` for *1_2*. It is empty by default.
   * - ``layer_index``
     - Number of the layer that contains the codes. 0, the default value, represents all the layers.
   * - ``layer_name``
     - Regular expression for the name of the layer, instead of its number
   * - ``fields``
     - List of the fields, in the order in which they appear in the code
   * - ``fields_per_row``
     - Number of fields in each row of the query window (3 by default)
   * - ``layer_field``
     - Number of a field that determines the layer (see below)

.. list-table:: Keys of a field
   :header-rows: 1
   :widths: 27 73

   * - Key
     - Value
   * - ``name``
     - Name of the field
   * - ``values``
     - List of the possible values. ``match`` is a regular expression for the code, and ``text`` is its description.
   * - ``match_all``
     - Regular expression for all the values, which is used if no value is ticked in a query

When labels are :ref:`validated <validate-labels>`, only the listed values are accepted. If the list is empty, ``match_all`` is used instead. In a JSON file, a backslash in a regular expression must be doubled, as in ``"\\d"``.

Choice of the layer
~~~~~~~~~~~~~~~~~~~

A field can represent the layer instead of a part of the code. Indicate its number, starting from 1, in ``layer_field``, and add a key ``layer_name`` to each of its values. For example, if the values of a field *Layer* are *phonetic*, with ``"layer_name": "^phon"``, and
*words*, with ``"layer_name": "^word"``, a query in which *phonetic* is ticked only searches the layers whose name starts with *phon*.

If no value or all the values are ticked, the query searches the layers that correspond to the optional key ``layer_pattern`` of the field, or those that are indicated by ``layer_name`` or ``layer_index``.
