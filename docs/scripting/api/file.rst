Text files
==========

This page describes the functions that read and write text files. To read a table of data, :func:`load` is usually preferable (see :doc:`dataset`).

To read a whole file, use :func:`read_file`. Otherwise, open it with :func:`File`:

.. code:: phon

   # Writes the name of each annotation in a file
   var output = File("/home/ana/annotations.txt", "w")
   for annot in get_annotations() do
       write_line(output, get_base_name(annot.path))
   end
   close(output)

   # Reads this file line by line
   var input = File("/home/ana/annotations.txt")
   while var line = read_line(input) do
       print(line)
   end

Files are written in UTF-8. When a file is read, UTF-16 and UTF-32 are detected if the file starts with the usual mark (BOM), as is the case with the files of Praat.

.. function:: read_file(path as String)

Returns the whole content of a file as a text.

------------

.. function:: File(path as String [, mode as String] [, encoding as String])

Opens a file. ``open_file`` is another name for this function.

.. list-table::
   :header-rows: 1
   :widths: 15 85

   * - Mode
     - Effect
   * - ``"r"``
     - Reads the file, which must exist (the default)
   * - ``"w"``
     - Writes a new file. If the file exists, its content is deleted.
   * - ``"a"``
     - Adds text at the end of the file, which is created if it does not exist
   * - ``"r+"``
     - Reads and writes a file that exists, from the beginning
   * - ``"w+"``
     - Writes and reads a new file. If the file exists, its content is deleted.
   * - ``"a+"``
     - Reads the file and adds text at the end

``encoding`` is only necessary to read files in UTF-16 or UTF-32 without a mark, for example ``"utf-16-le"``.

------------

.. function:: close(file as File)

Closes a file. This happens automatically when the variable is no longer used, but the file must be closed before it is opened again.


Reading
-------

.. function:: read_line(file as File)

Returns the next line, or ``null`` at the end of the file.

------------

.. function:: read_lines(file as File)

Returns the list of the remaining lines.

------------

.. function:: read(file as File)

Returns the remaining text.

------------

.. function:: eof(file as File)

Returns ``true`` at the end of the file.


Writing
-------

.. function:: write(file as File, text as String)

Writes a text.

------------

.. function:: write_line(file as File, text as String)

Writes a text, followed by a new line.

------------

.. function:: write_lines(file as File, lines as List)

Writes each item of the list on a separate line.


Position and encoding
---------------------

.. function:: tell(file as File)
              seek(file as File, position as Integer)

Return or modify the current position in the file.

------------

.. function:: rewind(file as File)

Returns to the beginning of the file.

------------

.. function:: encoding(file as File)

Returns the name of the encoding, for example ``"utf-8"``.
