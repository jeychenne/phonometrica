#!/bin/sh
# Offscreen GUI smoke test for align() (forced alignment from scripts).
#
# Usage: test/gui/run_smoke_align.sh <binary> <model.gguf> <sound.wav> <annotation.TextGrid> <dictionary> [<language> [<tagger.gguf>]]
#
# The annotation's first layer must hold an orthographic transcription covered (mostly) by the dictionary. See
# smoke_align.phon. Needs a build with WITH_WHISPER. With an espeak-ng language code (e.g. fr-fr; needs WITH_ESPEAK),
# the layer is also aligned without a dictionary. With a part-of-speech tagging model (tagger-fr-camembertv2-v1-f16.gguf),
# the transcription is tagged and the tags are copied onto the aligned words.

set -eu

BIN=${1:?usage: $0 <binary> <model.gguf> <sound.wav> <annotation.TextGrid> <dictionary>}
MODEL=${2:?model}
SOUND=${3:?sound}
ANNOT=${4:?annotation}
DICT=${5:?dictionary}
LANG_CODE=${6:-}
TAGGER=${7:-}
HERE=$(cd "$(dirname "$0")" && pwd)
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

mkdir -p "$WORK/home/.config/phonometrica/Scripts" "$WORK/data"
cp "$SOUND" "$WORK/data/sample.wav"
cp "$ANNOT" "$WORK/data/sample.TextGrid"
sed -e "s|__BASE__|$WORK|" -e "s|__MODEL__|$MODEL|g" -e "s|__DICT__|$DICT|g" -e "s|__LANG__|$LANG_CODE|g" -e "s|__TAGGER__|$TAGGER|g" "$HERE/smoke_align.phon" \
    > "$WORK/home/.config/phonometrica/Scripts/zz_smoke_align.phon"

if HOME="$WORK/home" QT_QPA_PLATFORM=offscreen PHON_GUI_SMOKE=45 \
       timeout 150 "$BIN" > "$WORK/app_output.txt" 2>&1; then
    :
else
    status=$?
    if [ "$status" -eq 124 ]; then
        echo "WARNING: app did not quit within the smoke window (killed)" >&2
    else
        echo "FAIL: app exited with status $status" >&2
        tail -20 "$WORK/app_output.txt" >&2
        exit 1
    fi
fi

if [ ! -f "$WORK/probe_result.txt" ]; then
    echo "FAIL: probe produced no result file (startup script did not run?)" >&2
    exit 1
fi

cat "$WORK/probe_result.txt"
grep -q "^ALL OK$" "$WORK/probe_result.txt" || {
    echo "FAIL: see probe output above" >&2
    exit 1
}
echo "smoke_align: OK"
