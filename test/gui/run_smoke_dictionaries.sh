#!/bin/sh
# Offscreen GUI smoke test for the dictionaries of plugins: Download..., the list of the dialogs, updates.
#
# Usage: test/gui/run_smoke_dictionaries.sh <binary> [<folder for the pictures>]
#
# A local HTTP server stands in for GitHub: it serves a small version of github.com/jeychenne/french-lexicons, whose
# dictionaries have the same names as the real ones. In the dialog "Phonetize transcriptions", the Southern French
# dictionary is downloaded, which selects it and its language, then an annotation is phonetized with it and saved. The
# dialog is then opened again, to see that the dictionary is still selected and that "Align transcriptions" has it too.
# The plugin is then disabled: its dictionaries are no longer offered, but the choice is kept until it is enabled again.
# Finally, the plugin is uninstalled.

set -eu

BIN=${1:?usage: $0 <binary> [<folder for the pictures>]}
WORK=$(mktemp -d)
SHOTS=${2:-$WORK}
SERVER_PID=
cleanup() {
    if [ -n "$SERVER_PID" ]; then kill "$SERVER_PID" 2>/dev/null || true; fi
    rm -rf "$WORK"
}
trap cleanup EXIT

SRV="$WORK/srv"
CONF="$WORK/home/.config"
mkdir -p "$SRV" "$CONF/phonometrica/Scripts" "$WORK/tools" "$WORK/data"

cat > "$WORK/tools/prepare.py" <<'EOT'
import json, os, sys, wave, zipfile
srv, data = sys.argv[1:]
repo = os.path.join(srv, "jeychenne", "french-lexicons")
api = os.path.join(srv, "repos", "jeychenne", "french-lexicons")
entry = ('{ "id": "%s", "name": "%s", "file": "%s", "language": "fr-be", "license": "CC BY-SA 4.0", '
         '"citation": ["First reference", "Second reference"] }')
manifest = ('{ "id": "french-lexicons", "name": "French lexicons", "version": "1.0", '
            '"repository": "https://github.com/jeychenne/french-lexicons", "dictionaries": [ %s, %s ] }\n'
            % (entry % ("lexicon-french", "French (standard)", "a/french.dict"),
               entry % ("lexicon-southern-french", "French (Southern)", "b/southern.dict")))
for folder in (os.path.join(repo, "v1.0"), os.path.join(repo, "archive", "refs", "tags"), api):
    os.makedirs(folder)
with open(os.path.join(repo, "v1.0", "description.phon"), "w") as f:
    f.write(manifest)
with open(os.path.join(api, "tags"), "w") as f:
    json.dump([{"name": "v1.0"}], f)
with zipfile.ZipFile(os.path.join(repo, "archive", "refs", "tags", "v1.0.zip"), "w") as z:
    top = "french-lexicons-1.0/"
    z.writestr(top + "description.phon", manifest)
    z.writestr(top + "Dictionaries/a/french.dict", "rose\t\u0281 o z\n")
    z.writestr(top + "Dictionaries/b/southern.dict", "rose\t\u0281 \u0254 z \u0259\n")
    z.writestr(top + "Dictionaries/b/southern.phonemap", "\u0259\t\u00f8 | \u0259\n")
with wave.open(os.path.join(data, "sample.wav"), "wb") as w:
    w.setnchannels(1); w.setsampwidth(2); w.setframerate(16000); w.writeframes(bytes(32000))
with open(os.path.join(data, "sample.TextGrid"), "w") as f:
    f.write('File type = "ooTextFile"\nObject class = "TextGrid"\n\nxmin = 0\nxmax = 1\ntiers? <exists>\nsize = 1\nitem []:\n'
            '    item [1]:\n        class = "IntervalTier"\n        name = "transcription"\n        xmin = 0\n        xmax = 1\n'
            '        intervals: size = 1\n        intervals [1]:\n            xmin = 0\n            xmax = 1\n            text = "rose"\n')
EOT
python3 -I "$WORK/tools/prepare.py" "$SRV" "$WORK/data"

cat > "$WORK/tools/serve.py" <<'EOT'
import functools, http.server, sys
class Quiet(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass
server = http.server.HTTPServer(("127.0.0.1", 0), functools.partial(Quiet, directory=sys.argv[1]))
with open(sys.argv[2], "w") as f:
    f.write(str(server.server_address[1]))
server.serve_forever()
EOT
python3 -I "$WORK/tools/serve.py" "$SRV" "$WORK/port" &
SERVER_PID=$!
for _ in 1 2 3 4 5 6 7 8 9 10; do
    [ -s "$WORK/port" ] && break
    sleep 0.3
done
BASE="http://127.0.0.1:$(cat "$WORK/port")"

cat > "$CONF/phonometrica/Scripts/smoke.phon" <<EOT
phon.project.add_file("$WORK/data/sample.wav")
phon.project.add_file("$WORK/data/sample.TextGrid")
EOT

cat > "$WORK/steps1.txt" <<EOT
wait 1500
action Phonetize transcriptions...
wait 1000
type Layer to convert:=transcription
click Download...
wait 800
shot dialog=$SHOTS/download.png
click Download
wait 2500
choose dictionaryCombo=French (Southern)
shot dialog=$SHOTS/phonetize.png
click Save the annotations that are not open
click Phonetize
wait 2000
shot dialog=$SHOTS/result.png
exit
EOT
cat > "$WORK/steps2.txt" <<EOT
wait 1500
action Align transcriptions...
wait 1000
shot dialog=$SHOTS/align.png
exit
EOT
cat > "$WORK/steps-disabled.txt" <<EOT
wait 1500
action Manage plugins...
wait 800
toggle French lexicons
click Close
action Phonetize transcriptions...
wait 1000
type Layer to convert:=transcription
choose dictionaryCombo=French (Southern)
choose dictionaryCombo=southern.dict
shot dialog=$SHOTS/disabled.png
click espeak-ng (no dictionary)
click Phonetize
wait 2000
exit
EOT
cat > "$WORK/steps-enabled.txt" <<EOT
wait 1500
action Manage plugins...
wait 800
toggle French lexicons
click Close
action Align transcriptions...
wait 1000
shot dialog=$SHOTS/enabled.png
exit
EOT
cat > "$WORK/steps3.txt" <<EOT
wait 1500
action Manage plugins...
wait 800
shot dialog=$SHOTS/uninstall.png
click Uninstall...
wait 800
shot dialog=$SHOTS/uninstall-confirm.png
click Uninstall
wait 800
shot dialog=$SHOTS/uninstall-empty.png
exit
EOT

run_app() { # run_app <output file> <steps>
    HOME="$WORK/home" XDG_CONFIG_HOME="$CONF" XDG_DATA_HOME="$WORK/home/.local/share" QT_QPA_PLATFORM=offscreen \
        PHON_GUI_SMOKE=30 PHON_GITHUB_API="$BASE" PHON_GITHUB_RAW="$BASE" PHON_GITHUB_WEB="$BASE" PHON_GUI_STEPS="$2" \
        timeout 60 "$BIN" > "$1" 2>&1 || { echo "FAIL: the application exited with status $?"; cat "$1"; exit 1; }
}
run_app "$WORK/out1.txt" "$WORK/steps1.txt"
run_app "$WORK/out2.txt" "$WORK/steps2.txt"
run_app "$WORK/out-disabled.txt" "$WORK/steps-disabled.txt"
cp "$CONF/phonometrica/settings.phon" "$WORK/settings-disabled.phon"
run_app "$WORK/out-enabled.txt" "$WORK/steps-enabled.txt"
mkdir -p "$CONF/phonometrica/Plugins/mine"
echo '{ "name": "My tools", "version": "0.1" }' > "$CONF/phonometrica/Plugins/mine/description.phon"
run_app "$WORK/out3.txt" "$WORK/steps3.txt"

fails=0
check() { # check <description> <file> <fixed string>
    if [ -f "$2" ] && grep -qF -- "$3" "$2"; then
        echo "PASS $1"
    else
        echo "FAIL $1 (no line with: $3)"
        fails=$((fails + 1))
    fi
}
SETTINGS="$CONF/phonometrica/settings.phon"
check "the plugin is installed" "$WORK/out1.txt" "Installed French lexicons 1.0"
check "the downloaded dictionary is selected" "$SETTINGS" "french-lexicons/Dictionaries/b/southern.dict"
check "so is its phone map, for the alignment" "$SETTINGS" "Dictionaries/b/southern.phonemap"
# The dialog only has a language, and this option, in a build with WITH_ESPEAK.
if grep -q '"espeak_missing"' "$SETTINGS"; then
    check "so is its language" "$SETTINGS" '"language":"fr-be"'
else
    echo "SKIP so is its language (this build has no espeak-ng)"
fi
check "the transcription is phonetized with it" "$WORK/data/sample.TextGrid" "ʁɔzə"
undone=$(grep -h '^\[steps\]' "$WORK/out-disabled.txt" | uniq | tr '\n' ';' || true)
if [ "$undone" = "[steps] not done: choose dictionaryCombo=French (Southern);[steps] not done: choose dictionaryCombo=southern.dict;" ]; then
    echo "PASS the dictionaries of a disabled plugin are not offered"
else
    echo "FAIL the dictionaries of a disabled plugin are not offered ($undone)"
    fails=$((fails + 1))
fi
if grep -q '"espeak_missing"' "$SETTINGS"; then
    check "the dialog was used while the plugin was disabled" "$WORK/settings-disabled.phon" '"input":"espeak"'
fi
check "the choice is kept while the plugin is disabled" "$WORK/settings-disabled.phon" "french-lexicons/Dictionaries/b/southern.dict"
if [ ! -d "$CONF/phonometrica/Plugins/french-lexicons" ] && [ -d "$CONF/phonometrica/Plugins/mine" ]; then
    echo "PASS the selected plugin, and no other, is uninstalled"
else
    echo "FAIL the selected plugin, and no other, is uninstalled"
    fails=$((fails + 1))
fi
if grep -h '^\[steps\]' "$WORK/out1.txt" "$WORK/out2.txt" "$WORK/out-enabled.txt" "$WORK/out3.txt"; then
    echo "FAIL every step finds its target"
    fails=$((fails + 1))
fi
if [ "$fails" -ne 0 ]; then
    cat "$WORK/out1.txt" "$WORK/out2.txt" "$WORK/out-disabled.txt" "$WORK/out-enabled.txt" "$SETTINGS"
    exit 1
fi
echo "smoke_dictionaries: OK"
