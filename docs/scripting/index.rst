.. _page-scripting:

Scripting
=========

Overview
--------

Phonometrica can be controlled and extended using a simple scripting
language. Scripting can be used in three ways:

-  Interactively, using the console at the bottom of the main window.
-  Creating scripts which can be saved and reused.
-  Creating :ref:`page-plugins`, which are extensions that can add features to Phonometrica.
   

.. attention::

   The scripting engine was rewritten. If you have scripts written for an
   earlier version of Phonometrica, read :ref:`page-migration` to update them.

.. _script-editor:

The script editor
-----------------

To write a script, choose ``File > New > New script`` (``Ctrl+N``), or open a ``.phon`` file of the project. The
script opens in a script view:

- **Run** (``Ctrl+Return``), on the right of the toolbar, runs the script, or only the selected lines if some text is
  selected. While the script runs, the button turns into **Stop**; ``Escape`` also stops the script.
- The **Edit** menu indents or unindents the current line or the selected lines, and comments them out or uncomments
  them (``#`` at the start of the line).
- The **View** menu switches on and off the **auto-completion and call tips** (names suggested as you type, and the
  parameters of the function you call, with the parameter you are typing highlighted) and the **highlighting of syntax errors** as you type, and shows the
  **bytecode** the script compiles to.
- ``Ctrl+F`` and ``Ctrl+H`` open the Find and Replace bar under the editor.

The **status bar** under the editor shows the line and column of the cursor, and the number of characters (and lines)
selected. On the right, it says how the last run ended: *Finished in 0.42 s*, *Stopped at line 12*, *Error at line
15*, or *Syntax error at line 3* when the script does not compile. Hover over it to see when the script was run and the error message, and click it to go to the line.

When a run fails, because of an error while the script runs or because it does not compile, the line of the error is
marked: its number is shown in red, with a red bar in the margin, and the
line is tinted. Hover over the line to see the error message. The mark stays until you edit the line or run the
script again. The error and its call-stack trace are also printed in the console: click a line of the trace
(*at my_script.phon:15 in main*) to go to that line, in the script view of that file, which is opened if needed.

Tutorials
---------

The following pages teach you how to use Phonometrica's scripting language.

.. toctree::
   :maxdepth: 1

   migration
   tutorial/getting_started
   tutorial/values_references
   tutorial/functions
   tutorial/classes
   tutorial/modules
   tutorial/user_dialogs


Types and functions
-------------------

The following pages document the types and functions offered by Phonometrica's scripting language. It is strongly recommended that you go
through the tutorials before reading this material.

.. toctree::
   :maxdepth: 1
   :glob:
	
   api/*

