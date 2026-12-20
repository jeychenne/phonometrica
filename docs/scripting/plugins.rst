.. _page-plugins:

Plugins
=======

A plugin adds commands to Phonometrica, usually in the menu **Tools**, and may contain :ref:`coding protocols <applying-coding-protocols>`. This page first explains how to install plugins, then how to create one with :ref:`scripts <page-scripting>`.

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
   * - ``Resources``
     - Any other files that the scripts need
   * - ``Documentation``
     - Help pages in HTML
   * - ``initialize.phon``
     - Script that is executed when the plugin is loaded
   * - ``finalize.phon``
     - Script that is executed when the plugin is unloaded, or when Phonometrica is closed

To start, create a folder for your plugin in the folder ``Plugins`` of the user settings (``get_plugin_directory()`` in the console displays its location). Create the file ``description.phon`` and a folder ``Scripts`` in it, then choose ``Tools > Plugins > Reload all plugins``.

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
            { "name": "Help", "target": "help.html" }
        ]
    }

Each action is a command in the menu of the plugin. Its ``target`` is a script in the folder ``Scripts``, or a page in the folder ``Documentation``. The shortcut is optional. The other keys are the following:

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

Testing
~~~~~~~

Modified scripts and modules are used the next time you execute a command. If you modify the description, the protocols or ``initialize.phon``, choose ``Tools > Plugins > Reload all plugins``. If a plugin contains an error, it appears in gray in the menu **Tools**, and
the message is displayed.

To disable a plugin temporarily, create an empty file called ``ignore.txt`` in its folder. If a user plugin has the same identifier as a plugin that is supplied with Phonometrica, it replaces the latter.

Publication
-----------

To share a plugin, you can simply send a ZIP file of its folder. To let users receive your updates automatically, publish it on GitHub:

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
