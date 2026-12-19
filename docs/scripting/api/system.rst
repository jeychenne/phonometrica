Operating System
================

This page documents functions that let you interact with the user's operating system, and perform operations such as checking whether a file
or directory exists, extracting parts of a file name, etc. All these functions accept and return UTF-8 paths, which
are resolved correctly on Linux, macOS and Windows alike.


Functions
---------


.. function:: get_user_directory()

Get the user's directory (read only).


------------

.. function:: get_current_directory()

Get the current directory.

.. code:: phon

   set_current_directory("/home/julien/Documents")
   print(get_current_directory())


------------

.. function:: set_current_directory(path as String)

Set the current directory to ``path``.


------------

.. function:: get_full_path(relative_path as String)

Turn a relative path into an absolute path.


------------

.. function:: get_path_separator()

Get the native path separator on the current platform. This is ``\\`` on Windows and ``/`` on other platforms.

------------

.. function:: get_os_name()

Return the name of the current platform: ``"windows"``, ``"macos"`` or ``"linux"``.

------------

.. function:: get_script_path()

Return the path of the script file whose code is currently running, so a script can locate data relative to itself.
If no script file is associated with the running code (for instance in the console), an error is raised.

------------

.. function:: get_temp_directory()

Get the name of a directory where temporary files can be written.

------------

.. function:: get_temp_name()

Return the name of a temporary file which is guaranteed to be unique.

------------

.. function:: get_base_name(path as String)

Return the file name part of ``path``, stripping all directories.

.. code:: phon

	print(get_base_name("/home/hodor/test.txt")) # prints "test.txt"


------------

.. function:: get_directory(path as String)

Return the directory part of ``path``, stripping the file name.

------------

.. function:: create_directory(path as String)

Create a new directory. If the directory could not be created, an error is thrown.

------------

.. function:: remove_directory(path as String [, options as Table])

Remove a directory. With the option ``recursive = true``, its content is removed too; otherwise, the directory must be
empty. If the directory could not be removed, an error is thrown.

------------

.. function:: remove_file(path as String)

Remove a file. If the file could not be removed, an error is thrown.

------------

.. function:: remove_path(path as String)

Remove ``path``, which can be either a file or a directory. If ``path`` could not be removed, an error is thrown.

------------

.. function:: list_directory(path as String [, options as Table])

Return a list containing the names of the files in ``path``. Hidden files are included only with the option
``include_hidden = true``.

------------

.. function:: exists(path as String)

Return ``true`` if the path exists, ``false`` otherwise.


------------

.. function:: is_document(path as String)

Return ``true`` if ``path`` exists and is a file, ``false`` otherwise.

------------

.. function:: is_directory(path as String)


Return ``true`` if ``path`` exists and is a directory, ``false`` otherwise.

------------

.. function:: get_extension(path as String [, options as Table])

Get the file's extension, starting with a dot. With the option ``lower = true``, the extension is converted to lower
case.

------------

.. function:: strip_extension(path as String)

Return ``path`` without extension.

------------

.. function:: split_extension(path as String)

Return a list whose first element is ``path`` with the extension removed, and whose second element is the extension.

------------

.. function:: join_path(s1 as String, s2 as String)

Concatenate ``s1`` and ``s2`` using the native path separator and returns the resulting path name.


------------

.. function:: genericize(path as String)

On Windows, this function converts the native path separator to the generic separator ``/``. On platforms that use the generic separator, it does nothing.

------------

.. function:: nativize(path as String)

On Windows, this function converts the generic path separator to the native separator ``\\``. On platforms that use the generic separator, it does nothing.

------------

.. function:: rename(old_name as String, new_name as String)

Renames a file. If the file could not be renamed, an error is raised.


.. function:: run_process(program as String, args as List [, options as Table])

Runs another program, such as R or Praat, with a list of arguments, waits for it to end and returns a ``Table``:
``status`` (its exit code; -1 if it crashed), ``output`` and ``error`` (what it wrote to its standard output and
standard error). The program is started directly, not through a shell: each argument reaches it as it is, spaces and
quotes included, and nothing is expanded. ``program`` is a path, or a name looked up in the ``PATH``. Options:

* ``input``: text written to the program's standard input;
* ``directory``: its working directory;
* ``timeout``: a number of seconds after which the program is stopped and an error is raised (none by default).

A script waits while the program runs: in the application, the window does not respond until it ends.

Example::

   to_csv(ds, "/tmp/f1.csv")
   var r = run_process("Rscript", ["-e", 'd <- read.csv("/tmp/f1.csv"); cat(mean(d$F1))'])
   if r["status"] != 0 then
       print(r["error"])
   else
       print("mean F1 in R: " & r["output"])
   end


.. _script-project:

Project
-------

``phon.project`` is a table of functions that act on the current project, as the file manager does:

``phon.project.load(path)``, ``phon.project.close()``
    Open a project file; close the current project.

``phon.project.save([path])``, ``phon.project.has_path()``, ``phon.project.is_empty()``
    Save the project (to ``path`` if it has no path yet, or to save it elsewhere); whether it has a path; whether it is
    empty.

``phon.project.add_file(path)``, ``phon.project.add_folder(path)``
    Add a file, or a folder with its files and subfolders, from the disk.

``phon.project.remove(document)``, ``phon.project.remove(folder as String)``
    Remove a document, or a folder of the project with everything in it, from the project. Files on disk are not
    affected.

``phon.project.create_folder(folder)``, ``phon.project.move(document, folder)``
    Create a folder in the project (with the folders above it that are missing), or move a document into one. A folder
    is given by its path in the project, from one of the root folders: ``"Corpus/speaker 1/reading"``. A document
    stays under its root folder: an annotation cannot go under ``Scripts``.

``phon.project.import_metadata(path [, separator])``, ``phon.project.export_metadata(path)``
    Read properties from a delimited file (the separator is guessed if it is not given), or write the properties of
    every file, as the **Import metadata** and **Export metadata** commands do. In the file, the first column holds a
    file name or a pattern from ``^`` to ``$``; in the values, ``$0`` is the file name and ``$1``... the groups of the
    pattern.

``phon.project.relink(old_folder, new_folder)``, ``phon.project.relink(folder)``
    Find the files that were missing when the project was opened: those that were under ``old_folder`` are looked for
    under ``new_folder``, or each is looked for by name in ``folder`` and its subfolders. Returns the number of files
    found.

``phon.project.refresh()``
    Update the file manager after changes.

Example::

   phon.project.create_folder("Corpus/done")
   for annot in get_annotations() do
       if get_property(annot, "checked") == true then
           phon.project.move(annot, "Corpus/done")
       end
   end


.. _script-settings:

Settings
--------

``phon.settings`` is a table with your preferences, by category: ``formants``, ``pitch_tracking``, ``intensity`` and
``spectrogram`` (the analysis settings), ``concordance``, ``query``, ``statistics``, ``sound_plots``... Each category is
itself a table, for instance ``phon.settings["formants"]["max_frequency"]``.

Scripts can read and change it. A change takes effect at once: the measurement functions read the settings at each
call when an option is not given, as the views do. In the application, the settings are saved when it quits, so a change
made by a script lasts; a script run from the command line (``phonometrica -r``) never saves them.

Example::

   print(phon.settings["formants"]["number_of_formants"])
   phon.settings["formants"]["number_of_formants"] = 4   # used by get_formants() from now on

A value of the wrong kind (a string where a number is expected...) is reported when it is used, with the name of the
setting: ``phon.settings["formants"]["number_of_formants"] must be a number, not a string``.

.. function:: reset_settings(category as String)

Gives a category of ``phon.settings`` its default values, as the **Reset** button of the preferences does. The
categories: ``"formants"``, ``"pitch_tracking"``, ``"intensity"``, ``"spectrogram"``, ``"waveform"``,
``"sound_plots"``, ``"concordance"``, ``"query"``, ``"statistics"``, ``"display"``, ``"appearance"``, ``"font"`` and
``"recording"``.

To set an option for one call only, give it to the function instead (``get_formants(snd, 1, 0.5, nformant = 4)``).
