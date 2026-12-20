.. _anonymize:

Anonymization
=============

Recordings often contain personal information (names, places, phone numbers) that must be
hidden before they are shared. **Anonymize** writes a copy of a sound in which chosen parts are
replaced, together with a copy of its annotation bound to the new sound, in which the labels of
these parts can be replaced too. The copies are named after their source with a suffix
(``_anon`` by default, e.g. ``interview_anon.wav`` and ``interview_anon.TextGrid``) and added to
the project next to it. The source files are not modified.

The command is in three places:

- the "…" (more commands) menu of sound and annotation views anonymizes the sound of the view;
- ``Speech > Anonymize...`` does the same for the current view, and when no sound is shown, offers
  every annotation of the project bound to a sound, which you can untick;
- right-clicking one or several annotations in the file manager anonymizes them (each must be bound
  to its sound).

.. screenshot:: anonymize
   :alt: The sound, the parts to anonymize, their replacement and the output files

Parts to anonymize
------------------

The parts are either:

- **the selection** of the view, for a quick job: select the name in the view (clicking an interval
  selects it), then choose **Anonymize...**;
- **the intervals of a layer whose label** is not empty, is a given text, contains it, or matches a
  regular expression. This is the way to anonymize several parts at once, and many files in a batch:
  mark the parts to hide in a layer of their own (for instance a layer named ``anon``, with an
  interval labelled ``x`` over each name), or use the labels of an existing layer (such as words
  transcribed between angle brackets, with the regular expression ``^<.*>$``). For several
  annotations, the layer is found by its name; the files that do not have it, or in which no label
  matches, are skipped, and the dialog says so. A layer named after anonymization (e.g. ``anon``)
  is chosen by default.

Keeping the marks in a layer also documents what was anonymized: the layer is copied unchanged into
the anonymized annotation.

Replacement
-----------

Each part can be replaced by:

- **silence**;
- **a tone** (the usual "beep"): a pure tone, by default at 1000 Hz and -20 dB below full scale;
- **a formula** of ``t``, the time in seconds from the start of the sound, and ``x``, the original
  sample (between -1 and 1), with the functions and constants of :ref:`transform` (including
  ``sin``, ``cos`` and ``tan``). For instance ``0.05 * sin(2*pi*500*t)`` is a soft 500 Hz tone,
  ``0.05 * (sin(2*pi*440*t) + sin(2*pi*660*t))`` a chord, and ``x * sin(2*pi*30*t)`` modulates
  the original signal;
- **the low-pass filtered signal**: only the frequencies below the cutoff (400 Hz by default) are
  kept, with the same linear-phase filters as :ref:`process-sound`. This classic technique keeps
  the melody, rhythm and loudness of speech, which can still be studied, but makes the words
  unintelligible. Listen to the result: if a word can still be made out, lower the cutoff.

To avoid clicks, the replacement fades in over a few milliseconds (5 ms by default) just before each
part and fades out just after it, with raised-cosine ramps: the whole part is always replaced, and
the original signal is untouched outside the parts and their fades. Parts that are closer than two
fades are merged. The sample rate, the channels (all of which are anonymized) and the bit depth of
the source are kept, and so is its duration, so that the annotation stays aligned with the new
sound.

Labels
------

The labels of the anonymized parts may reveal as much as the sound (the transcription of a name, for
instance). When a copy of the annotation is written, you can keep them, replace the labels of the
events that lie **inside** the parts (the default), or replace those of the events that
**overlap** them, even partly, with a text of your choice (``xxx`` by default). Empty labels are
left alone, and so is the layer that marks the parts. Note that a longer interval, such as a whole
sentence that contains a name, only lies partly in a part: either choose the second option, which
replaces its whole label, or edit it by hand in the copy.

Always listen to the anonymized sound, and check the annotation, before you share them.
