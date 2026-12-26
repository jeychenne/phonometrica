Classes
=======

A class is a new type of value, which gathers several pieces of information under one name. Most scripts do not need any: a :doc:`table <language>` is sufficient to store a few values together. Classes are useful in longer scripts, since Phonometrica can check
that an object has the expected content.

Fields
------

The information that a class contains is stored in its *fields*. The following class represents a vowel:

.. code:: phon

    class Vowel
        field label = ""
        field f1 = 0.0
        field f2 = 0.0
    end

    var v = Vowel()
    v.label = "i"
    v.f1 = 280
    print(v.label, v.f1)               # i 280

``Vowel()`` creates an *instance* of the class, whose fields have the default values. By convention, the name of a class starts with an uppercase letter. A field without default value is ``null``, unless its type is indicated (see below). The default value is calculated again for each instance, so that two instances never share the list of a field such as ``field labels = []``.

The values of the fields can also be given when the instance is created. Each value is preceded by the name of its field:

.. code:: phon

    var v = Vowel(label = "i", f1 = 280, f2 = 2250)
    print(v.label, v.f2)               # i 2250

The order of the fields does not matter, and those that you leave out keep their default values. The names are required: ``Vowel("i", 280, 2250)`` is an error for this class. A name that is not a field causes the error *'Vowel' has no field 'f3'*.

An instance only has the fields declared by its class: ``v.duration = 0.1`` causes the error *'Vowel' has no field 'duration'*. Unlike a table, an instance therefore cannot lose a field or gain one by mistake. ``print(v)`` displays ``<Vowel>``, unless the class defines the method ``to_string`` (see below).

You can indicate the type of a field, as in ``field f1 as Number = 0``. The field then only accepts values of this type (or of a type based on it) and ``null``: ``v.f1 = "high"`` causes the error *field 'f1' of 'Vowel' expects Number, not String*. The rule also applies to a function that modifies the field through a parameter declared with ``ref`` (see :doc:`values_references`). As for parameters, types are optional: a field without a type is of type ``Object``, and accepts any value. ``Number`` is preferable to ``Float`` for a field that may receive an integer.

If a field has one of the following types and no default value, it starts with an empty value of this type rather than with ``null``:

.. list-table::
    :header-rows: 1

    * - Type
      - Initial value
    * - ``Boolean``
      - ``false``
    * - ``Integer``, ``Real``
      - ``0``
    * - ``Float``, ``Number``
      - ``0.0``
    * - ``String``
      - ``""``
    * - ``List``
      - ``[]``
    * - ``Table``
      - ``{}``
    * - ``Set``
      - ``Set()``
    * - ``Array``
      - ``@[]``

A field of any other type, such as ``Sound`` or ``Vowel``, starts with ``null``. If zero could be mistaken for a measurement, write the default value explicitly, as in ``field f1 as Number = null``.

A field that only concerns the internal functioning of the class can be declared with ``local field``. Such a field is *private*: it can only be read and modified through ``this``, in the methods of the class, which are presented below. Anywhere else, ``v.cache`` would cause the error *field 'cache' of 'Vowel' is private*, and so would ``Vowel(cache = 1)``.

A field can also be calculated each time it is read, instead of being stored. Such a field contains a block ``get``, which returns its value and, if it can be modified, a block ``set``, which receives the new value. These two blocks are called *accessors*, and each of them ends with ``end``. In the following class, the period is not stored, since it can be deduced from the frequency:

.. code:: phon

    class Tone
        field frequency as Number = 100

        field period as Number
            get
                return 1 / this.frequency
            end
            set(value as Number)
                this.frequency = 1 / value
            end
        end
    end

    var tone = Tone(frequency = 200)
    print(tone.period)                 # 0.005
    tone.period = 0.01
    print(tone.frequency)              # 100

Without a block ``set``, the field can only be read. The user of the class does not see any difference between a field with accessors and an ordinary one.

Functions and methods
---------------------

In many programming languages, the operations on a class are defined inside the class, as *methods*, and are called with a period, as in ``v.distance(w)``. Phonometrica follows a different approach: the operations on a class are ordinary :doc:`functions <functions>`, which are defined outside the class. The type of the parameters guarantees that they receive the right kind of object:

.. code:: phon

    function distance(a as Vowel, b as Vowel)
        return sqrt((a.f1 - b.f1) ^ 2 + (a.f2 - b.f2) ^ 2)
    end

Such a function is called like any other, as in ``distance(v, w)``. Since Phonometrica chooses the version of a function according to the types of all its arguments (see :ref:`function-overloading`), a function can have a version for each class, and a version can be added later for a class defined in another module, without modifying the class. A period after an instance only gives access to its fields: ``v.distance(w)`` causes the error *'Vowel' has no field 'distance'*.

Methods therefore play a limited role in Phonometrica. They are reserved for the operations that the language performs on its own when it creates an instance, displays it, reads or modifies one of its items with square brackets, or goes through it in a ``for`` loop. A class can only define the following six methods, each of which is in charge of one of these operations; any other name is an error, and calls for a function instead.

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Method
     - Called by
   * - ``init(...)``
     - ``Vowel(...)``, which creates an instance
   * - ``to_string()``
     - ``print``, braces in a text, ``&`` and the function ``to_string``
   * - ``get_item(i)``
     - ``x[i]``
   * - ``set_item(i, value)``
     - ``x[i] = value``
   * - ``iterate()``
     - ``for item in x``
   * - ``next()``
     - ``for item in x``, once for each item

In a method, the instance is called ``this``. The following sections present these methods in turn.

Initialization
--------------

As we have seen, the values of the fields can be given by name when an instance is created. Define the method ``init`` if you want to give them without their names, to check them, or to calculate the content of the fields:

.. code:: phon

    class Vowel
        field label
        field f1
        field f2

        method init(label as String, f1 as Number, f2 as Number)
            assert(f2 >= f1, "F2 must be higher than F1")
            this.label = label
            this.f1 = f1
            this.f2 = f2
        end

        method to_string()
            return "[{this.label}] F1 = {this.f1}, F2 = {this.f2}"
        end
    end

    var v = Vowel("i", 280, 2250)
    print(v)                           # [i] F1 = 280, F2 = 2250
    print(distance(v, Vowel("e", 400, 2050)))

The arguments can still be given by name, in any order. The names are then those of the parameters of ``init``, not those of the fields, and ``init`` checks the values as usual:

.. code:: phon

    var u = Vowel(label = "u", f2 = 700, f1 = 300)
    var y = Vowel("y", f1 = 280, f2 = 1900)

In the second line, the first argument is given by its place, and the others by their names. Once an argument has been given by its name, the following ones must be named too. All the parameters without default value are required: ``Vowel(label = "a")`` causes the error *cannot create a 'Vowel': the argument 'f1' is missing*. If the class has several methods ``init``, the names contribute to the choice of the version. Two kinds of parameters cannot be given by name: those declared with ``ref``, and a last parameter followed by ``...``. Note that this only applies to the creation of an instance: in a call to an ordinary function, only the :ref:`options <named_arguments>` have names.

For a class with this method ``init``, ``Vowel()`` without arguments causes the error *cannot create a 'Vowel' without arguments*, unless you add a second method ``init`` without parameters. When ``init`` starts, the fields already have their default values. ``init`` cannot return a value, since the result of ``Vowel(...)`` is always the new instance; ``return`` alone leaves ``init`` early.

In most classes, ``init`` does little more than copy its parameters into the fields. The script editor can write it for you: declare the fields first, then see :ref:`script-class-init`.

Like any function, ``init`` can have :ref:`options <named_arguments>`, which are given by name when the instance is created. With ``method init(label as String, speaker as String = null)``, for example, both ``Vowel("i")`` and ``Vowel("i", speaker = "s03")`` are possible.

The method ``to_string`` returns the text that represents the instance. Without it, an instance is displayed as ``<Vowel>``. The result must be a ``String``, whether you write ``method to_string()`` or ``method to_string() as String``: another declared type is an error, and so is a result of another type, ``null`` included. To display a number, for example, write ``return "{this.f1}"``.

Square brackets
---------------

Like a list or a table, an instance can give access to its items with square brackets. ``x[i]`` calls the method ``get_item``, which receives the index and returns the item, and ``x[i] = value`` calls ``set_item``, which receives the index and the new value and modifies the instance. Like ``init``, ``set_item`` cannot return a value. An index can be of any type, and there can be several of them, as in ``x[i, j]``: the methods then receive all of them, in the same order. The following class counts the confusions between vowels in a perception experiment, with the stimulus and the response as indices:

.. code:: phon

    class Confusions
        field counts = {}

        method get_item(stimulus as String, response as String)
            return get(this.counts, "{stimulus} > {response}", 0)
        end

        method set_item(stimulus as String, response as String, n as Integer)
            this.counts["{stimulus} > {response}"] = n
        end
    end

    var c = Confusions()
    c["i", "e"] = 12
    c["e", "i"] += 3
    print(c["i", "e"], c["e", "i"], c["u", "o"])   # 12 3 0

The methods determine the meaning of the brackets: here, a pair that was never counted gives 0 instead of an error, and the instance hides the way in which the counts are stored. Compound assignments also work, as in ``c["e", "i"] += 3``: they call ``get_item``, then ``set_item``. As with any instance of an ordinary class, a modification only concerns the variable that holds the instance (see :ref:`below <reference-classes>`).

Loops
-----

A ``for`` loop over an instance calls the method ``iterate``, which returns the value to go through in place of the instance. This value must be a list, a table, a set, a text, an array or an iterator (see below). In most cases, it is a list or a table stored in a field:

.. code:: phon

    class VowelSet
        field vowels = []

        method set_item(label as String, v as Vowel)
            this.vowels = [x for x in this.vowels if x.label != label]
            append(this.vowels, v)
        end

        method iterate()
            return this.vowels
        end
    end

    var vowels = VowelSet()
    vowels["i"] = Vowel("i", 280, 2250)
    vowels["a"] = Vowel("a", 750, 1300)

    for v in vowels do
        print(v)
    end

The loop then behaves as a loop over this list: with two loop variables, as in ``for i, v in vowels``, the first one is the position of the item.

Some items are better produced one at a time than stored in a list, for instance when they are numerous or calculated. Such items are provided by the method ``next``: the loop calls it once for each item, and stops when it returns ``null``. An object with a method ``next`` is called an *iterator*. Since ``next`` must remember where it stands, and therefore modifies the instance at each call, the class of an iterator must be declared with ``ref class`` (see :ref:`below <reference-classes>`). The following iterator produces the times of the analysis frames of an interval, every 10 milliseconds:

.. code:: phon

    ref class Frames
        field time = 0.0
        field end_time = 0.0

        method init(start as Number, end_time as Number)
            this.time = start
            this.end_time = end_time
        end

        method next()
            if this.time >= this.end_time then
                return null
            end
            var t = this.time
            this.time += 0.01
            return t
        end
    end

    for t in Frames(1.20, 1.23) do
        print(t)                       # 1.2, then 1.21 and 1.22
    end

Since the items are requested one at a time, a loop left with ``break`` does not calculate the following ones. An item cannot be ``null``, since ``null`` ends the loop. With two loop variables, the first one counts the items from 1.

An iterator is used up by the loop: a second loop over the same ``Frames`` would not find any item. For this reason, ``iterate`` and ``next`` are often combined. A class whose method ``iterate`` returns a new iterator can be gone through as many times as needed, and remains an ordinary class:

.. code:: phon

    class Excerpt
        field label = ""
        field start = 0.0
        field end_time = 0.0

        method init(label as String, start as Number, end_time as Number)
            this.label = label
            this.start = start
            this.end_time = end_time
        end

        method iterate()
            return Frames(this.start, this.end_time)
        end
    end

    var e = Excerpt("a", 1.20, 1.23)
    for t in e do
        print(t)                       # 1.2, 1.21, 1.22
    end

.. _reference-classes:

Values and references
---------------------

By default, an instance is copied when it is assigned to another variable (see :doc:`values_references`). To share it instead, declare the class with ``ref class``:

.. code:: phon

    ref class Speaker
        field code = ""
        field recordings = []
    end

    var a = Speaker()
    var b = a
    a.code = "s03"
    print(b.code)                      # s03

For a ``ref class``, the operator ``==`` tests whether two variables represent the same instance, and not whether their fields are equal. For an ordinary class, whose instances are values, ``==`` compares the fields: two instances of the same class are equal if all their fields are equal, and instances of different classes are never equal.

Since an instance of an ordinary class is copied when it is given to a function, a function that must modify it declares its parameter with ``ref`` (see :doc:`values_references`):

.. code:: phon

    function relabel(ref v as Vowel, label as String)
        v.label = label
    end

    var v = Vowel("e", 400, 2050)
    relabel(v, "ɛ")
    print(v.label)                     # ɛ

.. _type-hierarchy:

Inheritance
-----------

A class can be based on another one with the keyword ``is``. It then has all its fields, and can be used wherever the first one is expected:

.. code:: phon

    class Segment
        field label = ""
        field duration = 0.0
    end

    class Consonant is Segment
        field voiced = false
    end

    var c = Consonant()
    c.label = "b"
    print(c is Segment)                # true

A class has at most one base class. It inherits the methods of its base class, ``init`` included, which it can define again; a method defined again replaces the one of the base class, which cannot be called from it. It can also declare a field of its base class again, to give it another default value. A class declared without ``is`` is based on ``Object``, the type from which all the others derive, directly or indirectly: every value, ``null`` included, is an ``Object``. The types of the language and of the application form a hierarchy of the same kind. For example, ``Integer`` and ``Float`` are based on ``Real``, which is itself based on ``Number``, and ``Annotation`` and ``Sound`` are both based on ``Document``:

.. code:: phon

    print(c is Object)                 # true
    print(12 is Number)                # true
    print(12 is Float)                 # false

The operator ``is`` takes this hierarchy into account, and so does the type of a :doc:`parameter <functions>`: a parameter of type ``Number`` accepts an ``Integer``, and a parameter of type ``Segment`` accepts a ``Consonant``. If several versions of a function apply, the one whose types are the most specific is chosen.

A class can also be based on ``Error``, to create a new type of :doc:`error <errors>`. Apart from ``Object`` and ``Error``, the types of the language and of the application, such as ``Integer``, ``List`` or ``Sound``, cannot be base classes: their content is not made of fields, so that a class based on them would have none of it.
