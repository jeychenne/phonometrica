Lists
=====

A ``List`` contains values in a given order. Items are numbered from 1, and negative numbers count from the end: ``vowels[1]`` is the first item, and ``vowels[-1]`` the last one. See :doc:`/scripting/tutorial/language` for an introduction.

.. code:: phon

    var vowels = ["i", "e", "a"]
    vowels[2] = "ɛ"
    print(vowels + ["u"])            # [i, ɛ, a, u]

.. note::

   Some functions modify their first argument, which must then be a variable. Their description starts with the mention *Modifies the list*.


Information
-----------

.. function:: len(list as List)

Returns the number of items.

------------

.. function:: is_empty(list as List)

Returns ``true`` if the list is empty.

------------

.. function:: contains(list as List, item)

Returns ``true`` if the list contains ``item``.

------------

.. function:: find(list as List, item [, pos as Integer])
              find_back(list as List, item)

Return the position of the first or of the last occurrence of ``item``, or 0 if it is not found. The search starts at the position ``pos``, or at the beginning.

------------

.. function:: first(list as List)
              last(list as List)

Return the first or the last item. An error occurs if the list is empty.

------------

.. function:: left(list as List, n as Integer)
              right(list as List, n as Integer)

Return a list of the first or of the last ``n`` items.

------------

.. function:: join(list as List, separator as String)

Returns a text that contains all the items, separated by ``separator``:

.. code:: phon

    print(join(["p", "ə", "t", "i"], " "))     # p ə t i

------------

.. function:: to_string(list as List)

Returns the representation of the list as a text, for example ``[1, 2]``.


Addition and removal
--------------------

.. function:: append(ref list as List, item)
              prepend(ref list as List, item)

*Modifies the list.* Add an item at the end or at the beginning.

------------

.. function:: insert(ref list as List, pos as Integer, item)

*Modifies the list.* Inserts an item at the position ``pos``.

------------

.. function:: pop(ref list as List)
              shift(ref list as List)

*Modifies the list.* Remove the last or the first item, and return it. An error occurs if the list is empty.

------------

.. function:: remove(ref list as List, item)
              remove_first(ref list as List, item)
              remove_last(ref list as List, item)

*Modifies the list.* Remove all the occurrences of ``item``, or only the first or the last one.

------------

.. function:: remove_at(ref list as List, pos as Integer)

*Modifies the list.* Removes the item at the position ``pos``.

------------

.. function:: clear(ref list as List)

*Modifies the list.* Removes all the items.


Order
-----

.. function:: sort(ref list as List [, comparator as Function])

*Modifies the list.* Sorts the items in ascending order. Texts are sorted according to the Unicode code of their characters, as with ``<``: uppercase letters come before lowercase letters, and accented letters after unaccented ones. To use another criterion, provide a function that receives two items and returns ``true`` if the first one must be placed before the second:

.. code:: phon

    var rows = [{ "word": "chat", "F1": 650 }, { "word": "lit", "F1": 300 }]
    sort(rows, function(a, b) return a["F1"] < b["F1"] end)
    print(rows[1]["word"])                     # lit

Items that are equivalent keep their original order.

------------

.. function:: is_sorted(list as List)

Returns ``true`` if the items are in ascending order.

------------

.. function:: reverse(ref list as List)
              shuffle(ref list as List)

*Modifies the list.* Reverse the order of the items, or place them in a random order.

------------

.. function:: sample(list as List, n as Integer)

Returns ``n`` items that are drawn at random, without repetition.

------------

.. function:: sorted_find(list as List, item)
              sorted_insert(ref list as List, item)

Search for an item in a list that is already sorted, which is faster than :func:`find` in long lists, or insert it at the correct position. The list must be sorted in ascending order.


Combination
-----------

.. function:: unite(list1 as List, list2 as List)
              intersect(list1 as List, list2 as List)
              subtract(list1 as List, list2 as List)

Return the items that are in at least one of the lists, in both of them, or only in the first one. The result does not contain any duplicates.

.. code:: phon

    print(unite(["a", "i"], ["i", "u"]))       # [a, i, u]
    print(intersect(["a", "i"], ["i", "u"]))   # [i]
    print(subtract(["a", "i"], ["i", "u"]))    # [a]

------------

.. function:: parallel_map(list as List, f as Function)

Applies a function to each item and returns the list of the results, in the same order. The calculations are distributed over the cores of the processor, which is useful if the function is slow. The function cannot use local variables of its context.

.. code:: phon

    print(parallel_map([1, 2, 3], x -> x * 2)) # [2, 4, 6]
