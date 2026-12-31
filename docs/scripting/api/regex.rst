Regular expressions
===================

A *regular expression* is a pattern that represents several texts. For example, ``petite?s?`` represents *petit*, *petite*, *petits* and *petites*. Regular expressions can be used in :ref:`queries <queries>`, in coding protocols and in scripts.

The syntax is that of the library PCRE, which is similar to that of most programming languages.


Syntax
------

Letters and digits represent themselves. The other elements are the following:

.. list-table::
   :header-rows: 1
   :widths: 20 45 35

   * - Symbol
     - Meaning
     - Example
   * - ``.``
     - Any character
     - ``p.t``: *pat*, *pit*, *p7t*
   * - ``[aiu]``
     - One of these characters
     - ``p[ai]t``: *pat*, *pit*
   * - ``[^aiu]``
     - Any character except these
     - ``[^0-9]``: anything but a digit
   * - ``[a-z]``
     - One character in this range
     - ``[0-2]``: *0*, *1*, *2*
   * - ``\d``, ``\s``, ``\w``
     - A digit, a space, a letter (or a digit or ``_``)
     - ``s\d\d``: *s03*
   * - ``^``, ``$``
     - Beginning and end of the text
     - ``^a$``: only *a*
   * - ``\b``
     - Beginning or end of a word
     - ``\ble\b``: the word *le*, but not *lent*
   * - ``x|y``
     - One expression or the other
     - ``est|était``
   * - ``(...)``
     - Group
     - ``(do)+``: *do*, *dodo*

A quantifier applies to the character or to the group that precedes it:

.. list-table::
   :header-rows: 1
   :widths: 20 45 35

   * - Symbol
     - Number of occurrences
     - Example
   * - ``?``
     - 0 or 1
     - ``aː?``: *a*, *aː*
   * - ``*``
     - Any number, including 0
     - ``^.*$``: any text
   * - ``+``
     - At least 1
     - ``\d+``: *3*, *42*
   * - ``{2}``, ``{2,}``, ``{2,4}``
     - Exactly 2, at least 2, between 2 and 4
     - ``[aiu]{2}``: *ai*, *uu*

To search for one of these symbols itself, place a backslash before it, as in ``\?`` or ``\.``.

Quantifiers select the longest possible text. In *je te l'ai dit*, for example, ``j.*e`` corresponds to *je te*. Add ``?`` to obtain the shortest one: ``j.*?e`` corresponds to *je*.

.. note::

   An expression finds its pattern anywhere in the text: ``a`` corresponds to all the labels that contain an *a*. Use ``^a$`` for the label *a* alone.


Use in a script
---------------

Create the expression with ``Regex``, between single quotes, and search for it with :func:`match`. The groups of the expression can then be extracted:

.. code:: phon

    # Extracts the speaker, the gender and the age from the name of a file
    var name = "s03m15m1"

    if var m = match(Regex('^(s\d+)([fm])(\d+)'), name) then
        print("Speaker: {get_group(m, 1)}")   # s03
        print("Gender: {get_group(m, 2)}")       # m
        print("Age: {get_group(m, 3)}")       # 15
    end

To replace the occurrences of an expression, see :func:`replace`, and to divide a text, see :func:`split`.

.. function:: Regex(pattern as String [, flags as String])

Creates a regular expression. An error occurs if it is not valid. ``flags`` can contain the following options, separated by ``|`` (any other option is an error):

.. list-table::
   :header-rows: 1
   :widths: 25 75

   * - Option
     - Effect
   * - ``caseless``
     - Ignores the difference between uppercase and lowercase letters
   * - ``multiline``
     - ``^`` and ``$`` also correspond to the beginning and the end of each line
   * - ``dotall``
     - ``.`` also corresponds to a new line
   * - ``extended``
     - Ignores spaces and comments (``#``) in the pattern
   * - ``anchored``
     - The pattern must be at the beginning of the text
   * - ``dollar_endonly``
     - ``$`` only corresponds to the very end of the text
   * - ``ungreedy``
     - Quantifiers select the shortest text

The pattern of an expression is in its field ``pattern``, as in ``re.pattern``.

------------

.. function:: match(regex as Regex, text as String [, from as Integer])

Searches for the expression in a text, from the beginning or from the position ``from``. The result is a ``Match``, or ``null`` if the expression is not found.

The following script finds all the occurrences:

.. code:: phon

    var text = "pa.ta.ka"
    var vowel = Regex('[aiu]')
    var pos = 1

    while var m = match(vowel, text, pos) do
        print("{get_group(m, 0)} at position {get_group_start(m, 0)}")
        pos = get_group_end(m, 0)
    end

------------

.. function:: get_group(match as Match, n as Integer)

Returns the text of a group, or ``null`` if this group is optional and is absent. The group 0 is the whole occurrence.

A ``Match`` also has two fields:

.. list-table::
   :widths: 25 75

   * - ``groups``
     - List of the texts of all the groups, without the group 0 (``null`` for an absent group)
   * - ``group_count``
     - Number of groups, including the group 0

------------

.. function:: get_group_start(match as Match, n as Integer)
              get_group_end(match as Match, n as Integer)

Return the position of the first character of a group, and the position that **follows** its last character. They are equal to 0 if the group is absent.
