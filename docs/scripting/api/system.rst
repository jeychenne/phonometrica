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

Converts a relative path into an absolute path. The file or folder must exist.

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
              remove_path(path as String [, options as Table])

Delete a file, a folder, or either of them. A folder must be empty, unless the option ``recursive = true`` is given: the folder is then deleted with all its contents. A symbolic link is deleted
without the file or the folder it leads to, and ``remove_directory`` refuses it.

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

.. function:: get_settings_directory()
              get_plugin_directory()
              get_script_directory()
              get_config_path()

Return the folders in which Phonometrica stores the files of the user:

- ``get_settings_directory``: the settings folder, which contains the other two. Its location depends on the system:
  ``~/.config/phonometrica`` on Linux, ``~/Library/Application Support/Phonometrica`` on macOS and
  ``%APPDATA%\Phonometrica`` on Windows.
- ``get_plugin_directory``: the folder ``Plugins``, in which the :ref:`plugins <page-plugins>` of the user are installed. With
  the name of a plugin as argument, the function returns the folder of this plugin instead (see :ref:`page-plugins`).
- ``get_script_directory``: the folder ``Scripts``. The scripts that it contains are executed each time Phonometrica starts.

These folders are created when Phonometrica starts. ``get_config_path`` returns the path of the settings file itself,
``settings.phon``, which is located in the settings folder. The content of this folder is described in :ref:`settings-folder`.

------------

.. function:: get_os_name()

Returns ``"windows"``, ``"macos"`` or ``"linux"``.

------------

.. function:: get_path_separator()

Returns the separator of the paths of the system: ``\\`` on Windows, and ``/`` elsewhere.


Date and duration
-----------------

.. function:: get_date([format as String])

Returns the current date as a text, such as ``2027-01-31``. Another ``format`` can be given, in which the following codes are replaced with numbers: ``%Y`` (year), ``%m`` (month), ``%d`` (day), ``%H`` (hour), ``%M`` (minutes) and ``%S`` (seconds). ``%%`` stands for the character ``%``.

.. code:: phon

   print("Results of {get_date("%d/%m/%Y")} at {get_date("%H:%M")}")
   var path = "results_{get_date()}.csv"

------------

.. function:: get_clock()

Returns a number of seconds, with decimals, from a fixed moment. The difference between two values is the duration of an operation:

.. code:: phon

   var start = get_clock()
   var m = fit("F1 ~ Vowel + (1 | Speaker)", data)
   print("Duration: {round(get_clock() - start, 2)} s")


Command line
------------

The following functions are intended for scripts that are run :ref:`from a terminal <command-line>`.

.. function:: get_arguments()

Returns a ``List`` with the arguments that follow the path of the script on the command line, as strings. The list is empty if
there are none, and in the application.

.. code:: phon

   # phonometrica -r measure.phon corpus.phon-project 0.025
   var args = get_arguments()
   if len(args) < 2 then
       print("Usage: phonometrica -r measure.phon <project> <window length>")
       exit(2)
   end
   var project = args[1]
   var window = to_float(args[2])

------------

.. function:: exit([code as Integer])

Ends the script immediately. From a terminal, ``code`` (a number from 0 to 255, 0 by default) becomes the exit code of
Phonometrica, which the calling program or shell script can test. In the application, the script stops and the code is ignored:
Phonometrica itself is not closed. A ``try`` block does not catch the end of the script. In a :ref:`thread <threads-type>`, ``exit``
only ends this thread, which reports an error.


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
   * - ``import_metadata(path [, separator, sheet])``
     - :ref:`Imports the properties <import-metadata>` from a text file or from an XLSX file, for instance ``import_metadata(path, sheet = "Speakers")`` (by default, the separator is detected, and the sheet is the first one that is not hidden)
   * - ``export_metadata(path [, separator])``
     - Exports the properties to an XLSX file, if the path ends with ``.xlsx``, or to a text file (separated by tabs by default)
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


Application
-----------

The table ``phon`` contains a few functions that concern the application itself. They are not available if a script is executed from the command line.

.. list-table::
   :header-rows: 1
   :widths: 40 60

   * - Function
     - Result
   * - ``phon.get_version()``
     - Version of Phonometrica, as a text
   * - ``phon.get_date()``
     - Date of this version
   * - ``phon.get_supported_sound_formats()``
     - List of the names of the sound formats that can be opened
   * - ``phon.close_current_view()``
     - None: closes the current tab without saving it
