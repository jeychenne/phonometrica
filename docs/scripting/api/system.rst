Folders and programs
====================

This page describes the functions that manage paths, files and folders, run other programs, and give access to the project and to the settings. To read and write the content of a file, see :doc:`file`.

The following script lists the sounds of a folder that have no annotation:

.. code:: phon

   var folder = "/home/ana/Corpus"
   for name in list_directory(folder) do
       if get_extension(name, lower = true) == ".wav" then
           var annotation = join_path(folder, strip_extension(name) & ".TextGrid")
           if not exists(annotation) then
               print(name)
           end
       end
   end


Parts of a path
---------------

.. list-table::
   :header-rows: 1
   :widths: 35 65

   * - Function
     - Result for ``/home/ana/s01.wav``
   * - ``get_base_name``
     - ``s01.wav``
   * - ``get_directory``
     - ``/home/ana``
   * - ``get_extension``
     - ``.wav``
   * - ``strip_extension``
     - ``/home/ana/s01``

.. function:: get_base_name(path as String)
              get_directory(path as String)

Return the name of a file without its folder, or the folder alone.

------------

.. function:: get_extension(path as String [, options as Table])

Returns the extension with its period. With ``lower = true``, it is converted to lowercase letters, so that ``.WAV`` and ``.wav`` are equivalent.

------------

.. function:: strip_extension(path as String)
              split_extension(path as String)

Return the path without its extension, or a list that contains the path without its extension and the extension.

------------

.. function:: join_path(folder as String, name as String)

Combines a folder and a name with the separator of the system.

------------

.. function:: get_full_path(path as String)

Converts a relative path into an absolute path.

------------

.. function:: genericize(path as String)
              nativize(path as String)

On Windows, replace the separators of a path with ``/`` or with ``\\``. They have no effect on the other systems.


Files and folders
-----------------

An error occurs if one of these operations is not possible.

.. function:: exists(path as String)
              is_document(path as String)
              is_directory(path as String)

Return ``true`` if the path exists, if it is a file, or if it is a folder.

------------

.. function:: list_directory(path as String [, options as Table])

Returns the list of the names in a folder. With ``include_hidden = true``, the list also contains the hidden files.

------------

.. function:: create_directory(path as String)

Creates a folder.

------------

.. function:: rename(old_path as String, new_path as String)

Renames or moves a file.

------------

.. function:: remove_file(path as String)
              remove_directory(path as String [, options as Table])
              remove_path(path as String)

Delete a file, a folder, or either of them. A folder must be empty, unless the option ``recursive = true`` is given.

.. warning::

   Files are deleted permanently, and not moved to the trash.


Special locations
-----------------

.. function:: get_script_path()

Returns the path of the current script, for example to find a file in the same folder. An error occurs in the console.

------------

.. function:: get_user_directory()

Returns the personal folder of the user.

------------

.. function:: get_current_directory()
              set_current_directory(path as String)

Read and modify the current folder, from which relative paths start. The functions that add a file to the project (:func:`load`, :func:`bind_to_sound` and ``phon.project.add_file``) are an exception: their relative paths start from the folder of the project, if it has been saved.

------------

.. function:: get_temp_directory()
              get_temp_name()

Return the folder for temporary files, or the path of a file in this folder that does not exist yet. ``get_temp_name`` only provides the path: the file itself is neither created nor reserved, and is not deleted at the end of the script.

------------

.. function:: get_os_name()

Returns ``"windows"``, ``"macos"`` or ``"linux"``.

------------

.. function:: get_path_separator()

Returns the separator of the paths of the system: ``\\`` on Windows, and ``/`` elsewhere.


Other programs
--------------

.. function:: run_process(program as String, args as List [, options as Table])

Runs another program, such as R or Praat, and waits until it ends. The program must be installed on the computer. The function is also available in a script that is executed from the command line with ``phonometrica -r``. The result is a ``Table`` with the keys ``status`` (0 if there was no error), ``output`` (the text displayed by the program) and ``error`` (its error messages).

.. list-table::
   :header-rows: 1
   :widths: 20 80

   * - Option
     - Value
   * - ``input``
     - Text that is sent to the program
   * - ``directory``
     - Folder in which the program is run
   * - ``timeout``
     - Maximum duration, in seconds, after which an error occurs

.. code:: phon

   var r = run_process("Rscript", ["-e", 'd <- read.csv("/home/ana/vowels.csv"); cat(mean(d$F1))'])
   if r["status"] == 0 then
       print("Mean F1 in R: {r["output"]}")
   else
       print(r["error"])
   end

The arguments are sent as they are, so spaces do not require any quotes. The window of Phonometrica does not respond while the program is running.


.. _script-project:

Project
-------

The functions of ``phon.project`` modify the current project, like the commands of the file manager:

.. list-table::
   :header-rows: 1
   :widths: 45 55

   * - Function
     - Effect
   * - ``load(path)``
     - Opens a project
   * - ``save([path])``
     - Saves the project, in another file if there is a path
   * - ``close()``
     - Closes the project
   * - ``add_file(path)``, ``add_folder(path)``
     - Adds a file, or a folder with its content (an error occurs if the file does not exist)
   * - ``create_folder(folder)``
     - Creates a folder in the project
   * - ``move(document, folder)``
     - Moves a file to a folder of the project
   * - ``remove(document)``, ``remove(folder)``
     - Removes a file or a folder from the project, without deleting it from the disk
   * - ``import_metadata(path [, separator])``
     - :ref:`Imports the properties <import-metadata>` from a text file
   * - ``export_metadata(path)``
     - Exports the properties to a text file
   * - ``relink(old_folder, new_folder)``, ``relink(folder)``
     - Finds :ref:`missing files <missing-files>` after the corpus was moved, and returns their number
   * - ``has_path()``, ``is_empty()``
     - Indicates whether the project was saved, and whether it is empty
   * - ``refresh()``
     - Updates the file manager

In the project, a folder is designated by its whole path, such as ``"Corpus/speaker 1"``. The following script places the annotations that were checked in a separate folder:

.. code:: phon

   phon.project.create_folder("Corpus/checked")
   for annot in get_annotations() do
       if get_property(annot, "Checked") == true then
           phon.project.move(annot, "Corpus/checked")
       end
   end


.. _script-settings:

Settings
--------

The table ``phon.settings`` contains the :ref:`preferences <preferences>`, which are grouped by category:

.. code:: phon

   print(phon.settings["formants"]["max_frequency"])
   phon.settings["formants"]["number_of_formants"] = 4

A modification applies immediately to the measurements in the scripts and in the views, and is saved when Phonometrica is closed. To modify a setting for a single measurement, use an option instead, as in ``get_formants(sound, 1, 0.5, nformant = 4)``. Scripts
that are run :ref:`from a terminal <command-line>` never modify the saved settings.

.. function:: reset_settings(category as String)

Restores the default values of a category: ``"formants"``, ``"pitch_tracking"``, ``"intensity"``, ``"spectrogram"``, ``"waveform"``, ``"sound_plots"``, ``"concordance"``, ``"query"``, ``"statistics"``, ``"display"``, ``"appearance"``, ``"font"`` or ``"recording"``.
