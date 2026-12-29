JSON
====

`JSON <https://www.json.org>`_ is a text format for structured data, which many programs can read and write. A JSON object corresponds to a ``Table``, and a JSON array to a ``List``.

.. function:: to_json(value [, options as Table])

Converts a value into JSON. The option ``indent`` is the number of spaces at each level, for a text that is easier to read:

.. code:: phon

    var speaker = { "code": "s03", "vowels": ["a", "i"] }
    print(to_json(speaker, indent = 2))

The order of the keys is not guaranteed. An error occurs if a value cannot be represented, such as a ``Sound``, ``nan`` or an infinite number, and if lists and tables are nested more than 1000 levels deep.

Numbers are written with as many digits as needed for :func:`from_json` to give the same number back. A float without a fractional part, such as ``2.0``, is written ``2``, and read back as an integer. The keys of a JSON object are texts: a key of another type is written as a text (``1`` becomes ``"1"``), and an error occurs if two keys of a table are then identical, as is the case of ``1`` and ``"1"``.

------------

.. function:: from_json(text as String)

Converts a JSON text into a value. An error indicates the position of the problem if the text is not valid. The text must follow the JSON standard: a number cannot start with ``0`` unless it is zero or a fraction (``01`` is refused), a decimal point must have a digit on each side, and a tabulation or a line end inside a string must be written ``\t`` or ``\n``. A number without fraction or exponent is read as an integer if it is in the range of integers, and as a float otherwise. A number that is too large for a float, such as ``1e400``, is an error.

.. code:: phon

    var speaker = from_json('{"code": "s03", "age": 15}')
    print(speaker["age"])            # 15

To read a JSON file, write ``from_json(read_file(path))``.
