.. _scripting-query:

Queries
=======

A ``Query`` searches the annotations of the project and, in the case of an acoustic query, measures the sound of each match. A script can run a query that was saved in the :ref:`query editor <queries>`, or create one:

.. code:: phon

   # Formants of three vowels
   var query = Query(
       measure = "formants",
       layer = "phoneme",
       op = "matches",
       text = '^(aa|ii|uu)$',
       max_frequency = 5500
   )

   var concordance = run(query)
   print("{concordance.nrow} vowels")
   to_csv(concordance, "/home/ana/formants.csv")


Functions
---------

.. function:: Query(specification as Table)

Creates a query from its specification, whose keys are described in :ref:`query-spec`. The keys can be given by name, as in the example above, or gathered in a table, which is convenient if you want to reuse the same specification (see :ref:`options-in-a-table`). An error indicates the keys that do not exist or do not apply to this type of query.

------------

.. function:: create_query(specification as Table)

Creates a query and adds it to the project, so that you can open it in the query editor.

------------

.. function:: run(query as Query)

Runs a query and returns a ``Concordance`` (see :ref:`scripting-concordance`). The latter is in the project, but it has no file yet: use :func:`save` or :func:`to_csv` to keep it. If the query has a script, the latter is run on the concordance first; if it fails, ``run`` fails as well.

------------

.. function:: save(query as Query [, path as String])

Saves a query (``.phon-query``). A new query requires a ``path``, and is added to the project.

------------

.. function:: get_queries()

Returns the list of the queries in the project. The following script runs all of them again, for example after files were added to the corpus:

.. code:: phon

   for query in get_queries() do
       to_csv(run(query), "/home/ana/{query.label}.csv")
   end

------------

.. function:: get_query(path as String)

Returns the query of the project whose path is ``path``, or ``null`` if it is not in the project.


.. _query-spec:

Specification of a query
------------------------

The specification is a table, whose keys correspond to the fields of the query editor. Only the searched text is mandatory: the other fields have the same default values as in the editor.

The key ``measure`` determines the type of query: ``"text"`` (the default), ``"formants"``, ``"pitch"``, ``"intensity"``, ``"spectral_moments"`` or ``"voice_quality"``.

Search
~~~~~~

.. list-table::
   :header-rows: 1
   :widths: 25 75

   * - Key
     - Value
   * - ``text``
     - Text or regular expression to search for
   * - ``op``
     - ``"contains"`` (the default), ``"equals"`` or ``"matches"`` (regular expression)
   * - ``layer``
     - Number or name of the layer. The name is a regular expression, which must match the whole name. By default, or with 0, all the layers are searched.
   * - ``case_sensitive``
     - ``true`` to distinguish uppercase and lowercase letters

If there are several constraints, gather them in the list ``constraints``. Each constraint after the first one has a ``relation`` with the previous one: ``"dominates"``, ``"strictly_dominates"``, ``"overlaps"``, ``"aligned"``, ``"left_aligned"``, ``"right_aligned"``, ``"precedes"`` or ``"follows"``.
The key ``reference`` is the number of the constraint whose matches are listed in the concordance. The following query finds the vowel [a] at the beginning of a word:

.. code:: phon

   var query = Query(
       constraints = [
           { "layer": "word", "op": "matches", "text": ".+" },
           { "layer": "phoneme", "op": "equals", "text": "aa", "relation": "left_aligned" }
       ],
       reference = 2
   )

Files and properties
~~~~~~~~~~~~~~~~~~~~

.. list-table::
   :header-rows: 1
   :widths: 25 75

   * - Key
     - Value
   * - ``files``
     - List of the annotations to search, or of their paths. By default, all the annotations of the project are searched.
   * - ``properties``
     - Table that associates properties with the required value, or with a list of possible values, for example ``{ "Gender": "F", "Task": ["reading", "interview"] }``. An error occurs if no file of the project has this property.
   * - ``metadata``
     - List of more complex conditions. For a numeric property, indicate a comparison, ``{ "property": "Age", "op": ">=", "value": 20 }``, or a range, ``{ "property": "Age", "range": [20, 40] }``. The limits of the range are included, unless ``bounds`` is ``"()"``,
       ``"[)"`` or ``"(]"``.
   * - ``description``
     - Condition on the description of the files: a table with the keys ``text`` and ``op``. The latter can be ``"contains"``, ``"equals"``, ``"matches"``, ``"not_contains"``, ``"not_equals"`` or ``"not_matches"``.

Concordance
~~~~~~~~~~~

.. list-table::
   :header-rows: 1
   :widths: 25 75

   * - Key
     - Value
   * - ``label``
     - Name of the query and of its concordance
   * - ``context``
     - ``"kwic"`` (characters on each side), ``"labels"`` (neighboring labels), ``"event"`` (whole event) or ``"none"``. By default, the setting of the preferences is used.
   * - ``context_length``
     - Number of characters on each side for ``"kwic"``
   * - ``include_duration``
     - ``true`` to add the duration of each match
   * - ``duration_in_ms``
     - ``true`` for durations in milliseconds
   * - ``script``
     - Path of a script that is run after the search, with the concordance in the variable ``concordance`` (see :func:`add_columns`)

Measurement points
~~~~~~~~~~~~~~~~~~

These keys apply to formants, pitch, intensity and spectral shape (see :ref:`measurement-points`). By default, the measurement is performed at the midpoint of each match.

.. list-table::
   :header-rows: 1
   :widths: 25 75

   * - Key
     - Value
   * - ``measurement_points``
     - List of percentages of the duration, for example ``[25, 50, 75]``
   * - ``measurement_step``
     - Interval between two measurements, in seconds, instead of ``measurement_points``
   * - ``method``
     - ``"midpoint"``, ``"npoint"`` or ``"step"``. This key is not necessary if one of the previous two is present.
   * - ``layout``
     - ``"wide"`` (one row per match, the default) or ``"long"`` (one row per point), with ``measurement_points``
   * - ``output_average``
     - ``true`` to add the mean of the points
   * - ``output_time``
     - ``true`` to add the time of each measurement

Formants
~~~~~~~~

.. list-table::
   :header-rows: 1
   :widths: 32 68

   * - Key
     - Value
   * - ``nformant``
     - Number of formants (3)
   * - ``max_frequency``
     - Maximum frequency (5500 Hz)
   * - ``lpc_order``
     - LPC order (10)
   * - ``window_size``
     - Duration of the analysis window (0.025 s)
   * - ``automatic``
     - ``true`` to choose the maximum frequency :ref:`automatically <automatic-formants>`. In this case, ``max_frequency`` and ``lpc_order`` are not accepted.
   * - ``max_freq_low``, ``max_freq_high``
     - With ``automatic``: range of the maximum frequencies (5000 and 7000 Hz)
   * - ``fast_track_steps``, ``fast_track_coefficients``, ``fast_track_smooth``
     - With ``automatic``: number of frequencies to try (20), complexity of the curves (5), and ``false`` to obtain the raw measurements
   * - ``output_bandwidth``, ``output_erb``, ``output_bark``
     - ``true`` to add the bandwidths, or the formants in ERB or in Bark

Pitch
~~~~~

.. list-table::
   :header-rows: 1
   :widths: 32 68

   * - Key
     - Value
   * - ``algorithm``
     - ``"praat"`` (the default), ``"harvest"``, ``"rapt"``, ``"reaper"`` or ``"swipe"``
   * - ``min_pitch``, ``max_pitch``
     - Limits of F0 (75 and 600 Hz)
   * - ``time_step``
     - Interval between two frames (0.01 s)
   * - ``voicing_threshold``
     - Voicing threshold, whose default value depends on the algorithm
   * - ``silence_threshold``, ``octave_cost``, ``octave_jump_cost``, ``voicing_cost``
     - Additional settings of Praat's method (0.03, 0.01, 0.35 and 0.14 by default; see :ref:`praat-pitch-settings`)
   * - ``use_gaussian``
     - ``true`` for the option **Very accurate** (``false`` by default)
   * - ``output_semitones``, ``output_erb``
     - ``true`` to add F0 in semitones or in ERB. ``semitone_reference`` is the reference of the semitones (100 Hz).

Intensity
~~~~~~~~~

The only key is ``min_pitch`` (75 Hz by default), which determines the duration of the analysis window, as in Praat.

Spectral shape
~~~~~~~~~~~~~~

.. list-table::
   :header-rows: 1
   :widths: 32 68

   * - Key
     - Value
   * - ``window_duration``, ``window_type``
     - Duration (0.025 s) and type of the analysis window: ``"gaussian"`` (the default), ``"hamming"``, ``"hann"``, ``"blackman"``, ``"bartlett"`` or ``"rectangular"``
   * - ``frame_count``
     - Number of windows that are averaged at each point (1)
   * - ``keep_frames_inside``
     - ``false`` to allow the windows to extend beyond the match
   * - ``min_frequency``, ``max_frequency``
     - Limits of the frequency band (0 by default, i.e. no limit)
   * - ``use_preemphasis``, ``preemphasis``
     - ``false`` to omit the pre-emphasis, or its frequency (50 Hz)
   * - ``output_cog``, ``output_spread``, ``output_skewness``, ``output_kurtosis``, ``output_flatness``
     - ``false`` to omit a measure
   * - ``flatness_linear``
     - ``true`` to obtain the flatness as a ratio instead of decibels

Voice quality
~~~~~~~~~~~~~

Voice quality is measured over the whole match. The limits of F0 are ``f0_min`` and ``f0_max`` (75 and 600 Hz). The following keys select the measures. By default, the concordance contains the pulses, voicing, the mean F0, local jitter, local shimmer and HNR.

- General: ``output_num_pulses``, ``output_voicing``, ``output_mean_period``, ``output_mean_f0``, ``output_hnr``
- Jitter: ``output_jitter_local``, ``output_jitter_local_abs``, ``output_jitter_rap``, ``output_jitter_ppq5``, ``output_jitter_ddp``
- Shimmer: ``output_shimmer_local``, ``output_shimmer_local_db``, ``output_shimmer_apq3``, ``output_shimmer_apq5``, ``output_shimmer_apq11``
- Harmonics: ``output_h1h2``, ``output_h1h2_corrected``. For the latter, ``max_formant``, ``formant_window`` and ``lpc_order`` determine the measurement of the formants.


.. _query-overrides:

Settings adjusted to the speakers
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

For formants, pitch and voice quality, some settings can depend on a property of the files, such as the speaker (see :ref:`setting-by-speaker`).

.. list-table::
   :header-rows: 1
   :widths: 25 75

   * - Key
     - Value
   * - ``overrides``
     - Table with two keys: ``property``, the name of the property, and ``values``, a table that associates the values of this property with their settings
   * - ``show_params``
     - ``false`` to hide the settings of each match in the concordance. They can be displayed again in the **Display** menu.

The settings are ``max_frequency`` for formants, or ``max_freq_low`` and ``max_freq_high`` with ``automatic``; ``min_pitch`` and ``max_pitch`` for pitch; and ``f0_min`` and ``f0_max`` for voice quality. A setting that is not given, and a file whose value is not in the table, keep the setting of the query. An error occurs if no file of the project has
the property or one of the values.

.. code:: phon

   var query = Query(
       measure = "pitch",
       layer = "phoneme",
       op = "equals",
       text = "aa",
       overrides = {
           "property": "Speaker",
           "values": {
               "s01": { "min_pitch": 100, "max_pitch": 500 },
               "s02": { "max_pitch": 300 }
           }
       }
   )


Examples
--------

Formants of the vowels at three points, with a different maximum frequency for women and men:

.. code:: phon

   var query = Query(
       measure = "formants",
       layer = "phoneme",
       op = "matches",
       text = '^(aa|ii|uu)$',
       overrides = {
           "property": "Gender",
           "values": { "female": { "max_frequency": 5500 }, "male": { "max_frequency": 5000 } }
       },
       measurement_points = [25, 50, 75],
       include_duration = true
   )
   to_csv(run(query), "/home/ana/vowels.csv")

Pitch contours of the words of one speaker, with one measurement every 10% of the duration:

.. code:: phon

   var query = Query(
       measure = "pitch",
       layer = "word",
       op = "matches",
       text = ".+",
       measurement_points = [10, 20, 30, 40, 50, 60, 70, 80, 90],
       layout = "long",
       properties = { "Speaker": "s03" }
   )
   to_csv(run(query), "/home/ana/contours.csv")


Coding protocols
----------------

The following functions use a :ref:`coding protocol <applying-coding-protocols>`, which is represented by its path or by the result of :func:`get_protocol`.

.. function:: get_protocols()

Returns the list of the protocols in the project.

------------

.. function:: get_protocol(path as String)

Returns the protocol of the project whose path is ``path``, or ``null`` if it is not in the project.

------------

.. function:: validate_layer(annot as Annotation, layer, protocol)

:ref:`Checks <validate-labels>` that all the labels of a layer follow a protocol. Empty labels are ignored. The keys of the result are ``checked``, the number of labels, and ``mismatches``, the list of the incorrect labels. Each of the latter is a table with the keys ``event``, ``start``, ``end`` and ``text``.

.. code:: phon

   for annot in get_annotations() do
       var result = validate_layer(annot, 2, "/home/ana/schwa.phon-protocol")
       for label in result["mismatches"] do
           print("{get_base_name(annot.path)}, {label["start"]} s: {label["text"]}")
       end
   end

------------

.. function:: compare_layers(annot as Annotation, layer1, layer2 [, options as Table])
              compare_layers(annotations as List, layer1, layer2 [, options as Table])

Measures the :ref:`agreement <compare-layers>` between two layers. With a list of annotations, the events of all the files are taken together: events are only paired within a file, but the measures are calculated once, on all the pairs. Every annotation must contain both layers.

.. code:: phon

   var result = compare_layers(get_annotations(), "ana", "ben")
   print("Events: {result["event_agreement"]}, labels: {result["agreement"]}, kappa: {result["kappa"]}")

   for item in result["disagreements"] do
       print("{get_base_name(item["annotation"].path)}, {item["start"]} s: {item["text1"]} / {item["text2"]}")
   end

.. list-table::
   :header-rows: 1
   :widths: 25 75

   * - Option
     - Value
   * - ``pairing``
     - ``"overlap"``, ``"order"`` or ``"automatic"`` (by default)
   * - ``tolerance``
     - Largest distance between two instants that are paired, in seconds (0.05 by default)
   * - ``protocol``
     - Coding protocol, to calculate the agreement for each field

The result is a table. Its times are in seconds, and its proportions are between 0 and 1. A measure that is not defined, such as kappa when there is a single label, is ``null``.

.. list-table::
   :header-rows: 1
   :widths: 35 65

   * - Key
     - Value
   * - ``pairing``
     - Rule that was applied, ``"overlap"`` (also for instants) or ``"order"``
   * - ``count1``, ``count2``
     - Number of labeled events in each layer
   * - ``paired``
     - Number of pairs
   * - ``event_agreement``
     - Agreement on the events
   * - ``agreement``
     - Proportion of pairs whose labels are identical
   * - ``kappa``, ``kappa_se``, ``kappa_low``, ``kappa_high``
     - Cohen's kappa, its standard error and its 95% confidence interval
   * - ``confusions``
     - List of the labels that differ, the most frequent first: ``text1``, ``text2``, ``count``
   * - ``fields``
     - With a protocol, list of the fields: ``name``, ``count`` (number of pairs), ``agreement`` and the keys of kappa
   * - ``invalid_pairs``
     - Number of pairs that are left out of ``fields`` because a label does not follow the protocol
   * - ``boundaries``
     - Differences between the boundaries, with the keys ``start`` and ``end`` (``time`` for instants). Each of them is a table: ``median``, ``median_absolute``, ``within_10ms``, ``within_20ms``, ``within_50ms``
   * - ``disagreements``
     - List of the events whose labels differ or that are in one layer only: ``annotation``, ``event1`` and ``event2`` (their numbers, or ``null``), ``text1``, ``text2``, ``start``, ``end``

------------

.. function:: apply_protocol(concordance as Concordance, column, protocol [, options as Table])

Divides the codes of a column into several columns, one per field of the protocol. By default, the codes are replaced with their description; use ``translate = false`` to keep them. The keys of the result are ``columns`` (names of the new columns), ``failed_rows`` (rows whose code is
incorrect) and ``untranslated_rows`` (rows that contain a value without a description).
