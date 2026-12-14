#!/bin/sh
# Offscreen GUI smoke test for the "Split speakers" action of the PFC plugin (Scripts/split_speakers_dialog.phon in
# https://github.com/jeychenne/PFC) on an annotation open in a view.
#
# Usage: test/gui/run_smoke_split_speakers.sh <binary> <PFC plugin folder>
#
# The PFC plugin is not part of this repository: give the folder of a clone of its repository (or of an installed
# copy). The driver installs it in a throwaway profile, opens a small PFC-style annotation in a view (PHON_GUI_OPEN),
# and triggers the action (PHON_GUI_ACTION). In smoke mode the dialog is accepted with its defaults (the transcription
# layer, and every code found in it), and the report, which view_text would show, is written on stderr. The test
# checks that the view adopted the three new layers, that the report has the expected counts, and that the annotation
# was not saved.

set -eu

BIN=${1:?usage: $0 <binary> <PFC plugin folder>}
PFC=${2:?usage: $0 <binary> <PFC plugin folder>}
if [ ! -f "$PFC/description.phon" ]; then
    echo "FAIL: $PFC is not a plugin folder (no description.phon)"
    exit 1
fi
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

mkdir -p "$WORK/home/.config/phonometrica/Plugins" "$WORK/data"
cp -r "$PFC" "$WORK/home/.config/phonometrica/Plugins/PFC"
rm -rf "$WORK/home/.config/phonometrica/Plugins/PFC/.git"
cat > "$WORK/data/sample.TextGrid" <<'EOT'
File type = "ooTextFile"
Object class = "TextGrid"

xmin = 0
xmax = 4
tiers? <exists>
size = 1
item []:
    item [1]:
        class = "IntervalTier"
        name = "Transcription"
        xmin = 0
        xmax = 4
        intervals: size = 4
        intervals [1]:
            xmin = 0
            xmax = 1
            text = "AB : Elles se laissent pas faire là <E : Oui> hein."
        intervals [2]:
            xmin = 1
            xmax = 2
            text = ""
        intervals [3]:
            xmin = 2
            xmax = 3
            text = "AB : Moins mais un peu. E : Oui. AB : Hein."
        intervals [4]:
            xmin = 3
            xmax = 4
            text = "E : votre euh <AB : Oui ah on allait> <TC : (rires)> bon."
EOT
before=$(cksum < "$WORK/data/sample.TextGrid")

# The action runs 3 s after start. Opening the file adds it to the (unsaved) default project, and at the end of the
# smoke window the main window asks whether to save the project or the modified annotation, which nobody can answer
# offscreen: the app is stopped by the timeout instead, and the file is checked before that, while the app runs.
HOME="$WORK/home" XDG_CONFIG_HOME="$WORK/home/.config" QT_QPA_PLATFORM=offscreen PHON_GUI_SMOKE=8 \
    PHON_GUI_OPEN="$WORK/data/sample.TextGrid" PHON_GUI_ACTION="Split speakers" \
    timeout 15 "$BIN" > "$WORK/app_output.txt" 2>&1 &
APP=$!
sleep 6
after=$(cksum < "$WORK/data/sample.TextGrid")
wait $APP || true

failures=0
expect() {
    if grep -qF -- "$1" "$WORK/app_output.txt"; then
        echo "PASS $2"
    else
        echo "FAIL $2 (no line with: $1)"
        failures=$((failures + 1))
    fi
}

expect 'Layers added to "sample.TextGrid" (not saved).' "the action split the annotation open in the view"
expect 'Layer 2 "AB": 3 non-empty intervals out of 4, 16 words' "layer AB"
expect 'Layer 3 "E": 3 non-empty intervals out of 4, 5 words' "layer E"
expect 'Layer 4 "TC": 1 non-empty intervals out of 4, 1 words' "layer TC"
expect '[script] 3 layer(s) added to the view of' "the view shows the new layers"

if [ "$after" = "$before" ]; then
    echo "PASS the annotation was not saved"
else
    echo "FAIL the annotation file was changed"
    failures=$((failures + 1))
fi

if [ "$failures" -ne 0 ]; then
    echo "--- app output ---" >&2
    cat "$WORK/app_output.txt" >&2
    exit 1
fi
echo "smoke_split_speakers: OK"
