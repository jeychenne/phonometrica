.. _scripting-query:

Queries
=======

This page documents the ``Query`` type and its subtypes (``FormantQuery``, ``PitchQuery``, ``IntensityQuery``,
``SpectralMomentsQuery``, ``VoiceQualityQuery``), which search the annotations of the project and, for the acoustic
queries, measure the sound behind each match. A script can run a query saved from the query editor, or build one
from a table that mirrors the editor. Running a query gives a ``Concordance`` (see :ref:`scripting-dataset`).

Like other documents, queries are :ref:`non-clonable <clonability>`: assignment shares the query.


Functions
---------

.. function:: Query(spec as Table)

Build a query from ``spec`` (see :ref:`query-spec` below). The query is not part of the project until it is saved
with :func:`save`. An unknown key, or a key that does not apply to the query (for instance ``max_pitch`` in a formant
query, or ``measurement_step`` with the midpoint method), is an error that names the key and lists the valid ones.

Example::

   var q = Query({"layer": "phone", "op": "matches", "text": '^[aeiou]$'})
   var conc = run(q)
   print(conc.nrow)

------------

.. function:: create_query(spec as Table)

Same as :func:`Query`, and add the query to the project's queries, as an unsaved query, the way
:func:`create_dataset` adds a dataset: it shows in the file manager, and you can open it in the query editor, change
it and save it.

------------

.. function:: run(query as Query)

Run ``query`` on the annotations of the project and return the resulting ``Concordance``. This is the same search
and measurement as the query editor's OK button; the query can come from :func:`Query`, :func:`create_query`,
:func:`get_query` or ``load("file.phon-query")``. The concordance is held in memory, among the project's
concordances (:func:`get_concordances`): write it with :func:`to_csv` to keep it. A run that lasts more than two
seconds prints its progress in the console. Queries saved with an automatic formant method that is no longer offered
(Weenink, intrinsic) still run, so that old results can be reproduced.

------------

.. function:: save(query as Query)
.. function:: save(query as Query, path as String)

Write ``query`` to its file, or to ``path`` (the extension ``.phon-query`` is added if it is missing). A query that
is not yet in the project, for instance one made by :func:`Query`, needs a path, and is then added to the project's
queries.

------------

.. function:: get_queries()

Return a list of all the queries in the current project.

------------

.. function:: get_query(path as String)

Return the query from the current project whose path is ``path``, or ``null`` if there is no such query.


.. _query-spec:

Query specification
-------------------

A query is specified by a table. The keys mirror the query editors, and every key except the search itself is
optional: a key that is left out takes the value a new editor shows. The key ``measure`` chooses the kind of query:
``"text"`` (the default), ``"formants"``, ``"pitch"``, ``"intensity"``, ``"spectral_moments"`` or
``"voice_quality"``.

Search
~~~~~~

A query with a single constraint gives its keys at the top level of the table:

======================  ==========================================================================================
Key                     Value
======================  ==========================================================================================
``text``                The search text or pattern (required).
``op``                  ``"contains"`` (default), ``"equals"`` or ``"matches"`` (a regular expression).
``layer``               The layer: an index, ``0`` (or left out) for every layer, or a name. As in the editor, a
                        name is a pattern that the whole layer name must match.
``case_sensitive``      ``true`` or ``false`` (default).
======================  ==========================================================================================

A query with several constraints lists them under ``constraints``, each one a table with the keys above. Every
constraint after the first also has a ``relation``, which reads from the previous constraint to this one, as in the
editor: ``"dominates"``, ``"strictly_dominates"``, ``"overlaps"``, ``"aligned"``, ``"left_aligned"``,
``"right_aligned"``, ``"precedes"`` or ``"follows"``. ``reference`` is the number of the constraint that the
concordance is built on (1 by default)::

   var q = Query({"constraints": [
       {"layer": "word", "op": "equals", "text": "le"},
       {"layer": "phone", "op": "equals", "text": "ə", "relation": "dominates"}],
       "reference": 2})

Files and metadata
~~~~~~~~~~~~~~~~~~

======================  ==========================================================================================
Key                     Value
======================  ==========================================================================================
``files``               A list of annotations or paths: search only these. By default, every annotation of the
                        project.
``properties``          A table from a property to a value. For a text property, a string or a list of strings
                        (any of them); for a numeric property, a number; for a boolean property, ``true`` or
                        ``false``. Example: ``{"Sex": "F", "Task": ["reading", "interview"]}``.
``metadata``            A list of tables, for what ``properties`` cannot say. Each one has a ``property`` and, for
                        a numeric property, either ``op`` (``"=="``, ``"!="``, ``"<"``, ``"<="``, ``">"``,
                        ``">="``) and ``value``, or ``range`` (two numbers) and ``bounds`` (``"[]"``, the default,
                        ``"()"``, ``"[)"`` or ``"(]"``); for a text property, ``values``; for a boolean property,
                        ``value``. Example: ``[{"property": "Age", "range": [20, 40]}]``.
``description``         A table with ``op`` (``"contains"``, the default, ``"not_contains"``, ``"equals"``,
                        ``"not_equals"``, ``"matches"`` or ``"not_matches"``) and ``text``: a condition on the
                        description of the file.
======================  ==========================================================================================

A property that no file of the project has is an error.

Concordance
~~~~~~~~~~~

======================  ==========================================================================================
Key                     Value
======================  ==========================================================================================
``label``               The name of the query and of its concordance.
``context``             ``"kwic"``, ``"labels"``, ``"event"`` or ``"none"``. The default is the one chosen in the
                        preferences.
``context_length``      The number of characters on each side, for ``"kwic"`` (by default, as in the preferences).
``include_duration``    Add the duration of each match (``false`` by default).
``duration_in_ms``      Durations in milliseconds rather than seconds (``false`` by default).
======================  ==========================================================================================

Where acoustic queries measure
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

Formant, pitch, intensity and spectral moment queries measure each match at one or more points:

======================  ==========================================================================================
Key                     Value
======================  ==========================================================================================
``method``              ``"midpoint"``, ``"npoint"`` or ``"step"``. Left out, it is ``"npoint"`` if
                        ``measurement_points`` is given, ``"step"`` if ``measurement_step`` is given, and
                        ``"midpoint"`` otherwise.
``measurement_points``  The points, as percentages of the match's duration (``[25, 50, 75]`` by default).
``measurement_step``    The step, in seconds (``0.005`` by default). Step measurements are in the long layout.
``layout``              ``"wide"`` (default: one row per match) or ``"long"`` (one row per point), for
                        ``"npoint"``.
``output_average``      Add the mean over the points (wide layout of ``"npoint"`` only).
``output_time``         Add the time of each measurement.
======================  ==========================================================================================

Formants
~~~~~~~~

============================  ======================================================================================
Key                           Value
============================  ======================================================================================
``nformant``                  Number of formants (3).
``window_size``               Analysis window, in seconds (0.025).
``max_bandwidth``             Maximum bandwidth of a formant, in Hz (400).
``automatic``                 Choose the ceiling automatically with Fast Track (``false``).
``max_frequency``             The ceiling, in Hz (5500), when ``automatic`` is false.
``lpc_order``                 The LPC order (10), when ``automatic`` is false.
``max_freq_low``              Lowest ceiling tried, in Hz (5000), when ``automatic`` is true.
``max_freq_high``             Highest ceiling tried, in Hz (7000), when ``automatic`` is true.
``fast_track_steps``          Number of ceilings tried (20).
``fast_track_coefficients``   Number of cosine terms in each formant's track (5).
``fast_track_smooth``         Report the smooth tracks rather than the raw formants (``true``).
``output_bandwidth``          Add the bandwidths.
``output_erb``                Add the formants in ERB.
``output_bark``               Add the formants in Bark.
============================  ======================================================================================

Pitch
~~~~~

======================  ==========================================================================================
Key                     Value
======================  ==========================================================================================
``algorithm``           ``"praat"`` (default), ``"harvest"``, ``"rapt"``, ``"reaper"`` or ``"swipe"``.
``min_pitch``           In Hz (75).
``max_pitch``           In Hz (600).
``voicing_threshold``   The default depends on the algorithm, as in the editor (0.45 for ``"praat"``).
``time_step``           In seconds (0.01).
``silence_threshold``   Praat's silence threshold (0.03), for ``"praat"`` only, like the next four keys.
``octave_cost``         Praat's octave cost (0.01).
``octave_jump_cost``    Praat's octave-jump cost (0.35).
``voicing_cost``        Praat's voiced/unvoiced cost (0.14).
``use_gaussian``        Praat's "Very accurate" option (``false``).
``output_semitones``    Add F0 in semitones, relative to ``semitone_reference`` (100 Hz).
``output_erb``          Add F0 in ERB.
======================  ==========================================================================================

Intensity
~~~~~~~~~

``min_pitch``, in Hz, sets the analysis window as in Praat (75 by default).

Spectral moments
~~~~~~~~~~~~~~~~

======================  ==========================================================================================
Key                     Value
======================  ==========================================================================================
``window_duration``     In seconds (0.025).
``window_type``         ``"gaussian"`` (default), ``"hamming"``, ``"hann"``, ``"blackman"``, ``"bartlett"`` or
                        ``"rectangular"``.
``frame_count``         Number of frames averaged at each point (1).
``keep_frames_inside``  Keep the frames inside the match (``true``).
``min_frequency``       Lower limit of the frequency band, in Hz (0 for no limit).
``max_frequency``       Upper limit of the frequency band, in Hz (0 for no limit).
``use_preemphasis``     Pre-emphasis (``true``), from ``preemphasis`` Hz (50).
``output_cog``          Centre of gravity (``true``).
``output_spread``       Spread (``true``).
``output_skewness``     Skewness (``true``).
``output_kurtosis``     Kurtosis (``true``).
``output_flatness``     Flatness (``true``), in dB, or as a ratio with ``flatness_linear``.
======================  ==========================================================================================

Voice quality
~~~~~~~~~~~~~

Voice quality is measured over the whole match. ``f0_min`` and ``f0_max`` (75 and 600 Hz) set the pitch range. The
measurements are ``output_num_pulses``, ``output_voicing``, ``output_mean_period``, ``output_mean_f0``,
``output_jitter_local``, ``output_jitter_local_abs``, ``output_jitter_rap``, ``output_jitter_ppq5``,
``output_jitter_ddp``, ``output_shimmer_local``, ``output_shimmer_local_db``, ``output_shimmer_apq3``,
``output_shimmer_apq5``, ``output_shimmer_apq11``, ``output_hnr``, ``output_h1h2`` and ``output_h1h2_corrected``; by
default, the editor's "Default" selection is on (pulses, voicing, mean F0, local jitter, local shimmer, HNR).
``max_formant``, ``formant_window`` and ``lpc_order`` set the formant analysis of H1*-H2*.


Examples
--------

Schwa codings of female and male speakers, in one file::

   var spec = {"layer": 2, "op": "matches", "text": '[012][1-5][1-6][1-4]', "context": "kwic"}
   spec["properties"] = {"Sex": "F"}
   to_csv(run(Query(spec)), "schwa_f.csv")
   spec["properties"] = {"Sex": "M"}
   to_csv(run(Query(spec)), "schwa_m.csv")

Vowel formants with a ceiling for each sex::

   var points = [25, 50, 75]
   for sex in ["F", "M"] do
       var ceiling = 5500
       if sex == "M" then
           ceiling = 5000
       end
       var q = Query({"measure": "formants", "layer": "phone", "op": "matches", "text": '^[aeiouy]$',
           "max_frequency": ceiling, "measurement_points": points, "include_duration": true,
           "properties": {"Sex": sex}})
       to_csv(run(q), "vowels_" & sex & ".csv")
   end

The same with the ceiling chosen by Fast Track::

   var q = Query({"measure": "formants", "layer": "phone", "op": "matches", "text": '^[aeiouy]$',
       "automatic": true, "max_freq_low": 5000, "max_freq_high": 7000, "measurement_points": [25, 50, 75]})
   to_csv(run(q), "vowels_fasttrack.csv")

A pitch contour of nine points on the reading task::

   var q = Query({"measure": "pitch", "layer": 1, "op": "matches", "text": ".+",
       "measurement_points": [10, 20, 30, 40, 50, 60, 70, 80, 90], "properties": {"Task": "reading"}})
   to_csv(run(q), "contours.csv")

Running the queries saved in the project again, after adding files to the corpus::

   for q in get_queries() do
       to_csv(run(q), q.label & ".csv")
   end


Coding protocols
----------------

A coding protocol (a ``.phon-protocol`` file, under **Queries** in the project) describes codes made of fields, such as
``e1`` for a graphical *e* with a schwa. The functions below take a protocol as a ``CodingProtocol`` of the project
(:func:`get_protocol`) or as the path of a protocol file, for instance one that a plugin provides.

.. function:: get_protocols()

Returns a list of the coding protocols of the project.

------------

.. function:: get_protocol(path as String)

Returns the coding protocol of the project whose path is ``path``, or ``null`` if there is none.

------------

.. function:: validate_layer(annot as Annotation, layer, protocol)

Checks the labels of a layer (by number or name) against a protocol used as a controlled vocabulary, as
**Validate layer** does: every label that is not empty must be made of one listed value per field. Returns a
``Table``: ``checked``, the number of labels checked (empty ones are skipped), and ``mismatches``, a ``List`` with one
``Table`` per wrong label: ``event`` (its number), ``start``, ``end`` and ``text``.

Example::

   var check = validate_layer(annot, "schwa", get_protocol("/data/PFC/schwa.phon-protocol"))
   for m in check["mismatches"] do
       print("event " & m["event"] & " at " & m["start"] & " s: " & m["text"])
   end

------------

.. function:: apply_protocol(concordance as Concordance, column, protocol [, options as Table])

Splits the codes of a column (by number or name) into one new column per field of the protocol, as **Apply coding
protocol** does in the concordance view. With the option ``translate`` (``true`` by default), each value is written as
the text the protocol gives it rather than as its code. Returns a ``Table``: ``columns`` (the names of the new
columns), ``failed_rows`` (the rows whose code does not follow the protocol, left empty) and ``untranslated_rows``
(the rows with a value the protocol does not list, kept as it is).
