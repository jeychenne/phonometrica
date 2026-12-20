.. _command-palette:

Command palette
===============

The **command palette** lets you run any command, or open any file of the project, by typing a few letters of its
name, without looking for it in the menus.

To open it, press ``Ctrl+K`` (``Cmd+K`` on macOS), click the search field in the menu bar (*Search commands and
files*; not on macOS), or choose ``Window > Command palette...``.

.. screenshot:: command-palette
   :alt: The command palette over the main window, with the files and commands found

   The command palette, searching for "formant".


What it searches
----------------

The palette lists, in this order:

1. the commands of the **current view**: its toolbar buttons and the entries of its menus (such as the Display and
   Measure menus of a sound view, or the Edit and Transform menus of a concordance), and commands that only have a
   keyboard shortcut;
2. the commands of the **menu bar**, including their submenus (such as the recent projects of the File menu);
3. the **files of the project**: sounds, annotations, queries, datasets, analyses, scripts and notes.

Each result shows an icon, its name, where it comes from in a lighter color (the menu, e.g. *File › New*, or the folder
of the project), and its keyboard shortcut on the right, if it has one. The palette is therefore also a handy
way to learn shortcuts. Only commands that are available at that moment are listed: for instance, *Play selection*
only appears when something is selected.


Searching
---------

Type in the search field to filter the list. The letters you type only need to appear in the name in the same order,
not next to each other: ``spset`` finds *Spectrogram settings*, ``nwann`` finds *New annotation*. Names whose words
start with the letters you type, and names that start with them, come first. With an empty search field, the palette
lists everything, the current view's commands first.

Use the keyboard to choose a result:

- ``Up`` and ``Down`` move to the previous and next result, ``Page Up`` and ``Page Down`` by ten results;
- ``Enter`` runs the selected command, or opens the selected file;
- ``Escape`` closes the palette without doing anything.

You can also click a result. The palette closes when you run a command or click elsewhere.


Examples
--------

- In an annotation view, type ``pitch`` to find the commands that show the pitch track, measure the pitch, or open the
  pitch settings in the :ref:`inspector <inspector>`.
- Type the name of a file of the project, or a part of it, and press ``Enter`` to open it.
- Type ``prefs`` to open the Preferences.
