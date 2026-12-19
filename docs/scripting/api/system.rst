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

To set an option for one call only, give it to the function instead (``get_formants(snd, 1, 0.5, nformant = 4)``).
