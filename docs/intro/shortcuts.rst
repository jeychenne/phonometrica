.. _shortcuts:

Keyboard shortcuts
==================

This page lists the default keyboard shortcuts of Phonometrica. On macOS, replace ``Ctrl`` with
``Cmd`` throughout.

Most of them can be changed on the page **Shortcuts** of the preferences, where you can also give a shortcut to the commands that do not
have one (see :ref:`preferences-shortcuts`). The menus and the tooltips always display the current shortcuts. The keys that are used to type
or to move, such as ``Space``, ``Escape`` or the arrows, those of the file manager and of the query editors, and the actions of the mouse
cannot be changed.


Global shortcuts
----------------

.. list-table::
   :widths: 35 65
   :header-rows: 1

   * - Shortcut
     - Action
   * - ``Ctrl+K``
     - Open the :ref:`command palette <command-palette>`
   * - ``Ctrl+N``
     - New script
   * - ``Ctrl+O``
     - Open project
   * - ``Ctrl+Shift+O``
     - Open the most recent project
   * - ``Ctrl+Shift+A``
     - Add files to the project
   * - ``Ctrl+S``
     - Save the current view (annotation, note, script, concordance, dataset, etc.)
   * - ``Ctrl+Shift+S``
     - Save the project (all modified files)
   * - ``Ctrl+W``
     - Close the current view
   * - ``Ctrl+Shift+W``
     - Close all the views
   * - ``Ctrl+Z``
     - Undo
   * - ``Ctrl+Y`` (Windows), ``Ctrl+Shift+Z``
     - Redo
   * - ``Ctrl+Up``
     - Hide all the panels around the viewer, or restore them
   * - ``Ctrl+Shift+Up``
     - Restore the default layout
   * - ``F1`` (``Cmd+?`` on macOS)
     - Open the manual
   * - ``Ctrl+Return``
     - Execute the current view's script (in the script editor) or the selected portion
   * - ``Escape``
     - Context-dependent: cancel editing, stop playback, or dismiss a transient overlay
   * - ``Ctrl+Q``
     - Quit Phonometrica


File manager
------------

.. list-table::
   :widths: 35 65
   :header-rows: 1

   * - Shortcut
     - Action
   * - ``Enter``
     - Open the selected file
   * - ``F2``
     - Rename the selected item
   * - ``Delete``
     - Remove the selected items from the project
   * - ``Ctrl+F``
     - Filter the files by name


Query shortcuts
---------------

.. list-table::
   :widths: 35 65
   :header-rows: 1

   * - Shortcut
     - Action
   * - ``Ctrl+Shift+F``
     - Find in annotations (open the text query editor)
   * - ``Ctrl+L``
     - Edit last query (reopen the most recent query for modification or re-execution)
   * - ``Alt+Insert`` (in a query editor)
     - Add a constraint below the current one
   * - ``Alt+Up``, ``Alt+Down`` (in a query editor)
     - Move the current constraint up or down
   * - ``Alt+Delete`` (in a query editor)
     - Remove the current constraint


Concordance and dataset views
-----------------------------

.. list-table::
   :widths: 35 65
   :header-rows: 1

   * - Shortcut
     - Action
   * - ``Space``
     - Play the selected match (if a sound file is bound)
   * - ``Escape``
     - Stop playback
   * - ``Ctrl+Return``
     - Open the selected match in its annotation
   * - ``Double-click`` (measurement or added column; any cell of a dataset)
     - Edit the cell in place
   * - ``Double-click`` (any other cell of a concordance)
     - Open the match in its annotation

Row deletion and other operations are available via the toolbar buttons and right-click
context menus.


Sound and annotation views
--------------------------

.. list-table::
   :widths: 35 65
   :header-rows: 1

   * - Shortcut
     - Action
   * - ``Space``
     - Play the current selection (or the visible window if no selection); pause or resume if playing
   * - ``Click`` (on the selection, in the time axis)
     - Play the selection, or stop it if it is playing
   * - ``Escape``
     - Stop playback
   * - ``Ctrl+[`` / ``Ctrl+]``
     - Play more slowly / faster (see :ref:`playback-speed`)
   * - ``Middle click`` (scroll wheel)
     - Zoom to the current selection
   * - ``Ctrl+0``
     - Move the cursor to the nearest zero crossing (or both edges of the selection to theirs)
   * - ``Ctrl+Shift+E``
     - Export a figure of the view (see :ref:`figure-export`)
   * - ``Scroll wheel`` (over wave bar, plots or layers)
     - Pan the visible window left (scroll up) or right (scroll down)
   * - ``Ctrl+Scroll wheel`` (over plots or layers; ``Cmd+Scroll`` on macOS)
     - Zoom in (scroll down) or out (scroll up) around the cursor's time
   * - ``F5`` / ``Shift+F5``
     - View the FFT spectrum / FFT and LPC spectra at the cursor
   * - ``F6`` / ``Shift+F6``
     - Get formants at the cursor / mean formants over the selection
   * - ``F7`` / ``Shift+F7``
     - Get pitch at the cursor / mean pitch over the selection
   * - ``F8`` / ``Shift+F8``
     - Get intensity at the cursor / mean intensity over the selection
   * - ``F9``
     - Get the voice report of the selection
   * - ``Left`` / ``Right``
     - Move backward / forward (when no layer is selected)
   * - ``+`` / ``-``
     - Zoom in / out


Annotation editing
------------------

.. list-table::
   :widths: 35 65
   :header-rows: 1

   * - Shortcut
     - Action
   * - ``Enter``
     - Open the label editor for the focused event; press again to validate
   * - ``Tab`` (in the label editor)
     - Validate the label and edit the next event
   * - ``Shift+Enter`` (in the label editor)
     - Start a new line
   * - ``Delete``
     - Remove the selected anchor, or the label of the selected event
   * - ``Ctrl+Click`` (on a plot)
     - Add an anchor to the current layer
   * - ``Ctrl+F`` / ``Ctrl+H``
     - Find / replace in the labels
   * - ``Escape``
     - Cancel label editing
   * - ``Left`` / ``Right``
     - Move to the previous / next event on the same layer
   * - ``Up`` / ``Down``
     - Move to the same event position on the previous / next layer
   * - ``Ctrl+B``
     - Bookmark the selected event on the focused layer (opens the bookmark editor)

.. note::

   ``Ctrl+B`` is also used for **Bold** in the note editor. The two shortcuts do not
   conflict because each is scoped to its own view: inside a note, ``Ctrl+B`` toggles
   bold; inside an annotation, it opens the bookmark editor.


.. _script-editor-shortcuts:

Script editor
-------------

.. list-table::
   :widths: 35 65
   :header-rows: 1

   * - Shortcut
     - Action
   * - ``Ctrl+Return``
     - Run the current script (or the selected portion)
   * - ``Ctrl+Shift+Return``
     - Run the section that contains the cursor
   * - ``Ctrl+Alt+Return``
     - Run the function that contains the cursor
   * - ``F5``
     - Debug the script, or continue after a pause
   * - ``F9``
     - Add or remove a breakpoint at the line of the cursor
   * - ``F10``
     - Execute the current line and pause at the next one
   * - ``F11``
     - Pause in the function that is called on the current line
   * - ``Shift+F11``
     - Finish the current function and pause in the one that called it
   * - ``Ctrl+F``
     - Open the Find bar
   * - ``Ctrl+H``
     - Open the Replace bar
   * - ``F3``, ``Shift+F3``
     - Go to the next or previous match
   * - ``Ctrl+Alt+F``
     - Find a text in the scripts of the project
   * - ``Ctrl+G``
     - Go to a line
   * - ``F12``
     - Go to the definition of the name at the cursor
   * - ``Alt+Left``
     - Return to the previous place
   * - ``Shift+F12``
     - Find the uses of the name at the cursor
   * - ``F2``
     - Rename the variable, function, etc. at the cursor
   * - ``F8``
     - Go to the next error or hint
   * - ``Shift+F8``
     - Go to the previous error or hint
   * - ``Ctrl+.``
     - Correct the error on the current line, if there is a suggestion
   * - ``Ctrl+Space``
     - Display the names that can be written at the cursor
   * - ``F1``
     - Open the manual at the page of the function at the cursor
   * - ``Ctrl+/``
     - Turn the selected lines into comments, or back into code
   * - ``Ctrl+Shift+I``
     - Reindent the selected lines or the whole script
   * - ``Ctrl+M``
     - Fold or unfold the block that contains the cursor
   * - ``Ctrl+Shift+M``
     - Fold all functions
   * - ``Ctrl+Shift+U``
     - Unfold the whole script

Most of these commands, as well as indent and unindent, are also in the toolbar of the script view: in the menu that the arrow of **Run** opens, and in the menus **Edit** and **View**.


Note editor
-----------

.. list-table::
   :widths: 35 65
   :header-rows: 1

   * - Shortcut
     - Action
   * - ``Ctrl+B``
     - Bold
   * - ``Ctrl+I``
     - Italic
   * - ``Ctrl+Shift+X``
     - Strikethrough
   * - ``Ctrl+E``
     - Code (the code font)
   * - ``Ctrl+Shift+8``
     - Bulleted list
   * - ``Ctrl+Shift+7``
     - Numbered list
   * - ``Ctrl+Shift+9``
     - Checklist
   * - ``Ctrl+\``
     - Clear formatting
   * - ``Ctrl+F``
     - Open the Find bar
   * - ``Ctrl+H``
     - Open the Replace bar
   * - ``Ctrl+S``
     - Save the note


Plugin shortcuts
----------------

The commands of a plugin can have their own shortcuts, which are specified in its description (see :ref:`plugin-commands`). If one of them
already belongs to another command, it is not used, and a message is displayed in the tab **Output**. You can give another shortcut to the
command, or give a shortcut to a command that does not have one, on the page **Shortcuts** of the preferences.
