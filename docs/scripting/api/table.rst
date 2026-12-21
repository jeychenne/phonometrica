Tables and sets
===============

A ``Table`` associates keys with values. It must not be confused with a :doc:`dataset <dataset>`, which has rows and columns. See :doc:`/scripting/tutorial/language` for an introduction.

.. code:: phon

    var speaker = { "code": "s03", "age": 15 }
    speaker["sex"] = "male"          # adds or replaces a value
    print(speaker["age"])            # 15
    print(speaker["language"])       # null: this key does not exist

Keys are usually texts, but they can also be numbers or Booleans; ``2`` and ``2.0`` are the same key. If a key is a simple name, it can be written after a period: ``speaker.age``. In this case, an error occurs if the key does not exist, whereas ``speaker["age"]`` gives ``null``. For the same reason, a table has no fields: ``speaker.keys`` is the value of the key ``"keys"``, and the list of the keys is ``keys(speaker)``. These rules are explained in :ref:`tables`.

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

.. function:: keys(table as Table)
              values(table as Table)

Return the list of the keys or of the values. The two lists are in the same order, so that ``values(t)[i]`` is the value of ``keys(t)[i]``.

------------

.. function:: remove(ref table as Table, key)

Removes a key and its value from the table, which must be a variable.

------------

.. function:: clear(ref table as Table)

Removes all the items from the table, which must be a variable.

.. _sets:

Sets
----

A ``Set`` contains values without duplicates, in no particular order (see :doc:`/scripting/tutorial/language`). Since ``{}`` is an empty table, an empty set is created with ``Set()``.

.. code:: phon

    var vowels = Set(["a", "i", "a"])
    insert(vowels, "u")
    print(len(vowels))               # 3
    print(contains(vowels, "a"))     # true

.. function:: Set([items as List])

Returns a set that contains the items of the list, without duplicates, or an empty set.

------------

.. function:: len(set as Set)
              is_empty(set as Set)

Return the number of values, or ``true`` if the set is empty.

------------

.. function:: contains(set as Set, item)

Returns ``true`` if the set contains ``item``.

------------

.. function:: insert(ref set as Set, item)
              remove(ref set as Set, item)

Add or remove a value. Adding a value that is already present, or removing one that is absent, has no effect.

------------

.. function:: clear(ref set as Set)

Removes all the values.
