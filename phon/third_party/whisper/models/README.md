# Bundled VAD model

`ggml-silero-v6.2.0.bin` (885,098 bytes) is the Silero VAD v6.2.0 voice activity detection
model converted to GGML format for whisper.cpp. Phonometrica ships it so that Silero speech
detection (the Transcribe dialog, pause detection, and `find_silences()` and `transcribe()` in
scripts) works without a separate download.

- **Source:** <https://huggingface.co/ggml-org/whisper-vad> (`ggml-silero-v6.2.0.bin`)
- **SHA-256:** `2aa269b785eeb53a82983a20501ddf7c1d9c48e33ab63a41391ac6c9f7fb6987`
- **Original model:** Silero VAD, <https://github.com/snakers4/silero-vad>
- **License:** MIT (Silero Team)

At build time the file is copied next to the executable (`<build>/models/`, or
`Contents/Resources/models/` inside the macOS bundle); on Linux it is installed to
`<prefix>/share/phonometrica/models/`. The Windows installer does not use the build tree:
`packaging/windows/setup.iss` ships the copy from this directory and installs it into `<app>\models\`.
`SpeechDetector::default_vad_model()` in `phon/application/speech_tools.cpp` looks for it in
all of those places.

To update: download the new `ggml-silero-*.bin` from the repository above and replace the
file here, deleting the old one: `packaging/windows/setup.iss` takes every `*.bin` in this directory, so a
leftover model would be shipped as dead weight. Then update the file name in three places:
`PHON_VAD_MODEL_FILE` in the top-level `CMakeLists.txt`, and `VAD_MODEL_FILE` in
`phon/application/speech_tools.cpp` and `phon/gui/pause_detection_widget.cpp`.
