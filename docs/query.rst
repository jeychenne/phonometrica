.. title:: Search in annotated speech corpora
.. meta::
   :description: Search the annotations of a speech corpus for a text or a regular expression, and list all the matches with their context in a concordance.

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

To enter phonetic symbols, click the keyboard button below the constraints: it shows the IPA keyboard at the bottom of the window. Each symbol is
inserted at the cursor, in the field that you are editing. Click the button again to hide the keyboard.

.. screenshot:: query-ipa
   :alt: The IPA keyboard below the search constraints, with the consonant chart

   A query for the consonants [ʃ] and [ʒ], entered with the IPA keyboard.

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
- Under **Description**, enter a text that the description of the files must contain, or choose another condition in the menu: the description can also
  be equal to the text, or match a :doc:`regular expression </scripting/api/regex>`. Each condition has a negative form.
- Under **File properties**, choose the values of the :ref:`properties <properties>` of the files. Only the properties of the annotations are listed, not
  those of the other files of the project (sounds, scripts, etc.).

If you tick several values of the same property, a file is included if it has any of them. If you use several properties, it must satisfy all the
conditions. For example, if you tick *reading* and *interview* for the property *Task*, and *F* for the property *Gender*, the query searches the readings
and the interviews of female speakers. For a numeric property such as *Age*, you can enter a value or a range.

Duration
~~~~~~~~

**Add target duration(s)** adds a column with the duration of the event in which the match was found, in seconds or in milliseconds.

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

.. _query-script:

Measurements by a script
------------------------

A query measures the events that it finds, but a study often needs other measurements as well: the formants of the vowel that precedes a consonant, the pitch of
the vowel that follows it, or the time between a burst and the onset of voicing. Rather than running a second query and merging the results, you can attach a
:doc:`script </scripting/index>` to the query. The script defines a function that receives one match and returns the values to add to its row, and the query
calls this function on each of its matches after the search.

Every query editor, text or acoustic, has a **Script** field below **Context**. Choose one of the scripts of the project in the list, or click **Browse...** to use a
script file (``.phon``) that is not in the project. The following script,
attached to a query that finds the laterals of the layer ``phoneme``, adds two columns to the concordance: the F2 of the preceding phoneme and the F0 of the
following one.

.. code:: phon

   local function measure(m)
       var before = get_previous(m.target)
       var after = get_next(m.target)
       var f2 = null
       var f0 = null
       if before then
           f2 = get_formants(m.sound, 1, (before.start_time + before.end_time) / 2)[2, 1]
       end
       if after then
           f0 = get_pitch(m.sound, 1, (after.start_time + after.end_time) / 2)
       end
       return [f2, f0]
   end

   add_columns(concordance, ["F2 before", "F0 after"], measure)

The function ``measure`` receives a match ``m``, whose field ``target`` is the event that the query found (in a complex query, the event of the reference
constraint). :func:`get_previous` and :func:`get_next` return the neighboring events in the same layer, or ``null`` at the edges of the layer, and ``m.sound``
is the sound of the annotation, which :func:`get_formants` and :func:`get_pitch` measure at the middle of each neighbor. The function returns one value per
column, in the order of the names, and ``null`` leaves a cell empty. Only the last line refers to the results of the search: the script finds them in the
variable ``concordance``, and :func:`add_columns` calls ``measure`` on each row.

A script can also use the other layers of the annotation. The following one calculates the speech rate of the utterance that contains each vowel, in
syllables per second. The utterances are in the layer 4, and each vowel or diphthong of the layer 1 counts as one syllable (in this
corpus, their symbols start with one of the letters *aeiouvxyw*):

.. code:: phon

   local function get_rate(m)
       var vowels = Regex('^[aeiouvxyw]')
       var middle = (m.target.start_time + m.target.end_time) / 2
       var utterance = get_event(m.annotation, 4, get_event_index(m.annotation, 4, middle))
       var syllables = 0
       for phoneme in get_events(m.annotation, 1, utterance.start_time, utterance.end_time) do
           if match(vowels, phoneme.text) then
               syllables += 1
           end
       end
       return [syllables / (utterance.end_time - utterance.start_time)]
   end

   add_columns(concordance, ["Speech rate"], get_rate)

This rate is one of the predictors of the :ref:`mixed model <stat-worked-example-formant-analysis-with-a-mixed-model>` that illustrates the pages on statistics.

In a complex query, the field ``targets`` contains the events of all the constraints, in the order of the constraints. For example, if the first constraint
describes a word and the second one a vowel of this word, ``m.targets[1]`` is the word and ``m.targets[2]`` the vowel, so that the function can measure both:

.. code:: phon

   add_columns(concordance, ["Word duration", "Vowel duration"], function(m)
       var word = m.targets[1]
       var vowel = m.targets[2]
       return [word.end_time - word.start_time, vowel.end_time - vowel.start_time]
   end)

The other fields of a match are listed under :func:`get_match`.

Since the script is saved with the query, the query produces the same columns each time it is run, for example after files were added to the corpus. While the
script runs, a dialog shows its progress, and **Stop** interrupts it. If the script fails, the error is displayed in the console, and the concordance only
contains the columns of the query. The same script can also be run on a concordance that is already open (see :ref:`concordance-script`), and a script can
attach it to a query with the key ``script`` of :func:`Query`.

Saved queries
-------------

Click **Save** to add the query to the project, in the folder **Queries** of the file manager. Double-click a saved query to open it again, modify it
or run it on new data. To keep the original query and save the modified version as a second one, click **Save as...** instead: both queries are then in
the project. If you did not change the name of the query, the new one is named after its file. Even if it was not saved, the last query can be opened
with ``Analysis > Edit last query...`` (``Ctrl+L``).

.. seealso::

   - :ref:`acoustic-queries` to measure formants, pitch, intensity, spectral shape or voice quality
   - :ref:`applying-coding-protocols` to search annotations that use a coding scheme
   - :ref:`query-spec` to run queries from a script
   - :ref:`scripting-concordance` for the functions of concordances in scripts
