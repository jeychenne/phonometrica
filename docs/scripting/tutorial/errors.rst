.. _page-errors:

Errors and debugging
====================

Reading an error message
------------------------

There are two types of errors. If the script is not correctly written, for example because a parenthesis is missing or a name is misspelled, it is not executed at all. If a problem occurs during the execution, such as a layer that does not exist, the
script stops at this point.

In both cases, the message indicates the line, which is also highlighted in the :ref:`editor <script-editor>`. Here are the most frequent messages:

.. list-table::
   :header-rows: 1
   :widths: 48 52

   * - Message
     - Usual cause
   * - *cannot assign to 'x'*
     - The variable was not created with ``var``.
   * - *call to undeclared function 'f'*
     - The name of the function is misspelled.
   * - *function 'f' cannot be called with (...)*
     - The function exists, but not for this number or these types of arguments. For a function of Phonometrica, one of the arguments may also be ``null``, for example because another function found nothing.
   * - *index out of range*
     - The list has fewer items than the requested position.

Handling errors
---------------

By default, an error stops the script. If you process many files, you may prefer to continue with the next one. Place the instructions that can fail between ``try`` and ``catch``, and the solution between ``catch`` and ``end``:

.. code:: phon

    for annot in get_annotations() do
        try
            print(get_base_name(annot.path), get_event_count(annot, "phones"))
        catch e
            print("{get_base_name(annot.path)} was skipped: {e.message}")
        end
    end

The variable after ``catch`` contains the error, and only exists between ``catch`` and ``end``. If you do not need it, write ``catch`` alone. An error has three fields:

- ``message``: the text of the message. For an error detected by Phonometrica, it starts with its category, as in *[Index error] List index out of range*;
- ``trace``: the list of the functions that were being executed, as a text;
- ``frames``: the same list, as a list of tables whose keys are ``function``, ``line`` and ``file``, starting with the function in which the error occurred.

Errors that occur inside the functions called in ``try`` are also caught, however deep the call.

The optional keyword ``finally`` introduces instructions that are always executed, whether there was an error or not, even if ``return``, ``break`` or ``continue`` leaves the ``try`` block early, or if another error occurs after ``catch``:

.. code:: phon

    var file = File("/home/ana/words.txt")
    try
        print(read_line(file))
    catch e
        print("The file cannot be read: {e.message}")
    finally
        close(file)
    end

Blocks can be nested. An error that occurs between ``catch`` and ``end`` is handled by the enclosing ``try``, if there is one. In particular, ``throw e`` passes the error on, after doing something with it; the error keeps its original ``trace``.

Signaling errors
----------------

Your own functions should check their arguments and signal a problem as early as possible. The simplest method is ``assert``, which stops the script with a message if a condition is false (the message is optional):

.. code:: phon

    function speech_rate(syllables as Integer, duration as Number)
        assert(duration > 0, "the duration must be positive")
        return syllables / duration
    end

You can also signal an error with ``throw``, which only accepts an ``Error``: ``throw "no layer"`` is itself an error.

.. code:: phon

    function find_layer(annot as Annotation, name as String)
        var i = get_layer_index(annot, name)
        if i == 0 then
            throw Error("no layer '{name}' in {annot.path}")
        end
        return i
    end

To distinguish your own errors from the others, create a :doc:`class <classes>` based on ``Error``, and indicate it after ``catch``. An error of another type is then not caught:

.. code:: phon

    class LabelError is Error
    end

    function check_label(label as String)
        if is_empty(label) then
            throw LabelError("empty label")
        end
    end

    try
        check_label("")
    catch e as LabelError
        print("Label to correct: {e.message}")
    end

A ``try`` block can have several ``catch`` clauses. The first one that matches the type of the error is executed, and a ``catch`` without a type, at the end, handles all the others. An error that matches no clause continues to the enclosing ``try``, or stops the script. Note that the errors detected by Phonometrica are all of type ``Error``: only your own classes can be distinguished in this way.

Debugging
---------

If the result of a script is unexpected, display the intermediate values with ``print``, and try the script on a single file first.

Temporary instructions can be preceded with ``debug``, or placed in a block:

.. code:: phon

    var durations = [0.08, 0.12]
    debug print("durations: {durations}")

    debug
        print("number of items: {len(durations)}")
        print("last item: {durations[-1]}")
    end

They are executed as usual, but you can turn all of them off by adding the following line at the beginning of the script, before any other instruction:

.. code:: phon

    option debug = false

The instructions are then removed when the script is read, as if they did not exist. As a consequence, they are not checked either: a misspelled name in a ``debug`` line goes unnoticed until debug instructions are turned on again. A ``debug`` block does not create a block of variables: a variable created inside it remains available after it, which is useful to measure the duration of an operation, for example. The option only applies to the file in which it appears, and not to the modules that it imports.

To turn them off in all the scripts and plugins, untick **Run debug statements in scripts** in the :ref:`preferences <preferences>`. This setting takes precedence over ``option debug = true``. It applies to the scripts that are read after the change: restart Phonometrica to apply it to the modules that have already been loaded.

.. _command-line:

Scripts without the interface
-----------------------------

A script can be executed from a terminal, for example to process many files on a server:

.. code-block:: bash

    phonometrica -r my_script.phon

The project is empty in this case: open one with ``phon.project.load("/path/to/corpus.phon-project")``, or a single file with ``load``. Dialogs, plots and the functions that apply to the current view are not available.
