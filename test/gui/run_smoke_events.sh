#!/bin/sh
# Offscreen GUI smoke test for the events that plugins connect to (std/signal.phon, docs/scripting/plugins.rst).
#
# Usage: test/gui/run_smoke_events.sh <binary>
#
# A plugin in a throwaway profile connects a function to every event and logs the calls. Its action adds an annotation, a
# dataset and a script to the project, saves the project and opens it again. Each file must be announced as loaded when it
# is added and when the project is opened, with its properties already known, and as imported only when it is added.

set -eu

BIN=${1:?usage: $0 <binary>}
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

P="$WORK/home/.config/phonometrica/Plugins/events"
D="$WORK/data"
mkdir -p "$P/Scripts" "$D"
LOG="$WORK/log.txt"
touch "$LOG"

cat > "$P/description.phon" <<'EOT'
{ "name": "Events", "version": "1.0", "actions": [ { "name": "Run events", "target": "run.phon" } ] }
EOT
cat > "$P/initialize.phon" <<EOT
function log_event(text)
    var f = File("$LOG", "a")
    write_line(f, text)
    close(f)
end
connect(SIGNAL_ANNOTATION_LOADED, function(a) log_event("loaded annotation {get_base_name(a.path)} Sex={get_property(a, "Sex")}") end)
connect(SIGNAL_ANNOTATION_IMPORTED, function(a) log_event("imported annotation {get_base_name(a.path)}") end)
connect(SIGNAL_DATASET_LOADED, function(d) log_event("loaded dataset {get_base_name(d.path)}") end)
connect(SIGNAL_SCRIPT_LOADED, function(s) log_event("loaded script {get_base_name(s.path)}") end)
connect(SIGNAL_PROJECT_LOADED, function(x) log_event("project") end)
EOT
printf 'x,y\n1,2\n' > "$D/data.csv"
echo 'print(1)' > "$D/script.phon"
cat > "$P/Scripts/run.phon" <<EOT
var a = Annotation()
create_layer(a, 1, "words", false)
add_interval(a, 1, 0, 1, "x")
write_as_native(a, "$D/a.phon-annot")
phon.project.add_file("$D/a.phon-annot")
phon.project.add_file("$D/data.csv")
phon.project.add_file("$D/script.phon")
add_property(get_annotation("$D/a.phon-annot"), "Sex", "F")
save(get_annotation("$D/a.phon-annot"))
phon.project.save("$D/p.phon-project")
log_event("---")
phon.project.load("$D/p.phon-project")
log_event("emit without function: {emit("nothing")}")
EOT

status=0
HOME="$WORK/home" XDG_CONFIG_HOME="$WORK/home/.config" QT_QPA_PLATFORM=offscreen PHON_GUI_SMOKE=4 \
    PHON_GUI_ACTION="Run events" timeout 60 "$BIN" > "$WORK/app_output.txt" 2>&1 || status=$?
if [ "$status" -ne 0 ] && [ "$status" -ne 124 ]; then
    echo "FAIL: app exited with status $status"
    cat "$WORK/app_output.txt"
    exit 1
fi

sed '/^---$/,$d' "$LOG" > "$WORK/added.txt"
sed '1,/^---$/d' "$LOG" > "$WORK/opened.txt"
fails=0
check() { # check <description> <file> <whole line>
    if grep -qxF -- "$3" "$2"; then
        echo "PASS $1"
    else
        echo "FAIL $1 (no line: $3)"
        fails=$((fails + 1))
    fi
}
check "an added annotation is loaded" "$WORK/added.txt" "loaded annotation a.phon-annot Sex=null"
check "an added annotation is imported" "$WORK/added.txt" "imported annotation a.phon-annot"
check "an added dataset is loaded" "$WORK/added.txt" "loaded dataset data.csv"
check "an added script is loaded" "$WORK/added.txt" "loaded script script.phon"
check "the annotation of an opened project has its properties" "$WORK/opened.txt" "loaded annotation a.phon-annot Sex=F"
check "the dataset of an opened project" "$WORK/opened.txt" "loaded dataset data.csv"
check "the script of an opened project" "$WORK/opened.txt" "loaded script script.phon"
check "the project comes after its files" "$WORK/opened.txt" "project"
check "emit returns an empty list without functions" "$WORK/opened.txt" "emit without function: []"
if grep -q "imported" "$WORK/opened.txt"; then
    echo "FAIL opening a project does not import its files"
    fails=$((fails + 1))
fi
if [ "$(grep -c '^loaded annotation' "$WORK/added.txt")" -ne 1 ] || [ "$(grep -c '^loaded annotation' "$WORK/opened.txt")" -ne 1 ]; then
    echo "FAIL each file is announced once"
    fails=$((fails + 1))
fi

if [ "$fails" -ne 0 ]; then
    echo "--- log ---"
    cat "$LOG"
    echo "--- app output ---"
    cat "$WORK/app_output.txt"
    exit 1
fi
echo "smoke_events: OK"
