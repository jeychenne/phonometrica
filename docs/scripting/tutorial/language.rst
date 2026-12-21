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
indicates the line.

Use ``const`` instead of ``var`` if the value must not change:

.. code:: phon

    const MAX_FORMANT = 5500

A statement usually fits on one line. It can only continue on the next line inside brackets or parentheses, or after an operator. The body of a :ref:`function <page-functions>` follows the usual rule, even if the function is written inside parentheses.

Numbers
-------

There are two types of numbers: ``Integer`` (``12``, ``-3``) and ``Float`` (``3.14``, ``1.5e-3``). The decimal separator is always a period, and it must be followed by a digit. An underscore can make large numbers easier to read, as in ``1_000_000``.

.. code:: phon

    print(3 + 5 * 10)   # 53
    print(2 ^ 3)        # 8 (power)
    print(7 / 2)        # 3.5
    print(7 div 2)      # 3 (integer division)
    print(7 mod 2)      # 1 (remainder)

A measurement that failed, such as the pitch of a voiceless sound, is represented by the special value ``nan`` ("not a number").

Text
----

A text is a ``String``. The operator ``&`` joins two values, and converts numbers into text if necessary. In double quotes, you can also insert any expression in braces:

.. code:: phon

    var vowel = "ɛ"
    var f1 = 542.3
    print("F1 of " & vowel & ": " & f1)
    print("F1 of {vowel}: {round(f1)} Hz")

The two types of quotes have different properties:

- **Double quotes** interpret braces, and special characters that start with a backslash: ``\n`` (new line), ``\t`` (tab), ``\"`` (quote), ``\\`` (backslash) and ``\{`` (brace).
- **Single quotes** keep the text as it is. Use them for :doc:`regular expressions </scripting/api/regex>` and Windows paths, for example ``'^[aeiou]$'`` or ``'C:\Corpus'``.

.. _windows-paths:

The reason for this advice is the backslash. Since Windows separates the folders of a path with a backslash, a path in double quotes is read as a series of special characters: in ``"C:\temp\new.csv"``, ``\t`` becomes a tab and ``\n`` a new line, so that the script looks for a file that does not exist, and ``"C:\Users"`` is an error, because ``\U`` is not a special character. In double quotes, each backslash must therefore be doubled, as in ``"C:\\Users\\Ana\\vowels.csv"``. This is correct, but harder to read than ``'C:\Users\Ana\vowels.csv'``. Regular expressions raise the same problem, since they contain backslashes and braces of their own, as in ``'\d{2}'``. A text in single quotes cannot contain braces to insert a value: use ``&`` instead, as in ``'C:\Corpus\' & name``.

A text that contains several lines is written between three quotes:

.. code:: phon

    var message = """Dear participant,
    Please read the following sentences aloud."""

Characters are those that a reader would count: *é* and *한* each represent one character. The following functions are frequently used; they are all described in the :doc:`reference </scripting/api/string>`:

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

See the :doc:`reference </scripting/api/list>` for the other functions, for example to sort a list.

Tables
------

A ``Table`` associates *keys* with *values*, as a dictionary associates words with definitions:

.. code:: phon

    var speaker = { "code": "s03", "age": 15 }
    print(speaker["age"])         # 15
    speaker["sex"] = "male"
    print(contains(speaker, "sex")) # true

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

The items of a table are not in a particular order. To process them in alphabetical order, sort the keys first:

.. code:: phon

    var counts = { "u": 1, "a": 3, "i": 1 }
    var vowels = keys(counts)
    sort(vowels)
    for vowel in vowels do
        print(vowel, counts[vowel])
    end

Other types
-----------

- ``Boolean``: ``true`` or ``false``.
- ``null``: the absence of a value. For example, ``get_sound`` returns ``null`` if the sound is not in the project.
- ``Array``: numbers in one or two dimensions, for calculations. ``@[1, 2; 3, 4]`` has two rows and two columns, and ``zeros(3, 5)`` creates an array of zeros. See the :doc:`reference </scripting/api/array>`.
- ``Set``: values without duplicates nor order, as in ``{"a", "i", "u"}``.
- The types of the application, such as ``Annotation``, ``Sound``, ``Dataset`` and ``Concordance``.

The operator ``is`` tests the type of a value:

.. code:: phon

    print("a" is String)          # true
    print(12 is Number)           # true: Integer and Float are types of Number
    print(12 is Object)           # true: every value is an Object

The types form a hierarchy, whose root is ``Object`` (see :ref:`type-hierarchy`).

Conditions
----------

The keyword ``if`` executes some lines only if a condition is true. ``elsif`` and ``else`` are optional:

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
     - Equal, different. Numbers are compared by value (``2 == 2.0``), lists, tables, sets and arrays by their elements (``[2.0] == [2]``), and instances by their fields (see :ref:`reference-classes`)
   * - ``<``, ``<=``, ``>``, ``>=``
     - Comparison of numbers, or alphabetical order
   * - ``and``, ``or``, ``not``
     - Combination of conditions, for example ``duration > 0.05 and label != ""``

Only ``false`` and ``null`` are false. Contrary to other languages, ``0``, an empty text and an empty list are true: write ``if not is_empty(label) then``, for example.

If a function returns ``null`` when it finds nothing, you can create the variable in the condition itself. It is available in this branch only:

.. code:: phon

    if var m = match(Regex('^([a-z]+)([0-9])$'), "a1") then
        print("vowel: {group(m, 1)}, stress: {group(m, 2)}")
    end

Finally, a condition can also provide a value:

.. code:: phon

    var sex = "f"
    var max_formant = if sex == "f" then 5500 else 5000 end

Loops
-----

A ``for`` loop goes through the items of a list, a table, a set or a text. With two variables, the first one is the position of the item, or its key in the case of a table:

.. code:: phon

    for vowel in ["i", "a", "u"] do
        print(vowel)
    end

    for i, vowel in ["i", "a", "u"] do
        print("{i}: {vowel}")
    end

It can also count between two numbers, which are both included. The optional keyword ``step`` indicates the increment:

.. code:: phon

    for i = 1 to 3 do
        print(i)             # 1, 2, 3
    end

    for i = 10 to 1 step -3 do
        print(i)             # 10, 7, 4, 1
    end

A ``while`` loop continues as long as a condition is true. It can create a variable too, for example to read a file until the last line:

.. code:: phon

    var file = File("/home/ana/words.txt")
    while var line = read_line(file) do
        print(line)
    end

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

A variable that is created inside a block (a loop, a condition or a function) only exists until the end of this block. If you need a value after a loop, create the variable before it:

.. code:: phon

    var total = 0
    for duration in [0.1, 0.2] do
        total += duration
    end
    print(total)

The variables created at the beginning of a line, outside any block, exist until the end of the script, and the functions of the script can also use them.
