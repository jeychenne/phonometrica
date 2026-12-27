#!/bin/sh
# Offscreen GUI smoke test for plugins that cannot be loaded: they can be replaced and uninstalled.
#
# Usage: test/gui/run_smoke_plugin_broken.sh <binary> [<folder for pictures>]
#
# Each case has its own throwaway profile, and they run at the same time:
#
#   github     a plugin with an error is replaced by the version of a repository (a local server stands in for GitHub);
#   zip        the same from a ZIP file, when the plugin is in a folder that does not have its name;
#   uninstall  a plugin with an error is uninstalled from the dialog, and its entry leaves the menu;
#   failed     the new version has an error too: the previous folder is put back.

set -eu

BIN=${1:?usage: $0 <binary> [<folder for pictures>]}
WORK=$(mktemp -d)
SHOTS=${2:-$WORK}
SERVER_PID=
cleanup() {
    if [ -n "$SERVER_PID" ]; then kill "$SERVER_PID" 2>/dev/null || true; fi
    rm -rf "$WORK"
}
trap cleanup EXIT
mkdir -p "$WORK/srv" "$WORK/tools"

cat > "$WORK/tools/make.py" <<'EOT'
import json, os, sys, zipfile
work = sys.argv[1]
def manifest(version):
    return '{ "name": "PlugX", "id": "plugx", "version": "%s", "actions": [ { "name": "X run", "target": "run.phon" } ] }\n' % version
def archive(path, version, broken=False):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with zipfile.ZipFile(path, "w") as z:
        z.writestr("plugx/description.phon", manifest(version))
        z.writestr("plugx/Scripts/run.phon", "print(1)\n")
        z.writestr("plugx/initialize.phon", "var broken = (\n" if broken else "var ok = true\n")
def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as f:
        f.write(text)
def installed(case, folder):
    p = os.path.join(work, case, ".config/phonometrica/Plugins", folder)
    write(p + "/description.phon", manifest("0.1"))
    write(p + "/Scripts/run.phon", "print(1)\n")
    write(p + "/initialize.phon", "var broken = (\n")
installed("github", "plugx")
installed("zip", "plugx-0.1")
installed("uninstall", "plugx")
installed("failed", "plugx")
archive(work + "/good.zip", "0.2")
archive(work + "/bad.zip", "0.3", True)
archive(work + "/srv/test/plugx/archive/refs/tags/v0.2.zip", "0.2")
write(work + "/srv/test/plugx/v0.2/description.phon", manifest("0.2"))
write(work + "/srv/repos/test/plugx/tags", json.dumps([{"name": "v0.2"}]))
EOT
python3 -I "$WORK/tools/make.py" "$WORK"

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
python3 -I "$WORK/tools/serve.py" "$WORK/srv" "$WORK/port" &
SERVER_PID=$!
for _ in 1 2 3 4 5 6 7 8 9 10; do
    [ -s "$WORK/port" ] && break
    sleep 0.3
done
BASE="http://127.0.0.1:$(cat "$WORK/port")"

cat > "$WORK/steps.txt" <<EOT
action PlugX (failed to load)
action Manage plugins...
shot dialog=$SHOTS/uninstall.png
click Uninstall...
shot dialog=$SHOTS/confirm.png
click Uninstall
shot dialog=$SHOTS/after.png
click Close
action PlugX (failed to load)
EOT

run_app() { # run_app <case> <extra env...>
    name=$1; shift
    status=0
    env HOME="$WORK/$name" XDG_CONFIG_HOME="$WORK/$name/.config" QT_QPA_PLATFORM=offscreen PHON_GUI_SMOKE=10 \
        PHON_GITHUB_API="$BASE" PHON_GITHUB_RAW="$BASE" PHON_GITHUB_WEB="$BASE" "$@" \
        timeout 60 "$BIN" > "$WORK/$name.txt" 2>&1 || status=$?
    echo "exit status $status" >> "$WORK/$name.txt"
}
run_app github PHON_GUI_PLUGIN_INSTALL="https://github.com/test/plugx" & P1=$!
run_app zip PHON_GUI_PLUGIN_ZIP="$WORK/good.zip" & P2=$!
run_app uninstall PHON_GUI_STEPS="$WORK/steps.txt" & P3=$!
run_app failed PHON_GUI_PLUGIN_ZIP="$WORK/bad.zip" & P4=$!
wait $P1 $P2 $P3 $P4

fails=0
report() { # report <status> <description>
    if [ "$1" -eq 0 ]; then echo "PASS $2"; else echo "FAIL $2"; fails=$((fails + 1)); fi
}
has() { # has <description> <file> <fixed string>
    r=0; grep -qF -- "$3" "$2" 2>/dev/null || r=1; report $r "$1"
}
gone() { # gone <description> <path>
    r=0; [ ! -e "$2" ] || r=1; report $r "$1"
}
for name in github zip uninstall failed; do
    has "$name: the plugin is not loaded at first" "$WORK/$name.txt" "[plugin error]"
    has "$name: the application ends normally" "$WORK/$name.txt" "exit status 0"
done
P=.config/phonometrica/Plugins
has "github: the user is told what is replaced" "$WORK/github.txt" "which is not loaded"
has "github: the new version is installed" "$WORK/github.txt" "Installed PlugX 0.2"
has "github: the old one is backed up" "$WORK/github/$P/.backup/plugx/description.phon" '"version": "0.1"'
has "zip: the user is told what is replaced" "$WORK/zip.txt" "which is not loaded"
has "zip: the new version is installed" "$WORK/zip/$P/plugx/description.phon" '"version": "0.2"'
gone "zip: the old folder is not left behind" "$WORK/zip/$P/plugx-0.1"
# The entry is there (disabled) before the plugin is uninstalled, but not after: the step is tried twice, and only the
# first one finds it.
r=0; [ "$(grep -F "PlugX (failed to load)" "$WORK/uninstall.txt" | sort -u | wc -l)" -eq 2 ] || r=1
last=$(grep -F "PlugX (failed to load)" "$WORK/uninstall.txt" | tail -2 | tr '\n' ' ')
case "$last" in *disabled:*) r=1 ;; esac
report $r "uninstall: the entry leaves the menu"
gone "uninstall: the folder is deleted" "$WORK/uninstall/$P/plugx"
has "failed: the failure is reported" "$WORK/failed.txt" "could not be loaded either"
has "failed: the previous folder is put back" "$WORK/failed/$P/plugx/description.phon" '"version": "0.1"'

if [ "$fails" -ne 0 ]; then
    for name in github zip uninstall failed; do echo "--- $name ---"; cat "$WORK/$name.txt"; done
    exit 1
fi
echo "smoke_plugin_broken: OK"
