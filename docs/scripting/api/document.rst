Files of the project
====================

``Document`` is the type of all the files that a project can contain: annotations, sounds, datasets, concordances, queries, scripts, etc. The functions on this page apply to all of them. The functions that modify the project itself, for example to add a folder, are described in
:ref:`script-project`.

.. function:: load(path as String [, options as Table])

Opens a file, adds it to the project if necessary, and returns it. The type of the result depends on the file: an ``Annotation``, a ``Sound``, a ``Dataset``, etc. A relative path starts from the folder of the project, or from the current folder (see :func:`get_current_directory`) if the project has never been saved. The project stores the corresponding absolute path. An error occurs if the file does not exist.

.. code:: phon

   var data = load("/home/ana/vowels.csv")
   print(data.nrow)

The separator of a CSV file is detected automatically.

For an XLSX file, the option ``sheet`` is the name of the sheet to read. By default, it is the first sheet that is not hidden. If some cells cannot be read as expected, such as formulas without a value, a warning is displayed in the console. See :ref:`xlsx-files` for the reading rules.

.. code:: phon

   var speakers = load("/home/ana/vowels.xlsx", sheet = "Speakers")

A file corresponds to a single dataset in a project. If it is loaded again with another sheet, the dataset contains the latter instead. An error occurs in this case if the dataset has unsaved changes.

------------

.. function:: sheet_names(path as String)

Returns the list of the names of the sheets of an XLSX file, in the order of the tabs, including hidden sheets.

.. code:: phon

   var path = "/home/ana/vowels.xlsx"
   for name in sheet_names(path) do
       print("{name}: {load(path, sheet = name).nrow} rows")
   end


Properties
----------

:ref:`Properties <properties>` describe a file, for example the code and the age of the speaker.

.. function:: get_property(document as Document, name as String)

Returns the value of a property, or ``null`` if the file does not have it.

------------

.. function:: get_properties(document as Document)

Returns all the properties of a file, as a ``Table``:

.. code:: phon

   var annot = get_annotations()[1]
   for name, value in get_properties(annot) do
       print("{name}: {value}")
   end

------------

.. function:: add_property(document as Document, name as String, value)

Adds a property, or replaces its value if it already exists. The value is a text, a number or a Boolean. The following script extracts the code of the speaker from the name of each file:

.. code:: phon

   for annot in get_annotations() do
       var name = get_base_name(annot.path)
       add_property(annot, "Speaker", left(name, 3))
   end

------------

.. function:: remove_property(document as Document, name as String)

Removes a property.

------------

.. function:: set_description(document as Document, text as String)

Modifies the description of a file.


Fields
------

.. list-table::
   :widths: 25 75

   * - ``path``
     - Path of the file
   * - ``label``
     - Name in the file manager
   * - ``description``
     - Description, or an empty text
