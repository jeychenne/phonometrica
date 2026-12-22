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

If an error occurs while a script is running, its line is highlighted. Hover over this line to display the message, which is also in the tab **Output**, after the text printed by the script, with the list of the functions that were being executed. Click a line of this list to go to
the corresponding line of the script.

Many errors are found before you run the script, as you write it: missing parentheses, unknown names, values assigned to variables that were not declared, etc. They are underlined, and the number of their line is displayed in red. While you are typing a line, new errors are only displayed after a short pause, or when you move to another line. Hover over the underlined text to display the message.

The status bar of the editor displays the number of errors. Click it to open the tab **Problems** of the **Utilities** panel, which lists them; click an error in the list to go to it. You can also press ``F8`` to go to the next error, and ``Shift+F8`` to go to the previous one.

These errors prevent a script from starting. If you run the script before correcting them, the tab **Problems** is displayed and nothing is executed. If the error is in a module that the script imports, a link in the list opens this module.

When a name is unknown, the editor looks for a similar one, for example ``print`` if you wrote ``pritn``. To accept the suggestion, press ``Ctrl+.`` on the line of the error, click the link in the tab **Problems**, or right-click the underlined text. If you assign a value to a variable that was not declared, the same commands can add the missing ``var``.

Note the following limitations:

- Only errors that do not depend on the values are found. For instance, a file that does not exist or a function that is called with a value of the wrong type will only cause an error when you run the script.
- A script shares its names with the console and with the other scripts that you run. If you remove the declaration of a variable after running the script, the variable still exists until you quit Phonometrica, and no error is displayed.
- If an imported module cannot be found, unknown names are not underlined, since they might come from this module.
- ``concordance`` is always accepted, because this variable is defined in the scripts that are run on a concordance.

Editing
~~~~~~~

- When you press ``Enter`` after the first line of a block, such as a function or a loop, the new line is indented and the corresponding ``end`` is added. Words such as ``else`` and ``end`` are aligned with their block as you type them.
- The menu **Edit** can indent several lines at once, or turn them into comments and back into code. **Reindent** corrects the indentation of the selected lines or, if there is no selection, of the whole script.
- ``Ctrl+F`` and ``Ctrl+H`` search and replace text, and ``Ctrl+G`` goes to a line.

The keyboard shortcuts are listed in :ref:`script-editor-shortcuts`.

.. _script-completion:

Completion
~~~~~~~~~~

After the second letter of a word, a list displays the names that begin with these letters, followed by those that contain them: for example, ``event_t`` finds ``get_event_text``. The names of the script come first. The description of the selected name is displayed below the list. Use the arrow keys to choose a name, and press ``Enter`` or ``Tab`` to insert it, or ``Escape`` to close the list. To display the list at any time, press ``Ctrl+Space``.

The content of the list depends on the position of the cursor:

- after a period, the fields of the object, or the names of the module;
- after ``as`` and ``is``, the types and the classes;
- after ``import``, the modules that can be imported;
- between the parentheses of a function, its options, in addition to the other names.

The type of an object is not always known before the script is executed. If the list does not open after a period, press ``Ctrl+Space`` to display the fields of all types. You can also declare the type of a parameter, for example ``function describe(annot as Annotation)``.

At the beginning of a line, the list also contains templates for the main structures, such as ``for``, ``if``, ``function`` and ``class``. They are indicated with the sign ≡. When you insert a template, its first part is selected: type your text, and press ``Tab`` to go to the next part or ``Shift+Tab`` to return to the previous one. If you have typed the whole word, ``Tab`` inserts the template directly.

When you open the parentheses of a function, its parameters are displayed above the line, and the one that you are writing is highlighted. This display and the automatic opening of the list can be turned off in the menu **View**.

The console provides the same list, which also contains the variables and functions that you defined in it. In the console, ``Tab`` displays the list, or inserts the name directly if there is only one.

.. _script-help:

Help on a name
~~~~~~~~~~~~~~

The section **Help** of the tab **Outline**, in the inspector, describes the function or the variable at the cursor, or the function whose arguments you are writing: its parameters, the type of its result, and its options. Hover over a name to display the same description. Click **Open manual**, or press ``F1``, to open the corresponding page of this manual.

Your own functions are described too. The description is the comment that directly precedes the function:

.. code-block:: phon

    # Returns the difference between the largest and the smallest value.
    function get_range(values)
        return max(values) - min(values)
    end

Folding
~~~~~~~

In a long script, you can hide the content of the blocks that you are not working on. Move the mouse over the line numbers to display the arrows, and click an arrow to fold or unfold the block that starts on this line. The number of hidden lines is displayed after the first line. The menu **View** can also fold all the functions at once, and unfold the whole script.

A folded block is still part of the script, and is executed as usual. It is unfolded automatically if it contains an error or the result of a search.

.. _script-outline:

Outline
~~~~~~~

While you edit a script, the tab **Outline** of the :ref:`inspector <inspector>` lists its functions, classes, imported modules and main variables. Click a name to go to the corresponding line. The item that contains the cursor is highlighted, and a red dot indicates the item that contains an error. Items declared with ``local`` are displayed in a lighter color.

Type a few letters in the field **Filter** to find a name. The button **A–Z** sorts the names alphabetically instead of following the order of the script. Right-click an item to copy its name or its parameters, or to fold it.

To organize a long script, you can divide it into sections. A section starts with a comment that has two ``#`` signs, followed by a title:

.. code-block:: phon

    ## Settings
    var min_pitch = 75

    ## Measurements
    function get_range(values)
        return max(values) - min(values)
    end

The sections group the items of the outline, and they can be folded like blocks. They have no effect on the execution of the script.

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
