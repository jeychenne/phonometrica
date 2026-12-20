JSON
====

`JSON <https://www.json.org>`_ is a text format for structured data, which many programs can read and write. A JSON object corresponds to a ``Table``, and a JSON array to a ``List``.

.. function:: to_json(value [, options as Table])

Converts a value into JSON. The option ``indent`` is the number of spaces at each level, for a text that is easier to read:

.. code:: phon

    var speaker = { "code": "s03", "vowels": ["a", "i"] }
    print(to_json(speaker, indent = 2))

The order of the keys is not guaranteed. An error occurs if a value cannot be represented, such as a ``Sound`` or ``nan``.

------------

.. function:: from_json(text as String)

Converts a JSON text into a value. An error indicates the position of the problem if the text is not valid.

.. code:: phon

    var speaker = from_json('{"code": "s03", "age": 15}')
    print(speaker["age"])            # 15

To read a JSON file, write ``from_json(read_file(path))``.
