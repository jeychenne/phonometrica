.. _page-functions:

Functions
=========

A function is a block of code that has a name and can be used several times. This page explains how to create your own functions.

Creation
--------

The following function calculates the duration of an event. Its *parameters* are between parentheses, and ``return`` indicates its result:

.. code:: phon

    function get_event_duration(annot, layer, i)
        return get_event_end(annot, layer, i) - get_event_start(annot, layer, i)
    end

Once it has been defined, it is used like any other function:

.. code:: phon

    var annot = get_annotations()[1]
    print(get_event_duration(annot, "phoneme", 6))

A function without ``return`` provides the value ``null``. Contrary to R, the value of the last line is not returned: a function whose last line is ``x * 2`` also provides ``null``.

.. _funcparam:

Types of the parameters
-----------------------

You can indicate the type of each parameter with the keyword ``as``. If the function is then used with a value of another type, Phonometrica displays an error immediately, instead of an obscure one later:

.. code:: phon

    function normalize(value as Number, mean as Number, sd as Number)
        return (value - mean) / sd
    end

    print(normalize(550, 500, 50))     # 1

Here, ``normalize("550", 500, 50)`` would cause the error *function 'normalize' cannot be called with (String, Integer, Integer)*: the types in parentheses are those of the arguments. A parameter without a type is of type ``Object``, the base of all the types, and therefore accepts all the values. We recommend indicating the types in the scripts that you share.

It must be noted that ``null`` is only accepted by a parameter without a type. ``normalize(null, 500, 50)`` therefore causes the same error, which frequently reveals that another function returned ``null``, for example because a file or a layer was not found.

The types are checked in the same way in a function that is local to a :doc:`module <modules>`, defined inside another function, or :ref:`without a name <closures>`. Since such a function cannot have several versions, the error indicates the parameter: *argument 'value' of 'normalize' expects Number, not String*.

The type of a parameter also accepts more specific types, which are based on it (see :ref:`the hierarchy of types <type-hierarchy>`): for example, a parameter of type ``Number`` accepts an ``Integer`` or a ``Float``, and a parameter of type ``Document`` accepts an ``Annotation`` or a ``Sound``.

.. _named_arguments:

Options
-------

A parameter with a default value is an option. It must come after the other parameters, and is always given by its name:

.. code:: phon

    function format_duration(duration as Number, unit as String = "ms", digits as Integer = 0)
        var value = if unit == "ms" then duration * 1000 else duration end
        return "{to_string(value, digits)} {unit}"
    end

    print(format_duration(0.0824))                           # 82 ms
    print(format_duration(0.0824, digits = 1))               # 82.4 ms
    print(format_duration(0.0824, unit = "s", digits = 3))   # 0.082 s

An option can only be given by its name: ``format_duration(0.0824, "s")`` is an error, since the function has a single parameter without default value. Similarly, a name that is not an option of the function causes the error *no such option*, and once an argument has been given by its name, the following ones must be named too. Options play no role in the choice between :ref:`several versions <function-overloading>` of a function: the version is chosen according to the other arguments, and its options are then filled in. The type of an option is checked when the function is called, for the value given by the caller as well as for the default value: ``format_duration(0.0824, unit = 3)`` causes the error *option 'unit' expects String, not Integer*. As with a field, ``null`` is also accepted, which is a convenient default value for an option that is not always needed, as in ``label as String = null``.

Options in a table
------------------

The functions of Phonometrica receive their options in another way: they gather them in a table, which is their last argument. Their options can therefore be given by name, as above, or directly as a table, which is convenient if you use the same options several times. The following two calls are equivalent:

.. code:: phon

    var sound = get_sounds()[1]
    var f0 = get_mean_pitch(sound, 1, 12.5, 12.7, min_pitch = 80, max_pitch = 400)

    var settings = { "min_pitch": 80, "max_pitch": 400 }
    var f0_again = get_mean_pitch(sound, 1, 12.5, 12.7, settings)

Your own functions can receive their options in the same way, with a last parameter of type ``Table``. If no version of the function applies to the arguments given without a name, the arguments given by name are gathered in a table, which is passed as the last argument. The function then reads the options in this table, and provides their default values itself:

.. code:: phon

    function describe_vowel(label as String, options as Table)
        var unit = options["unit"] or "Hz"
        var system = options["system"] or "IPA"
        return "{label} ({system}, {unit})"
    end

    print(describe_vowel("a", unit = "Bark"))            # a (IPA, Bark)
    print(describe_vowel("a", { "unit": "Bark" }))       # a (IPA, Bark)
    print(describe_vowel("a", {}))                       # a (IPA, Hz)

A parameter with a default value and an option read from a table are therefore not equivalent, and the choice between them determines the ways in which the function can be called:

.. list-table::
   :header-rows: 1
   :widths: 30 35 35

   * -
     - Parameters with a default value
     - Parameter of type ``Table``
   * - Options given by name
     - Yes
     - Yes
   * - Options given as a table
     - No
     - Yes
   * - Call without options
     - ``format_duration(0.0824)``
     - ``describe_vowel("a", {})``: the table is required
   * - Name that is not an option
     - Error *no such option*
     - Accepted and stored in the table
   * - Default values
     - In the declaration
     - In the body of the function

For your own functions, prefer parameters with default values: the declaration shows the options and their default values, and a misspelled name causes an error instead of being silently ignored. A parameter of type ``Table`` is useful when the function passes its options on to a function of Phonometrica, since it then does not need to know them:

.. code:: phon

    function mean_f0(sound as Sound, t1 as Number, t2 as Number, options as Table)
        return get_mean_pitch(sound, 1, t1, t2, options)
    end

    var f0 = mean_f0(sound, 12.5, 12.7, min_pitch = 80, max_pitch = 400)

Modification of an argument
---------------------------

A function works on a copy of the numbers, texts, lists and tables that it receives, so it cannot modify the variables of the caller by accident. If its purpose is precisely to modify a variable, use the keyword ``ref``:

.. code:: phon

    function add_label(ref labels as List, label as String)
        if not is_empty(label) then
            append(labels, label)
        end
    end

    var labels = ["a"]
    add_label(labels, "i")
    print(labels)                      # [a, i]

See :doc:`values_references` for more details.

.. _function-overloading:

Several versions of a function
------------------------------

Several functions can have the same name if their parameters have different types, or if their number is different. Phonometrica chooses the version that corresponds to the arguments:

.. code:: phon

    function describe(x as Number)
        return "the number {x}"
    end

    function describe(x as List)
        return "a list of {len(x)} items"
    end

    print(describe(12))                # the number 12
    print(describe(["a", "i"]))        # a list of 2 items

This principle, which is called *multiple dispatch*, is used by many functions of Phonometrica: ``save``, for example, accepts an annotation, a dataset or a query.

A version applies if it has as many parameters as there are arguments (options aside), and if the type of each argument is the type of the parameter or is based on it. If several versions apply, the one whose types are the most specific is chosen: a version for ``Integer`` is preferred to a version for ``Number``. If none applies, the error is *function 'describe' cannot be called with ...*, followed by the types of the arguments.

Two versions that would be equally appropriate for the same arguments, such as ``f(x as Integer, y as Number)`` and ``f(x as Number, y as Integer)`` for ``f(1, 2)``, cause the error *ambiguous definition* as soon as the second one is defined, before any call. To solve the problem, first define a version whose types correspond exactly to this case (here, ``f(x as Integer, y as Integer)``), then the two others. A version whose parameters have the same types as an earlier one replaces it.

.. _closures:

Functions as values
-------------------

A function can be stored in a variable or given to another function. A short one can be written with an arrow ``->``, which separates its parameter from its result:

.. code:: phon

    var to_ms = x -> x * 1000
    print(to_ms(0.082))                # 82

The arrow notation always takes exactly one parameter, and its result is a single expression. If the function contains several lines, or a different number of parameters, use the keyword ``function`` without a name. The following example sorts labels by decreasing length:

.. code:: phon

    var labels = ["a", "ɑ̃ː", "iː"]
    sort(labels, function(a, b)
        return len(a) > len(b)
    end)

A function that is defined inside another one can use the variables of the latter, even after its execution. This type of function is called a *closure*:

.. code:: phon

    function make_counter()
        var n = 0
        return function()
            n += 1
            return n
        end
    end

    var next_number = make_counter()
    print(next_number())               # 1
    print(next_number())               # 2

Each call of ``make_counter`` creates a new variable ``n``, so that two counters are independent. A closure uses the variable itself, and not a copy of its value at the time the closure was created: it sees the later modifications of the variable. As a consequence, the functions created in the body of a ``for`` loop all share the loop variable, and see its last value:

.. code:: phon

    var functions = []
    for i = 1 to 3 do
        append(functions, function()
            return i
        end)
    end
    print(functions[1]())              # 3, not 1

To give each function its own value, create it in a separate function that receives this value as a parameter:

.. code:: phon

    function make_getter(value)
        return function()
            return value
        end
    end

    var getters = []
    for i = 1 to 3 do
        append(getters, make_getter(i))
    end
    print(getters[1]())                # 1

A function that is defined with a name inside another function can only be called inside the latter. At the top level of a script, by contrast, a named function is public, can have several versions, and is visible in the scripts that import yours (see :doc:`modules`). A function stored in a variable is an ordinary value: assigning another function to the variable replaces the first one instead of adding a version.
