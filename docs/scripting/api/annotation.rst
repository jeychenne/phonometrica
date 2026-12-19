Annotations
===========

This page documents the ``Annotation`` type, which corresponds to a time-aligned annotation of a sound file, on one or more layers. ``Annotation`` is :ref:`non-clonable <clonability>`.

In every function of this page, a layer (``layer_index``, ``layer``, ``index``) is given by its number (1-based,
negative from the end) or by its label, for instance ``get_event_count(annot, "phones")``. A label must name exactly
one layer: if several layers have the same label, give the layer's number. The positions of :func:`create_layer`,
:func:`duplicate_layer` and :func:`move_layer` (where the layer goes) are numbers. Events are numbered from 1, and
negative numbers count from the end.


Functions
---------


.. class:: Annotation


.. function:: get_annotations()

Return a list of all the annotations in the current project.

------------


.. function:: Annotation()

Create and return a fresh empty ``Annotation`` (native format, no path, no layers). Layers and events are then
added with the regular API (``create_layer``, ``add_interval``, ``add_instant``), and the result can be written to
disk with ``write_as_native`` or ``write_as_textgrid``. This is useful to generate annotations from scratch in a
script.

Example::

   var annot = Annotation()
   create_layer(annot, 1, "words", false)
   add_interval(annot, 1, 0.0, 0.5, "hello")
   write_as_textgrid(annot, "/tmp/hello.TextGrid")

------------


.. function:: get_annotation(path as String)

Return the ``Annotation`` object from the current project whose path is ``path``, or ``null`` if there is no such
annotation. If the object exists but is not an annotation, an error is thrown. The file must already be in the project:
:func:`load` opens a file whether or not it is (and adds it to the project), and ``phon.project.add_file(path)`` adds
it. In a script run from the command line, the project is empty at first, so use :func:`load`.


------------

.. function:: get_current_annotation()

Return the ``Annotation`` object loaded in the current view, or ``null`` if the current view is not an annotation view.
This function is only available in the graphical interface.

A script can change the annotation of a view directly. Layers that it adds after the last layer (with ``create_layer``,
``duplicate_layer``, ``merge_layers``, ``tag_layer``, ``align``...) appear in the view when the script ends, as one change
that can be undone. The annotation is not saved: save it from the view, or call ``save``.


------------

.. function:: bind_to_sound(annot as Annotation, path as String)

Binds the annotation to the sound file whose path is ``path``. If the sound file is not in the current project,
it will be automatically imported.

------------

.. function:: get_layer_count(annot as Annotation)

Returns the number of annotation layers.

------------

.. function:: get_layer_label(annot as Annotation, layer_index as Integer)


Gets the layer's label.

------------

.. function:: anonymize(annot as Annotation, layer, sound_path as String [, options as Table])

Replaces the stretches of the annotation's sound that a layer (by number or name) marks, as **Speech > Anonymize**
does, and writes the new sound to ``sound_path`` (its format follows the extension). With the option
``annotation_path``, a copy of the annotation is written there too, with the labels inside the stretches masked
(except on the marking layer) and bound to the new sound. Neither file is added to the project. Options:

* ``match``: which labels mark a stretch: ``"non_empty"`` (the default), ``"equals"``, ``"contains"`` or ``"regex"``,
  with ``pattern`` for the last three (``match`` is ``"regex"`` if only ``pattern`` is given);
* ``signal``: what replaces the stretches: ``"tone"`` (the default), ``"silence"``, ``"formula"`` (an expression of
  ``t``, the time, and ``x``, the original sample) or ``"low_pass"`` (the words are no longer understood, but pitch,
  rhythm and loudness remain); ``frequency`` (1000 Hz) and ``level`` (−20 dB) of the tone, ``formula``, ``cutoff``
  (400 Hz) of the filter, and ``ramp`` (0.005 s), the fade between the original signal and the replacement;
* ``labels``: which labels of the copy are masked: ``"inside"`` (events entirely inside a stretch, the default),
  ``"overlapping"`` or ``"keep"``; ``replacement``: the masking text (``"xxx"``).

Returns a ``Table``: ``sound``, ``annotation`` (``null`` without ``annotation_path``), ``spans`` (the number of
stretches) and ``labels`` (the number of labels masked).

Example::

   var r = anonymize(annot, "names", "/data/anon/S01.wav", annotation_path = "/data/anon/S01.phon-annot")
   phon.project.add_file("/data/anon/S01.phon-annot")

------------

.. function:: fill_layer(annot as Annotation, layer, lines as List [, options as Table])

Puts lines of text into the intervals of a layer (by number or name), in time order, as **Fill intervals from text**
does, and returns the number of intervals filled. Options:

* ``target``: which intervals receive the lines: ``"empty"`` (those with no text, the default), ``"labelled"`` (those
  whose text is ``label``, ``"speech"`` by default, as left by :func:`find_silences`) or ``"all_except"`` (all but
  those whose text is ``label``, for instance the silence label);
* ``label``: see ``target``;
* ``partial``: by default, there must be as many lines as intervals; with ``partial = true``, as many intervals as
  possible are filled.

Example::

   var lines = split(read_file("/data/transcript.txt"), "\n")
   fill_layer(annot, "utterances", lines, target = "labelled", label = "speech")
   save(annot)

------------

.. function:: add_bookmark(annot as Annotation, layer, t1 as Number, t2 as Number, title as String [, notes as String])

Adds a bookmark to the project on the stretch from ``t1`` to ``t2`` of a layer (by number or name), as **Bookmark this
selection** does in the annotation view, and returns it. A bookmark opens the annotation at that place.

------------

.. function:: get_layer_index(annot as Annotation, label as String)

Returns the number of the first layer whose label is ``label``, or 0 if there is none.

------------

.. function:: replace_in_layer(annot as Annotation, layer_index as Integer, pattern as Regex, replacement as String)
              replace_in_layer(annot as Annotation, layer_index as Integer, text as String, replacement as String)

Replaces text in the labels of a layer, or of every layer if ``layer_index`` is 0, as **Edit > Replace all** does in
the annotation view, and returns the number of events whose label changed. With a regular expression, every match is
replaced as by :func:`replace`: the replacement can use ``$1`` to ``$9``, ``${n}``, ``$0`` and ``$$`` (write it in
single quotes), and the text it inserts is not searched again. With a string, every occurrence is replaced; the
search is case-sensitive (use a ``Regex`` with the ``"caseless"`` flag to ignore case). The annotation is not saved:
call :func:`save` to keep the result.

Example::

   # Remove the stress marks of a phonetic transcription on every layer, then save.
   var n = replace_in_layer(annot, 0, Regex('[ˈˌ]'), "")
   print(n & " labels changed")
   save(annot)

------------

.. function:: set_layer_label(annot as Annotation, layer_index as Integer, new_label as String)


Sets the layer's label.


------------

.. function:: get_event_count(annot as Annotation, layer_index as Integer)

Returns the number of events on a given layer. 


------------

.. function:: get_event_start(annot as Annotation, layer_index as Integer, event_index as Integer)

Gets the start time of an event on a given layer. Note that if the event is an instant, its start time is equal to
its end time.

------------

.. function:: get_event_end(annot as Annotation, layer_index as Integer, event_index as Integer)

Gets the end time of an event on a given layer. Note that if the event is an instant, its end time is equal to
its start time.

------------

.. function:: get_event_text(annot as Annotation, layer_index as Integer, event_index as Integer)


Gets the text of an event on a given layer.

------------

.. function:: set_event_text(annot as Annotation, layer_index as Integer, event_index as Integer, text as String)


Sets the text of an event on a given layer.

------------

.. function:: get_event_index(annot as Annotation, layer_index as Integer, time as Number)


Returns the number of the event at ``time``: on an interval layer, the interval that contains it; on an instant
layer, the instant exactly at that time. Returns 0 if there is none (a gap between intervals, or no instant there). At
a boundary shared by two intervals, the first of the two (the one that ends there) is returned.

------------

.. function:: add_interval(annot as Annotation, layer_index as Integer, start as Number, end as Number, text as String)

Add a new interval on a given layer.

------------

.. function:: add_instant(annot as Annotation, layer_index as Integer, time as Number, text as String)

Add a new instant on a given layer.

------------

.. function:: remove_interval(annot as Annotation, layer_index as Integer, start as Number, end as Number)

Remove the interval with exactly these start and end times from the specified layer; this leaves a gap. On an
instant layer, give the same time twice to remove the instant at that time. To remove an event by its number, use
:func:`remove_event`; to merge two intervals, :func:`remove_anchor`.

------------

.. function:: remove_events(annot as Annotation, layer_index as Integer)

Remove all events from the specified layer.

------------

.. function:: remove_event(annot as Annotation, layer_index as Integer, event_index as Integer)

Remove one event, given by its number (1-based, negative from the end). On an interval layer, this leaves a gap, as
:func:`remove_interval` does; to merge two intervals instead, use :func:`remove_anchor`.

------------

.. function:: add_anchor(annot as Annotation, layer_index as Integer, time as Number)

Add an anchor at ``time``, as in the annotation view: on an interval layer, the interval that contains ``time`` is
split in two (its text stays in the left part); on an instant layer, an empty instant is added. An error is raised if
there is already an anchor at that time, or no interval to split.

------------

.. function:: remove_anchor(annot as Annotation, layer_index as Integer, time as Number [, options as Table])

Remove the anchor at ``time``: on an interval layer, the two intervals on each side are merged; on an instant layer,
the instant is removed. The option ``text`` says what the merged interval keeps: ``"join"`` (the default, both texts
separated by a space, as in the view), ``"left"`` or ``"right"``. An error is raised if there is no anchor at that time;
the first and last boundaries of an interval layer cannot be removed.

------------

.. function:: move_anchor(annot as Annotation, layer_index as Integer, from as Number, to as Number)

Move the anchor at ``from`` to ``to``. On an interval layer, both intervals that share the anchor change; on an
instant layer, the instant moves. The order of the events never changes: an error is raised if ``to`` would reach or
pass a neighbouring anchor, or is negative.

------------

.. function:: create_layer(annot as Annotation, index as Integer, name as String, has_instants as Boolean)

Creates a new, empty annotation layer at the given index. If ``has_instants`` is ``true``, the layer
contains point events (instants); otherwise, it contains intervals. Fill it with ``add_interval`` or ``add_instant``.

The layer is empty even if the annotation is bound to a sound. This is unlike *Add layer* in an annotation view,
which puts an empty interval over the whole sound so that you can split it with anchors. To prepare an interval
layer for annotation by hand in a script, add that interval yourself::

   create_layer(annot, 1, "words", false)
   add_interval(annot, 1, 0, annot.sound.duration, "")

Example::

   var annot = get_annotations()[1]
   # Add a new interval layer at the end
   create_layer(annot, get_layer_count(annot) + 1, "syllables", false)

------------

.. function:: remove_layer(annot as Annotation, index as Integer)

Removes the annotation layer at the given index.

------------

.. function:: clear_layer(annot as Annotation, index as Integer)

Clears the text of all the events on the layer at the given index. The events themselves (and the layer) are kept;
use ``remove_events`` to delete the events instead.

------------

.. function:: duplicate_layer(annot as Annotation, index as Integer, new_index as Integer)

Duplicates the layer at ``index`` and inserts the copy at ``new_index``.

------------

.. function:: move_layer(annot as Annotation, index as Integer, new_index as Integer)

Moves the layer at ``index`` so that it becomes the layer at ``new_index``. The layers in between shift by one
position; the other layers do not move. Like other indices, a negative index counts from the end.

Example::

   var annot = get_annotations()[1]
   # Put the last layer first
   move_layer(annot, -1, 1)

------------

.. function:: merge_layers(annot as Annotation, layer1 as Integer, layer2 as Integer, name as String [, options as Table])

Merges two layers of ``annot`` into a new layer called ``name``, which is added after the last layer. The source
layers are left as they are. Both layers must have intervals, or both instants.

For interval layers, only labelled intervals count: where only one of the layers has a labelled interval, the new layer
has that interval. Where labelled intervals of both layers overlap, there are two ways of merging them:

* by default, every boundary of both layers is kept: the overlapping intervals are cut where either of them starts or
  ends, and each piece gets the labels of the intervals that cover it;
* if ``fuse_overlaps`` is ``true``, the overlapping intervals are fused into a single interval that spans them all.

The options are ``separator`` and ``fuse_overlaps`` (``false`` by default). The labels of overlapping intervals are
joined with ``separator`` (a space by default); two identical labels on the same
stretch are kept once. The rest of the time, from the earliest to the latest boundary of either layer, is filled with
empty intervals.

For instant layers, the new layer has the instants of both layers; instants at the same time become one instant, whose
labels are joined with ``separator``.

Example::

   # Two speakers transcribed on layers 1 and 2: one layer with the turns of both
   merge_layers(annot, 1, 2, "turns", separator = " | ")

------------

.. function:: layer_has_instants(annot as Annotation, index as Integer)

Returns ``true`` if the layer contains point events (instants), ``false`` if it contains intervals.

------------

.. function:: save(annot as Annotation)

Saves the annotation to disk in its current format (native XML or TextGrid, depending on the file's type).

------------

.. function:: write_as_native(annot as Annotation [, path as String])

Saves the annotation in Phonometrica's native XML format. If ``path`` is provided, the annotation is written
to that path; otherwise, it is saved in place.

------------

.. function:: write_as_textgrid(annot as Annotation [, path as String])

Exports the annotation as a Praat TextGrid file. If ``path`` is provided, the annotation is written
to that path; otherwise, it is saved in place.


------------

.. function:: write_as_elan(annot as Annotation [, path as String])

Exports the annotation as an ELAN file (``.eaf``), as **Export to ELAN** does. Without ``path``, the file is written
next to the annotation, with the extension ``.eaf``. Every layer becomes a tier; empty intervals are left out, since
ELAN tiers need not cover the whole file, and instants become short annotations, which :func:`import_elan` reads back
as instants. Times are rounded to the millisecond.

------------

.. function:: import_elan(path as String, output_path as String [, options as Table])

Reads an ELAN file into a new annotation, writes it in Phonometrica's format to ``output_path`` and returns it, as
**File > Import ELAN** does. The annotation is not added to the project (call ``phon.project.add_file(output_path)``
for that). Every tier becomes an interval layer named after it, the gaps between its annotations becoming empty
intervals. The annotation is bound to the media file of the ELAN document if it is found, or to the sound given by the
option ``sound`` (a path or a ``Sound``); the interval layers then reach the end of the sound.

Example::

   for eaf in list_directory("/data/elan") do
       if ends_with(eaf, ".eaf") then
           var out = replace(eaf, ".eaf", ".phon-annot")
           import_elan(join_path("/data/elan", eaf), join_path("/data/elan", out))
       end
   end


------------


Structural transformations
~~~~~~~~~~~~~~~~~~~~~~~~~~

These functions produce a **new** annotation file on disk and return a fresh ``Annotation`` handle.
They do not modify the source, and they do not add the result to the current project — call
``phon.project.add_file(path)`` if you want the new file in the project. Properties, description, and (where
the operation preserves it) sound binding are inherited from the source; for multi-source
operations, property collisions are resolved in favour of the first input (the base, for :func:`merge`).

The on-disk format of the result is inferred from the output path's extension (``.phon-annot`` →
native, ``.TextGrid`` → Praat TextGrid). A path with neither extension gets the extension of the source's format (the
base's, for :func:`merge`): the ``path`` field of the returned annotation gives the file's actual name.


.. function:: duplicate(annot as Annotation, path as String)

Writes a copy of ``annot`` to ``path`` and returns the new ``Annotation``. The output format
follows the source.

------------

.. function:: extract_layers(annot as Annotation, indices as List, path as String)

Extracts the layers whose 1-based indices appear in ``indices`` into a new annotation at
``path`` and returns it. Indices must be distinct and in range; the order in the result follows
the order of ``indices``. The sound binding is preserved (duration is unchanged).

For example, to extract only the first and third layers::

    var small = extract_layers(annot, [1, 3], "/tmp/small.phon-annot")

------------

.. function:: merge(base as Annotation, others as List, path as String [, options as Table])

Builds a new annotation at ``path`` whose layers are the layers of ``base`` followed by the layers
of each annotation in ``others`` (in list order). All annotations must have the same effective
duration within 1 ms (the bound sound's duration if available, otherwise the maximum event end
time). The sound binding and description are inherited from ``base``. Layer-label collisions in
the output are disambiguated by appending ``" (2)"``, ``" (3)"``, and so on. Returns the new
``Annotation``.

To keep only some layers, give the option ``layers``: a list with one list of layer indices per annotation, ``base`` first and then
the annotations of ``others`` in order. The layers are put in the new annotation in the order given. A list may be
empty, but at least one layer must be kept. For example, to take the first layer of ``a`` and the second and third
layers of ``b``::

    var merged = merge(a, [b], "/tmp/merged.phon-annot", layers = [[1], [2, 3]])

------------

.. function:: extract(annot as Annotation, t_start as Number, t_end as Number, path as String [, options as Table])

Extracts the time slice ``[t_start, t_end]`` from ``annot`` into a new annotation at ``path`` and
returns it. Event times in the result are shifted so the slice starts at zero. The option ``clip_partial`` is ``true``
by default.

How intervals are handled:

* fully outside the slice → dropped;
* fully inside → kept and shifted;
* partially overlapping → kept and clipped to the slice when ``clip_partial`` is true,
  dropped otherwise.

Instants are not affected by ``clip_partial`` — an instant at time *t* is kept iff
``t_start <= t <= t_end``.

The sound binding is **not** inherited: the bound sound no longer matches the new duration. To
extract a matching sound slice, call :func:`extract` on the sound (see :ref:`sound-type`).

------------

.. function:: concatenate(sources as List, path as String [, options as Table])

Concatenates the annotations in ``sources`` end-to-end into a new annotation at ``path`` and
returns it. Events from source *i* are shifted by the cumulative duration offset. All sources
must have the same number of layers and matching layer kinds (interval vs. instant) at each index;
layer labels and the on-disk format are taken from the first source.

Without the option ``durations``, every source must be bound to a sound (the bound sound's duration is
used). Otherwise, ``durations`` must give one duration in seconds per source, in the same order. Use it when any
source is unbound — inferring durations from "maximum
event end" would silently truncate an annotation with meaningful trailing silence.

The result is **not** bound to any sound. To build a bound concatenation, concatenate the matching
sounds separately with :func:`concatenate` and call ``bind_to_sound`` on the result. (With a list of sounds,
:func:`concatenate` concatenates sounds: see :ref:`sound-type`.)

------------


.. function:: find_silences(sound as Sound [, options as Table])

Finds the speech and the silences in ``sound``, as **Speech > Find silences** does (see :ref:`find-silences`), and returns
a new ``Annotation`` bound to the sound, with one layer of speech and silence intervals covering the whole sound. The
annotation has no file yet: write it with :func:`write_as_native` or :func:`write_as_textgrid`.

Without ``options``, the settings of the last use of the dialog are used. ``options`` may contain:

- ``layer``: the name of the layer (``"silences"`` by default).
- ``detector``: ``"silero"`` (a neural speech detector, which needs a build with whisper and its model) or
  ``"intensity"`` (an intensity threshold, as Praat's *To TextGrid (silences)*).
- ``vad_model``: the path of the Silero model (by default, the one installed with Phonometrica).
- ``vad_threshold``: Silero's speech probability threshold, between 0 and 1.
- ``silence_threshold``: the intensity method's threshold, in dB below the peak (-25 by default).
- ``min_speech``, ``min_silence``, ``padding``: the shortest speech region and the shortest silence that are kept, and
  the padding added on each side of the speech regions, in seconds, for the detector in use.
- ``speech_label``, ``silence_label``: the labels of the intervals (``"speech"`` and an empty label by default).

Example::

   var snd = load("/data/interview.wav")
   var annot = find_silences(snd, detector = "intensity", silence_label = "#")
   write_as_textgrid(annot, "/data/interview.TextGrid")

------------

.. function:: transcribe(sound as Sound [, options as Table])

Transcribes ``sound`` with whisper, as **Speech > Transcribe** does (see :ref:`transcribe-audio`), and returns a new
``Annotation`` bound to the sound: a transcription layer (one per speaker with several speakers), and a layer of
speech and silence intervals if asked for. The annotation has no file yet. This needs a build of Phonometrica with
whisper and a whisper model. A transcription that lasts more than two seconds prints its progress in the console.

Without ``options``, the settings of the last use of the dialog are used (with one speaker). ``options`` may contain:

- ``model``: the path of the whisper model (ggml).
- ``language``: an ISO 639-1 code such as ``"fr"``, or ``"auto"``.
- ``keep_hesitations``: whether whisper writes hesitations such as *euh* (``true`` by default).
- ``layer``: the name of the transcription layer.
- ``pauses``: detect pauses (``true`` or ``false``); with them, ``split_at_pauses`` gives one interval per speech
  region, and ``pause_layer`` (``true``, ``false``, or the name of the layer) adds the speech and silence layer.
- ``speakers``: the number of speakers (with 2 or more, pauses are detected and each speaker gets a layer);
  ``speaker_model``: the path of the speaker model, if it was not downloaded in the dialog.
- ``threads``: the number of threads (0, the default, for as many as the processor has).
- the options of :func:`find_silences` that set pause detection (``detector``, ``vad_threshold``, ``min_speech``...).

Example (a whole pipeline: transcription, then forced alignment)::

   var snd = load("/data/interview.wav")
   var annot = transcribe(snd, model = "/models/ggml-large-v3-turbo-q5_0.bin", language = "fr")
   align(annot, "transcription", language = "fr")
   write_as_native(annot, "/data/interview.phon-annot")

------------

.. function:: align(annot as Annotation, layer_index as Integer [, options as Table])


Aligns the transcriptions in the intervals of layer ``layer_index`` with the sound of the annotation (forced
alignment, see :ref:`align-transcription`), and appends a word layer and a phone layer to the annotation, and a
layer of phones to check if requested. The annotation is not saved: call ``save`` to keep the result.

Without ``options``, the settings of the last use of the **Align transcription** dialog are used (since a script
cannot ask for pronunciations, **Missing words** set to *Suggest* amounts to *Type their pronunciation*). ``options``
may contain the following keys, which override them:

- ``model``: path of the acoustic model (GGUF);
- ``input``: ``"dictionary"`` (orthographic transcription and a pronunciation dictionary), ``"espeak"``
  (orthographic transcription pronounced by espeak-ng, without a dictionary) or ``"phones"`` (phonemic
  transcription in IPA);
- ``dictionary``: path of a pronunciation dictionary in MFA format (implies ``input = "dictionary"``);
- ``user_dictionary``: path of a second dictionary, checked first;
- ``phone_map``: path of a phone map, which says which symbols of the acoustic model each phone is aligned with
  (see :ref:`alignment-phone-map`); ``""`` for none. When ``dictionary`` is given without ``phone_map``, the phone
  map next to the dictionary (same name, extension ``.phonemap``) is used if there is one; when neither is given, the
  one chosen in the dialog;
- ``word_labels``: with ``input = "phones"``, an orthographic interval layer (index or name) whose words label the
  word layer when an interval has as many orthographic words as IPA words (see :ref:`align-transcription`);
- ``language``: espeak-ng language code, such as ``"fr-fr"``, ``"en-us"`` or ``"en-gb"`` (``"fr"`` and ``"en"`` are
  accepted too; the **Language** list of the dialog shows the codes). With a dictionary, words missing from it are
  pronounced by espeak-ng in this language; ``""`` turns this off. Given without ``dictionary`` or ``input``, it
  selects ``input = "espeak"``;
- ``words``, ``phones``: names of the layers to create (default ``"words"`` and ``"phones"``);
- ``check``: name of the layer of phones to check, or ``""`` for none;
- ``threshold``: confidence below which a phone is marked (between 0 and 1, default 0.001);
- ``pauses``: whether pauses are allowed between words (default ``true``);
- ``refine``: whether boundaries are refined at spectral changes (default ``true``);
- ``pause_label``: label of pauses (default ``""``);
- ``threads``: number of threads (default: number of cores, at most 8);
- ``tags``: names of layers with one item per word of the transcription (a list, or one string with the names
  separated by spaces), such as those made by ``tag_layer``. For each, a layer with the intervals of the word layer is
  added after it, named after both (``"words-pos"``...), each word with its item (see **Tag the words with** in
  :ref:`align-transcription`). The layers must exist; without ``options``, the names saved by the dialog are used and
  those missing from the annotation are skipped.

Returns a table with the number of intervals aligned (``aligned``), the number of phones marked for checking
(``check``), a list of the intervals that could not be aligned, with the reason (``problems``), and, with
``word_labels``, the number of intervals labelled with orthographic words (``labelled``) and a list of those that kept
their IPA words (``label_mismatches``); with ``tags``, the number of intervals whose words were tagged (``tagged``)
and a list of those whose words were not, because the number of items differs from the number of words
(``tag_mismatches``). Unlike the
dialog, the function does not ask for unknown words: if a language is set, they are pronounced by espeak-ng without
review; otherwise, intervals that contain them are skipped and listed in ``problems``.

Examples::

    var annot = get_current_annotation()
    var options = { "model": "/data/models/wav2vec2-xlsr-53-espeak-f16.gguf", "dictionary": "/data/french_mfa.dict" }
    var result = align(annot, 1, options)
    print "Aligned: ", result["aligned"]

    # No dictionary: every word is pronounced by espeak-ng.
    result = align(annot, 1, { "language": "en-us" })

    # Tag the transcription, then align it with the part of speech and lemma of each word.
    tag_layer(annot, 1)
    result = align(annot, 1, { "language": "fr-fr", "tags": ["pos", "lemma"] })

------------


.. function:: get_missing_words(annot as Annotation, layer [, options as Table])

Finds what :func:`align` could not align in a layer (by number or name) with these options, as the review step of
**Align transcription** does, so that the missing pronunciations can be added first. It takes the options of
:func:`align` (``model``, ``dictionary``, ``user_dictionary``, ``language``...) and loads the model. With a dictionary,
it lists the words missing from the dictionaries; with a ``language`` as well, each comes with espeak-ng's suggested
pronunciation, to check. With espeak-ng alone, it lists the words espeak-ng cannot pronounce. Returns a ``Table``:
``words`` (the missing words, lowercased, in order of appearance), ``suggestions`` (a ``Table`` from each word to its
suggested pronunciation, ``""`` if there is none) and ``symbols`` (phone symbols the model does not know).

------------

.. function:: add_pronunciation(word as String, pronunciation as String [, options as Table])

Adds a pronunciation to the user dictionary, which :func:`align`, :func:`phonetize` and :func:`get_missing_words` read
before the main dictionary. The pronunciation is written with the phones of the model, separated by spaces or not
(``"p ə t i"`` or ``"pəti"``); a phone in parentheses is optional (``"p(ə)ti"``). The phones are checked against the
model: a symbol it does not know is an error that lists it. Options: ``user_dictionary`` (the file to add to) and
``model``, as in :func:`align`; by default, those of the **Align transcription** dialog.

Example (adding espeak-ng's suggestions as they are, which is better checked by ear first)::

   var options = {"model": model, "dictionary": dict, "user_dictionary": "/data/my_words.dict", "language": "fr-fr"}
   var missing = get_missing_words(annot, "words", options)
   for w in missing["words"] do
       var p = missing["suggestions"][w]
       if p != "" then
           add_pronunciation(w, p, options)
       end
   end
   align(annot, "words", options)

------------

.. function:: phonetize(annot as Annotation, layer_index as Integer [, options as Table])


Converts the orthographic transcription in the intervals of layer ``layer_index`` into a phonemic one in IPA
(grapheme-to-phoneme conversion, see :ref:`phonetize-transcription`), and appends it to the annotation as a new
interval layer with the same intervals. Words are separated by spaces, phones of several letters are written with a
tie bar, and words that cannot be converted are copied between asterisks. The result can be aligned with ``align``
and ``"input": "phones"``. The annotation is not saved.

Without ``options``, the settings of the last use of the **Phonetize transcription** dialog are used. ``options`` may
contain the following keys:

- ``input``: ``"dictionary"`` (pronunciation dictionary, and espeak-ng for missing words if a language is set) or
  ``"espeak"`` (espeak-ng only);
- ``dictionary``: path of a pronunciation dictionary in MFA format (implies ``input = "dictionary"``);
- ``user_dictionary``: path of a second dictionary, checked first;
- ``language``: espeak-ng language code, as for ``align``; given without ``dictionary`` or ``input``, it selects
  ``input = "espeak"``;
- ``layer``: name of the layer to create (default ``"ipa"``).

Returns a table with the number of intervals converted (``converted``) and the list of the words that could not be
converted (``unknown``).

Example::

    var annot = get_current_annotation()
    var result = phonetize(annot, 1, { "language": "fr-fr", "layer": "ipa" })
    # ... check and correct the new layer, then align it, with the words of layer 1 in the word layer:
    align(annot, annot.nlayer, { "input": "phones", "word_labels": 1 })

------------

.. function:: phonetize(text as String [, options as Table])

Returns the phonemic transcription of a text, as a string, with the same rules and options as above (except
``layer``): words separated by spaces, words that cannot be converted between asterisks.

Example::

    print(phonetize("le petit chat", dictionary = "/data/french_mfa.dict"))

------------


.. function:: tag_layer(annot as Annotation, layer_index as Integer [, options as Table])


Tags the words of the orthographic transcription in the intervals of layer ``layer_index`` with their part of speech,
lemma and morphological features (see :ref:`tag-parts-of-speech`), and appends one new interval layer per kind of
label, with the same intervals, in the order part of speech, lemma, features. Each layer has one item per word,
separated by spaces; the labels of the parts of a word are joined with ``+`` (``DET+NOUN`` for *l'homme*). Empty
intervals, and intervals without words, are left empty. The annotation is not saved.

Without ``options``, the settings of the last use of the **Tag parts of speech** dialog are used. ``options`` may
contain the following keys:

- ``model``: path of the tagging model (GGUF);
- ``pos``, ``lemma``, ``features``: whether to create the layer of parts of speech, lemmas and morphological features
  (default ``true``, ``true`` and ``false``);
- ``pos_layer``, ``lemma_layer``, ``features_layer``: names of the layers to create (default ``"pos"``, ``"lemma"``
  and ``"morph"``).

Returns a table with the number of words tagged (``words``).

Example::

    var annot = get_current_annotation()
    var result = tag_layer(annot, 1, { "features": true })
    print "Tagged: ", result["words"], " words"

------------


Fields
------

.. attribute:: path

Returns the path of the annotation file.


------------

.. attribute:: sound

Returns the ``Sound`` object to which the annotation is bound, or ``null`` if it is not bound to any sound.


------------

.. attribute:: nlayer

Returns the number of layers in the annotation.

------------

.. attribute:: duration

Returns the duration of the annotation, in seconds: that of its sound if it is bound to one, otherwise the end of
its last event.
