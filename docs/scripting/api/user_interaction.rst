Dialogs and messages
====================

This page describes the functions that communicate with the user. They are only available in the application, and not in scripts that are run :ref:`from a terminal <command-line>`. To display text in the tab **Output**, use ``print``.


Messages
--------

.. function:: info(message as String [, title as String])
              warning(message as String [, title as String])
              alert(message as String [, title as String])

Display an information message, a warning or an error message.

------------

.. function:: ask(message as String [, title as String])

Asks a question, and returns ``true`` if the user clicks **Yes**, and ``false`` otherwise.

------------

.. function:: get_input(label as String, title as String, text as String)

Displays a text field whose initial content is ``text``, and returns its new content, or ``null`` if the user clicks **Cancel**.


Files
-----

These functions return ``null`` if the user clicks **Cancel**.

.. function:: open_file_dialog(message as String)
              open_files_dialog(message as String)

Let the user select an existing file, and return its path, or several files, and return the list of their paths.

------------

.. function:: save_file_dialog(message as String)

Lets the user choose the location of a new file, and returns its path.

------------

.. function:: open_directory_dialog(message as String)

Lets the user select a folder, and returns its path.


Progress
--------

.. function:: create_progress_dialog(message as String, title as String, count as Integer)

Displays the progress of a long operation, which is divided into ``count`` steps.

------------

.. function:: update_progress_dialog(value as Integer)

Updates the dialog after each step, from 1 to ``count``. The result is ``false`` if the user clicked **Cancel**, or if the operation is finished:

.. code:: phon

   var annotations = get_annotations()
   create_progress_dialog("Processing annotations...", "Please wait", len(annotations))

   for i, annot in annotations do
       # process the annotation here
       if not update_progress_dialog(i) then
           break
       end
   end


Custom dialogs
--------------

.. function:: create_dialog(description as Table)

Displays a dialog that contains several elements, and returns a ``Table`` with their values, or ``null`` if the user clicks **Cancel**. The keys are explained, with examples, in :ref:`page-user-dialogs`. They are summarized below:

.. list-table::
   :header-rows: 1
   :widths: 22 48 30

   * - Type
     - Keys (the optional ones are in parentheses)
     - Result
   * - ``label``
     - ``text``
     -
   * - ``field``
     - ``name`` (``default``)
     - Text
   * - ``check_box``
     - ``name`` (``text``, ``default``)
     - ``true`` or ``false``
   * - ``radio_buttons``
     - ``name``, ``values`` (``title``, ``default``)
     - Position of the selected value
   * - ``combo_box``
     - ``name``, ``values`` (``default``)
     - Position of the selected value
   * - ``check_list``
     - ``name``, ``values`` (``labels``)
     - List of the ticked values
   * - ``file_selector``
     - ``name``, ``title`` (``default``, ``filter``, ``save``)
     - Path
   * - ``button``
     - ``label`` (``action``, ``position``)
     -
   * - ``container``
     - ``items`` (``orientation``)
     -
   * - ``spacing``
     - ``size``
     -
   * - ``stretch``
     -
     -


Other functions
---------------

.. function:: view_text(path as String, title as String)

Displays the content of a text file in a window.

------------

.. function:: launch_browser(url as String)

Opens an address in the web browser.

------------

.. function:: clear_console()

Clears the console or, in a script, the tab **Output**.
