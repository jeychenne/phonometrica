.. _queries:

Queries
=======

A query searches the annotations of a project for a text or a pattern, and lists all the matches in a :ref:`concordance <concordance-view>`.
This page describes text queries. :ref:`Acoustic queries <acoustic-queries>` search the annotations in the same way, and also measure the signal of
each match.

All the queries are in the **Analysis** menu.

.. _text-queries:

Text queries
------------

1. Choose ``Analysis > Find in annotations...`` (``Ctrl+Shift+F``).
2. Enter the **layer** in which you want to search and the **text** that you are looking for.
3. If necessary, restrict the search to some files in the column on the right.
4. Click **Search**.

.. screenshot:: query-text
   :alt: The search constraints and the context on the left, the files and their properties on the right

   A query for three vowels in the layer *phoneme*.

Layer
~~~~~

The layer is given by its number or by its name. If the field is empty, all the layers are searched. The name is a :doc:`regular expression </scripting/api/regex>`
that the whole name of the layer must match: for example, ``word.*`` searches all the layers whose name starts with *word*.

Search text
~~~~~~~~~~~

The list between the two fields determines how the text is compared with the labels:

- **equals**: the label is identical to the text;
- **contains**: the text is found anywhere in the label. If it occurs several times, each occurrence is a match;
- **matches**: the text is a regular expression, which is also searched anywhere in the label. Use ``^`` and ``$`` to match the whole label: for
  example, ``^(aa|ee|ii)$`` finds the labels *aa*, *ee* and *ii*, but not *aai*.

Uppercase and lowercase letters are considered identical, unless you tick **Aa**.

Context
~~~~~~~

The concordance can display the text on each side of the match:

- **No context**;
- **Surrounding labels**: the labels of the previous and of the next event;
- **Within event**: the rest of the label in which the match was found;
- **Number of characters**: a fixed number of characters on each side (40 by default), taken from as many events as necessary.

The default context can be changed in the :ref:`preferences <preferences>`.

Files
~~~~~

By default, the query searches all the annotations of the project. You can restrict it in three ways, which can be combined:

- Under **Annotations**, tick the files that you want to search.
- Under **Description**, enter a text that the description of the files must contain (or not contain).
- Under **File properties**, choose the values of the :ref:`properties <properties>` of the files.

If you tick several values of the same property, a file is included if it has any of them. If you use several properties, it must satisfy all the
conditions. For example, if you tick *reading* and *interview* for the property *Task*, and *F* for the property *Sex*, the query searches the readings
and the interviews of female speakers. For a numeric property such as *Age*, you can enter a value or a range.

Duration
~~~~~~~~

**Add target duration(s)** adds a column with the duration of the event in which the match was found, in seconds or in milliseconds.

.. _query-script:

Script
~~~~~~

A query can run a :doc:`script </scripting/index>` after the search, in order to take measurements that the query itself does not offer: for example the formants of the vowel that
precedes each lateral, the pitch of the following vowel, or the time between a burst and the onset of voicing. Choose the script under **Script**. The script finds the results of the search
in the variable ``concordance``, and adds columns with :func:`add_columns`. Since the script is saved with the query, the query produces the same columns each time it is run.

While the script runs, a dialog shows its progress, and **Stop** interrupts it. If the script fails, the error is displayed in the console, and the concordance only contains the columns of the
query. A script can also be run on a concordance that is already open (see :ref:`concordance-script`). If the events themselves cannot be described by constraints, a script can choose them and build the concordance (see
:ref:`scripted-concordances`).

.. _complex-queries:

Complex queries
---------------

A complex query searches for several events that are related to each other: for example, the vowels of a given word, or a sequence of two phonemes. Each
event is described by a **constraint**, i.e. a row in the search panel.

Use the buttons ``+`` and ``-`` below the constraints to add a constraint or to remove the last one. From the second constraint on, a list
indicates its **relation** with the previous one. The query is read from top to bottom:

.. screenshot:: query-complex
   :alt: Three constraints, linked by the relations dominates and precedes

   The sequences of [s] and [ʌ] in words that contain 서울 'Seoul'.

The concordance has one column per constraint (*Target 1*, *Target 2*, etc.). If an event matches several combinations, for example a word that contains two
vowels, there is one row for each of them.

Relations
~~~~~~~~~

In the following table, *A* is the event of the previous constraint and *B* the event of the current one.

.. list-table::
   :header-rows: 1
   :widths: 28 72

   * - Relation
     - Condition
   * - *A* **dominates** *B*
     - *B* lies within *A*. They may start or end at the same time. Example: a word and its phonemes.
   * - *A* **strictly dominates** *B*
     - *B* lies within *A*, and neither starts nor ends at the same time. Example: a word and the phonemes that are neither initial nor final.
   * - *A* **overlaps with** *B*
     - *A* and *B* have a portion of time in common. Example: a laugh and the syllables that it affects.
   * - *A* **is aligned with** *B*
     - *A* and *B* start and end at the same time. Example: a word and its part of speech.
   * - *A* **is left aligned with** *B*
     - *A* and *B* start at the same time. Example: an utterance and its first word.
   * - *A* **is right aligned with** *B*
     - *A* and *B* end at the same time. Example: an utterance and its last word.
   * - *A* **precedes** *B*
     - *B* is the event that immediately follows *A*. Example: a determiner and a noun.
   * - *A* **follows** *B*
     - *B* is the event that immediately precedes *A*.

The relations *precedes* and *follows* apply to events of the same layer, whereas the others apply to events of different layers. Events that merely
touch each other do not overlap.

If a sequence comes after a relation between layers, it must be contained in the dominating event. In the figure above, the two phonemes must
therefore belong to the same word.

Reference constraint
~~~~~~~~~~~~~~~~~~~~

The **reference constraint** is the number of the constraint whose event provides the time, the context and, in an acoustic query, the measurements. For
example, if the first constraint describes a word and the second one a vowel of this word, choose 2 to measure the vowel rather than the word.

Order of the constraints
~~~~~~~~~~~~~~~~~~~~~~~~

The menu ``⋮`` at the end of a row can insert, duplicate, move or remove a constraint. You can also drag a constraint by the handle on the left, or
use the keyboard:

.. list-table::
   :header-rows: 1
   :widths: 28 72

   * - Shortcut
     - Action
   * - ``Alt+Up``, ``Alt+Down``
     - Move the constraint
   * - ``Alt+Insert``
     - Insert a constraint below
   * - ``Alt+Delete``
     - Remove the constraint

Since a relation always applies to the previous row, check the relations after you move a constraint.

.. _scripted-concordances:

Concordances built by a script
------------------------------

Constraints and relations describe events by their labels and their positions in time. Some selections depend on other properties, such as the duration of a neighboring event or a
measurement. In such cases, a :doc:`script </scripting/index>` can go through the events of the annotations, keep those that meet its conditions, and build a concordance from them with
:func:`create_concordance`. The following script lists the vowels that precede a pause of more than 200 ms, i.e. an empty interval:

.. code:: phon

   var rows = []
   for annot in get_annotations() do
       for e in get_events(annot, "phoneme") do
           var next = get_next(e)
           if contains(["a", "e", "i", "o", "u"], e.text) and next and next.text == "" and next.end_time - next.start_time > 0.2 then
               append(rows, e)
           end
       end
   end

   var vowels = create_concordance(rows, label = "Vowels before a pause")

The result is an ordinary concordance: it is added to the project like that of a query, it has the same columns, and it can be saved, filtered or exported in the same way.
Measurements are added with :func:`add_columns`. Each row can also contain several events, which then play the role of the constraints of a complex query (*Target 1*,
*Target 2*, etc.). Since a concordance refers to events of the annotations, its rows must be events that exist in the annotations of the project.

Saved queries
-------------

Click **Save** to add the query to the project, in the folder **Queries** of the file manager. Double-click a saved query to open it again, modify it
or run it on new data. Even if it was not saved, the last query can be opened with ``Analysis > Edit last query...`` (``Ctrl+L``).

.. seealso::

   - :ref:`acoustic-queries` to measure formants, pitch, intensity, spectral shape or voice quality
   - :ref:`applying-coding-protocols` to search annotations that use a coding scheme
   - :ref:`query-spec` to run queries from a script
   - :ref:`scripting-concordance` for the functions of concordances in scripts
