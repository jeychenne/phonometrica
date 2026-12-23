.. _sets:

Sets
====

A ``Set`` contains values without duplicates, in no particular order. It is useful to find the distinct values of a list, or to test whether a value has already been encountered: in a large collection, this test is much faster with a set than with a list. See :doc:`/scripting/tutorial/language` for an introduction.

A set is written between braces:

.. code:: phon

    var vowels = {"i", "a", "u"}
    insert(vowels, "a")              # no effect: "a" is already there
    print(len(vowels))               # 3
    print(contains(vowels, "a"))     # true

Since ``{}`` is an empty :doc:`table <table>`, an empty set is created with ``Set()``.

.. note::

   Some functions modify their first argument, which must then be a variable. Their description starts with the mention *Modifies the set*.


Order and access
----------------

The values of a set have no position: ``vowels[1]`` causes an error. To process them one by one, use a loop, which goes through them in an unspecified order:

.. code:: phon

    for vowel in vowels do
        print(vowel)
    end

If the order matters, copy the values into a list and sort it. The following example displays the distinct labels of a list in alphabetical order:

.. code:: phon

    var labels = ["a", "i", "a", "u", "i"]
    var types = [label for label in Set(labels)]
    sort(types)
    print(types)                     # [a, i, u]

The same conversion is necessary for the functions that expect a list, such as :func:`join` and :func:`to_json`.


Comparison of values
--------------------

Two numbers that are equal are the same value, even if their types differ: ``{2, 2.0}`` has a single item. Texts must be identical, including the case: ``"a"`` and ``"A"`` are different values, as are the number ``2`` and the text ``"2"``.

It must be noted that a list, a table or a set that is stored in a set is not recognized by its content. For example, ``contains({[1, 2]}, [1, 2])`` is ``false``, and ``{[1, 2], [1, 2]}`` has two items. For this reason, it is preferable to store only simple values, such as texts and numbers. To identify a combination of values, use a text, for example ``"{speaker}/{vowel}"``.

Two sets are equal if they contain the same values: ``{"a", "i"} == {"i", "a"}`` is ``true``. Like lists, sets are values: after ``var copy = vowels``, modifying ``copy`` does not modify ``vowels`` (see :doc:`/scripting/tutorial/values_references`).


Creation and information
------------------------

.. function:: Set([items as List])

Returns a set that contains the items of the list, without duplicates, or an empty set if there is no argument.

.. code:: phon

    print(len(Set(["a", "i", "a"]))) # 2

------------

.. function:: len(set as Set)

Returns the number of items.

------------

.. function:: is_empty(set as Set)

Returns ``true`` if the set is empty.

------------

.. function:: contains(set as Set, item)

Returns ``true`` if the set contains ``item``.

------------

.. function:: is_subset(set1 as Set, set2 as Set)

Returns ``true`` if all the items of ``set1`` are in ``set2``. This is also the case if the two sets are equal, or if ``set1`` is empty.

.. code:: phon

    print(is_subset({"i", "u"}, {"i", "a", "u"}))        # true
    print(is_subset({"i", "y"}, {"i", "a", "u"}))        # false

Do not use :func:`contains` for this purpose: since a set can be an item of another set, ``contains(set2, set1)`` checks whether ``set1`` itself is one of the items of ``set2``.


Modification
------------

.. function:: insert(ref set as Set, item)

*Modifies the set*. Adds ``item``. If it is already present, the set does not change.

------------

.. function:: remove(ref set as Set, item)

*Modifies the set*. Removes ``item``. If it is absent, the set does not change, and no error occurs.

------------

.. function:: clear(ref set as Set)

*Modifies the set*. Removes all the items.


Combination
-----------

.. function:: unite(set1 as Set, set2 as Set)
              intersect(set1 as Set, set2 as Set)
              subtract(set1 as Set, set2 as Set)

Return a new set with the items that are in at least one of the sets, in both of them, or only in the first one. The two sets are not modified.

.. code:: phon

    var front = {"i", "e", "a"}
    var high = {"i", "u"}
    print(len(unite(front, high)))                       # 4
    print(intersect(front, high))                        # {i}
    print(subtract(front, high) == {"e", "a"})           # true

Both arguments must be sets. To combine a set with a list, convert the list first, as in ``unite(front, Set(labels))``. The same functions exist for :doc:`lists <list>`, in which case the order of the items is preserved.
