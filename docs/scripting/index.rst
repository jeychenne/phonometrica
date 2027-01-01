.. title:: Scripting language for phonetics
.. meta::
   :description: Automate repetitive tasks, process many files at once and add commands to Phonometrica with a simple scripting language.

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

To write a script, choose ``File > New > New script`` (``Ctrl+N``). To open an existing one, double-click it in the file manager. Click **Run** or press ``Ctrl+Return`` to execute it. If some text is selected, only this text is executed. To execute a script without opening it, choose ``Tools > Run script...``.

The submenu ``File > New > New script from template`` provides a starting point for three common tasks: measuring the events of all the annotations of the project and displaying them in a :ref:`concordance <concordance-view>`, from which each event can be played and opened in its annotation; adding measurements to the results of a :ref:`query <query-script>`; and writing a command of a :ref:`plugin <page-plugins>`.

.. screenshot:: script
   :alt: A script that computes the mean duration of each vowel, and its result in the Output panel

   A script and its output.

While a script is running, **Run** is replaced with **Stop**; you can also press ``Escape``. The status bar of the editor then displays the result, for example *Finished in 420 ms*. This message disappears after a few seconds, or as soon as you edit the script.

.. _script-runs:

Execution
~~~~~~~~~

Each time you run a script, it starts afresh: it does not see the variables of its previous run, nor those of the console or of another script. Its result therefore does not depend on the commands that you executed before. Only the variables of the :ref:`modules <modules>` that it imports keep their value from one run to the next. The functions of a script, on the other hand, can be called in the console and in the other scripts once it has been executed, unless they are declared with ``local``. If you remove a function from the script, it no longer exists after the next run.

Once a script has been executed, you can run a part of it again with the variables of the last run. This is useful if the beginning of the script takes a long time, for instance because it reads many files. The arrow on the right of **Run** opens a menu with the following commands:

- **Run whole script** executes the script even if some text is selected.
- **Run selection** executes the selected text.
- **Run section** (``Ctrl+Shift+Return``) executes the :ref:`section <script-sections>` that contains the cursor.
- **Run function** (``Ctrl+Alt+Return``) calls the function that contains the cursor. A dialog asks for the value of each parameter, and the result is displayed in the tab **Output**.
- **Run in console** executes the script, or the selected text, with the variables of the console. Those of the script then remain available in the console, where you can continue to work with them.

If a part of the script uses a variable that has not been declared yet, an error indicates that you must first run the part that declares it.

.. _script-variables:

Variables
~~~~~~~~~

After a run, the tab **Variables** of the **Utilities** panel lists the main variables of the script with their type and their value. Click the arrow on the left of a list, a table, an array or an object to display its elements, and that of a dataset to display its columns. Double-click a dataset, a concordance, an annotation or a sound to open it, provided that it is in the project.

The variables that you declared in the console are listed under **Console**, or alone if the current tab is not a script.

Contrary to those of a script, the variables of the console are kept until you quit Phonometrica. If you no longer need one of them, right-click it and choose **Remove**; to start afresh, choose **Remove all variables**, which is also available when you right-click **Console**. This releases the memory that their values occupy, and the names can be declared again. A function that uses a variable that was removed stops with an error, until you declare this variable again.

.. _script-debugger:

Debugging
~~~~~~~~~

If a script runs but gives an unexpected result, you can execute it line by line and look at its variables at each step. Press ``F5``, or choose **Debug script** in the menu opened by the arrow of **Run**. The script pauses at its first statement, or at the first breakpoint if there is one. The instructions that are preceded with ``debug`` are only executed in this mode (see :ref:`debug-statements`).

A breakpoint is a line at which the script must pause. To add one, click on the left of the line number, where a red dot is then displayed, or press ``F9`` to add it at the line of the cursor. The same command removes it, and **Remove all breakpoints**, in the menu of **Run**, removes all those of the script. If no statement starts on this line, the breakpoint is placed on the next one. Breakpoints have no effect when you use **Run**. They also work in the modules that the script imports, and they are kept until you quit Phonometrica.

During a pause, the line that is about to be executed is highlighted, and the following commands are displayed in the toolbar:

- **Continue** (``F5``) resumes the execution until the next breakpoint.
- **Step over** (``F10``) executes the line and pauses at the next one.
- **Step into** (``F11``) pauses at the first line of the function that is called on the line. If there is none, it is equivalent to **Step over**.
- **Step out** (``Shift+F11``) finishes the current function, and pauses in the function that called it.

While the script is running, **Continue** is replaced by **Pause**, which interrupts it at the next line. This is useful to find out where a script spends its time. **Stop** or ``Escape`` ends the script.

The tab **Variables** displays the functions that are being executed on the left, starting with the innermost one, and the variables of the selected function on the right, followed by those of the script. Click another function to display its variables and the line that it has reached. You can also hover over the name of a variable in the script to display its value.

If an error is about to end the script, the script pauses at the line of the error, so that you can look at the values that caused it. The execution cannot be resumed from this point: **Continue** ends the script and displays the error as usual. To turn this off, clear **Pause on errors** in the menu of **Run**.

Note the following limitations:

- During a pause, the script cannot be modified, the value of the variables cannot be changed, and the rest of the window is blocked.
- Breakpoints are ignored in the functions that are executed in a :ref:`thread <threads-type>`.
- The script cannot pause while one of its dialogs is open. In this case, a message is displayed in the tab **Output**.

.. _script-errors:

Errors
~~~~~~

If an error occurs while a script is running, its line is highlighted. Hover over this line to display the message, which is also in the tab **Output**, after the text printed by the script, with the list of the functions that were being executed. Click a line of this list to go to
the corresponding line of the script.

Many errors are found before you run the script, as you write it: missing parentheses, unknown names, values assigned to variables that were not declared, etc. They are underlined, and the number of their line is displayed in red. While you are typing a line, new errors are only displayed after a short pause, or when you move to another line. Hover over the underlined text to display the message. To turn this off, clear **Check for errors as you type** in the menu **View**.

The status bar of the editor displays the number of errors. Click it to open the tab **Problems** of the **Utilities** panel, which lists them; click an error in the list to go to it. You can also press ``F8`` to go to the next error, and ``Shift+F8`` to go to the previous one.

These errors prevent a script from starting. If you run the script before correcting them, the tab **Problems** is displayed and nothing is executed. If the error is in a module that the script imports, a link in the list opens this module.

When a name is unknown, the editor looks for a similar one, for example ``print`` if you wrote ``pritn``. To accept the suggestion, press ``Ctrl+.`` on the line of the error, click the link in the tab **Problems**, or right-click the underlined text. If you assign a value to a variable that was not declared, the same commands can add the missing ``var``.

Note the following limitations:

- Only errors that do not depend on the values are found. For instance, a file that does not exist or a function that is called with a value of the wrong type will only cause an error when you run the script.
- The variables of the console are unknown in a script, even if you intend to use **Run in console**.
- If an imported module cannot be found, unknown names are not underlined, since they might come from this module.
- ``concordance`` is always accepted, because this variable is defined in the scripts that are run on a concordance.

.. _script-hints:

Hints
~~~~~

Hints indicate code that is most likely a mistake, although it does not prevent the script from starting. They are underlined with dots, counted separately in the status bar, and listed in the tab **Problems** after the word *Hint*. ``F8`` and ``Shift+F8`` also go through them. The following cases are detected:

- a function is called with a number of arguments that it does not accept, or with an option that it does not have. For the functions of Phonometrica that have options, the names of the options are only checked when the script is executed;
- the result of a function is used, but this function does not return a value;
- a variable of a function is never used. If this is intentional, start its name with ``_``;
- some code is never executed, for example because it follows ``return``;
- a function has the same name and the same types of parameters as a function of Phonometrica. It then replaces this function in all the scripts, until you quit Phonometrica or run the script again without it. To avoid this, declare it with ``local``.

No hint is displayed if the script has syntax errors, or for a function that might come from a module that cannot be read. To turn hints off, use **Show hints** in the menu **View**.

.. _script-editing:

Editing
~~~~~~~

- When you type ``(``, ``[``, ``{``, ``"`` or ``'``, the closing sign is added after the caret. If you type this sign yourself, it is not duplicated, and ``Backspace`` between the two signs deletes both. Nothing is added in front of a word, in comments or in the text of strings, except for the braces of an expression in a string, as in ``"{x} ms"``. To turn this off, use **Close brackets and quotation marks** in the menu **Edit** or, for all new script views, the :ref:`preferences <preferences>`.
- When you press ``Enter`` after the first line of a block, such as a function or a loop, the new line is indented and the corresponding ``end`` is added. Words such as ``else`` and ``end`` are aligned with their block as you type them.
- The menu **Edit** can indent several lines at once, or turn them into comments and back into code. **Reindent** corrects the indentation of the selected lines or, if there is no selection, of the whole script.
- ``Ctrl+G`` goes to a line.

The keyboard shortcuts are listed in :ref:`script-editor-shortcuts`.

.. _script-search:

Search
~~~~~~

``Ctrl+F`` opens the search bar, and ``Ctrl+H`` also displays the field for the replacement. All the matches are highlighted as you type, and their number is displayed next to the field, for example *3 of 12*. Press ``Enter`` or ``F3`` to go to the next match, and ``Shift+Enter`` or ``Shift+F3`` to go to the previous one. If some text is selected when you open the bar, this text is searched. **Regex** enables regular expressions; in this case, ``$1`` stands for the first group in the replacement.

To search several scripts at once, choose **Find in scripts** in the menu **Edit**, or press ``Ctrl+Alt+F``. The tab **Script search** of the **Utilities** panel lists the matches; click one of them to open the script at this place. The search includes the scripts of the project, those that are open, and those that are in the same folder or in the same plugin as the current script. It does not include annotations, which are searched with a :ref:`text query <text-queries>`.

.. _script-names:

Definition, uses and renaming
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

When the cursor is on a name, its other uses in the script are highlighted. Only the uses of the same variable are taken into account: two functions can each have a variable called ``total``, and these are different variables.

The following commands are in the menu **Edit** and in the context menu of the editor:

- **Go to definition** (``F12``, or ``Ctrl`` and a click on the name) goes to the place where the name is declared, even if it is in another script. If a function has several versions, a list lets you choose one of them. To return to the place where you were, press ``Alt+Left``.
- **Find uses** (``Shift+F12``) lists all the places where the name is used, in the same scripts as **Find in scripts**, in the tab **Script search**.
- **Rename** (``F2``) changes the name in all these places. Type the new name and press ``Enter``. A name that is already taken, or that would change the meaning of the script, is refused.

If the new name affects several scripts, the list of the changes is displayed first, and you can clear the ones that you do not want. The scripts that are open are modified in the editor, where you can undo the change and must save it; the others are saved directly.

Some uses are uncertain, and are indicated as such. For example, the class of the object is not always known when a field is read, and a script can call a function of another script without importing it. These uses are not checked in the list: read them before you include them.

.. _script-completion:

Completion
~~~~~~~~~~

After the second letter of a word, a list displays the names that begin with these letters, followed by those that contain them: for example, ``event_t`` finds ``get_event_text``. The names of the script come first. The description of the selected name is displayed below the list. Use the arrow keys to choose a name, and press ``Enter`` or ``Tab`` to insert it, or ``Escape`` to close the list. To display the list at any time, press ``Ctrl+Space``.

The content of the list depends on the position of the cursor:

- after a period, the fields of the object, or the names of the module;
- after ``as`` and ``is``, the types and the classes;
- after ``import``, the modules that can be imported;
- between the parentheses of a function, its options, in addition to the other names;
- between the parentheses of a class, the parameters of its method ``init``, or its fields if it has no such method.

The classes of the modules that the script imports are treated in the same way as its own classes, for example in ``vowel_tools.Vowel(...)``. Their content is read from the file of the module, as it was last saved.

The type of an object is not always known before the script is executed; after a run, the types of the main variables are those of their values. If the list does not open after a period, press ``Ctrl+Space`` to display the fields of all types. You can also declare the type of a parameter, for example ``function describe(annot as Annotation)``.

At the beginning of a line, the list also contains templates for the main structures, such as ``for``, ``if``, ``function`` and ``class``. They are indicated with the sign ≡. When you insert a template, its first part is selected: type your text, and press ``Tab`` to go to the next part or ``Shift+Tab`` to return to the previous one. If you have typed the whole word, ``Tab`` inserts the template directly.

When you open the parentheses of a function, its parameters are displayed above the line, and the one that you are writing is highlighted. This display and the automatic opening of the list can be turned off in the menu **View**.

The console provides the same list, which also contains the variables and functions that you defined in it. In the console, ``Tab`` displays the list, or inserts the name directly if there is only one.

.. _script-class-init:

Initialization of a class
~~~~~~~~~~~~~~~~~~~~~~~~~

A :doc:`class <tutorial/classes>` does not need a method ``init`` if you give the values of its fields by name, as in ``Vowel(label = "i", f1 = 280)``. To give them without their names, or to check them, define ``init``. This method usually has one parameter for each field, and gives it to the field. The editor can write it. Declare the fields first, with their types if you wish:

.. code:: phon

    class Vowel
        field label as String
        field f1 as Number
        field notes = []

    end

Then type ``init`` on the empty line, and choose **init** (*from the fields*) in the list. The class becomes:

.. code:: phon

    class Vowel
        field label as String
        field f1 as Number
        field notes = []

        method init(label as String, f1 as Number)
            this.label = label
            this.f1 = f1
        end
    end

The parameters have the types of the fields, and follow the order of their declarations. The following fields are left out: those that have a default value, such as ``notes``, since they do not need another one; those that are declared with ``local``; and those that have accessors. If the class is based on another class of the script, the fields of this class come first. A class based on ``Error`` also has the parameter ``message``.

The command **Create init from the fields**, in the menu **Edit** and in the menu displayed by a right-click in the class, has the same effect, and places the method after the last field. If you add fields to the class later, it is replaced with **Add missing fields to init**, which adds the parameters and the assignments that are missing, and does not change the rest of the method.

.. _script-help:

Help on a name
~~~~~~~~~~~~~~

The section **Help** of the tab **Outline**, in the inspector, describes the function or the variable at the cursor, or the function whose arguments you are writing: its parameters, the type of its result, and its options. Hover over a name to display the same description. Click **Open manual**, or press ``F1``, to open the corresponding page of this manual.

Your own functions are described too. The description is the comment that directly precedes the function, without an empty line between them:

.. code-block:: phon

    # Formats a duration for display. The value is rounded.
    #
    # - duration: value in seconds
    # - unit: `"ms"` or `"s"`
    # - digits: number of decimals
    function format_duration(duration as Number, unit as String = "ms", digits as Integer = 0)
        var value = if unit == "ms" then duration * 1000 else duration end
        return "{to_string(value, digits)} {unit}"
    end

The layout of the comment is simple:

- a line that only contains ``#`` separates two paragraphs;
- a line that starts with a hyphen and a space is an item of a list, which can continue on the following lines;
- an item that starts with the name of a parameter and a colon describes this parameter. The parameters are listed after the description, and the description of an option is also displayed in the completion list;
- a text between grave accents is displayed as code.

A comment between ``#*`` and ``*#`` can be used in the same way. If a function has :ref:`several versions <function-overloading>`, each version has its own comment. The functions of the modules that you import are described as well, as are the public functions of the installed plugins, along with the name of the plugin.

Folding
~~~~~~~

In a long script, you can hide the content of the blocks that you are not working on. Move the mouse over the line numbers to display the arrows, and click an arrow to fold or unfold the block that starts on this line. The number of hidden lines is displayed after the first line. The menu **View** can also fold all the functions at once, and unfold the whole script.

A folded block is still part of the script, and is executed as usual. It is unfolded automatically if it contains an error or the result of a search.

.. _script-outline:

Outline
~~~~~~~

While you edit a script, the tab **Outline** of the :ref:`inspector <inspector>` lists its functions, classes, imported modules and main variables. Click a name to go to the corresponding line. The item that contains the cursor is highlighted, and a red dot indicates the item that contains an error. Items declared with ``local`` are displayed in a lighter color.

.. screenshot:: scripting
   :alt: A script in the editor, with its outline in the inspector and its variables in the Utilities panel

   A script after a run: its outline and the help of the function at the cursor on the right, its variables at the bottom.

Type a few letters in the field **Filter** to find a name. The button **A–Z** sorts the names alphabetically instead of following the order of the script. Right-click an item to find its uses, rename it, copy its name or its parameters, or fold it. You can also press ``Ctrl+K`` and type ``@`` followed by a few letters to find a function or a class, or ``:`` followed by a number to go to a line.

.. _script-sections:

To organize a long script, you can divide it into sections. A section starts with a comment that has two ``#`` signs, followed by a title:

.. code-block:: phon

    ## Settings
    var min_pitch = 75

    ## Measurements
    function get_range(values)
        return max(values) - min(values)
    end

The sections group the items of the outline, they can be folded like blocks, and they can be :ref:`executed separately <script-runs>`. They have no effect when the whole script is executed.

.. _script-metadata:

Description and properties
~~~~~~~~~~~~~~~~~~~~~~~~~~

Like the other files of a project, a script can have a description and :ref:`properties <properties>`, which you can edit in the tab **File** of the :ref:`inspector <inspector>`. They are stored in the script itself, in a block of comments at the top of the file, so that they are kept if you share the script:

.. code-block:: phon

    # ---
    # description: Mean formants of the stressed vowels
    # Project: PFC
    # Version: 2
    # ---

    var min_pitch = 75

This block has no effect on the execution of the script. It must start on the first line (or on the second one, if the first line starts with ``#!``), and its first and last lines must contain exactly three dashes. Other comments at the top of a script are not read as metadata. The values follow the same rules as in :ref:`notes <notes-metadata>`: for example, ``2`` is a number, whereas ``"2"`` is a text.

You can also edit the block in the editor: the inspector displays the new values once the script is saved. Conversely, if the script is open, a change made in the inspector immediately appears in its text, where it can be undone.

.. note::

   If a project was created with a version older than 1.0, this information is moved from the project to the scripts the next time you save the project.

Changes by another program
~~~~~~~~~~~~~~~~~~~~~~~~~~

If you modify a script in another editor while it is open in Phonometrica, the new version is loaded automatically. **Undo** restores the previous one. If the script has changes that you have not saved, you are asked whether to load the new version or keep your changes.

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

Functions that make an object follow two naming conventions. A function named after a type, such as ``Query``, ``File`` or ``Regex``, makes a value without adding it to the project or displaying it. (``File`` nevertheless creates the file, or empties it, if it is opened for writing.) A function whose name starts with ``create_`` also adds its result somewhere: to the project (``create_dataset``, ``create_query``), to the disk (``create_directory``) or to the screen (``create_dialog``).

Corpus and files
~~~~~~~~~~~~~~~~

.. toctree::
   :maxdepth: 1

   api/annotation
   api/sound
   api/sound_processing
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
   api/set
   api/json
   api/threads

Interface
~~~~~~~~~

.. toctree::
   :maxdepth: 1

   api/user_interaction
   api/signal
