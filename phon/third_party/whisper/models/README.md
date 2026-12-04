# Bundled VAD model

`ggml-silero-v6.2.0.bin` (885,098 bytes) is the Silero VAD v6.2.0 voice activity detection
model converted to GGML format for whisper.cpp. Phonometrica ships it so that the optional
"skip silences" (VAD) mode of the Transcribe dialog works without a separate download.

- **Source:** <https://huggingface.co/ggml-org/whisper-vad> (`ggml-silero-v6.2.0.bin`)
- **SHA-256:** `2aa269b785eeb53a82983a20501ddf7c1d9c48e33ab63a41391ac6c9f7fb6987`
- **Original model:** Silero VAD, <https://github.com/snakers4/silero-vad>
- **License:** MIT (Silero Team)

At build time the file is copied next to the executable (`<build>/models/`, or
`Contents/Resources/models/` inside the macOS bundle); on Linux it is installed to
`<prefix>/share/phonometrica/models/`. `TranscribeDialog` looks for it in those places.

To update: download the new `ggml-silero-*.bin` from the repository above, replace the file
here, and update `PHON_VAD_MODEL_FILE` in the top-level `CMakeLists.txt` and
`VAD_MODEL_FILE` in `phon/gui/transcribe_dialog.cpp`.
