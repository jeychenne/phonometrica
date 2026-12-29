.. _clonability:

Values and references
=====================

If you assign a variable to another one and modify the first, the effect on the second depends on the type of the value.

Values
------

Numbers, texts, lists, tables, sets and arrays are *clonable*: an assignment behaves as a copy, so the two variables are independent.

.. code:: phon

    var a = ["i", "a"]
    var b = a
    append(a, "u")
    print(a)          # [i, a, u]
    print(b)          # [i, a]

The same applies to the arguments of a function: the function cannot modify the variables of the caller. This is an important difference from Python, in which lists are shared.

You do not need to worry about the cost of these copies. The content is only duplicated if one of the variables is modified, so giving a large list to a function is immediate.

References
----------

Annotations, sounds, datasets and the other documents are *non-clonable*: they represent a unique file. Several variables can designate the same document, and a modification is visible in all of them, as well as in the project and in the
open views:

.. code:: phon

    var first = get_annotations()[1]
    var second = first
    set_layer_label(first, 1, "phones")
    print(get_layer_label(second, 1))      # phones

To work on a separate copy of an annotation, create a new file with ``duplicate``.

Open files (``File``) and instances of the classes that are declared with :ref:`ref class <reference-classes>` also behave in this way.

The keyword ``ref``
-------------------

Parameters
~~~~~~~~~~

With the keyword ``ref``, a function can modify a clonable variable of the caller:

.. code:: phon

    function clean(ref label as String)
        trim(label)
        label = to_lower(label)
    end

    var label = "  Chat "
    clean(label)
    print("[{label}]")                     # [chat]

The call is written as usual. The argument must be a variable, an item of a list or a table, or a field of an object: ``clean("Chat")`` is an error, since there would be nothing to modify. This is how ``append``, ``sort`` and ``trim`` work.

The keyword is not allowed for non-clonable types, for which it would have no effect. Use it only if the purpose of the function is to modify its argument, and not to make the script faster.

Loops
~~~~~

In a loop, ``ref`` makes it possible to modify the items of a list or the values of a table:

.. code:: phon

    var labels = ["A", "I", "U"]
    for ref label in labels do
        label = to_lower(label)
    end
    print(labels)                          # [a, i, u]

    var durations = { "a": 0.12, "i": 0.08 }
    for vowel, ref duration in durations do
        duration = duration * 1000
    end
    print(durations["a"])                  # 120

Only the value can be a reference: ``for ref vowel, duration in durations`` is an error, since the keys of a table and the positions of a list cannot be modified in this way. If the loop is left early with ``break`` or ``return``, the items that were already modified keep their new value. If an error interrupts the loop, on the other hand, the list is not modified. The loop works on a copy of its own, which replaces the list when the loop ends: inside the loop, the name of the list still gives its content before the loop.
