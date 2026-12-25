#!/bin/sh
# Offscreen GUI smoke test for the tagging models of plugins: Download... in "Tag transcriptions".
#
# Usage: test/gui/run_smoke_tagging_model.sh <binary> <model.gguf> [<folder for the pictures>]
#
# A local HTTP server stands in for GitHub: it serves a small version of github.com/jeychenne/french-tagger, whose
# description points to the model given as an argument (tagger-fr-camembertv2-v1-f16.gguf). The plugin and the file are
# downloaded, and an annotation is tagged. Then a script names the model. Needs a build with WITH_WHISPER.

set -eu

BIN=${1:?usage: $0 <binary> <model.gguf> [<folder for the pictures>]}
MODEL=$(realpath "${2:?model}")
WORK=$(mktemp -d)
SHOTS=${3:-$WORK}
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
import hashlib, json, os, sys, zipfile
srv, data, model = sys.argv[1:]
repo = os.path.join(srv, "jeychenne", "french-tagger")
api = os.path.join(srv, "repos", "jeychenne", "french-tagger")
digest = hashlib.sha256()
with open(model, "rb") as f:
    while block := f.read(1 << 20):
        digest.update(block)
manifest = ('{ "id": "french-tagger", "name": "French tagger", "version": "1.0", '
            '"repository": "https://github.com/jeychenne/french-tagger", "models": [ { "id": "tagger-french", "type": "tagging", '
            '"name": "French (spoken)", "url": "https://github.com/files/model.gguf", "size": %d, "sha256": "%s", '
            '"license": "CC BY-SA 4.0", "citation": "The reference" } ] }\n' % (os.path.getsize(model), digest.hexdigest()))
for folder in (os.path.join(repo, "v1.0"), os.path.join(repo, "archive", "refs", "tags"), api, os.path.join(srv, "files")):
    os.makedirs(folder)
os.symlink(model, os.path.join(srv, "files", "model.gguf"))
with open(os.path.join(repo, "v1.0", "description.phon"), "w") as f:
    f.write(manifest)
with open(os.path.join(api, "tags"), "w") as f:
    json.dump([{"name": "v1.0"}], f)
with zipfile.ZipFile(os.path.join(repo, "archive", "refs", "tags", "v1.0.zip"), "w") as z:
    z.writestr("french-tagger-1.0/description.phon", manifest)
for name in ("sample", "other"):
    with open(os.path.join(data, name + ".TextGrid"), "w") as f:
        f.write('File type = "ooTextFile"\nObject class = "TextGrid"\n\nxmin = 0\nxmax = 1\ntiers? <exists>\nsize = 1\nitem []:\n'
                '    item [1]:\n        class = "IntervalTier"\n        name = "transcription"\n        xmin = 0\n        xmax = 1\n'
                '        intervals: size = 1\n        intervals [1]:\n            xmin = 0\n            xmax = 1\n'
                '            text = "les petites maisons"\n')
EOT
python3 -I "$WORK/tools/prepare.py" "$SRV" "$WORK/data" "$MODEL"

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
phon.project.add_file("$WORK/data/sample.TextGrid")
EOT
cat > "$WORK/steps.txt" <<EOT
wait 1500
action Tag transcriptions...
wait 1000
type Layer to tag:=transcription
shot dialog=$SHOTS/tag-empty.png
click Download...
wait 800
shot dialog=$SHOTS/tag-download.png
click Download
wait 6000
shot dialog=$SHOTS/tag.png
click Save the annotations that are not open
click Tag
wait 8000
shot dialog=$SHOTS/tag-result.png
exit
EOT
cat > "$WORK/named.phon" <<EOT
var models = get_tagging_models()
print("{models[1]["id"]} {models[1]["version"]}")
phon.project.add_file("$WORK/data/other.TextGrid")
var annot = get_annotations()[1]
tag_layer(annot, 1, { "model": "tagger-french" })
print(get_event_text(annot, 2, 1))
EOT

export HOME="$WORK/home" XDG_CONFIG_HOME="$CONF" XDG_DATA_HOME="$WORK/home/.local/share" QT_QPA_PLATFORM=offscreen
PHON_GUI_SMOKE=45 PHON_GITHUB_API="$BASE" PHON_GITHUB_RAW="$BASE" PHON_GITHUB_WEB="$BASE" PHON_GUI_STEPS="$WORK/steps.txt" \
    timeout 90 "$BIN" > "$WORK/out1.txt" 2>&1 || { echo "FAIL: the application exited with status $?"; cat "$WORK/out1.txt"; exit 1; }
timeout 60 "$BIN" -r "$WORK/named.phon" > "$WORK/out2.txt" 2>&1 || true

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
MODELS="$WORK/home/.local/share/phonometrica/Models"
check "the plugin is installed" "$WORK/out1.txt" "Installed French tagger 1.0"
if cmp -s "$MODEL" "$MODELS/model.gguf"; then echo "PASS the file of the model is downloaded"; else echo "FAIL the file of the model is downloaded"; fails=$((fails + 1)); fi
check "its references are next to it" "$MODELS/model-LICENSE.txt" "The reference"
check "so is the text of the license" "$MODELS/model-LICENSE.txt" "Attribution-ShareAlike 4.0 International"
check "the model is remembered by name" "$SETTINGS" '"model_id":"tagger-french"'
check "the transcription is tagged" "$WORK/data/sample.TextGrid" "DET ADJ NOUN"
check "a script lists the model" "$WORK/out2.txt" "tagger-french 1.0"
check "a script names the model" "$WORK/out2.txt" "DET ADJ NOUN"
if grep -h '^\[steps\]' "$WORK/out1.txt"; then
    echo "FAIL every step finds its target"
    fails=$((fails + 1))
fi
if [ "$fails" -ne 0 ]; then
    cat "$WORK/out1.txt" "$WORK/out2.txt" "$SETTINGS"
    exit 1
fi
echo "smoke_tagging_model: OK"
