#!/bin/sh
# Offscreen GUI smoke test for Plugins > Reload all plugins (PLAN-plugins.md §8.4).
#
# Usage: test/gui/run_smoke_plugin_reload.sh <binary>
#
# Two plugins in a throwaway profile. The actions are triggered in order (PHON_GUI_ACTION with '|'):
#
#   A run, A run         an action imports Scripts/rutil.phon and bumps a variable of the plugin's module
#   A edit               edits plugin A's files (rutil.phon returns "v2", a new action in description.phon) and puts a
#                        syntax error in plugin B's initialize.phon
#   Reload all plugins   A comes back with its edits; B fails to load
#   A run, A new         the edited module is used, the module state starts afresh, the new action exists
#   B run                B is not loaded
#   A fix                repairs B's initialize.phon
#   Reload all plugins   B loads again
#   B run
#
# A third plugin, plug_s, connects a named and an anonymous function to an event in its initialize.phon; "S emit",
# before and after the reloads, must call each of them once: a reload disconnects the handlers of the unloaded code
# (and initialize.phon sees the SIGNAL_* constants).
#
# Each action appends a line to plug_a's Resources/log.txt, which the test checks.

set -eu

BIN=${1:?usage: $0 <binary>}
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

P="$WORK/home/.config/phonometrica/Plugins"
mkdir -p "$P/plug_a/Scripts" "$P/plug_a/Resources" "$P/plug_b/Scripts" "$P/plug_s/Scripts"

cat > "$P/plug_a/description.phon" <<'EOT'
{
    "name": "Plug A",
    "actions": [ { "name": "A run", "target": "run.phon" }, { "name": "A edit", "target": "edit.phon" } ]
}
EOT
echo 'var count = 0' > "$P/plug_a/initialize.phon"
printf 'function rutil_value()\n\treturn "v1"\nend\n' > "$P/plug_a/Scripts/rutil.phon"
cat > "$P/plug_a/Scripts/run.phon" <<'EOT'
import rutil
count += 1
var f = File(get_plugin_resource("plug_a", "log.txt"), "a")
write_line(f, "run {rutil_value()} count={count}")
close(f)
EOT
cat > "$P/plug_a/Scripts/edit.phon" <<'EOT'
var dir = get_plugin_directory("plug_a")
var f = File(dir & "/Scripts/rutil.phon", "w")
write_line(f, 'function rutil_value()')
write_line(f, '	return "v2"')
write_line(f, 'end')
close(f)
f = File(dir & "/description.phon", "w")
write_line(f, '{ "name": "Plug A", "actions": [ { "name": "A run", "target": "run.phon" }, { "name": "A new", "target": "new.phon" }, { "name": "A fix", "target": "fix.phon" } ] }')
close(f)
f = File(dir & "/Scripts/new.phon", "w")
write_line(f, 'var g = File(get_plugin_resource("plug_a", "log.txt"), "a")')
write_line(f, 'write_line(g, "new ok")')
write_line(f, 'close(g)')
close(f)
f = File(dir & "/Scripts/fix.phon", "w")
write_line(f, 'var h = File(get_directory(get_plugin_directory("plug_a")) & "/plug_b/initialize.phon", "w")')
write_line(f, 'write_line(h, "var ready = true")')
write_line(f, 'close(h)')
close(f)
f = File(get_directory(dir) & "/plug_b/initialize.phon", "w")
write_line(f, 'var ready = (')
close(f)
f = File(get_plugin_resource("plug_a", "log.txt"), "a")
write_line(f, "edited")
close(f)
EOT

cat > "$P/plug_b/description.phon" <<'EOT'
{ "name": "Plug B", "actions": [ { "name": "B run", "target": "run.phon" } ] }
EOT
echo 'var ready = true' > "$P/plug_b/initialize.phon"
cat > "$P/plug_b/Scripts/run.phon" <<'EOT'
var f = File(get_plugin_resource("plug_a", "log.txt"), "a")
write_line(f, "b ready={ready}")
close(f)
EOT

cat > "$P/plug_s/description.phon" <<'EOT'
{ "name": "Plug S", "actions": [ { "name": "S emit", "target": "emit.phon" } ] }
EOT
cat > "$P/plug_s/initialize.phon" <<'EOT'
var known = SIGNAL_PROJECT_LOADED
local function slog(text as String)
	var f = File(get_plugin_resource("plug_a", "log.txt"), "a")
	write_line(f, text)
	close(f)
end
function plug_s_named(x)
	slog("named")
end
connect("__PLUG_S_TEST", plug_s_named)
connect("__PLUG_S_TEST", function(x) slog("anon") end)
EOT
echo 'emit("__PLUG_S_TEST")' > "$P/plug_s/Scripts/emit.phon"

status=0
HOME="$WORK/home" XDG_CONFIG_HOME="$WORK/home/.config" QT_QPA_PLATFORM=offscreen PHON_GUI_SMOKE=6 \
    PHON_GUI_ACTION="S emit|A run|A run|A edit|Reload all plugins|A run|A new|B run|A fix|Reload all plugins|B run|S emit" \
    timeout 60 "$BIN" > "$WORK/app_output.txt" 2>&1 || status=$?
if [ "$status" -ne 0 ] && [ "$status" -ne 124 ]; then
    echo "FAIL: app exited with status $status"
    cat "$WORK/app_output.txt"
    exit 1
fi

LOG="$P/plug_a/Resources/log.txt"
touch "$LOG"
expected="$WORK/expected.txt"
cat > "$expected" <<'EOT'
named
anon
run v1 count=1
run v1 count=2
edited
run v2 count=1
new ok
b ready=true
named
anon
EOT

fails=0
check() { # check <description> <file> <fixed string>
    if grep -qF -- "$3" "$2"; then
        echo "PASS $1"
    else
        echo "FAIL $1 (no line with: $3)"
        fails=$((fails + 1))
    fi
}

if cmp -s "$LOG" "$expected"; then
    echo "PASS the actions ran in order with the reloaded code"
else
    echo "FAIL the log differs from the expected one"
    diff "$expected" "$LOG" || true
    fails=$((fails + 1))
fi
check "the first reload reports the broken plugin" "$WORK/app_output.txt" "plug_b/initialize.phon"
check "the broken plugin is not loaded" "$WORK/app_output.txt" '[smoke] no action called "B run"'
check "the first reload loaded two plugins" "$WORK/app_output.txt" "[plugin] Reloaded 2 plugin(s)"
check "the second reload loaded all three" "$WORK/app_output.txt" "[plugin] Reloaded 3 plugin(s)"

if [ "$fails" -ne 0 ]; then
    echo "--- app output ---"
    cat "$WORK/app_output.txt"
    exit 1
fi
echo "smoke_plugin_reload: OK"
