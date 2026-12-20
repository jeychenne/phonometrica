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
   * - *no applicable method for 'f'*
     - The function exists, but not for this number or these types of arguments. The result of another function may for example be ``null``.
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

The variable after ``catch`` contains the error. Its field ``message`` is the text of the message, and ``trace`` the list of the functions that were being executed.

The optional keyword ``finally`` introduces instructions that are always executed, whether there was an error or not:

.. code:: phon

    var file = File("/home/ana/words.txt")
    try
        print(read_line(file))
    catch e
        print("The file cannot be read: {e.message}")
    finally
        close(file)
    end

Signaling errors
----------------

Your own functions should check their arguments and signal a problem as early as possible. The simplest method is ``assert``, which stops the script with a message if a condition is false:

.. code:: phon

    function speech_rate(syllables as Integer, duration as Number)
        assert(duration > 0, "the duration must be positive")
        return syllables / duration
    end

You can also signal an error with ``throw``:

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

They are executed as usual, but you can turn all of them off by adding the following line at the beginning of the script:

.. code:: phon

    option debug = false

To turn them off in all the scripts and plugins, untick **Run debug statements in scripts** in the :ref:`preferences <preferences>`.

.. _command-line:

Scripts without the interface
-----------------------------

A script can be executed from a terminal, for example to process many files on a server:

.. code-block:: bash

    phonometrica -r my_script.phon

The project is empty in this case: open one with ``phon.project.load("/path/to/corpus.phon-project")``, or a single file with ``load``. Dialogs, plots and the functions that apply to the current view are not available.
