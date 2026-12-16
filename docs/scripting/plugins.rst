.. _page-plugins:

Plugins
=======


Phonometrica can be extended with plugins, which are written in Phonometrica's scripting language.
When it starts up, Phonometrica loads all plugins which are located in the system plugin directory or in the user plugin directory. Plugins
can add functionality to Phonometrica in a number of ways, but most commonly they will create a submenu in the ``Tools`` menu which provides
additional commands offered by the plugin and/or custom coding protocols.

See :ref:`page-scripting` to learn more about scripting. If you are updating a plugin written for a version of
Phonometrica older than the current scripting engine, see :ref:`page-migration` for the list of language changes.

Installing, updating and uninstalling plugins
---------------------------------------------

Plugins are installed in the current user's plugin directory, from GitHub or from a ZIP file:

- ``Tools > Plugins > Install plugin from GitHub...`` asks for the address of the plugin's GitHub repository, such as
  ``https://github.com/jeychenne/PFC`` (the address of one of its release archives works too). Phonometrica installs
  the newest version of the plugin that works with your version of Phonometrica.
- ``Tools > Plugins > Install plugin from ZIP...`` installs the plugin contained in a ZIP file.

Before anything is installed, Phonometrica shows the plugin's name, version and description, and asks for your
confirmation: a plugin runs scripts on your computer, so only install plugins from people you trust. If a plugin with
the same id is already installed, it is replaced, and the previous version is kept as a backup: if the new version
cannot be loaded, the previous one is put back.

When it starts, Phonometrica checks whether the plugins installed from GitHub (or whose description file gives a
``repository``) have a new version, at most once a day for each plugin. If there are new versions, a button appears in
the status bar: it lists them with their release notes, and lets you update them, skip these versions, or decide
later. ``Tools > Plugins > Check for plugin updates`` checks immediately. The automatic check can be turned off in the
preferences. Plugins that come with Phonometrica (system plugins) are updated with Phonometrica.

``Tools > Plugins > Uninstall plugin...`` removes one of your plugins.

Structure of a plugin
---------------------

To be valid, a plugin must adhere to a number of conventions. A plugin usually contains the following items:

-  a description file, named ``description.phon`` (compulsory)
-  a script named ``initialize.phon`` (optional). If it exists, it is loaded as the plugin's module after the
   description file has been read (see below).
-  a script named ``finalize.phon`` (optional). If it exists, it is run when the program exits, when the plugin is
   uninstalled, and when plugins are reloaded.
-  a ``Scripts`` sub-directory, which contains all your scripts
   (optional).
-  a ``Protocols`` sub-directory, which contains coding protocols (``.phon-protocol`` or ``.json`` files, optional)
-  a ``Resources`` sub-directory, which may contain anything (optional).
-  a ``Documentation`` sub-directory, which may contain HTML pages that menu actions can open (optional).

Plugins are loaded in alphabetical order, system plugins first, then user plugins. If a user plugin has the same
id as a system plugin (see below), only the user plugin is loaded, so a user can install a newer version of a plugin
that comes with Phonometrica. To temporarily disable a plugin without uninstalling it, create an empty file named
``ignore.txt`` at the root of the plugin's directory: Phonometrica will skip it at startup. Folders whose name starts
with a dot are never loaded.

The description file (``description.phon``) holds a single **table** with all the information needed to load the
plugin. It is written with the syntax of the scripting language, but it is **data**: Phonometrica reads it without
running it, so it may only contain literal values (strings, numbers, booleans, ``null``, lists and tables) and
``#`` comments. Variables, function calls, operators and interpolated strings are refused, with the line where they
occur. This lets Phonometrica check a plugin before any of its code runs. The table must **at least** contain a
name.

.. code:: phon

    {
        "name": "My first plugin"
    }

Here is a more realistic (and useful) example:

.. code:: phon

    {
        "name": "PFC",
        "version": "0.5.0",
        "requires": "1.0",
        "repository": "https://github.com/jeychenne/PFC",
        "description": [
            "Plugin for the PFC project.\n",
            "See http://www.projet-pfc.net"
        ],

        "actions": [
            { "name": "Add metadata", "target": "add_metadata.phon" },
            { "name": "Split speakers", "target": "split_speakers_dialog.phon", "shortcut": "Ctrl+Shift+S" }
        ]
    }

The following keys are recognized; all of them are optional except ``name``:

- ``name``: the plugin's name, as displayed in the ``Tools`` menu.
- ``id``: the plugin's identity, which never changes even if the plugin is renamed. It is made of letters, digits,
  ``-`` and ``_``, starts with a letter, and is compared without regard to case. By default, it is the name of the
  plugin's folder. Two plugins cannot have the same id.
- ``version``: the plugin's version, made of one to four numbers separated by dots (``"0.5"``, ``"1.2.3"``).
- ``requires``: the oldest version of Phonometrica that the plugin works with, in the same format (``"1.0"``,
  ``"1.2"``). If the running version is older, the plugin is not loaded: its menu shows a disabled entry, and the
  output panel explains why. Use it as soon as your plugin calls a function that was added in a later version of
  Phonometrica. The development builds of a version count as that version.
- ``repository``: the address of the plugin's GitHub repository, such as ``https://github.com/jeychenne/PFC``.
  Phonometrica checks it for new versions (see above).
- ``description``: the text displayed in the ``About`` entry of the plugin's menu. It can be a simple string or, as
  in the example above, a list of strings (which are concatenated).
- ``actions``: the entries of the plugin's menu (see below).

A malformed ``id``, ``version`` or ``requires`` value is an error: the plugin is not loaded.

The ``actions`` key maps to a list of tables: each action describes a menu entry, and must have two fields: a ``name`` key,
which is the entry's label (as it is displayed in the menu), and a ``target`` field, which usually gives the name of a script (located in the plugin's
``Scripts`` sub-directory) which will be executed when the menu entry is clicked on. If the target ends with ``.html`` instead, it names a page in
the plugin's ``Documentation`` sub-directory, which is opened in the help browser when the entry is clicked on. An action may also have a
``shortcut`` field, a key sequence such as ``"Ctrl+Shift+S"``.

.. warning::

    In the scripting language, double-quoted strings interpolate expressions between braces (``"{...}"``),
    which the description file does not allow. A literal brace in a double-quoted string must be written
    ``\{``. Alternatively, use single-quoted strings, which are raw (no interpolation and no escapes).

    Plugins written for older versions of Phonometrica used a JSON file named ``description.json``. That
    file is no longer read: Phonometrica will refuse to load the plugin and ask for the file to be renamed
    to ``description.phon``. The JSON syntax for tables and lists is essentially unchanged, so the conversion
    usually amounts to renaming the file (and escaping any literal braces inside double-quoted strings).

Initialization, finalization and startup scripts
------------------------------------------------

If the plugin contains a script named ``initialize.phon``, it is loaded as the plugin's **module** immediately
after the description file has been read. This is the place to set up state shared by the plugin's actions or to
connect to events (see below). Each plugin has its own module: the variables declared at the top level of
``initialize.phon`` belong to the plugin, so two plugins can use the same names without interfering with each
other, and they do not appear in the console.

Each action script runs as a file of its own, with the plugin's module imported, as if the script began with
``import <plugin> for *``: the public variables of ``initialize.phon`` are visible in the script by their bare
names, and assigning to them changes the plugin's state, which persists from one run to the next. The script's own
top-level variables, on the other hand, are created afresh each time the script runs, and they do not remain in
the console afterwards. The script's output and errors appear in the console, and an error names the file and the
line where it occurred.

.. code:: phon

    # initialize.phon
    var count = 0

    # Scripts/count.phon (an action)
    count += 1
    print("This action has run {count} times")

A script can load another file of the same folder as a module with ``import``, by name and without extension: an
action script can run ``import mytools`` to load ``Scripts/mytools.phon``. Imports are resolved from the
importing file's own folder first: the plugin's ``Scripts`` sub-directory is not added to the global module search
path, so a plugin cannot accidentally load another plugin's module of the same name. ``initialize.phon`` imports
from the plugin's root folder and from ``Scripts``, so the plugin's module and its actions can share the modules
stored in ``Scripts``.

.. note::

    Functions declared with ``function`` are global, whatever the module that declares them: if two plugins
    declare a function with the same name and the same parameter types, the last one loaded replaces the other,
    for both plugins. Declare the helper functions of a plugin with ``local function``, which keeps them private
    to the file that declares them, and give the public ones names that are unlikely to clash (for instance
    with a prefix).

If the plugin contains a script named ``finalize.phon``, it is run when Phonometrica exits, when the plugin is
uninstalled and when plugins are reloaded, which gives the plugin a chance to do some cleanup. Like an action script,
it sees the plugin's module.

Reloading plugins
-----------------

When you are working on a plugin, ``Tools > Plugins > Reload all plugins`` lets you test your changes without restarting
Phonometrica. It unloads every plugin (running their ``finalize.phon``), then loads them again, reading every file
anew: changes to ``description.phon`` (names of the actions, new actions), to ``initialize.phon``, to the scripts
and the modules they import, and to the coding protocols all take effect. The state of each plugin starts afresh,
as at startup. A plugin that was copied into a plugin folder appears, and a plugin that was deleted disappears.

Editing an action script or a module that it imports does not require a reload: the script is read each time it
runs, and a module is read again when its file has changed. A reload is needed for changes to ``description.phon``,
``initialize.phon`` and the coding protocols.

If a plugin cannot be loaded (for instance because of a syntax error in ``initialize.phon``), the error is shown,
and the plugin appears as a disabled entry in the ``Tools`` menu: fix the error and reload the plugins again.

Unloading a plugin removes what its files declared, so that the reloaded plugin starts from a clean slate:

- its functions are removed, and a function that the plugin had redefined gets back its previous definition;
- its variables declared with ``global var`` are removed;
- the functions that it connected to events with ``connect`` are disconnected (``initialize.phon`` connects them
  again when the plugin is loaded);
- its classes are retired. An object created before the reload belongs to the old version of its class, whose methods
  are gone: using it gives an error that says so, and the object must be created again.

In addition to plugins, Phonometrica also runs standalone startup scripts: every file located in the
``Scripts`` directory of the user settings directory (next to the ``Plugins`` directory) is executed at
startup, in alphabetical order. This is a convenient way to customize Phonometrica without creating a
full-fledged plugin.

A plugin's scripts have access to the whole scripting API, including GUI functions such as ``info()``,
``warning()``, ``alert()`` and ``ask()``, and the ``phon`` namespace (e.g. ``phon.project``). For example,
an action script might look like this:

.. code:: phon

    var annot = get_current_annotation()

    if annot then
        info("Current annotation: " & annot.path)
    else
        alert("No annotation is currently open")
    end

Three functions are specifically useful in plugin scripts. In each of them, a plugin is named by its id or by
its name, and it may be a system plugin or a user plugin:

- ``get_plugin_version(plugin)`` returns the version string of the plugin (or ``null`` if there is no such plugin);
- ``get_plugin_resource(plugin, file_name)`` returns the path of the file ``file_name`` in the ``Resources``
  sub-directory of the plugin;
- ``get_plugin_directory(plugin)`` returns the path of the plugin's folder. (Without an argument,
  ``get_plugin_directory()`` returns the user's plugin directory.)

``phon.get_version()`` returns the version of Phonometrica.

What plugins can rely on
------------------------

Within a major version of Phonometrica (1.x), the following stay compatible: a plugin written for 1.0 keeps working
in later 1.x versions.

- the layout of a plugin folder and the keys of ``description.phon`` described on this page;
- when ``initialize.phon``, the action scripts and ``finalize.phon`` run, and what they can see (the plugin's
  module, as described above);
- the scripting functions documented in the scripting reference, and the ``SIGNAL_*`` events listed below.

New keys, functions and events may be added in later 1.x versions: use ``requires`` when your plugin depends on
them. A function or key that is going to be removed is first deprecated: it keeps working for at least one more
minor version, and a warning is shown in the output panel. Anything that is not documented (for instance the
order in which plugins are loaded, or anything a plugin finds in the console's variables) may change at any
time.

Publishing a plugin on GitHub
-----------------------------

To let other people install your plugin and receive its updates:

1. Put the plugin in a public GitHub repository. The repository's root is the plugin's folder: ``description.phon``
   must be at the top of the repository, not in a sub-folder.
2. In ``description.phon``, give a ``version``, a ``repository`` (the address of the repository) and, if your plugin
   needs functions that were added in a later version of Phonometrica, ``requires``. Without an ``id``, the plugin's id
   is the name of the repository.
3. For each release, set the ``version`` in ``description.phon``, commit, and tag that commit with the same version,
   with or without a leading ``v``:

   .. code:: bash

       git tag v0.5
       git push origin v0.5

   The tag must point to the commit that has the new version number: Phonometrica installs the files of the tagged
   commit, and warns if the tag and ``description.phon`` disagree. Tags that are not version numbers (such as
   ``v1.0-beta``) are ignored, which lets you publish test versions that nobody receives automatically.
4. Optionally, create a GitHub release for the tag: its description is shown as the release notes when users update.

Files that users don't need (tests, ``.github``) can be left out of the archives that GitHub builds, and thus out of
users' installations, by marking them ``export-ignore`` in a ``.gitattributes`` file.

Plugins can also be shared as ZIP files: the ZIP file must contain ``description.phon`` at its top, or a single folder
that contains it.

Reacting to events
------------------

Phonometrica provides a simple signal/slot mechanism (also known as event/callback), implemented in the
``signal`` library that is preloaded at startup. A *signal* is a unique string identifier; any number of
functions (*slots*) can be connected to it. The following functions are available:

- ``create_signal()`` creates and returns a new signal identifier.
- ``connect(id, slot)`` connects the function ``slot`` to the signal ``id``.
- ``disconnect(id, slot)`` disconnects ``slot`` from ``id``.
- ``emit(id, arg)`` emits the signal ``id``: each connected slot is called in turn with ``arg`` as its
  argument. The values returned by the slots are collected into a list, which is returned by ``emit``.
  ``emit(id)`` emits the signal with ``null`` as the argument.

Phonometrica itself emits a number of signals as the project changes. The corresponding identifiers are
available as global constants:

- ``SIGNAL_PROJECT_LOADED``: a project was loaded (slots receive ``null``)
- ``SIGNAL_ANNOTATION_LOADED``: an annotation was added to the project (slots receive the ``Annotation``)
- ``SIGNAL_SOUND_LOADED``: a sound was added to the project (slots receive the ``Sound``)
- ``SIGNAL_ANNOTATION_IMPORTED``: an annotation was imported (slots receive the ``Annotation``)
- ``SIGNAL_SOUND_IMPORTED``: a sound was imported (slots receive the ``Sound``)
- ``SIGNAL_SCRIPT_LOADED``: a script was added to the project (slots receive the ``Document``)
- ``SIGNAL_DATASET_LOADED``: a dataset was added to the project (slots receive the ``Document``)

A plugin typically connects to these events in its ``initialize.phon`` script. For example, the following
code displays a message box every time an annotation is loaded into the project:

.. code:: phon

    function on_annotation_loaded(annot)
        info("Loaded annotation " & annot.path)
    end

    connect(SIGNAL_ANNOTATION_LOADED, on_annotation_loaded)

Plugins can also define their own events to decouple their components:

.. code:: phon

    var my_signal = create_signal()

    function greet(name)
        return "Hello " & name & "!"
    end

    connect(my_signal, greet)
    var results = emit(my_signal, "world")

Defining coding protocols
-------------------------

If you have devised a coding scheme for your data, Phonometrica lets you define a **coding protocol**. A coding protocol is a description of your
coding scheme which offers a user-friendly interface for querying your data; it tells Phonometrica what to look for and how to present the
information to the user in the query editor. Phonometrica will automatically load all valid coding protocols in your plugin's submenu, and
list them in ``Analysis > Find with coding protocol``.

A coding protocol is used in three places:

- to **query** coded labels: each protocol of a plugin has its own query editor, described in this section;
- to **split** the codes of a concordance column into one column per field (see :ref:`applying-coding-protocols`);
- to **validate** the labels of an annotation layer, as a controlled vocabulary: every label of the layer must be a valid code, and those
  that are not are listed so that you can fix them (see :ref:`validate-labels`).

A coding protocol defines a number of **fields** which can take on a number of values. The user is presented with a number of checkboxes for each
field, and Phonometrica converts the query to the corresponding regular expression, as defined by the coding protocol. A coding protocol is a
JSON document holding a table: every file in the plugin's ``Protocols`` sub-directory is read when the plugin is loaded. Like the description
file, it is data and it is never run. Here is a simple yet realistic example, drawn from the
`PFC project <http://www.projet-pfc.net>`_:

.. note::

    Writing a coding protocol by hand is not strictly necessary. The **protocol builder** dialog (available from
    ``Tools > Build coding protocol...`` or from the right-click menu of any concordance column) provides an
    interactive editor with live preview and saves the result as a file that can be dropped into a plugin's
    ``Protocols/`` directory. Hand-editing remains useful when you need features that the builder does not expose
    (for instance the ``layer_field`` or ``fields_per_row`` attributes described below, which the builder keeps
    but does not edit), or when
    you want to version-control the protocol source directly. See :ref:`applying-coding-protocols` for more on
    using the builder.

.. code:: phon

    {
        "type": "coding_protocol",
        "name": "Schwa coding",
        "version": "0.1",

        "separator": "",
        "layer_index": 2,
        "fields_per_row": 3,

        "fields": [
            {"name": "Spelling", "match_all": ".",
                "values": [
                {"match": "e", "text": "graphical e"},
                {"match": "[^e]", "text": "no e"}
                ]
            },

            {"name": "Schwa", "match_all": "[0-2]",
                "values": [
                {"match": "0", "text": "Absent"},
                {"match": "1", "text": "Present"},
                {"match": "2", "text": "Uncertain"}
                ]
            },

            {"name": "Position", "match_all": "[1-5]",
                "values": [
                    {"match": "1", 	"text": "monosyllable"},
                    {"match": "2", 	"text": "initial syllable"},
                    {"match": "3", 	"text": "median syllable"},
                    {"match": "4", 	"text": "final syllable"},
                    {"match": "5", 	"text": "metathesis"}
                ]
            },


            {"name": "Left context", "match_all": "[1-5]",
                "values": [
                    {"match": "1", 	"text": "vowel"},
                    {"match": "2", 	"text": "consonant"},
                    {"match": "3", 	"text": "start of an intonational phrase"},
                    {"match": "4", 	"text": "uncertain vowel"},
                    {"match": "5", 	"text": "simplified cluster"}
                ]
            },

            {"name": "Right context", "match_all": "[1-4]",
                "values": [
                    {"match": "1", "text": "vowel"},
                    {"match": "2", "text": "consonant"},
                    {"match": "3", "text": "weak prosodic boundary"},
                    {"match": "4", "text": "strong prosodic boundary"}
                ]
            }
        ]
    }

The ``type`` field is required and indicates that this file is a coding protocol. The ``name`` field corresponds to the name of the grammar, as it
will be seen by the user, and ``version`` is an optional field which corresponds to the version of the protocol.

Next, the ``separator`` is an optional attribute which indicates the separator to be used between fields. In this case, it is an empty string,
which means that the fields are concatenated directly (e.g. ``1412``). If the separator
was ``_``, for instance, each field should be separated by this symbol (e.g. ``1_4_1_2``).

Next the ``layer_index`` attribute indicates the index of the layer in which codings
should be searched for. The default value is 0, which means that codings are searched for in all
annotation layers. Instead of an index, ``layer_name`` gives a regular expression that the name of the layer must
match, such as ``"^phon"``; it takes precedence over ``layer_index``.

A protocol may also let one of its fields choose the layer: ``layer_field`` is the number of that field (starting at 1).
Each value of that field has a ``layer_name`` (a regular expression, like the protocol's ``layer_name``), and the field
may have a ``layer_pattern``. In the query form, the codes are searched in the layers of the values checked in that
field; if all or none are checked, in the layers that match the field's ``layer_pattern``, or else in those of the
protocol's ``layer_name`` or ``layer_index`` (every layer if it has neither). Such a field names layers: it is not part
of the codes. It is left out of the regular expression of the query, of the columns a code is split into, and of what
a valid label is made of. For instance, with a field "Layer" whose values are "phonetic" (``"layer_name": "^phon"``)
and "words" (``"layer_name": "^word"``), checking "phonetic" searches the codes in the phonetic layers only.

The following attribute, ``fields_per_row``, lets us specify how many fields should be displayed in a row. In our case, since there are 5
fields, we decide to distribute them across 2 rows. The default value is 3.

Finally, the ``fields`` attribute contains a list of fields, each of them corresponding to a table. The ``name`` attribute provides a
descriptive label for the field. The ``match_all`` attribute is a partial regular expression that should match all possible values for the field. If a
user doesn't check any value for a field, this attribute will be used to retrieve all possible values. The ``values`` attribute contains a list
of values. Each of them contains (at least) a ``match`` attribute, which is a string corresponding to the value, and a ``text`` attribute which
is the label that will be displayed in the user interface for the corresponding value, along with a check box. Note that leaving all values unchecked
has the same effect as checking them all.

The values also define what a valid code is when the protocol is used to :ref:`validate the labels of a layer <validate-labels>`: a label
is valid if it is made of one of the listed values for each field, in the order of the fields, with the separator between them. The
``match_all`` attribute is not used for a field that lists values, so that it can stay as loose as ``.`` without letting unlisted values
through; it defines the valid values of a field only if the field lists none (``"values": []``). It is therefore worth listing every
value that annotators are allowed to use.

.. note::

    Since a protocol is JSON, a regular expression that contains braces, such as a counted repetition
    (``"[0-9]{2}"``), is written as is. Remember that a backslash must be doubled in a JSON string (``"\\d"``).
    Protocols written by versions of Phonometrica older than 1.0 escaped braces as ``\{``, which is not JSON:
    such files are still read correctly.
