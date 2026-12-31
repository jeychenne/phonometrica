Tables
======

A ``Table`` associates keys with values. It must not be confused with a :doc:`dataset <dataset>`, which has rows and columns. For a collection of values without keys, use a :doc:`list <list>` or a :doc:`set <set>`. See :doc:`/scripting/tutorial/language` for an introduction.

.. code:: phon

    var speaker = { "code": "s03", "age": 15 }
    speaker["gender"] = "male"          # adds or replaces a value
    print(speaker["age"])            # 15
    print(contains(speaker, "language"))             # false
    print(get(speaker, "language", "unknown"))       # unknown

Keys are usually texts, but they can also be numbers or Booleans; ``2`` and ``2.0`` are the same key. If a key is a simple name, it can be written after a period: ``speaker.age`` is equivalent to ``speaker["age"]``. With both notations, reading a key that does not exist is an error: use :func:`contains` to know whether a key exists, or :func:`get` to provide a default value. Since the period reads a key, a table has no fields: ``speaker.keys`` is the value of the key ``"keys"``, and the list of the keys is ``keys(speaker)``. These rules are explained in :ref:`tables`.

The items are not in a particular order. To process them in a fixed order, sort the keys:

.. code:: phon

    var counts = { "u": 4, "a": 12, "i": 7 }
    var vowels = keys(counts)
    sort(vowels)
    for vowel in vowels do
        print(vowel, counts[vowel])
    end

If the order does not matter, use ``for vowel, n in counts do``, or ``for n in counts do`` for the values only.


Functions
---------

.. function:: len(table as Table)

Returns the number of items.

------------

.. function:: is_empty(table as Table)

Returns ``true`` if the table is empty.

------------

.. function:: contains(table as Table, key)

Returns ``true`` if the table contains this key.

------------

.. function:: get(table as Table, key, default)

Returns the value of a key, or ``default`` if the table does not contain this key. This is useful for the options of a function:

.. code:: phon

    var options = { "verbose": false }
    print(get(options, "verbose", true))      # false
    print(get(options, "rate", 16000))        # 16000

------------

.. function:: keys(table as Table)
              values(table as Table)

Return the list of the keys or of the values. The two lists are in the same order, so that ``values(t)[i]`` is the value of ``keys(t)[i]``.

------------

.. function:: remove(ref table as Table, key)

Removes a key and its value from the table, which must be a variable.

------------

.. function:: clear(ref table as Table)

Removes all the items from the table, which must be a variable.
