#!/bin/sh
# Offscreen GUI smoke test for tag_layer() (part-of-speech tagging from scripts).
#
# Usage: test/gui/run_smoke_tag.sh <binary> <model.gguf>
#
# The model is the French tagging model (tagger-fr-camembertv2-v1-f16.gguf, see tools/convert_tagger.py). See
# smoke_tag.phon. Needs a build with WITH_WHISPER.

set -eu

BIN=${1:?usage: $0 <binary> <model.gguf>}
MODEL=${2:?model}
HERE=$(cd "$(dirname "$0")" && pwd)
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

mkdir -p "$WORK/home/.config/phonometrica/Scripts" "$WORK/data"
cat > "$WORK/data/sample.TextGrid" <<'EOT'
File type = "ooTextFile"
Object class = "TextGrid"

xmin = 0
xmax = 3
tiers? <exists>
size = 1
item []:
    item [1]:
        class = "IntervalTier"
        name = "transcription"
        xmin = 0
        xmax = 3
        intervals: size = 3
        intervals [1]:
            xmin = 0
            xmax = 1
            text = "je pense que l'homme est venu hier"
        intervals [2]:
            xmin = 1
            xmax = 2
            text = "..."
        intervals [3]:
            xmin = 2
            xmax = 3
            text = "qu'est-ce qu'il a dit, euh, au marché du village ?"
EOT
sed -e "s|__BASE__|$WORK|" -e "s|__MODEL__|$MODEL|g" "$HERE/smoke_tag.phon" \
    > "$WORK/home/.config/phonometrica/Scripts/zz_smoke_tag.phon"

if HOME="$WORK/home" QT_QPA_PLATFORM=offscreen PHON_GUI_SMOKE=20 \
       timeout 90 "$BIN" > "$WORK/app_output.txt" 2>&1; then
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
echo "smoke_tag: OK"
