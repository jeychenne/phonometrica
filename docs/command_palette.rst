.. _command-palette:

Command palette
===============

The command palette runs any command, or opens any file of the project, when you type a few letters of its name. To open it,
press ``Ctrl+K`` (``Cmd+K`` on macOS), choose ``Window > Command palette...`` or, on Windows and Linux, click the search field in the menu bar.

.. screenshot:: command-palette
   :alt: The command palette over the main window, with the files and commands found

   The command palette, searching for "formant".

The letters that you type must appear in the same order in the name, but they do not need to be adjacent: ``spset`` finds
*Spectrogram settings*, and ``nwann`` finds *New annotation*. Select a result with the arrow keys and press ``Enter`` to run the command or
to open the file. Press ``Escape`` to close the palette.

The results include:

- the commands of the current view, i.e. the buttons of its toolbar and the content of its menus;
- the commands of the menu bar;
- the files of the project.

While you edit a :ref:`script <script-editor>`, type ``@`` followed by a few letters to go to one of its functions or classes, or ``:`` followed by a number to go to a line.

Only the commands that are currently available are listed: *Play selection*, for instance, requires a selection. The location of each
command is indicated next to its name, as well as its keyboard shortcut, which makes the palette a convenient way of learning the
shortcuts that you need most often.

For example, type ``pitch`` in an annotation to find the commands that display the pitch track, measure the pitch or open its settings, or
type ``prefs`` to open the preferences.
