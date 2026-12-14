#!/bin/sh
# Offscreen GUI smoke test for installing and updating plugins (PLAN-plugins.md §8.5-8.6).
#
# Usage: test/gui/run_smoke_plugin_install.sh <binary>
#
# A local HTTP server stands in for GitHub (PHON_GITHUB_API, PHON_GITHUB_RAW, PHON_GITHUB_WEB): it serves the tags of a
# repository test/plugx, the description.phon of each tag, release notes, and the archives. The app runs four times
# against one throwaway profile:
#
#   1. install version 0.3 from a ZIP file;
#   2. install from GitHub (address of a release archive): v0.6 needs Phonometrica 99.0, so v0.5 is installed, over
#      0.3, which is backed up; v0.5's description.phon says 0.4.9, which is reported;
#   3. check for updates once v0.7 (and v0.8, which needs 99.0) exist: v0.7 is installed;
#   4. check again once v0.9 exists, whose initialize.phon has a syntax error: the update fails and 0.7 is put back;
#   5. run the background check of startup once v1.0 exists: it reports the update without applying it, and a second
#      start the same day does not check again.
#
# After each installation, the plugin's action appends its version to Plugins/log.txt.

set -eu

BIN=${1:?usage: $0 <binary>}
WORK=$(mktemp -d)
SERVER_PID=
cleanup() {
    if [ -n "$SERVER_PID" ]; then kill "$SERVER_PID" 2>/dev/null || true; fi
    rm -rf "$WORK"
}
trap cleanup EXIT

SRV="$WORK/srv"
P="$WORK/home/.config/phonometrica/Plugins"
mkdir -p "$SRV" "$P" "$WORK/tools"

# make_versions <tag:version:requires[:broken]>... : write the tags list, each tag's description.phon and archive.
cat > "$WORK/tools/make_versions.py" <<'EOT'
import json, os, sys, zipfile
srv = sys.argv[1]
tags = []
for spec in sys.argv[2:]:
    parts = spec.split(":")
    tag, version, requires = parts[0], parts[1], parts[2]
    broken = len(parts) > 3
    tags.append({"name": tag})
    manifest = ('{ "name": "PlugX", "version": "%s", "requires": "%s", '
                '"actions": [ { "name": "X run", "target": "run.phon" } ] }\n' % (version, requires))
    raw = os.path.join(srv, "test", "plugx", tag)
    os.makedirs(raw, exist_ok=True)
    with open(os.path.join(raw, "description.phon"), "w") as f:
        f.write(manifest)
    run = ('var f = File(get_directory(get_plugin_directory("plugx")) & "/log.txt", "a")\n'
           'write_line(f, "x " & get_plugin_version("plugx"))\n'
           'close(f)\n')
    archive_dir = os.path.join(srv, "test", "plugx", "archive", "refs", "tags")
    os.makedirs(archive_dir, exist_ok=True)
    top = "plugx-" + tag.lstrip("v") + "/"
    with zipfile.ZipFile(os.path.join(archive_dir, tag + ".zip"), "w") as z:
        z.writestr(top + "description.phon", manifest)
        z.writestr(top + "Scripts/run.phon", run)
        z.writestr(top + "initialize.phon", "var broken = (\n" if broken else "var ok = true\n")
    notes = os.path.join(srv, "repos", "test", "plugx", "releases", "tags")
    os.makedirs(notes, exist_ok=True)
    with open(os.path.join(notes, tag), "w") as f:
        json.dump({"tag_name": tag, "body": "Notes for " + tag}, f)
tags_dir = os.path.join(srv, "repos", "test", "plugx")
os.makedirs(tags_dir, exist_ok=True)
with open(os.path.join(tags_dir, "tags"), "w") as f:
    json.dump(tags, f)
EOT

cat > "$WORK/tools/serve.py" <<'EOT'
import functools, http.server, sys
handler = functools.partial(http.server.SimpleHTTPRequestHandler, directory=sys.argv[1])
class Quiet(handler.func):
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

run_app() { # run_app <output file> <extra env...>
    out=$1; shift
    status=0
    env HOME="$WORK/home" XDG_CONFIG_HOME="$WORK/home/.config" QT_QPA_PLATFORM=offscreen PHON_GUI_SMOKE=7 \
        PHON_GITHUB_API="$BASE" PHON_GITHUB_RAW="$BASE" PHON_GITHUB_WEB="$BASE" PHON_GUI_ACTION="X run" "$@" \
        timeout 60 "$BIN" > "$out" 2>&1 || status=$?
    if [ "$status" -ne 0 ] && [ "$status" -ne 124 ]; then
        echo "FAIL: app exited with status $status"
        cat "$out"
        exit 1
    fi
}

fails=0
check() { # check <description> <file> <fixed string>
    if [ -f "$2" ] && grep -qF -- "$3" "$2"; then
        echo "PASS $1"
    else
        echo "FAIL $1 (no line with: $3)"
        fails=$((fails + 1))
    fi
}
LOG="$P/log.txt"

# --- 1. ZIP -------------------------------------------------------------------------------------------------------
python3 -I - "$WORK/plugx.zip" <<'EOT'
import sys, zipfile
manifest = '{ "name": "PlugX", "version": "0.3", "actions": [ { "name": "X run", "target": "run.phon" } ] }\n'
run = ('var f = File(get_directory(get_plugin_directory("plugx")) & "/log.txt", "a")\n'
       'write_line(f, "x " & get_plugin_version("plugx"))\nclose(f)\n')
with zipfile.ZipFile(sys.argv[1], "w") as z:
    z.writestr("plugx/description.phon", manifest)
    z.writestr("plugx/Scripts/run.phon", run)
EOT
run_app "$WORK/out1.txt" PHON_GUI_PLUGIN_ZIP="$WORK/plugx.zip"
check "1: installed from a ZIP file" "$WORK/out1.txt" "Installed PlugX 0.3"
check "1: the installed plugin runs" "$LOG" "x 0.3"

# --- 2. GitHub install --------------------------------------------------------------------------------------------
python3 -I "$WORK/tools/make_versions.py" "$SRV" v0.5:0.4.9:1.0 v0.6:0.6:99.0
run_app "$WORK/out2.txt" PHON_GUI_PLUGIN_INSTALL="https://github.com/test/plugx/archive/refs/tags/v0.6.zip"
check "2: the newest compatible version is installed" "$WORK/out2.txt" "Installed PlugX 0.4.9"
check "2: the newer, incompatible version is mentioned" "$WORK/out2.txt" "PlugX 0.6 needs Phonometrica 99.0"
check "2: a tag that disagrees with description.phon is reported" "$WORK/out2.txt" 'tagged v0.5 on GitHub, but its description.phon gives version "0.4.9"'
check "2: the replaced version is backed up" "$P/.backup/plugx/description.phon" '"version": "0.3"'
check "2: the new version runs" "$LOG" "x 0.4.9"
check "2: the source is remembered" "$WORK/home/.config/phonometrica/settings.phon" "https://github.com/test/plugx"

# --- 3. update ----------------------------------------------------------------------------------------------------
python3 -I "$WORK/tools/make_versions.py" "$SRV" v0.5:0.4.9:1.0 v0.6:0.6:99.0 v0.7:0.7:1.0 v0.8:0.8:99.0
run_app "$WORK/out3.txt" PHON_GUI_PLUGIN_UPDATE=1
check "3: the update is applied" "$WORK/out3.txt" "Updated: PlugX 0.7"
check "3: the updated plugin runs" "$LOG" "x 0.7"
check "3: the previous version is backed up" "$P/.backup/plugx/description.phon" '"version": "0.4.9"'

# --- 4. failed update ---------------------------------------------------------------------------------------------
python3 -I "$WORK/tools/make_versions.py" "$SRV" v0.5:0.4.9:1.0 v0.7:0.7:1.0 v0.9:0.9:1.0:broken
run_app "$WORK/out4.txt" PHON_GUI_PLUGIN_UPDATE=1
check "4: the failure is reported" "$WORK/out4.txt" "PlugX could not be loaded"
check "4: the previous version is put back" "$WORK/out4.txt" "The previous version was put back."
check "4: the installed version is still 0.7" "$P/plugx/description.phon" '"version": "0.7"'
if [ "$(grep -c '^x 0.7$' "$LOG")" -eq 2 ]; then
    echo "PASS 4: the previous version still runs"
else
    echo "FAIL 4: the previous version still runs"
    fails=$((fails + 1))
fi
if [ -d "$P/.staging" ]; then
    echo "FAIL no staging folder is left behind"
    fails=$((fails + 1))
else
    echo "PASS no staging folder is left behind"
fi

# --- 5. background check -------------------------------------------------------------------------------------------
# What startup does: report the update without applying it, then not check again the same day. Run 4's check
# recorded today's date for plugx: clear it first.
python3 -I - "$WORK/home/.config/phonometrica/settings.phon" <<'EOT'
import json, sys
with open(sys.argv[1]) as f:
    # The file starts with a comment banner; the rest is JSON.
    settings = json.loads("".join(line for line in f if not line.lstrip().startswith("#")))
settings["plugins"]["plugx"]["last_check"] = 0
with open(sys.argv[1], "w") as f:
    json.dump(settings, f)
EOT
python3 -I "$WORK/tools/make_versions.py" "$SRV" v0.7:0.7:1.0 v1.0:1.0:1.0
run_app "$WORK/out5.txt" PHON_GUI_PLUGIN_CHECK=1
check "5: the background check reports the update" "$WORK/out5.txt" "Plugin updates available: PlugX 1.0"
check "5: it does not apply it" "$P/plugx/description.phon" '"version": "0.7"'
run_app "$WORK/out6.txt" PHON_GUI_PLUGIN_CHECK=1
if grep -qF "Plugin updates available" "$WORK/out6.txt"; then
    echo "FAIL 5: a plugin is checked at most once a day"
    fails=$((fails + 1))
else
    echo "PASS 5: a plugin is checked at most once a day"
fi

if [ "$fails" -ne 0 ]; then
    for i in 1 2 3 4 5 6; do echo "--- app output $i ---"; cat "$WORK/out$i.txt"; done
    echo "--- log ---"; cat "$LOG" 2>/dev/null || true
    exit 1
fi
echo "smoke_plugin_install: OK"
