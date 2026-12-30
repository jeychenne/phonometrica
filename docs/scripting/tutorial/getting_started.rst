First scripts
=============

In this tutorial, we will write a script that measures the duration of the vowels in a corpus. It introduces the main elements of the language, which the :doc:`next page <language>` describes in more detail.

Open a project that contains annotations, then choose ``File > New > New script``. The examples assume that each annotation contains a layer named ``phoneme``, with one phoneme per interval: replace this name with that
of a layer of your own corpus.

Displaying text
---------------

Type the following line, and press ``Ctrl+Return`` to run it:

.. code:: phon

    print("Hello!")

The text is displayed in the tab **Output**. ``print`` is a *function*, i.e. a command that performs an operation. The values between the parentheses are its *arguments*. A text must be written between quotes.

Going through the annotations
-----------------------------

The function ``get_annotations`` provides the list of the annotations in the project. The following script displays the name of each of them:

.. code:: phon

    for annot in get_annotations() do
        print(get_base_name(annot.path))
    end

This is a *loop*: the lines between ``do`` and ``end`` are executed once for each annotation, which is called ``annot`` in the meantime. ``annot.path`` is the location of the file, and ``get_base_name`` keeps only its name.

Reading the events
------------------

The next script counts the phonemes of each annotation:

.. code:: phon

    for annot in get_annotations() do
        var n = get_event_count(annot, "phoneme")
        print("{get_base_name(annot.path)}: {n} phonemes")
    end

The keyword ``var`` creates a *variable*, i.e. a name that represents a value. In a text between double quotes, the expressions in braces are replaced with their value. The result looks like this:

.. code-block:: text

    s03m15m1.TextGrid: 3652 phonemes
    s06f18m1.TextGrid: 3855 phonemes

The events of a layer are numbered from 1. To display the first phonemes of an annotation (ten at most) and their duration, we can use a second type of loop, which counts from one number to another:

.. code:: phon

    var annot = get_annotations()[1]
    var count = min(10, get_event_count(annot, "phoneme"))

    for i = 1 to count do
        var label = get_event_text(annot, "phoneme", i)
        var start_time = get_event_start(annot, "phoneme", i)
        var end_time = get_event_end(annot, "phoneme", i)
        print(label, round(end_time - start_time, 3))
    end

The number in square brackets selects an item in a list: here, the first annotation. ``min`` gives the smaller of two numbers, in case the annotation contains fewer than ten phonemes.

Selecting the vowels
--------------------

We will now keep only some vowels, and store their duration in order to analyze them. The condition after ``if`` determines whether the lines up to ``end`` are executed:

.. code:: phon

    # Vowels to measure (change these labels according to your corpus)
    var vowels = ["aa", "ii", "uu"]

    var speakers = []
    var labels = []
    var durations = []

    for annot in get_annotations() do
        for i = 1 to get_event_count(annot, "phoneme") do
            var label = get_event_text(annot, "phoneme", i)

            if contains(vowels, label) then
                var duration = get_event_end(annot, "phoneme", i) - get_event_start(annot, "phoneme", i)
                append(speakers, get_property(annot, "Speaker"))
                append(labels, label)
                append(durations, duration * 1000)
            end
        end
    end

    print("{len(durations)} vowels")

The line that starts with ``#`` is a *comment*, which is ignored by Phonometrica. The square brackets create a list, which is empty at first in the case of ``speakers``, ``labels`` and ``durations``, and ``append`` adds an item to it. The function
``get_property`` reads a :ref:`property <properties>` of the annotation: here, *Speaker*.

Saving the results
------------------

Finally, add the following lines at the end of the script to gather the three lists in a :ref:`dataset <dataset-view>`:

.. code:: phon

    var data = create_dataset(["Speaker", "Vowel", "Duration"], [speakers, labels, durations])
    set_unit(data, "Duration", "ms")
    save(data, "/home/ana/vowels.csv")

The dataset is in the folder **Data tables** of the file manager. You can open it, or analyze it directly in the script. The last line saves it to a CSV file, or to an Excel workbook if you replace ``.csv`` with ``.xlsx``: change its location according to your computer. On Windows, write the path between single quotes, as in ``'C:\Users\Ana\vowels.csv'``: in double quotes, a backslash starts a special character, such as ``\n`` for a new line, so that each backslash would have to be doubled (``"C:\\Users\\Ana\\vowels.csv"``). See :ref:`the explanation of the two types of quotes <windows-paths>` for details.

Simpler solutions
-----------------

Many tasks do not require going through all the events. A script can also run a :doc:`query </scripting/api/query>`, whose result is a concordance. The following lines measure the formants of the same vowels and calculate their mean F1:

.. code:: phon

    var query = Query(
        layer = "phoneme",
        op = "matches",
        text = '^(aa|ii|uu)$',
        measure = "formants"
    )

    var vowels = run(query)
    print("Mean F1: {round(mean(get_column(vowels, "F1")))} Hz")

You may have noticed that the dataset above was made by ``create_dataset``, whereas the query is made by calling ``Query``. The difference is deliberate: a function named after a type, such as ``Query`` or ``File``, makes a value without adding it anywhere, while a function whose name starts with ``create_`` also adds its result to the project, to the disk or to the screen. The query is therefore not part of the project. Calling ``create_query`` instead would add it to the project's queries, so that you could open it in the query editor.

Further reading
---------------

- :doc:`language` describes the types of values, the conditions and the loops.
- :doc:`functions` explains how to create your own functions.
- :ref:`The reference <api-reference>` lists all the functions, for example to modify :doc:`annotations </scripting/api/annotation>` or to measure :doc:`sounds </scripting/api/sound>`.
