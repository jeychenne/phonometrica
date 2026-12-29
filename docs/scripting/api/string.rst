Text
====

This page describes the functions that apply to texts, i.e. to the type ``String``. The notation of texts, with single or double quotes, is explained in :doc:`/scripting/tutorial/language`.

Characters are numbered from 1, and negative numbers count from the end. A character is a symbol that a reader would count as such, even if it is encoded as a letter followed by a diacritic.

.. note::

   Some functions modify their first argument, which must then be a variable, and do not return anything. Their description starts with the mention *Modifies the text*.


Information
-----------

.. function:: len(string as String)

Returns the number of characters.

.. code:: phon

    print(len("été"))          # 3
    print(len("안녕하세요"))      # 5

------------

.. function:: is_empty(string as String)

Returns ``true`` if the text is empty.

------------

.. function:: contains(string as String, substring as String)

Returns ``true`` if the text contains ``substring``.

------------

.. function:: starts_with(string as String, prefix as String)
              ends_with(string as String, suffix as String)

Return ``true`` if the text starts or ends with another one.

------------

.. function:: find(string as String, substring as String [, pos as Integer])

Returns the position of ``substring``, or 0 if it is not found. The search starts at the position ``pos``, or at the beginning.

.. code:: phon

    print(find("banana", "an"))       # 2
    print(find("banana", "an", 3))    # 4

------------

.. function:: find_back(string as String, substring as String [, pos as Integer])

Returns the position of the last occurrence of ``substring``, or 0 if it is not found. If ``pos`` is given, the occurrences that start after this position are ignored.

.. code:: phon

    print(find_back("banana", "an"))       # 4
    print(find_back("banana", "an", 3))    # 2

------------

.. function:: count(string as String, substring as String)

Returns the number of occurrences of ``substring``, which do not overlap.


Extraction
----------

.. function:: char(string as String, pos as Integer)

Returns a character: ``char("chat", 2)`` is *h*, and ``char("chat", -1)`` is *t*.

------------

.. function:: left(string as String, n as Integer)
              right(string as String, n as Integer)

Return the first or the last ``n`` characters.

------------

.. function:: slice(string as String, from as Integer [, to as Integer])

Returns the characters between two positions, both of which are included. Without ``to``, the result extends to the end. A negative position counts from the end, as everywhere else. The result is empty if ``to`` comes before ``from``, and a position beyond one end of the text stands for this end.

.. code:: phon

    print(slice("s03m15m1", 1, 3))    # s03
    print(slice("s03m15m1", 4))       # m15m1
    print(slice("s03m15m1", 4, -3))   # m15

------------

.. function:: split(string as String, separator)

Divides a text into a ``List``. The separator is a ``String`` or a ``Regex``. If there are two consecutive separators, the list contains an empty text.

.. code:: phon

    print(split("a,b,c", ","))                      # [a, b, c]
    print(split("le  petit chat", Regex('\s+')))    # [le, petit, chat]

The opposite operation is :func:`join`: joining the pieces with the same separator always gives the original text back.

The separator is searched for as it is written, like the text of :func:`count` and :func:`replace`, and it may be a part of a character. If a letter is followed by a combining diacritic, for instance, the letter alone is found, and the diacritic stays at the beginning of the next piece. Similarly, a file created on Windows ends its lines with a carriage return and a line feed, which count as one character: ``split(text, "\n")`` leaves the carriage return at the end of each line. Use ``"\r\n"`` as the separator for such a text, or remove the carriage returns with :func:`trim`.


Modification
------------

.. function:: append(ref string as String, suffix as String)
              prepend(ref string as String, prefix as String)

*Modifies the text.* Add another text at the end or at the beginning.

------------

.. function:: replace(ref string as String, old as String, new as String)
              replace(ref string as String, regex as Regex, replacement as String)

*Modifies the text.* Replaces all the occurrences of a text, or of a :doc:`regular expression <regex>`. In the latter case, ``$1`` to ``$9`` represent the groups of the expression in the replacement, and ``$0`` the whole occurrence. Write the
replacement between single quotes.

.. code:: phon

    var label = "a:ba:"
    replace(label, ":", "ː")
    print(label)                                     # aːbaː

    var date = "2026-12-19"
    replace(date, Regex('(\d+)-(\d+)-(\d+)'), '$3/$2/$1')
    print(date)                                      # 19/12/2026

------------

.. function:: remove(ref string as String, substring as String)

*Modifies the text.* Removes all the occurrences of ``substring``.

------------

.. function:: trim(ref string as String)
              ltrim(ref string as String)
              rtrim(ref string as String)

*Modifies the text.* Remove the spaces, tabs and new lines at both ends, on the left or on the right.

.. code:: phon

    var label = "  chat "
    trim(label)
    print("[{label}]")                               # [chat]

------------

.. function:: reverse(ref string as String)

*Modifies the text.* Reverses the order of the characters.

------------

.. function:: to_lower(string as String)
              to_upper(string as String)

Return the text in lowercase or in uppercase letters. The original is not modified.


Conversion
----------

.. function:: to_string(x [, ndigits as Integer])

Converts a value into text. For a number, ``ndigits`` is the number of decimals: ``to_string(3.14159, 2)`` is *3.14*.
A value that is nested more than 1000 levels deep (a list in a list, and so on) cannot be converted: the conversion is an error,
as it is with ``print``, ``&`` and ``join``.

------------

.. function:: to_float(x)

Converts a text into a number, for example ``to_float("3.5")``. An error occurs if the text is empty or does not represent a number.

------------

.. function:: to_int(x)

Converts a text, or a number with decimals, into an integer. The decimals are removed: ``to_int(3.9)`` is 3. To round a number, use :func:`round` first. An error occurs if the text is empty or does not represent an integer, or if the number is outside the range of integers (see :doc:`../tutorial/language`).
