#!/bin/sh
# Offscreen GUI smoke test for the creation of plugins: New plugin, Edit plugin files, Build plugin ZIP, Markdown pages.
#
# Usage: test/gui/run_smoke_plugin_authoring.sh <binary> [folder for pictures]
#
# The app runs several times against one throwaway profile:
#
#   1. New plugin creates "My tools" in the folder Plugins, where its commands are available at once; its help page is
#      displayed; Edit plugin files opens its script; Build plugin ZIP writes its archive. New plugin then creates
#      "Elsewhere" in another folder, and Build plugin ZIP installs it from its archive.
#   2. The script of a plugin whose source is in another folder is run from the editor, then the installed one: both see
#      the module of the plugin (initialize.phon). Its help page shows a table and an image.
#   3. Unsaved changes to a script of a plugin are restored after a crash.

set -eu

BIN=${1:?usage: $0 <binary> [folder for pictures]}
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
PICS=${2:-$WORK}
P="$WORK/home/.config/phonometrica/Plugins"
mkdir -p "$P" "$WORK/src" "$WORK/zip"

run_app() { # run_app <output file> <seconds> <extra env...>
    out=$1; seconds=$2; shift 2
    status=0
    env HOME="$WORK/home" XDG_CONFIG_HOME="$WORK/home/.config" XDG_DATA_HOME="$WORK/home/.local/share" \
        QT_QPA_PLATFORM=offscreen PHON_GUI_SMOKE="$seconds" "$@" timeout 90 "$BIN" > "$out" 2>&1 || status=$?
    if [ "$status" -ne 0 ] && [ "$status" -ne 124 ]; then
        echo "FAIL: app exited with status $status"
        cat "$out"
        exit 1
    fi
}

fails=0
pass() { echo "PASS $1"; }
fail() { echo "FAIL $1"; fails=$((fails + 1)); }
check() { # check <description> <command...>
    what=$1; shift
    if "$@" > /dev/null 2>&1; then pass "$what"; else fail "$what"; fi
}

# --- 1. dialogs ---------------------------------------------------------------------------------------------------
cat > "$WORK/steps1.txt" <<EOT
size 1300x850
action New plugin...
type pluginName=My tools
shot dialog=$PICS/new_plugin.png
click Create
wait 500
shot window=$PICS/created.png
action Help
wait 300
shot window=$PICS/page.png
action Edit plugin files...
wait 300
shot dialog=$PICS/edit_files.png
select example.phon
click Open
wait 300
action Build plugin ZIP...
wait 300
type archivePath=$WORK/zip/first.zip
shot dialog=$PICS/build.png
click Build
wait 500
action New plugin...
type pluginName=Elsewhere
type pluginLocation=$WORK/src
click Create
wait 300
action Build plugin ZIP...
wait 300
choose pluginCombo=Elsewhere (not installed)   —   $WORK/src/Elsewhere
type archivePath=$WORK/zip/second
shot dialog=$PICS/build_install.png
click Build
wait 1000
shot window=$PICS/end.png
EOT
run_app "$WORK/out1.txt" 25 PHON_GUI_STEPS="$WORK/steps1.txt"

check "1: every step found its target" sh -c "! grep -i 'step' '$WORK/out1.txt'"
check "1: the plugin was created" test -f "$P/My-tools/Scripts/example.phon"
check "1: its archive holds one folder" python3 -I - "$WORK/zip/first.zip" <<'EOT'
import sys, zipfile
names = sorted(zipfile.ZipFile(sys.argv[1]).namelist())
assert names == ["My-tools/Documentation/help.md", "My-tools/README.md", "My-tools/Scripts/example.phon",
                 "My-tools/description.phon"], names
EOT
check "1: the other plugin was created elsewhere" test -f "$WORK/src/Elsewhere/description.phon"
check "1: it was installed from its archive" test -f "$P/Elsewhere/description.phon"
check "1: the extension of the archive was added" test -f "$WORK/zip/second.zip"
check "1: the installation is reported" grep -q "Installed Elsewhere 0.1" "$WORK/out1.txt"
check "1: no staging folder is left" test ! -e "$P/.staging"
check "1: the source is remembered" grep -q "src/Elsewhere" "$WORK/home/.config/phonometrica/settings.phon"

# --- 2. running a plugin's script from the editor -------------------------------------------------------------------
echo 'var my_count = 41' > "$P/Elsewhere/initialize.phon"
cat > "$WORK/src/Elsewhere/Scripts/example.phon" <<EOT
my_count += 1
var f = File("$WORK/log.txt", "a")
write_line(f, "count={my_count}")
close(f)
EOT
run_app "$WORK/out2.txt" 6 PHON_GUI_OPEN="$WORK/src/Elsewhere/Scripts/example.phon" PHON_GUI_RUN_SCRIPT=1
check "2: the source of a script runs with the module of the plugin" grep -qx "count=42" "$WORK/log.txt"
rm -f "$WORK/log.txt"
cp "$WORK/src/Elsewhere/Scripts/example.phon" "$P/Elsewhere/Scripts/example.phon"
cat > "$P/Elsewhere/Documentation/help.md" <<'EOT'
# Codes

| Code | Meaning | Examples |
| :--- | :------ | -------: |
| `0`  | Absent  |      120 |
| `1`  | Present |       35 |

![Icon](icon.svg)
EOT
cp "$(dirname "$0")/../../icons/database.svg" "$P/Elsewhere/Documentation/icon.svg"
cat > "$WORK/steps3.txt" <<EOT
size 1300x850
wait 3000
shot window=$PICS/script.png
action Edit plugin files...
wait 300
choose pluginCombo=My tools
select help.md
click Open
wait 300
shot window=$PICS/edit_page.png
EOT
run_app "$WORK/out3.txt" 10 PHON_GUI_OPEN="$P/Elsewhere/Scripts/example.phon" PHON_GUI_RUN_SCRIPT=1 PHON_GUI_STEPS="$WORK/steps3.txt"
check "2: the installed script runs with it too" grep -qx "count=42" "$WORK/log.txt"
check "2: every step found its target" sh -c "! grep -i 'step' '$WORK/out3.txt'"
rm -rf "$P/My-tools"
printf 'size 1300x850\naction Help\nwait 300\nshot window=%s/table.png\n' "$PICS" > "$WORK/steps4.txt"
run_app "$WORK/out4.txt" 7 PHON_GUI_STEPS="$WORK/steps4.txt"
check "2: the help page is displayed" sh -c "! grep -i 'step' '$WORK/out4.txt'"

# --- 3. recovery ----------------------------------------------------------------------------------------------------
R="$WORK/home/.config/phonometrica/Recovery/crashed"
mkdir -p "$R"
echo '# RESTORED' > "$R/copy.phon"
cat > "$R/index.json" <<EOT
{ "project": "", "files": [ { "kind": "script", "path": "$WORK/src/Elsewhere/Scripts/example.phon", "label": "example",
  "copy": "copy.phon", "saved": "2099-01-01T00:00:00.000" } ] }
EOT
printf 'size 1300x850\nwait 2000\nshot window=%s/recovered.png\n' "$PICS" > "$WORK/steps5.txt"
run_app "$WORK/out5.txt" 9 PHON_GUI_RECOVER=restore PHON_GUI_STEPS="$WORK/steps5.txt"
check "3: the changes to the script were found" grep -q "1 file(s) from a crashed session, restoring" "$WORK/out5.txt"
check "3: the file itself was not changed" grep -q "count={my_count}" "$WORK/src/Elsewhere/Scripts/example.phon"

if [ "$fails" -ne 0 ]; then
    for i in 1 2 3 4 5; do echo "--- app output $i ---"; cat "$WORK/out$i.txt" 2>/dev/null; done
    ls -laR "$P" "$WORK/src" "$WORK/zip"
    exit 1
fi
echo "smoke_plugin_authoring: OK"
