Annotations
===========

An ``Annotation`` contains the layers of labels that are associated with a sound file. The functions on this page read and modify annotations, and give access to the :ref:`speech tools <speech-tools-scripting>`.

A layer is designated by its number or by its name: ``get_event_count(annot, 2)`` or ``get_event_count(annot, "phones")``. If several layers have the same name, use the number. Layers and events are numbered from 1, and negative
numbers count from the end.

The following script displays the labels of a layer with their duration. In the other examples of this page, ``annot`` represents an annotation.

.. code:: phon

   var annot = get_annotations()[1]

   for i = 1 to get_event_count(annot, "phoneme") do
       var duration = get_event_end(annot, "phoneme", i) - get_event_start(annot, "phoneme", i)
       print(get_event_text(annot, "phoneme", i), duration)
   end

.. note::

   Modifications are not saved automatically: call :func:`save` at the end of the script. An annotation is :ref:`shared <clonability>` by all the variables that represent it.


Access to annotations
---------------------

.. function:: get_annotations()

Returns the list of the annotations in the project.

------------

.. function:: get_annotation(path as String)

Returns the annotation of the project whose path is ``path``, or ``null`` if it is not in the project. To open a file in all cases, use :func:`load`.

------------

.. function:: get_current_annotation()

Returns the annotation in the current view, or ``null`` if there is none. This function is only available in the application.

The modifications are visible in the view. The layers that the script adds at the end can be removed with a single **Undo**.

------------

.. function:: Annotation()

Creates an empty annotation, without any layers:

.. code:: phon

   var annot = Annotation()
   create_layer(annot, 1, "words", false)
   add_interval(annot, 1, 0.0, 0.5, "hello")
   write_as_textgrid(annot, "/home/ana/hello.TextGrid")

------------

.. function:: bind_to_sound(annot as Annotation, path as String)

Associates the annotation with the sound file ``path``, which is added to the project if necessary. As with :func:`load`, a relative path starts from the folder of the project. An error occurs if the file does not exist or is not a sound.

Fields
~~~~~~

.. list-table::
   :widths: 25 75

   * - ``path``
     - Path of the file
   * - ``sound``
     - Associated ``Sound``, or ``null``
   * - ``nlayer``
     - Number of layers
   * - ``duration``
     - Duration in seconds: that of the sound if there is one, and otherwise the end of the last event

The fields and the functions that are common to all the files, for example to read the properties, are described in :doc:`document`.


Layers
------

.. function:: get_layer_label(annot as Annotation, layer)
              set_layer_label(annot as Annotation, layer, name as String)

Read and modify the name of a layer.

------------

.. function:: get_layer_index(annot as Annotation, name as String)

Returns the number of the first layer that has this name, or 0 if there is none.

------------

.. function:: layer_has_instants(annot as Annotation, layer)

Returns ``true`` if the layer contains instants, and ``false`` if it contains intervals.

------------

.. function:: create_layer(annot as Annotation, index as Integer, name as String, has_instants as Boolean)

Creates an empty layer at the position ``index``, with instants or intervals.

Contrary to the command **Add layer** of the annotation view, this function does not create any interval. If the layer must be annotated manually afterwards, add an interval that covers the whole sound:

.. code:: phon

   var annot = get_annotations()[1]
   var last = annot.nlayer + 1
   create_layer(annot, last, "syllables", false)
   add_interval(annot, last, 0, annot.duration, "")

------------

.. function:: duplicate_layer(annot as Annotation, layer, new_index as Integer)

Copies a layer, with its name, to the position ``new_index``.

------------

.. function:: move_layer(annot as Annotation, layer, new_index as Integer)

Moves a layer. For example, ``move_layer(annot, -1, 1)`` places the last layer first.

------------

.. function:: merge_layers(annot as Annotation, layer1, layer2, name as String [, options as Table])

Creates a layer called ``name``, at the end, which combines the labels of two layers of the same type. The original layers are not modified. If two labels overlap, they are joined with ``separator`` (a space by default).

By default, overlapping intervals are divided at each boundary. With ``fuse_overlaps = true``, they become a single interval.

.. code:: phon

   # Two speakers transcribed on layers 1 and 2: one layer with the turns of both
   merge_layers(annot, 1, 2, "turns", separator = " | ")

------------

.. function:: clear_layer(annot as Annotation, layer)

Removes the text of all the events of a layer. The events themselves are kept.

------------

.. function:: remove_layer(annot as Annotation, layer)

Removes a layer.


Events
------

.. function:: get_event_count(annot as Annotation, layer)

Returns the number of events.

------------

.. function:: get_event_text(annot as Annotation, layer, event as Integer)
              set_event_text(annot as Annotation, layer, event as Integer, text as String)

Read and modify the label of an event.

------------

.. function:: get_event_start(annot as Annotation, layer, event as Integer)
              get_event_end(annot as Annotation, layer, event as Integer)

Return the start and the end of an event, in seconds. They are equal for an instant.

------------

.. function:: get_event_index(annot as Annotation, layer, time as Number)

Returns the number of the interval that contains ``time``, or of the instant at this exact time, or 0 if there is none. At the boundary between two intervals, the result is the first one.

------------

.. function:: get_event(annot as Annotation, layer, event as Integer)

Returns an event as an ``Event``, whose fields are ``annotation``, ``layer`` and ``index`` (the number of the layer and that of the event), ``start_time``, ``end_time`` and ``text``. These fields cannot be modified, and they are not updated if the annotation is edited afterwards.

------------

.. function:: get_events(annot as Annotation, layer [, t1 as Number, t2 as Number])

Returns the list of the events of a layer, or those that are located between two times, even partially. An interval that only touches this span is not included, but an instant at ``t1`` or ``t2`` is.

.. code:: phon

   # Duration of the phonemes of each word
   for word in get_events(annot, "word") do
       for phoneme in get_events(annot, "phoneme", word.start_time, word.end_time) do
           print(word.text, phoneme.text, phoneme.end_time - phoneme.start_time)
       end
   end

------------

.. function:: get_previous(event as Event)
              get_next(event as Event)

Return the preceding or the following event of the same layer, or ``null`` if there is none. Empty intervals count as events.

------------

.. function:: add_interval(annot as Annotation, layer, start as Number, end as Number, text as String)
              add_instant(annot as Annotation, layer, time as Number, text as String)

Add an event to a layer.

------------

.. function:: remove_event(annot as Annotation, layer, event as Integer)

Removes an event. In a layer of intervals, this leaves a gap. To merge an interval with its neighbor instead, use :func:`remove_anchor`.

------------

.. function:: remove_interval(annot as Annotation, layer, start as Number, end as Number)

Removes the interval that has exactly this start and this end.

------------

.. function:: remove_events(annot as Annotation, layer)

Removes all the events of a layer.

Anchors
~~~~~~~

The following functions perform the same operations as the annotation view, in which events are delimited by anchors.

.. function:: add_anchor(annot as Annotation, layer, time as Number)

Splits the interval that contains ``time`` into two intervals, the first of which keeps the text. In a layer of instants, the function adds an empty instant.

------------

.. function:: remove_anchor(annot as Annotation, layer, time as Number [, options as Table])

Merges the two intervals that share this anchor, or removes the instant. The option ``text`` determines the label of the merged interval: ``"join"`` (both labels, the default), ``"left"`` or ``"right"``.

------------

.. function:: move_anchor(annot as Annotation, layer, from as Number, to as Number)

Moves an anchor, which modifies the two intervals that share it. The anchor cannot go beyond the next or the previous one.


Labels
------

.. function:: replace_in_layer(annot as Annotation, layer, pattern, replacement as String)

Replaces a text in all the labels of a layer, or of all the layers if ``layer`` is 0, and returns the number of modified events. ``pattern`` is a ``String`` or a ``Regex``. In the latter case, ``$1`` to ``$9`` in the replacement represent the
groups of the expression; write the replacement between single quotes.

.. code:: phon

   # Remove the stress marks in all the layers
   var n = replace_in_layer(annot, 0, Regex('[ˈˌ]'), "")
   print("{n} modified labels")

------------

.. function:: fill_layer(annot as Annotation, layer, lines as List [, options as Table])

Writes each item of ``lines`` in an interval, from left to right, like the command :ref:`Fill intervals from text <fill-intervals>`, and returns the number of intervals.

.. list-table::
   :header-rows: 1
   :widths: 20 80

   * - Option
     - Value
   * - ``target``
     - Intervals to fill: ``"empty"`` (the default), ``"labeled"`` (those whose text is ``label``) or ``"all_except"`` (all those whose text is not ``label``)
   * - ``label``
     - Text of the intervals. It is ``"speech"`` by default for ``"labeled"``, must be given for ``"all_except"``, and cannot be given for ``"empty"``.
   * - ``partial``
     - ``true`` to accept a number of lines that is different from the number of intervals

.. code:: phon

   var file = File("/home/ana/transcript.txt")
   var lines = read_lines(file)
   close(file)
   fill_layer(annot, "utterances", lines, target = "labeled", label = "speech")

------------

.. function:: add_bookmark(annot as Annotation, layer, t1 as Number, t2 as Number, title as String [, notes as String])

Adds a bookmark to the project, which opens the annotation at this place, and returns it.

To check the labels of a layer against a coding protocol, see :func:`validate_layer`. To compare two layers, see :func:`compare_layers`.


Files
-----

.. function:: save(annot as Annotation)

Saves the annotation in its current format, which is either that of Phonometrica or that of Praat.

------------

.. function:: write_as_native(annot as Annotation [, path as String])
              write_as_textgrid(annot as Annotation [, path as String] [, options as Table])

Write the annotation in the format of Phonometrica (``.phon-annot``) or of Praat (``.TextGrid``). Without ``path``, the file of the annotation itself is replaced.

With the option ``metadata = true``, the TextGrid also contains the properties, the description and the sound of the annotation, in a tier named ``metadata`` (see :ref:`textgrid-metadata`). By default, it contains them only if the annotation is a TextGrid that already does.

.. code-block:: phon

   write_as_textgrid(annot, "/home/ana/s01.TextGrid", metadata = true)

------------

.. function:: write_as_elan(annot as Annotation [, path as String])

Exports the annotation to :ref:`ELAN <elan-files>`, by default in a file that has the same name with the extension ``.eaf``. If this file exists, it is replaced: if the annotation was imported from ELAN, indicate another ``path`` to keep the original, which contains more information.

------------

.. function:: import_elan(path as String, output_path as String [, options as Table])

Converts an ELAN file into an annotation in the format of Phonometrica, which is saved to ``output_path`` and returned. Each tier becomes a layer of intervals; :ref:`the other information <elan-files>`, such as the hierarchy of the tiers, is not kept. If the sound was synchronized with an offset in ELAN, the labels are shifted to match it. The annotation is associated with the media file of the ELAN document, if it is found, or with the option
``sound``.

.. code:: phon

   var folder = "/home/ana/elan"
   for name in list_directory(folder) do
       if get_extension(name) == ".eaf" then
           var path = join_path(folder, name)
           import_elan(path, strip_extension(path) & ".phon-annot")
       end
   end


Extraction and combination
--------------------------

The following functions create a new file and return the corresponding annotation, without modifying the original. The new annotation keeps the properties and the description of the original (of the first one, if there are several). The extension of ``path``
determines the format. The result is not added to the project: use ``phon.project.add_file(path)`` for this purpose.

.. function:: duplicate(annot as Annotation, path as String)

Copies an annotation.

------------

.. function:: extract_slice(annot as Annotation, t_start as Number, t_end as Number, path as String [, options as Table])

Extracts the events between two times. The new annotation starts at 0. Intervals that are partly outside this range are shortened or, with ``clip_partial = false``, omitted. The result is not associated with a sound: use the same function on the
:doc:`sound <sound>` to extract the corresponding part.

------------

.. function:: extract_layers(annot as Annotation, layers as List, path as String)

Extracts some layers, in the order of the list, for example ``extract_layers(annot, [1, 3], "/home/ana/small.TextGrid")``.

------------

.. function:: merge(base as Annotation, others as List, path as String [, options as Table])

Gathers the layers of several annotations of the same recording, for example by different annotators. The annotations must have the same duration. The result is associated with the sound of ``base``. If several layers have the same name, a number is added to it.

The option ``layers`` selects the layers: it contains one list of numbers per annotation, starting with ``base``:

.. code:: phon

   var first = get_annotations()[1]
   var second = duplicate(first, "/home/ana/second.TextGrid")

   # Layer 1 of the first annotation, and layers 2 and 3 of the second one
   var merged = merge(first, [second], "/home/ana/merged.TextGrid", layers = [[1], [2, 3]])

------------

.. function:: concatenate(annotations as List, path as String [, options as Table])

Places several annotations one after the other. They must have the same number and the same types of layers. If some of them are not associated with a sound, indicate all the durations, in seconds, with the option ``durations``. The result is not associated with a
sound: use the same function on the :doc:`sounds <sound>`, followed by :func:`bind_to_sound`.


.. _speech-tools-scripting:

Speech tools
------------

These functions correspond to the commands of the menu **Speech**. Options that are not given have the value that was last used in the corresponding dialog. To obtain the same results on all computers, indicate them explicitly.

.. function:: find_silences(sound as Sound [, options as Table])

Finds speech and silences (see :ref:`find-silences`) and returns a new annotation, which must then be written to a file.

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Option
     - Value
   * - ``detector``
     - ``"silero"`` (neural model) or ``"intensity"``
   * - ``vad_threshold``
     - Silero: minimum probability of speech, between 0 and 1
   * - ``vad_model``
     - Silero: path of another model
   * - ``silence_threshold``
     - Intensity: threshold in dB below the peak, for example -25
   * - ``min_speech``, ``min_silence``
     - Minimum durations, in seconds
   * - ``padding``
     - Duration added on each side of the speech intervals, in seconds
   * - ``layer``
     - Name of the layer (``"silences"`` by default)
   * - ``speech_label``, ``silence_label``
     - Labels of the intervals (by default ``"speech"`` and an empty text)

.. code:: phon

   var sound = get_sounds()[1]
   var annot = find_silences(sound, detector = "intensity", silence_threshold = -25, silence_label = "#")
   write_as_textgrid(annot, "/home/ana/silences.TextGrid")

------------

.. function:: transcribe(sound as Sound [, options as Table])

:ref:`Transcribes <transcribe-audio>` a sound and returns a new annotation, which must then be written to a file.

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Option
     - Value
   * - ``model``
     - Path of the Whisper model
   * - ``language``
     - Code of the language, such as ``"fr"``, or ``"auto"``
   * - ``keep_hesitations``
     - ``true`` to transcribe hesitations (the default)
   * - ``layer``
     - Name of the layer of the transcription
   * - ``pauses``
     - ``true`` to detect pauses. The options of :func:`find_silences` determine the detection.
   * - ``split_at_pauses``
     - ``true`` to create one interval per stretch of speech
   * - ``pause_layer``
     - ``true``, or a name, to add a layer of speech and silences
   * - ``speakers``
     - Number of speakers, each of whom has a separate layer
   * - ``speaker_model``
     - Path of the model that separates the speakers
   * - ``threads``
     - Number of processor threads (0 by default: all of them)

The following script transcribes a recording and aligns the result with the sound:

.. code:: phon

   var sound = load("/home/ana/interview.wav")
   var annot = transcribe(sound, model = "/home/ana/models/ggml-large-v3-turbo-q5_0.bin", language = "fr", layer = "transcription")
   align(annot, "transcription", language = "fr")
   write_as_native(annot, "/home/ana/interview.phon-annot")

------------

.. function:: align(annot as Annotation, layer [, options as Table])

:ref:`Aligns <align-transcription>` the transcription of a layer with the sound, and adds a layer of words and a layer of phones.

.. list-table::
   :header-rows: 1
   :widths: 25 75

   * - Option
     - Value
   * - ``input``
     - Content of the layer and source of the pronunciations: ``"dictionary"``, ``"espeak"`` (orthography without a dictionary) or ``"phones"`` (transcription in IPA)
   * - ``language``
     - Language of espeak-ng, such as ``"fr-fr"`` or ``"en-us"``. With a dictionary, espeak-ng pronounces the missing words; with ``""``, the intervals that contain such words are not aligned.
   * - ``dictionary``, ``user_dictionary``
     - Pronunciation dictionary, which is either the name of an installed :ref:`dictionary <pronunciation-dictionaries>` (``"lexicon-french"``) or the path of a file, and path of your additions, which have priority
   * - ``model``
     - Path of the acoustic model
   * - ``phone_map``
     - Path of the :ref:`phone map <alignment-phone-map>`, or ``""`` for none. By default, the file with the extension ``.phonemap`` that has the same name as the dictionary is used.
   * - ``words``, ``phones``
     - Names of the new layers
   * - ``check``
     - Name of a layer that indicates the phones to check, or ``""`` for none
   * - ``threshold``
     - Confidence below which a phone must be checked (0.001 by default)
   * - ``pauses``
     - ``false`` if there are no pauses between the words
   * - ``pause_label``
     - Label of the pauses (empty by default)
   * - ``refine``
     - ``false`` to keep the boundaries of the model without adjusting them to the spectrum
   * - ``word_labels``
     - For a transcription in IPA: layer that contains the orthographic words
   * - ``tags``
     - Names of the layers whose labels contain one item per word, for example ``["pos", "lemma"]``: the items are aligned with the words
   * - ``threads``
     - Number of processor threads

The result is a ``Table``. The most important keys are ``aligned``, the number of aligned intervals, ``check``, the number of phones to check, and ``problems``, the list of the intervals that could not be aligned, with the reason. With ``word_labels``, ``labeled`` is the number of intervals
that received orthographic words, and ``label_mismatches`` lists the others. With ``tags``, the corresponding keys are ``tagged`` and ``tag_mismatches``.

.. code:: phon

   tag_layer(annot, "transcription", pos_layer = "pos", lemma_layer = "lemma")
   var result = align(annot, "transcription", language = "fr-fr", tags = ["pos", "lemma"])

   print("{result["aligned"]} intervals aligned")
   for problem in result["problems"] do
       print(problem)
   end

------------

.. function:: get_dictionaries()

Returns the pronunciation dictionaries of the installed plugins, as a list of tables whose keys are ``id`` (the name to use in the option ``dictionary``), ``name``, ``description``, ``path``, ``language``, ``license``, ``citation`` (a list of references), ``plugin`` and ``version`` (those of the plugin).

.. code:: phon

   for d in get_dictionaries() do
       print("{d["id"]}: {d["license"]}")
   end

------------

.. function:: get_missing_words(annot as Annotation, layer [, options as Table])

Returns the words that :func:`align` could not pronounce with the same options or, with a dictionary, all the words that the dictionaries do not contain, even if espeak-ng can pronounce them. The keys of the result are ``words``, ``suggestions`` (a ``Table`` that associates each word with the pronunciation of espeak-ng, if a language is given) and ``symbols`` (the symbols that the model does not know).

------------

.. function:: add_pronunciation(word as String, pronunciation as String [, options as Table])

Adds a word to the user dictionary. The phones can be separated by spaces, and a phone between parentheses is optional, as in ``"p(ə)ti"``. An error indicates the symbols that the model does not know. The options are ``user_dictionary`` and ``model``, as in :func:`align`.

The following script adds all the suggestions of espeak-ng. Check them first, since they may be wrong, in particular for proper nouns.

.. code:: phon

   var options = { "dictionary": "/home/ana/french.dict", "user_dictionary": "/home/ana/my_words.dict", "language": "fr-fr" }
   var missing = get_missing_words(annot, "transcription", options)
   for word in missing["words"] do
       var pronunciation = missing["suggestions"][word]
       if pronunciation != "" then
           add_pronunciation(word, pronunciation, options)
       end
   end

------------

.. function:: phonetize(annot as Annotation, layer [, options as Table])
              phonetize(text as String [, options as Table])

Converts an orthographic transcription into IPA (see :ref:`phonetize-transcription`). For an annotation, the result is in a new layer, and the function returns a ``Table`` with the keys ``converted`` (number of intervals) and ``unknown`` (list of the words without a pronunciation). For a text, it
returns the transcription. Unknown words are written between asterisks.

The options ``input`` (``"dictionary"`` or ``"espeak"``), ``dictionary``, ``user_dictionary`` and ``language`` are the same as for :func:`align`. The option ``layer`` is the name of the new layer (``"ipa"`` by default).

.. code:: phon

   print(phonetize("le petit chat", language = "fr-fr"))

------------

.. function:: tag_layer(annot as Annotation, layer [, options as Table])

:ref:`Tags the parts of speech <tag-parts-of-speech>` of a transcription in new layers, whose labels contain one item per word. The key ``words`` of the result is the number of tagged words.

.. list-table::
   :header-rows: 1
   :widths: 43 57

   * - Option
     - Value
   * - ``pos``, ``lemma``, ``features``
     - ``true`` to create the layer of the parts of speech, the lemmas or the morphological features. By default, the first two are created.
   * - ``pos_layer``, ``lemma_layer``, ``features_layer``
     - Names of the layers (``"pos"``, ``"lemma"`` and ``"morph"`` by default)
   * - ``model``
     - Name of an installed :ref:`model <tagging-models>` (``"tagger-french"``, ``"tagger-english"``) or path of a file

------------

.. function:: get_tagging_models()

Returns the tagging models of the installed plugins, as a list of tables with the same keys as :func:`get_dictionaries`. The ``path`` is empty if the file of the model has not been downloaded yet.

------------

.. function:: anonymize(annot as Annotation, layer, sound_path as String [, options as Table])

:ref:`Replaces <anonymize>` the parts of the sound that are marked in a layer, and writes the result to ``sound_path``.

.. list-table::
   :header-rows: 1
   :widths: 25 75

   * - Option
     - Value
   * - ``match``, ``pattern``
     - Labels that mark a part to replace: ``"non_empty"`` (all the labels, the default), or ``"equals"``, ``"contains"`` or ``"regex"`` with a ``pattern``
   * - ``signal``
     - Replacement: ``"tone"`` (the default), ``"silence"``, ``"low_pass"`` (prosody without intelligible words) or ``"formula"``
   * - ``frequency``, ``level``
     - Tone: frequency (1000 Hz) and level (-20 dB)
   * - ``cutoff``
     - Low-pass filter: cutoff frequency (400 Hz)
   * - ``formula``
     - Expression of ``t`` (the time) and ``x`` (the original sample)
   * - ``ramp``
     - Duration of the transitions, in seconds (0.005)
   * - ``annotation_path``
     - Path of an anonymized copy of the annotation, associated with the new sound
   * - ``labels``
     - Labels to mask in this copy: ``"inside"`` (the events that are entirely in a replaced part, the default), ``"overlapping"`` or ``"keep"`` (none)
   * - ``replacement``
     - Text of the masked labels (``"xxx"``)

The keys of the result are ``sound``, ``annotation`` (only with ``annotation_path``), ``spans`` (number of replaced parts) and ``labels`` (number of masked labels). The labels of the layer that marks the parts are never masked: check that they do not contain the names themselves.

.. code:: phon

   anonymize(annot, "names", "/home/ana/S01_anonymous.wav", annotation_path = "/home/ana/S01_anonymous.TextGrid")
