#!/bin/sh
# Offscreen GUI smoke test for the commands of plugins: their keys, and the keys "where" and "when" of their description.
#
# Usage: test/gui/run_smoke_plugin_commands.sh <binary>
#
# A throwaway profile holds two plugins and a startup script that opens an annotation with a selected event. The commands
# append a line to a log, which the test then checks:
#   first    "Log event" needs an event and has a free key; "Log concordance" needs a concordance, so it does not run;
#            "Save too" asks for the key of a command of the window, which is reported.
#            Its initialize.phon adds "Log alpha" and "Log beta", from a file of the plugin, and "Log never", which needs
#            a concordance and asks for the key of a command of the window.
#   second   asks for the key of the first plugin, which is reported.
#   both     are loaded even though "second" has a place and a condition that do not exist.

set -eu

BIN=${1:?usage: $0 <binary>}
HERE=$(cd "$(dirname "$0")" && pwd)
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

C="$WORK/home/.config/phonometrica"
P="$C/Plugins"
mkdir -p "$C/Scripts" "$P/first/Scripts" "$P/second/Scripts"
cp "$HERE/../data/vowel_f500_1500_2500.wav" "$WORK/v.wav"

cat > "$P/first/description.phon" <<'EOT'
{ "name": "First", "actions": [
    { "name": "Log event", "target": "event.phon", "where": ["annotation.toolbar", "sound.measure"], "when": ["annotation", "event"], "shortcut": "Ctrl+Shift+L" },
    { "name": "Log concordance", "target": "conc.phon", "where": "analysis", "when": "concordance" },
    { "name": "Save too", "target": "conc.phon", "id": "save", "shortcut": "Ctrl+S" }
] }
EOT
mkdir -p "$P/first/Resources"
echo "alpha,beta" > "$P/first/Resources/names.txt"
cat > "$P/first/initialize.phon" <<EOT
var total = 0
local function trimmed_text(path)
    var text = read_file(path)
    trim(text)
    return text
end
local function log(text)
    total += 1
    var f = File("$WORK/log.txt", "a")
    write_line(f, "{text} {total}")
    close(f)
end
local function add_log(name)
    add_command("log_" & name, "Log " & name, function() log("added " & name) end, where = "speech", when = "annotation")
end
for name in split(trimmed_text(get_plugin_resource("first", "names.txt")), ",") do
    add_log(name)
end
add_command("log_never", "Log never", function() log("never") end, when = "concordance", shortcut = "Ctrl+S")
add_command("fail", "Fail", function() throw Error("wrong on purpose") end)
EOT
cat > "$P/second/description.phon" <<'EOT'
{ "name": "Second", "actions": [ { "name": "Same key", "target": "x.phon", "where": "nowhere", "when": "never", "shortcut": "Ctrl+Shift+L" } ] }
EOT
for name in event conc; do
    printf 'var f = File("%s/log.txt", "a")\nwrite_line(f, "%s {get_selected_event()}")\nclose(f)\n' "$WORK" "$name" > "$P/first/Scripts/$name.phon"
done
echo 'print(1)' > "$P/second/Scripts/x.phon"

cat > "$C/Scripts/start.phon" <<EOT
var a = Annotation()
create_layer(a, 1, "words", false)
add_interval(a, 1, 0, 0.4, "le")
add_interval(a, 1, 0.4, 1, "chat")
bind_to_sound(a, "$WORK/v.wav")
write_as_native(a, "$WORK/a.phon-annot")
phon.project.add_file("$WORK/a.phon-annot")
view(get_annotation("$WORK/a.phon-annot"), layer = "words", t1 = 0.4, t2 = 1)
EOT

status=0
HOME="$WORK/home" XDG_CONFIG_HOME="$WORK/home/.config" QT_QPA_PLATFORM=offscreen PHON_GUI_SMOKE=5 \
    PHON_GUI_ACTION="Log event|Log concordance|Log alpha|Log beta|Log never|Fail" timeout 60 "$BIN" > "$WORK/output.txt" 2>&1 || status=$?
if [ "$status" -ne 0 ] && [ "$status" -ne 124 ]; then
    echo "FAIL: app exited with status $status"
    cat "$WORK/output.txt"
    exit 1
fi

touch "$WORK/log.txt"
fails=0
check() { # check <description> <file> <fixed string>
    if grep -qF -- "$3" "$2"; then
        echo "PASS $1"
    else
        echo "FAIL $1 (no line with: $3)"
        fails=$((fails + 1))
    fi
}
check "a command whose conditions hold runs" "$WORK/log.txt" "event "
check "it finds the selected event" "$WORK/log.txt" "chat"
check "a command whose conditions do not hold says why" "$WORK/output.txt" '"Log concordance" is not available: the current view does not show a concordance'
if grep -q "^conc" "$WORK/log.txt"; then echo "FAIL it ran"; fails=$((fails + 1)); else echo "PASS and does not run"; fi
check "a command of add_command() runs its function" "$WORK/log.txt" "added alpha 1"
check "another one shares the variables of the plugin" "$WORK/log.txt" "added beta 2"
check "its conditions are checked" "$WORK/output.txt" '"Log never" is not available'
check "its key is refused if it is taken" "$WORK/output.txt" 'the command "Log never" cannot have the key Ctrl+S'
if grep -q "never" "$WORK/log.txt"; then echo "FAIL it ran"; fails=$((fails + 1)); else echo "PASS and does not run"; fi
check "the key of a command of the window is refused" "$WORK/output.txt" 'Plugin First: the command "Save too" cannot have the key Ctrl+S: it is the key of the command "Save'
check "the key of another plugin is refused" "$WORK/output.txt" 'Plugin Second: the command "Same key" cannot have the key Ctrl+Shift+L: it is the key of the command "Log event"'
check "an unknown place is reported" "$WORK/output.txt" 'has the value "nowhere" in "where"'
check "an unknown condition is reported" "$WORK/output.txt" 'has the value "never" in "when"'

if [ "$fails" -ne 0 ]; then
    echo "--- app output ---"
    cat "$WORK/output.txt"
    exit 1
fi
echo "smoke_plugin_commands: OK"
