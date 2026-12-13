# PFC
Plugin for the PFC project. See http://www.projet-pfc.net

Actions (Plugins menu):

- **Add metadata**: adds the survey, task and speaker of each annotation of the project as properties, and binds each
  annotation to its sound file. It expects PFC file names: `75cab1lg.TextGrid` (survey `75c`, speaker `ab1`, task `l`),
  where the last letter (`g` or `w`) may be missing, with the sound `75cab1lw.flac` or `75cab1l.flac` (or `.wav`,
  `.mp3`).
- **Split speakers**: splits the transcription layer of an annotation into one layer per participant (one per speaker
  code, such as `E` and `AB`), without the codes and the brackets of overlaps. With an annotation open in the current
  view, the layers are added to it and it is not saved; otherwise the script asks for a file and for the file to write.
  `Scripts/split_speakers.phon` does the same from the command line (`phonometrica -r split_speakers.phon`), with its
  parameters at the top of the script.
