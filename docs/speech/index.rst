.. _speech-menu:

Speech tools
============

The ``Speech`` menu groups tools that process the speech signal itself to help populate or
enrich annotations. It contains these commands:

- **Find silences**, which detects speech regions in a sound and builds an annotation with
  alternating silence and speech intervals, optionally filled with the lines of a text file.
- **Transcribe audio**, which runs automatic speech recognition on a sound and builds an
  annotation whose intervals contain the recognized text.
- **Tag transcriptions**, which gives each word of an orthographic transcription its part of
  speech, lemma and morphological features (see :ref:`tag-parts-of-speech`).
- **Phonetize transcriptions**, which converts orthographic transcriptions into phonemic
  ones in IPA (see :ref:`phonetize-transcription`).
- **Align transcriptions**, which finds where each word and phone was said (see
  :ref:`align-transcription`), and can give each aligned word the tags of the first command.
- **Anonymize**, which hides parts of recordings, such as names, by writing copies of the
  sounds and annotations in which they are silenced, bleeped or muffled (see :ref:`anonymize`).

The commands that work on a sound (**Find silences** and **Transcribe audio**) are also in the
**Speech** submenu of a sound's context menu in the file manager, where they open with that sound
selected, and in the "…" (more commands) menu in the toolbar of sound and annotation views, where
they open with the sound of the view. Likewise, the **Speech** submenu of an annotation's context
menu tags, phonetizes or aligns the annotations selected in the file manager.

The first two tools produce a new annotation that is opened in a new tab in the viewer. The
annotation is bound to the source sound but is not saved yet. The first time you save it
(``Ctrl+S``), Phonometrica asks where to save it, suggesting a file named after the sound
(for instance ``g1f01lst.phon-annot`` for ``g1f01lst.flac``) in the sound's folder, and
adds the annotation to the current project.

The two tools are complementary. **Find silences** is the tool of choice when you
already know what was said (for example, a word list read from a prompt sheet) and you
just need the intervals, which you can then fill from a text file (see
:ref:`fill-intervals`), by hand or with a script. **Transcribe audio** is the tool of
choice when you need both the intervals and the text in one step and a rough
transcription is enough to start from.

Both tools rely on the same :ref:`pause detection <pause-detection>` settings: a choice
made in one dialog carries over to the other.

All processing runs locally on your computer. No data is sent over the network by either
tool.
