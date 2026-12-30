.. title:: Plugins: installation and creation
.. meta::
   :description: Install plugins that add commands, coding protocols and dictionaries to Phonometrica, or create your own with scripts.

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
   * - **Manage plugins...**
     - Enables, disables, reloads or uninstalls plugins (see :ref:`manage-plugins`)
   * - **Install plugin from GitHub...**
     - Installs a plugin from the address of its page, such as ``https://github.com/jeychenne/PFC``
   * - **Install plugin from ZIP...**
     - Installs a plugin from a ZIP file
   * - **Check for plugin updates**
     - Searches for new versions of the plugins that were installed from GitHub

.. warning::

   A plugin can read and modify the files on your computer. Only install plugins from people that you trust.

Phonometrica checks once a day whether there are new versions. If this is the case, a button in the status bar displays the changes and lets you install them or ignore them. You can turn off this check in the
:ref:`preferences <preferences>`.

.. _manage-plugins:

Plugin manager
~~~~~~~~~~~~~~

``Tools > Plugins > Manage plugins...`` displays the installed plugins, with their version, content and status. Select one to display its description and its folder.

Uncheck a plugin to disable it. Its files are kept, but its commands, protocols, dictionaries, models and modules are no longer available, including in your scripts, and it is not updated. The change takes effect immediately and is remembered until you check the plugin again. Installing the plugin again also enables it.

If a plugin contains errors or requires a more recent version of Phonometrica, it is not loaded, and the reason is displayed below the list. You can disable it, uninstall it, or install a new version, which replaces it. Once the error is corrected, click **Reload**.

**Uninstall...** deletes the folder of the plugin, with all the files that it contains. Everything that Phonometrica remembers about it is forgotten, such as the shortcuts that you chose for its commands, and the backup of its previous version is deleted. Plugins that are supplied with Phonometrica can be disabled, but not uninstalled.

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
     - :ref:`Pronunciation dictionaries <create-dictionary>` (``.dict``) and their phone maps (``.phonemap``)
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

The command ``Tools > Plugins > Edit plugin files...`` displays the files of a plugin. Double-click a file to open it, or click on **New script...** to add a script. If the plugin is in another location, such as a clone of its GitHub repository, choose it once with **Other folder...**: it will then remain in the list, even if the plugin is not installed. It is removed from the list if you uninstall the plugin or click on **Remove from list**; its files are not deleted.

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

Each action is a command in the menu of the plugin. Its ``target`` is a script in the folder ``Scripts``, or a :ref:`help page <plugin-pages>` in the folder ``Documentation``. The shortcut is optional, and the command can also be added to other menus (see :ref:`plugin-commands`). The other keys of the description are the following:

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
   * - ``dictionaries``, ``models``
     - Pronunciation dictionaries and tagging models of the plugin (see :ref:`create-dictionary` and :ref:`create-tagging-model`)

This file only contains data: it can have comments, but no variables, function calls or braces inside a text in double quotes (write ``\{`` or use single quotes).

.. _plugin-commands:

Commands
~~~~~~~~

The commands of a plugin are always available in its menu in ``Tools``. Two optional keys of an action, which were introduced in version 1.1, add it to other menus and specify the conditions under which it is available:

.. code:: phon

    {
        "name": "Check label",
        "target": "check_label.phon",
        "shortcut": "Ctrl+Shift+L",
        "where": ["annotation.layer", "annotation.toolbar"],
        "when": ["annotation", "event"]
    }

The key ``where`` contains one or more of the following places. The commands of plugins are displayed at the end of the menu, after a separator.

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Place
     - Menu
   * - ``file.import``
     - ``File > Import``
   * - ``file.export``
     - ``File > Export``
   * - ``speech``
     - ``Speech``
   * - ``analysis``
     - ``Analysis``
   * - ``annotation.layer``
     - Menu of a layer in an annotation. The function ``get_current_layer()`` returns the number of this layer.
   * - ``annotation.toolbar``
     - Button **Plugins** in the toolbar of annotations, which is only displayed if a plugin uses it
   * - ``sound.measure``
     - Menu **Measure** in the toolbar of sounds and annotations

The key ``when`` contains one or more of the following conditions. If one of them is not met, the command is displayed in gray, and its shortcut has no effect other than a message in the status bar.

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Condition
     - Requirement
   * - ``project``
     - The project contains at least one file
   * - ``sound``
     - The current view displays a sound, on its own or with an annotation
   * - ``annotation``
     - The current view is an annotation
   * - ``selection``
     - Part of the sound is selected in the current view
   * - ``event``
     - An event is selected in the current annotation
   * - ``concordance``
     - The current view is a concordance

Phonometrica ignores the places and conditions that it does not know, and displays a message in the tab **Output**. Version 1.0 ignores both keys: the command is then only in the menu ``Tools``, and is always available. If your plugin must also work with this version, its scripts should therefore check these conditions themselves.

The ``shortcut`` of a command is only used if it is free. If it already belongs to a command of Phonometrica, in any view, or to a plugin that was loaded earlier, the command has no shortcut, and a message in the tab **Output** indicates the conflict. Users can give it another one in the preferences (see :ref:`preferences-shortcuts`), and their choice always comes first. The keys that are used to type, to move or to edit text, such as ``Space`` or ``Ctrl+C``, cannot be shortcuts.

Each command has a permanent identifier, which consists of ``plugin``, the identifier of the plugin and the name of the target without its extension, as in ``plugin.my-corpus-tools.check_label``. If you rename the target, add the key ``id`` to the action with the previous name (``"id": "check_label"``), so that the command remains the same and users keep the shortcut that they chose. An ``id`` contains lowercase letters, digits and ``_``, and must be unique in the plugin.

.. _plugin-add-command:

Commands added by a script
~~~~~~~~~~~~~~~~~~~~~~~~~~

Some commands cannot be written in the description, because they depend on files or settings that are only known when the plugin is loaded. ``initialize.phon`` can add them with the function ``add_command(id, name, action [, options])``, which was introduced in version 1.1. The following plugin, for example, has one command for each word list in its folder ``Resources``:

.. code:: phon

    # initialize.phon
    local var folder = get_plugin_resource("my-corpus-tools", "")

    local function count_words(file)
        var f = File(join_path(folder, file))
        var words = [line for line in read_lines(f) if not is_empty(line)]
        close(f)
        info("{file}: {len(words)} words")
    end

    local function add_count_command(file)
        var name = strip_extension(file)
        add_command("count_" & name, "Count words of " & name, function() count_words(file) end, where = "analysis")
    end

    for file in list_directory(folder) do
        add_count_command(file)
    end

- ``id`` is the last part of the permanent identifier of the command, here ``plugin.my-corpus-tools.count_verbs`` for the file ``verbs.txt``. It contains lowercase letters, digits and ``_``, and must be unique in the plugin. Always give the same ``id`` to the same command, so that users keep the shortcut that they chose.
- ``name`` is the text that is displayed in the menus.
- ``action`` is a function without arguments, which is called each time the command is executed. It can use the variables and the functions of ``initialize.phon``. If you add several commands in a loop, create each function in another function, such as ``add_count_command``: otherwise, they would all use the last value of the loop variable (see :ref:`closures`).
- The options ``shortcut``, ``where`` and ``when`` have the same values as in the description (see :ref:`plugin-commands`).

These commands are displayed after those of the description. They are removed when the plugin is disabled, and created again when it is reloaded. The function can only be called while ``initialize.phon`` is executed: a script of the plugin cannot add a command later. If the list of commands changes, reload the plugin.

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

Scripts can share functions in a :ref:`module <modules>`, i.e. another file in the folder ``Scripts``. Since public functions are visible in all the plugins, declare them with ``local function`` in the scripts, and add a prefix to the names of those in a module. If two plugins define a public function with the same name and the same types of parameters, only the version of the last plugin loaded can be used, including by the other plugin. Phonometrica then displays a warning in the tab **Output**, with the names of the plugins and of the function.

The modules of a plugin can also be imported by the scripts of the users and by the other plugins (see :ref:`modules`). Add a prefix to the name of the file as well, such as ``pfc_utils.phon``, so that it does not conflict with a module of another plugin. Importing a file executes it: put the functions that you want to share in a module of their own, separate from the scripts of the commands. If your plugin needs a module of another plugin, mention it in its description, since users must install both.

If other users are likely to call the public functions of your plugin in their own scripts, describe each of them in a comment directly above its declaration:

.. code:: phon

    # Counts the empty labels of a layer.
    #
    # - annot: annotation to check
    # - layer: number of the layer
    function myplugin_count_empty(annot as Annotation, layer as Integer) as Integer
        return len([e for e in get_events(annot, layer) if is_empty(e.text)])
    end

The script editor displays this description in the same way as that of the functions of Phonometrica (see :ref:`script-help`). The functions of ``initialize.phon`` are available as soon as the plugin is loaded, whereas those of a module are only available once a script of the plugin has imported it.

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

Modified scripts and modules are used the next time you execute a command. If you modify the description, the protocols or ``initialize.phon``, choose ``Tools > Plugins > Reload all plugins``, or select the plugin in the :ref:`plugin manager <manage-plugins>` and click **Reload**. If a plugin contains an error, it appears in gray in the menu **Tools**, and
the message is displayed.

A plugin whose folder contains a file called ``ignore.txt`` is also disabled. This file is deleted if you enable the plugin in the plugin manager. If a user plugin has the same identifier as a plugin that is supplied with Phonometrica, it replaces the latter.

Publication
-----------

.. _plugin-zip:

ZIP file
~~~~~~~~

To share a plugin, choose ``Tools > Plugins > Build plugin ZIP...``. Phonometrica first checks the description, the files of the commands, the scripts, the protocols, the dictionaries and the models. If there is a problem, double-click it to open the file. The archive can then be installed with ``Tools > Plugins > Install plugin from ZIP...``.

Use this command rather than the archiver of your system, which may add other files to the archive or omit the folder of the plugin. Hidden files, such as the folder ``.git``, are left out.

If the plugin is not in the folder ``Plugins``, the option **Install the plugin from this file** replaces the version that is installed on your computer. This is also a way to test the plugin as your users will receive it.

.. _plugin-github:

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
     - A file is available in the project, because the project was opened or because the file was added to it
   * - ``SIGNAL_ANNOTATION_IMPORTED``, ``SIGNAL_SOUND_IMPORTED``
     - A file was added to the project that is open (this event follows the previous one)

The argument of the function is the file. A plugin can also create its own events (see :doc:`api/signal`).

Startup scripts
~~~~~~~~~~~~~~~

If you only want to execute some code when Phonometrica starts, a plugin is not necessary: place a script in the folder ``Scripts`` of the user settings, next to the folder ``Plugins``.

Dictionaries and models
-----------------------

A plugin can contain pronunciation dictionaries in the folder ``Dictionaries``, and indicate the address of tagging models. With or without scripts, this is the way to distribute them. See :ref:`create-dictionary` and :ref:`create-tagging-model`.

.. _protocol-format:

Coding protocols
----------------

The easiest way to create a :ref:`coding protocol <applying-coding-protocols>` is the command ``Tools > Build coding protocol...``. Save the result in the folder ``Protocols`` of the plugin: the protocol is then available in ``Analysis > Find with coding protocol``.

A protocol is a text file in the JSON format. The following one is the protocol for schwa in version 1.0 of the plugin for the `PFC project <http://www.projet-pfc.net>`_. A code consists of four digits, which follow the letter that they describe:
the realization of the schwa, its position in the word, its left context and its right context. In *usine0412*, for example, the schwa is absent (*0*), in a final syllable (*4*), after a vowel (*1*) and before a consonant (*2*). The left context does not
include the consonant that immediately precedes the schwa: in *usine*, it is the vowel [i]. The first field of the protocol, *Spelling*, corresponds to the letter, and the other four to the digits:

.. code-block:: json

    {
        "type": "coding_protocol",
        "name": "Schwa coding",
        "version": "1.0",
        "separator": "",
        "layer_index": 2,
        "fields_per_row": 3,
        "fields": [
            { "name": "Spelling", "match_all": ".",
              "values": [
                { "match": "e", "text": "graphical e" },
                { "match": "[^e]", "text": "no e" }
              ]
            },
            { "name": "Schwa", "match_all": "[0-2]",
              "values": [
                { "match": "0", "text": "Absent" },
                { "match": "1", "text": "Present" },
                { "match": "2", "text": "Uncertain" }
              ]
            },
            { "name": "Position", "match_all": "[1-5]",
              "values": [
                { "match": "1", "text": "monosyllable" },
                { "match": "2", "text": "initial syllable" },
                { "match": "3", "text": "median syllable" },
                { "match": "4", "text": "final syllable" },
                { "match": "5", "text": "metathesis" }
              ]
            },
            { "name": "Left", "match_all": "[1-5]",
              "values": [
                { "match": "1", "text": "vowel" },
                { "match": "2", "text": "consonant" },
                { "match": "3", "text": "start of an intonational phrase" },
                { "match": "4", "text": "uncertain vowel" },
                { "match": "5", "text": "simplified cluster" }
              ]
            },
            { "name": "Right", "match_all": "[1-4]",
              "values": [
                { "match": "1", "text": "vowel" },
                { "match": "2", "text": "consonant" },
                { "match": "3", "text": "weak prosodic boundary" },
                { "match": "4", "text": "strong prosodic boundary" }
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
   * - ``case_sensitive``
     - ``true`` to distinguish uppercase and lowercase letters in the codes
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
     - List of the possible values. ``match`` is a regular expression for the code, and ``text`` is its description. A value can be divided into several choices:
       ``choices`` contains their regular expressions and ``display`` their descriptions, both separated by ``|``.
   * - ``match_all``
     - Regular expression for all the values, which is used if no value is ticked in a query (mandatory)

When labels are :ref:`validated <validate-labels>`, only the listed values are accepted. If the list is empty, ``match_all`` is used instead. In a JSON file, a backslash in a regular expression must be doubled, as in ``"\\d"``.

Choice of the layer
~~~~~~~~~~~~~~~~~~~

A field can represent the layer instead of a part of the code. Indicate its number, starting from 1, in ``layer_field``, and add a key ``layer_name`` to each of its values. For example, if the values of a field *Layer* are *phonetic*, with ``"layer_name": "^phon"``, and
*words*, with ``"layer_name": "^word"``, a query in which *phonetic* is ticked only searches the layers whose name starts with *phon*.

If no value or all the values are ticked, the query searches the layers that correspond to the optional key ``layer_pattern`` of the field, or those that are indicated by ``layer_name`` or ``layer_index``.
