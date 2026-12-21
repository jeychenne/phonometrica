Files of the project
====================

``Document`` is the type of all the files that a project can contain: annotations, sounds, datasets, concordances, queries, scripts, etc. The functions on this page apply to all of them. The functions that modify the project itself, for example to add a folder, are described in
:ref:`script-project`.

.. function:: load(path as String)

Opens a file, adds it to the project if necessary, and returns it. The type of the result depends on the file: an ``Annotation``, a ``Sound``, a ``Dataset``, etc. A relative path starts from the folder of the project, or from the current folder (see :func:`get_current_directory`) if the project has never been saved. The project stores the corresponding absolute path. An error occurs if the file does not exist.

.. code:: phon

   var data = load("/home/ana/vowels.csv")
   print(data.nrow)

The separator of a CSV file is detected automatically.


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
