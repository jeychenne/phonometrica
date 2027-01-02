.. _page-language:

Elements of the language
========================

This page describes the values that a script can contain, and the instructions that control its execution.

Variables
---------

A variable is created with the keyword ``var``, and its value can then be changed:

.. code:: phon

    var speaker = "s03"
    speaker = "s06"

    var n = 10
    n += 1       # same as n = n + 1
    print(n)     # 11

A name may contain letters, digits and the symbol ``_``, but cannot start with a digit. Uppercase and lowercase letters are different. If you use a variable that was not created, for example because of a typo, the script is not executed and an error
indicates the line. Likewise, an assignment such as ``n = 10`` does not create a variable in a script, and is an error if ``n`` does not exist. The console is the only exception: there, an assignment creates the variable, which is convenient to try something out.

Use ``const`` instead of ``var`` if the name must always designate the same value:

.. code:: phon

    const MAX_FORMANT = 5500

Assigning another value to a constant is an error, and so is passing it to a function that modifies its argument, such as ``append``. On the other hand, the items of a list or of a table that is stored in a constant can still be modified one at a time, as in ``VOWELS[1] = "e"``. The names of the predefined constants ``PI``, ``E``, ``nan`` and ``inf`` cannot be declared again.

A statement usually fits on one line. It can only continue on the next line inside brackets or parentheses, or after an operator. The body of a :ref:`function <page-functions>` follows the usual rule, even if the function is written inside parentheses.

Numbers
-------

There are two types of numbers: ``Integer`` (``12``, ``-3``) and ``Float`` (``3.14``, ``1.5e-3``). The decimal separator is always a period, and it must be followed by a digit. An underscore can make large numbers easier to read, as in ``1_000_000``.

Integers range from −140,737,488,355,328 to 140,737,488,355,327 (about 1.4 × 10\ :sup:`14`). A calculation whose result exceeds this range stops the script with the error *integer overflow*; floats do not have this limit.

.. code:: phon

    print(3 + 5 * 10)   # 53
    print(2 ^ 3)        # 8 (power)
    print(7 / 2)        # 3.5
    print(7 div 2)      # 3 (integer division)
    print(7 mod 2)      # 1 (remainder)

The operators ``/`` and ``^`` always give a ``Float``, even if both numbers are integers: ``6 / 2`` is the float 3. Since a float without decimals is displayed without a decimal point, ``print(6 / 2)`` displays ``3``: use ``is Integer`` if the type matters. A division by zero with ``/`` gives ``inf`` (infinity), or ``nan`` for ``0 / 0``. ``div`` and ``mod`` only accept integers. ``div`` rounds toward zero, and the result of ``mod`` has the sign of the first number: ``-7 div 2`` is -3, and ``-7 mod 2`` is -1.

``^`` has the highest priority, followed by ``*``, ``/``, ``div`` and ``mod``, then by ``+`` and ``-``. The minus sign of a negative number has a lower priority than ``^``, so that ``-2 ^ 2`` is -4. Use parentheses to change the order, as in ``(3 + 5) * 10``. The other operators come after the arithmetic ones, in the following order: ``&``, the comparisons (``==``, ``<``, …), ``not``, ``and`` and finally ``or``. For example, ``"n = " & n + 1`` adds 1 before joining the texts.

A measurement that failed, such as the pitch of a voiceless sound, is represented by the special value ``nan`` ("not a number"). The names ``nan`` and ``inf`` can also be used in a script, for example to initialize a variable, and ``-inf`` is negative infinity. Since ``nan`` is different from all values, including itself, use ``is_nan(x)`` and not ``x == nan`` to determine whether ``x`` is ``nan``. It has no order either: ``x < 1``, ``x <= 1``, ``x > 1`` and ``x >= 1`` are all false if ``x`` is ``nan``. As a consequence, ``not (x > 1)`` is true for a missing value, contrary to ``x <= 1``.

Text
----

A text is a ``String``. The operator ``&`` joins two values, and converts them into text if necessary. In double quotes, you can also insert any expression in braces:

.. code:: phon

    var vowel = "ɛ"
    var f1 = 542.3
    print("F1 of " & vowel & ": " & f1)
    print("F1 of {vowel}: {round(f1)} Hz")

The braces can contain any expression, including another text in double quotes, as in ``"code: {speaker["code"]}"``. The value is converted in the same way as with ``&``. By contrast, ``+`` never converts its operands: ``"F1 = " + 542`` is an error, since ``+`` adds numbers or joins two lists. ``&`` is the only operator that converts a value into text.

The two types of quotes have different properties:

- **Double quotes** interpret braces, and special characters that start with a backslash: ``\n`` (new line), ``\t`` (tab), ``\"`` (double quote), ``\'`` (single quote), ``\\`` (backslash) and ``\{`` (brace). The less frequent ``\r`` (carriage return), ``\v`` (vertical tab), ``\b`` (backspace), ``\f`` (form feed) and ``\a`` (bell) are also recognized. A backslash followed by any other character is an error.
- **Single quotes** keep the text as it is. Use them for :doc:`regular expressions </scripting/api/regex>` and Windows paths, for example ``'^[aeiou]$'`` or ``'C:\Corpus'``.

.. _windows-paths:

The reason for this advice is the backslash. Since Windows separates the folders of a path with a backslash, a path in double quotes is read as a series of special characters: in ``"C:\temp\new.csv"``, ``\t`` becomes a tab and ``\n`` a new line, so that the script looks for a file that does not exist, and ``"C:\Users"`` is an error, because ``\U`` is not a special character. In double quotes, each backslash must therefore be doubled, as in ``"C:\\Users\\Ana\\vowels.csv"``. This is correct, but harder to read than ``'C:\Users\Ana\vowels.csv'``. Regular expressions raise the same problem, since they contain backslashes and braces of their own, as in ``'\d{2}'``. A text in single quotes cannot contain braces to insert a value: use ``&`` instead, as in ``'C:\Corpus\' & name``.

A text in single or double quotes must end on the line where it starts. A text that contains several lines is written between three quotes:

.. code:: phon

    var message = """Dear participant,
    Please read the following sentences aloud."""

Three double quotes behave like double quotes (braces and backslashes are interpreted), whereas three single quotes (``'''...'''``) keep the text as it is. Inside, a quote that is not followed by two others is part of the text.

Characters are those that a reader would count: *é* and *한* each represent one character. Texts are encoded in UTF-8, and so must be script files. The following functions are frequently used; they are all described in the :doc:`reference </scripting/api/string>`:

.. code:: phon

    var word = "chapeau"
    print(len(word))              # 7
    print(slice(word, 1, 2))      # ch (characters 1 to 2)
    print(starts_with(word, "ch")) # true
    print(to_upper(word))         # CHAPEAU

    append(word, "x")             # modifies the variable
    print(word)                   # chapeaux

It must be noted that functions such as ``append``, ``replace`` and ``trim`` modify the variable itself, and do not return a new text.

Lists
-----

A ``List`` contains values in a given order. They are numbered from 1, and negative numbers count from the end:

.. code:: phon

    var vowels = ["i", "e", "a"]
    print(vowels[1])              # i
    print(vowels[-1])             # a

    vowels[2] = "ɛ"
    append(vowels, "u")
    print(len(vowels))            # 4
    print(contains(vowels, "u"))  # true

A list can be created from another one with the following notation, which selects and transforms its items:

.. code:: phon

    var durations = [0.082, 0.015, 0.104]
    var long_enough = [d * 1000 for d in durations if d > 0.03]
    print(long_enough)            # [82, 104]

Instead of the items of a list, the variable can go through numbers, as in a ``for`` loop:

.. code:: phon

    print([i * i for i = 1 to 5])           # [1, 4, 9, 16, 25]
    print([t for t = 0 to 1 step 0.25])     # [0, 0.25, 0.5, 0.75, 1]

See the :doc:`reference </scripting/api/list>` for the other functions, for example to sort a list.

.. _tables:

Tables
------

A ``Table`` associates *keys* with *values*, as a dictionary associates words with definitions:

.. code:: phon

    var speaker = { "code": "s03", "age": 15 }
    print(speaker["age"])         # 15
    speaker["gender"] = "male"
    print(contains(speaker, "gender")) # true

Tables are useful to count items:

.. code:: phon

    var counts = {}
    for vowel in ["a", "i", "a", "u", "a"] do
        if contains(counts, vowel) then
            counts[vowel] += 1
        else
            counts[vowel] = 1
        end
    end
    print(counts["a"])            # 3

**Keys.** A key is usually a text, but it can also be a number or a Boolean. Two numbers that are equal designate the same item: ``counts[2]`` and ``counts[2.0]`` are the same value. A list or a table can also serve as a key, but it is then compared by identity, and not by content: a list written again with the same items is a different key, so that texts and numbers are preferable.

**The period.** If a key is a simple name (letters, digits and underscores, starting with a letter), it can be written after a period: ``speaker.age`` is equivalent to ``speaker["age"]``, and ``speaker.age = 16`` modifies this item, or adds it if it does not exist. The period is suited to tables whose keys are known in advance, such as the options of a function, whereas square brackets are suited to keys that come from the data.

**Missing keys.** Reading a key that is not in the table is an error, which stops the script: ``speaker["language"]`` and ``speaker.language`` both cause the error *the table has no key "language"*. A misspelled key is thus noticed immediately. If a key may be missing, test it first with ``contains``, or read it with ``get``, which takes a default value as its last argument:

.. code:: phon

    print(get(speaker, "language", "unknown"))      # unknown

``counts[vowel] += 1`` also reads the previous value, so it fails for a vowel that is not in the table yet. This is why the example above calls ``contains`` first. With ``get``, the four lines of the condition can be replaced with ``counts[vowel] = get(counts, vowel, 0) + 1``.

Since the period reads a key, a table has no fields, unlike the objects of the application (see :ref:`api-reference`). Its properties are read with functions instead: ``len(speaker)`` is the number of items, and ``keys(speaker)`` and ``values(speaker)`` are the lists of its keys and of its values. ``speaker.keys`` would be the value of the key ``"keys"``.

**Order.** The items of a table are not in a particular order: it is neither the order in which they were written nor the alphabetical order, and it may change when items are added. The loop ``for key, value in counts do`` goes through the keys and the values, and ``for value in counts do`` through the values only. ``keys``, ``values`` and these loops list the items in the same order as each other, as long as the table is not modified. To process the items in a fixed order, sort the keys first:

.. code:: phon

    var counts = { "u": 1, "a": 3, "i": 1 }
    var vowels = keys(counts)
    sort(vowels)
    for vowel in vowels do
        print(vowel, counts[vowel])
    end

**Copies and comparison.** Like lists, tables are values: after ``var copy = counts``, modifying ``copy`` does not modify ``counts`` (see :doc:`values_references`). A table can contain other tables, which are modified in place: ``speaker["scores"]["F1"] = 512``. Two tables are equal if they have the same keys, associated with equal values, whatever the order of their items.

Other types
-----------

- ``Boolean``: ``true`` or ``false``.
- ``null``: the absence of a value. For example, ``get_sound`` returns ``null`` if the sound is not in the project.
- ``Array``: numbers in one or two dimensions, for calculations. ``@[1, 2; 3, 4]`` has two rows and two columns, and ``zeros(3, 5)`` creates an array of zeros. See the :doc:`reference </scripting/api/array>`.
- ``Set``: values without duplicates nor order, as in ``{"a", "i", "u"}`` (see below).
- The types of the application, such as ``Annotation``, ``Sound``, ``Dataset`` and ``Concordance``.

The operator ``is`` tests the type of a value:

.. code:: phon

    print("a" is String)          # true
    print(12 is Number)           # true: Integer and Float are types of Number
    print(12 is Object)           # true: every value is an Object

All the types, those of the language as well as the classes that you define, derive from ``Object``, directly or indirectly (see :ref:`type-hierarchy`). A type is itself a value, which can be displayed or stored in a variable: ``print(String)`` displays *String*, and after ``var t = Integer``, ``12 is t`` is true. If the name after ``is`` does not refer to a type, the test raises an error. Avoid giving a variable or a parameter the name of a type, which would then refer to the variable.

The operator ``cast`` checks the type of a value: ``cast x as Number`` is ``x`` itself if it is a number, and causes an error otherwise, ``null`` included. It does not convert anything. To convert a value, use ``to_int``, ``to_float`` or ``to_string``.

A set keeps one copy of each value. Since ``{}`` is an empty table, an empty set is created with ``Set()``, and ``Set(list)`` makes a set from the items of a list:

.. code:: phon

    var seen = Set()
    for label in ["a", "i", "a", "u"] do
        insert(seen, label)            # no effect if the label is already there
    end
    print(len(seen))                   # 3
    print(contains(seen, "i"))         # true
    remove(seen, "i")

``is_empty`` and ``clear`` also apply to sets, and ``unite``, ``intersect`` and ``subtract`` combine two sets, and ``is_subset`` compares them (see the :ref:`reference <sets>`). A set has no positions: to sort its values, copy them into a list with ``[x for x in seen]``.

.. _blocks:

Blocks
------

The instructions of a script are executed one after the other, from top to bottom. The conditions and the loops described below change this order: they apply to a group of instructions, called a *block*, which is executed only in some cases, or several times. A block starts after a keyword such as ``then`` or ``do``, and the keyword ``end`` indicates where it stops:

.. code:: phon

    for vowel in ["i", "a", "u"] do
        print(vowel)
        print("---")
    end
    print("finished")

The two lines between ``do`` and ``end`` form the block of the loop, and are executed for each vowel. The last line comes after ``end``: it does not belong to the loop, and is executed only once.

A block can itself contain conditions and loops, which have their own block. Each ``end`` closes the last block that is still open:

.. code:: phon

    for speaker in ["s01", "s02"] do
        for vowel in ["i", "a", "u"] do
            if vowel != "i" then
                print("{speaker}: {vowel}")
            end                          # end of the condition
        end                              # end of the loop on the vowels
        print("{speaker} is done")
    end                                  # end of the loop on the speakers

The same keyword closes all the constructions that contain instructions: ``if``, ``for`` and ``while``, but also :ref:`functions <page-functions>`, :doc:`classes <classes>` and the :ref:`handling of errors <page-errors>`. The only exception is the ``repeat`` loop, which is closed by ``until`` and its condition.

The spaces at the beginning of the lines have no effect on the execution, contrary to Python: only the keywords determine the limits of a block. It is nevertheless strongly recommended to indent the content of each block, as in these examples, since the structure of the script is then visible at a glance. The script editor does it for you, and adds ``end`` when you press ``Enter`` after the first line of a block. If an ``end`` is missing, the script is not executed, and the error indicates which block is probably not closed.

Conditions
----------

The keyword ``if`` executes a block only if a condition is true. ``elsif`` and ``else`` are optional. Each of them closes the block that precedes it and starts another one, so that a single ``end`` is needed, after the last block:

.. code:: phon

    var duration = 0.12

    if duration < 0.05 then
        print("short")
    elsif duration < 0.15 then
        print("medium")
    else
        print("long")
    end

Conditions can contain the following operators:

.. list-table::
   :header-rows: 1
   :widths: 35 65

   * - Operator
     - Meaning
   * - ``==``, ``!=``
     - Equal, different. Numbers are compared by value (``2 == 2.0``), lists, tables, sets and arrays by their elements (``[2.0] == [2]``), and instances by their fields (see :ref:`reference-classes`). Values of different types are simply different: ``"2" == 2`` is false. Nested values are compared down to 1000 levels; a comparison that would go deeper is an error
   * - ``<``, ``<=``, ``>``, ``>=``
     - Comparison of two numbers or of two texts. Texts are compared character by character according to their Unicode code, and not in alphabetical order: uppercase letters come before lowercase letters, and accented letters after all of them (``"B" < "a"`` and ``"f" < "é"`` are true). Comparing values of different types, such as a number and a text, or ``null``, is an error
   * - ``and``, ``or``, ``not``
     - Combination of conditions, for example ``duration > 0.05 and label != ""``

Only ``false`` and ``null`` are false. Contrary to other languages, ``0``, an empty text and an empty list are true: write ``if not is_empty(label) then``, for example.

The operands of an operator, the arguments of a function and the items of a list are evaluated from left to right, and each of them keeps the value that it had at that point: in ``x + f()``, the sum uses the value of ``x`` before the call, even if ``f`` modifies this variable.

``and`` and ``or`` only evaluate their second operand if necessary: in ``x > 0 and f(x)``, ``f`` is not called if ``x`` is not positive. Their result is one of their operands, and not necessarily a Boolean: ``a or b`` gives ``a`` if it is true, and ``b`` otherwise. This provides a default value for a result that may be ``null``, as in ``var gender = get_property(annot, "Gender") or "unknown"``. In a table, on the other hand, reading a missing key is an error: use ``get(speaker, "gender", "unknown")`` instead.

If a function returns ``null`` when it finds nothing, you can create the variable in the condition itself. It is available in this branch only, and not in the following ones, but an ``elsif`` can create its own variable:

.. code:: phon

    var label = "a1"
    if var m = match(Regex('^([a-z]+)([0-9])$'), label) then
        print("vowel: {get_group(m, 1)}, stress: {get_group(m, 2)}")
    elsif var n = match(Regex('^[0-9]+$'), label) then
        print("number: {get_group(n, 0)}")
    end

Only ``var`` can be used in a condition: ``const``, ``local`` and ``global`` are refused. The variable exists once its value is calculated: in ``if var label = clean(label) then``, the argument of ``clean`` is the variable ``label`` that already exists, and the new one hides it in the branch.

Finally, a condition can also provide a value:

.. code:: phon

    var gender = "f"
    var max_formant = if gender == "f" then 5500 else 5000 end

Loops
-----

A ``for`` loop goes through the items of a list, a table, a set, a text or an array in one dimension. With two variables, the first one is the position of the item, or its key in the case of a table:

.. code:: phon

    for vowel in ["i", "a", "u"] do
        print(vowel)
    end

    for i, vowel in ["i", "a", "u"] do
        print("{i}: {vowel}")
    end

The loop variable is created by the loop, without ``var``, and only exists inside it. A ``for`` loop can also count between two numbers, which are both included. The optional keyword ``step`` indicates the increment:

.. code:: phon

    for i = 1 to 3 do
        print(i)             # 1, 2, 3
    end

    for i = 10 to 1 step -3 do
        print(i)             # 10, 7, 4, 1
    end

The bounds are calculated once, before the first iteration, and the step can be a float (``step 0.25``). If the step goes in the wrong direction, as in ``for i = 1 to 10 step -1``, the loop is not executed at all.

With floats, the first value is the start itself, and each of the following ones is obtained by adding the step to the previous one. Since most decimal fractions are not represented exactly, the last value may be slightly off, or missing: ``for x = 0 to 0.3 step 0.1`` gives 0, 0.1 and 0.2 only, because the next value is 0.30000000000000004, which is beyond the end. To obtain a given number of values, it is safer to count with integers and to calculate each value, as in ``for i = 0 to 3 do`` followed by ``var x = i / 10``. A step that is too small to change the variable, as in ``for x = 1.0 to 2.0 step 1e-20``, is an error, since the loop would never end. A step of zero is an error for the same reason, and so is a bound or a step that is ``nan``, since a missing value cannot be compared with a number: the message indicates the value at fault, as in *'for' end must not be nan*. If such a value is possible, test it with ``is_nan`` before the loop.

A ``while`` loop continues as long as a condition is true. It can create a variable too, for example to read a file until the last line:

.. code:: phon

    var file = File("/home/ana/words.txt")
    while var line = read_line(file) do
        print(line)
    end

The variable is calculated again before each iteration, including after ``continue``, and the loop stops when its value is ``null`` or ``false``. This only works with a function that returns ``null`` at the end, as ``read_line`` does: an empty text or ``0`` would not stop the loop, since they are true.

A ``repeat`` loop is executed at least once, since its condition is at the end:

.. code:: phon

    var n = 1
    repeat
        n = n * 2
    until n > 100
    print(n)                 # 128

In any loop, ``continue`` goes directly to the next item, and ``break`` leaves the loop:

.. code:: phon

    for label in ["a", "", "i", "STOP", "u"] do
        if is_empty(label) then
            continue
        end
        if label == "STOP" then
            break
        end
        print(label)         # a, i
    end

.. _variable-scope:

Scope of variables
------------------

The rules depend on the place where a variable is created.

**Inside a function**, a variable only exists until the end of the :ref:`block <blocks>` in which it is created (that of the function itself, of a loop or of a branch of a condition). A variable created in an inner block hides a variable of the same name until the end of this block:

.. code:: phon

    function demo()
        var label = "outer"
        if true then
            var label = "inner"
            print(label)     # inner
        end
        print(label)         # outer
    end

It follows that a variable created in the block of a ``repeat`` loop cannot be used in the condition that comes after ``until``: create it before the loop.

A variable exists once its first value is calculated. In ``var label = label & "!"``, written in an inner block or in a function, the second ``label`` therefore refers to the variable that the new one is about to hide, whether it belongs to an outer block, to the function or to the script; if there is none, the name is unknown and the script is not executed. The only exception is a function stored in a variable, which can call itself by this name, as in ``var fact = function(n) ... fact(n - 1) ... end``.

**Outside any function**, ``var`` and ``const`` create a variable of the script, which exists until the end of the script, even if it is created inside a loop or a condition. A second ``var`` with the same name designates the same variable, and does not hide it:

.. code:: phon

    for duration in [0.1, 0.2] do
        var last = duration
    end
    print(last)              # 0.2

To keep scripts easy to read, it is nevertheless better to create such variables before the loop. The loop variables of ``for`` and the variables created in a condition are the exception: they only exist inside their loop or their branch, wherever they are.

The functions of a script can read and modify its variables without declaring them. A name is searched for first among the variables of the function, then in the functions that contain it (see :ref:`closures`), then among the variables of the script, and finally among the global variables (see :doc:`modules`).
