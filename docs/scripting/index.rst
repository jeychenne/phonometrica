.. _page-scripting:

Scripting
=========

Phonometrica has a simple programming language, with which you can automate repetitive tasks, process many files at once, and add new commands. You do not need any experience in programming to learn it: the
:doc:`first tutorial <tutorial/getting_started>` starts from the beginning.

Scripts can be used in three ways:

- The tab **Console** of the **Utilities** panel at the bottom of the main window executes a single line immediately. It is useful to try a function.
- A **script** is a text file with the extension ``.phon``, which can be saved, reused and shared.
- A :ref:`plugin <page-plugins>` adds commands to the menu **Tools**.

.. _script-editor:

Script editor
-------------

To write a script, choose ``File > New > New script`` (``Ctrl+N``). To open an existing one, double-click it in the file manager. Click **Run** or press ``Ctrl+Return`` to execute it. If some lines are selected, they
are the only ones that are executed.

.. screenshot:: script
   :alt: A script that computes the mean duration of each vowel, and its result in the Output panel

   A script and its output.

While a script is running, **Run** is replaced with **Stop**; you can also press ``Escape``. The status bar of the editor then displays the result, for example *Finished in 0.42 s*. This message disappears after a few seconds, or as soon as you edit the script.

Errors
~~~~~~

If there is an error, its line is highlighted. Hover over this line to display the message, which is also in the console with the list of the functions that were being executed. Click a line of this list to go to
the corresponding line of the script.

Editing
~~~~~~~

- The editor suggests names as you type, and displays the parameters of the function that you are calling. Syntax errors are underlined. These features can be turned off in the menu **View**.
- The menu **Edit** can indent several lines at once, or turn them into comments.
- ``Ctrl+F`` and ``Ctrl+H`` search and replace text.

.. _tutorials:

Tutorials
---------

.. toctree::
   :maxdepth: 1

   tutorial/getting_started
   tutorial/language
   tutorial/functions
   tutorial/values_references
   tutorial/errors
   tutorial/classes
   tutorial/modules
   tutorial/user_dialogs

The first three pages are sufficient to write most scripts.

.. _api-reference:

Reference
---------

The following pages describe all the functions that are available in a script.

The information that an object contains is read in one of three ways. A property that requires no argument and no calculation is a *field* of the object, written after a period: ``sound.duration``, ``data.nrow`` or ``model.aic``. Fields can be read but not modified. A function whose name starts with ``get_`` reads information that requires an argument, a calculation or a search in the project, as in ``get_cell(data, 2, "F1")``, ``get_formants(sound, 1, 0.5)`` or ``get_sound(path)``. Finally, the basic types of the language (texts, lists, tables and arrays) have no fields: their properties are read with a function named after the property, such as ``len(names)`` or ``keys(counts)``. In a table, the period gives access to a key (see :ref:`tables`), so that ``counts.keys`` would be the value of the key ``"keys"``, and not the list of the keys.

Functions that make an object follow two naming conventions. A function named after a type, such as ``Query``, ``File`` or ``Regex``, makes a value and has no other effect. A function whose name starts with ``create_`` also adds its result somewhere: to the project (``create_dataset``, ``create_query``), to the disk (``create_directory``) or to the screen (``create_dialog``).

Corpus and files
~~~~~~~~~~~~~~~~

.. toctree::
   :maxdepth: 1

   api/annotation
   api/sound
   api/document
   api/query
   api/concordance
   api/file
   api/system

Data and statistics
~~~~~~~~~~~~~~~~~~~

.. toctree::
   :maxdepth: 1

   api/dataset
   api/statistics
   api/plotting
   api/math
   api/array

Language
~~~~~~~~

.. toctree::
   :maxdepth: 1

   api/string
   api/regex
   api/list
   api/table
   api/json
   api/threads

Interface
~~~~~~~~~

.. toctree::
   :maxdepth: 1

   api/user_interaction
   api/signal
