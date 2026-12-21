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

``Vowel()`` creates an *instance* of the class, whose fields have the default values. By convention, the name of a class starts with an uppercase letter. A field without default value is ``null``. The default value is calculated again for each instance, so that two instances never share the list of a field such as ``field labels = []``.

An instance only has the fields declared by its class: ``v.duration = 0.1`` causes the error *'Vowel' has no field 'duration'*. Unlike a table, an instance therefore cannot lose a field or gain one by mistake. ``print(v)`` displays ``<Vowel>``, unless the class defines the method ``to_string`` (see below).

You can indicate the type of a field, as in ``field f1 as Number = 0``. The field then only accepts values of this type (or of a type based on it) and ``null``: ``v.f1 = "high"`` causes the error *field 'f1' of 'Vowel' expects Number, not String*. As for parameters, prefer ``Number`` to ``Float`` for a field that may receive an integer.

Initialization
--------------

To provide the values when you create an instance, define the method ``init``. The instance is called ``this`` in a method:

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

``Vowel()`` without arguments is then no longer possible, unless you add a second method ``init`` without parameters. When ``init`` starts, the fields already have their default values. ``init`` cannot return a value, since the result of ``Vowel(...)`` is always the new instance; ``return`` alone leaves ``init`` early.

The method ``to_string`` determines the text that represents the instance. It is used by ``print``, in braces, by ``&`` and by the function ``to_string``.

Functions
---------

The operations on a class are ordinary :doc:`functions <functions>`, which are defined outside the class. The type of the parameter guarantees that they receive a vowel:

.. code:: phon

    function distance(a as Vowel, b as Vowel)
        return sqrt((a.f1 - b.f1) ^ 2 + (a.f2 - b.f2) ^ 2)
    end

    print(distance(Vowel("i", 280, 2250), Vowel("e", 400, 2050)))

Two methods have a special role, and are the only ones to define inside a class:

.. list-table::
   :header-rows: 1
   :widths: 35 65

   * - Method
     - Use
   * - ``init``
     - Initializes a new instance
   * - ``to_string``
     - Converts an instance to text

An instance cannot be indexed with square brackets nor used in a ``for`` loop: store the items in a field, and go through this field instead.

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

A class has at most one base class. It inherits the methods ``init`` and ``to_string`` of its base class, which it can define again. It can also declare a field of its base class again, to give it another default value. A class declared without ``is`` is based on ``Object``, the type from which all the others derive, directly or indirectly: every value, ``null`` included, is an ``Object``. The types of the language and of the application form a hierarchy of the same kind. For example, ``Integer`` and ``Float`` are based on ``Real``, which is itself based on ``Number``, and ``Annotation`` and ``Sound`` are both based on ``Document``:

.. code:: phon

    print(c is Object)                 # true
    print(12 is Number)                # true
    print(12 is Float)                 # false

The operator ``is`` takes this hierarchy into account, and so does the type of a :doc:`parameter <functions>`: a parameter of type ``Number`` accepts an ``Integer``, and a parameter of type ``Segment`` accepts a ``Consonant``. If several versions of a function apply, the one whose types are the most specific is chosen.

A class can also be based on ``Error``, to create a new type of :doc:`error <errors>`. Apart from ``Object`` and ``Error``, the types of the language and of the application, such as ``Integer``, ``List`` or ``Sound``, cannot be base classes: their content is not made of fields, so that a class based on them would have none of it.
