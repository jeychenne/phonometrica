Tables
======

A ``Table`` associates keys with values. It must not be confused with a :doc:`dataset <dataset>`, which has rows and columns. See :doc:`/scripting/tutorial/language` for an introduction.

.. code:: phon

    var speaker = { "code": "s03", "age": 15 }
    speaker["sex"] = "male"          # adds or replaces a value
    print(speaker["age"])            # 15
    print(speaker["language"])       # null: this key does not exist

Keys are usually texts, but they can also be numbers. If a key is a simple name, it can be written after a period: ``speaker.age``. In this case, an error occurs if the key does not exist.

The items are not in a particular order. To process them in alphabetical order, sort the keys:

.. code:: phon

    var counts = { "u": 4, "a": 12, "i": 7 }
    var vowels = keys(counts)
    sort(vowels)
    for vowel in vowels do
        print(vowel, counts[vowel])
    end

If the order does not matter, use ``for vowel, n in counts do``.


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

.. function:: keys(table as Table)
              values(table as Table)

Return the list of the keys or of the values.

------------

.. function:: remove(ref table as Table, key)

Removes a key and its value from the table, which must be a variable.

------------

.. function:: clear(ref table as Table)

Removes all the items from the table, which must be a variable.
