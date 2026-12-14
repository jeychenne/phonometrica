#!/bin/sh
# Offscreen GUI smoke test for the plugin contract (PLAN-plugins.md §5 and §8.2-8.3).
#
# Usage: test/gui/run_smoke_plugins.sh <binary>
#
# A throwaway profile holds several plugins:
#   plug_a          initialize.phon declares `re` and `count`; its action bumps `count` and logs it.
#   zz_b            id "plug_b" (folder name differs from the id); declares the same names as plug_a.
#   plug_new        "requires": "99.0": not loaded, reported on stderr, disabled menu entry.
#   plug_code       a function call in description.phon: refused (the manifest is data).
#   plug_dup        same id as plug_a: refused.
#   .staging/plug_s a valid plugin in a dot folder: never loaded.
#
# The actions are triggered in order (PHON_GUI_ACTION with '|'). Each one appends a line to plug_a's Resources/log.txt,
# found with get_plugin_resource, which the test then checks: module state persists across runs (count 1 then 2),
# the two plugins keep their own `re`, a plugin is found by id case-insensitively and by a folder name that differs
# from its id, and an action's own variables start afresh on each run.

set -eu

BIN=${1:?usage: $0 <binary>}
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

P="$WORK/home/.config/phonometrica/Plugins"
mkdir -p "$P/plug_a/Scripts" "$P/plug_a/Resources" "$P/zz_b/Scripts" "$P/plug_new/Scripts" "$P/plug_code" \
    "$P/plug_dup/Scripts" "$P/.staging/plug_s/Scripts"

cat > "$P/plug_a/description.phon" <<'EOT'
# Manifest of a test plugin
{
    "name": "Plug A",
    "version": "1.2",
    "requires": "1.0",
    "actions": [ { "name": "A bump", "target": "bump.phon" } ]
}
EOT
cat > "$P/plug_a/initialize.phon" <<'EOT'
var re = "a"
var count = 0
EOT
cat > "$P/plug_a/Scripts/bump.phon" <<'EOT'
var runs = 0
runs += 1
count += 1
var f = File(get_plugin_resource("PLUG_A", "log.txt"), "a")
write_line(f, "bump re={re} count={count} runs={runs} version={get_plugin_version("plug_a")}")
close(f)
EOT

cat > "$P/zz_b/description.phon" <<'EOT'
{ "id": "plug_b", "name": "Plug B", "version": "0.1", "actions": [ { "name": "B show", "target": "show.phon" } ] }
EOT
cat > "$P/zz_b/initialize.phon" <<'EOT'
var re = "b"
var count = 100
EOT
cat > "$P/zz_b/Scripts/show.phon" <<'EOT'
var f = File(get_plugin_resource("plug_a", "log.txt"), "a")
write_line(f, "show re={re} count={count} dir={get_base_name(get_plugin_directory("plug_b"))}")
close(f)
EOT

cat > "$P/plug_new/description.phon" <<'EOT'
{ "name": "Plug New", "version": "1.0", "requires": "99.0", "actions": [ { "name": "New action", "target": "x.phon" } ] }
EOT
echo 'print("should not run")' > "$P/plug_new/Scripts/x.phon"

cat > "$P/plug_code/description.phon" <<'EOT'
{
    "name": get_name()
}
EOT

cat > "$P/plug_dup/description.phon" <<'EOT'
{ "id": "PLUG_A", "name": "Plug Dup", "actions": [ { "name": "Dup action", "target": "x.phon" } ] }
EOT
echo 'print("should not run")' > "$P/plug_dup/Scripts/x.phon"

cat > "$P/.staging/plug_s/description.phon" <<'EOT'
{ "name": "Staged", "actions": [ { "name": "Staged action", "target": "x.phon" } ] }
EOT
echo 'print("should not run")' > "$P/.staging/plug_s/Scripts/x.phon"

status=0
HOME="$WORK/home" XDG_CONFIG_HOME="$WORK/home/.config" QT_QPA_PLATFORM=offscreen PHON_GUI_SMOKE=6 \
    PHON_GUI_ACTION="A bump|A bump|B show|New action|Dup action|Staged action" \
    timeout 60 "$BIN" > "$WORK/app_output.txt" 2>&1 || status=$?
if [ "$status" -ne 0 ] && [ "$status" -ne 124 ]; then
    echo "FAIL: app exited with status $status"
    cat "$WORK/app_output.txt"
    exit 1
fi

LOG="$P/plug_a/Resources/log.txt"
touch "$LOG"
fails=0
check() { # check <description> <file> <fixed string>
    if grep -qF -- "$3" "$2"; then
        echo "PASS $1"
    else
        echo "FAIL $1 (no line with: $3)"
        fails=$((fails + 1))
    fi
}
check_absent() { # check_absent <description> <file> <fixed string>
    if grep -qF -- "$3" "$2"; then
        echo "FAIL $1 (unexpected line with: $3)"
        fails=$((fails + 1))
    else
        echo "PASS $1"
    fi
}

check "first run sees the plugin module" "$LOG" "bump re=a count=1 runs=1 version=1.2"
check "module state persists, script state does not" "$LOG" "bump re=a count=2 runs=1 version=1.2"
check "plugins with the same names stay independent" "$LOG" "show re=b count=100 dir=zz_b"
check "a plugin needing a newer version is reported" "$WORK/app_output.txt" \
    "[plugin] Plugin Plug New 1.0 needs Phonometrica 99.0 or later"
check "a plugin needing a newer version is not loaded" "$WORK/app_output.txt" '[smoke] no action called "New action"'
check "code in description.phon is refused" "$WORK/app_output.txt" "plug_code/description.phon, line 2"
check "a duplicate id is refused" "$WORK/app_output.txt" 'has the same id ("PLUG_A")'
check "a duplicate plugin is not loaded" "$WORK/app_output.txt" '[smoke] no action called "Dup action"'
check "dot folders are not loaded" "$WORK/app_output.txt" '[smoke] no action called "Staged action"'
check_absent "no refused plugin ran" "$WORK/app_output.txt" "should not run"

if [ "$fails" -ne 0 ]; then
    echo "--- log ---"
    cat "$LOG"
    echo "--- app output ---"
    cat "$WORK/app_output.txt"
    exit 1
fi
echo "smoke_plugins: OK"
