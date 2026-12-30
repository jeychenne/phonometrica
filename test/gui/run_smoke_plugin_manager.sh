#!/bin/sh
# Offscreen GUI smoke test for Tools > Plugins > Manage plugins.
#
# Usage: test/gui/run_smoke_plugin_manager.sh <binary> [<folder for pictures>]
#
# The application runs three times against one throwaway profile, which holds four plugins: Alpha, Beta,
# Gamma (its initialize.phon has an error) and Delta (disabled by a file ignore.txt).
#
#   1. Alpha and Gamma are disabled, Delta is enabled; Alpha's command and Gamma's entry leave the menu at once, and
#      Delta's command appears;
#   2. after a restart, this is still the case; Alpha is enabled again, Beta is reloaded after its files were modified,
#      and Gamma, which is enabled too, still has its error;
#   3. after another restart, Alpha's command works, and Beta is uninstalled: nothing that was stored about it is left,
#      nor about Old, which was uninstalled with a previous version, while Alpha, Delta (disabled) and New, which was never
#      installed, are still remembered.

set -eu

BIN=${1:?usage: $0 <binary> [<folder for pictures>]}
WORK=$(mktemp -d)
SHOTS=${2:-$WORK}
trap 'rm -rf "$WORK"' EXIT

CONF="$WORK/home/.config/phonometrica"
P="$CONF/Plugins"
LOG="$WORK/log.txt"
touch "$LOG"

plugin() { # plugin <name>
    mkdir -p "$P/$1/Scripts"
    echo "{ \"name\": \"$1\", \"version\": \"1.0\", \"description\": \"The plugin $1.\", \"actions\": [ { \"name\": \"$1 run\", \"target\": \"run.phon\" } ] }" \
        > "$P/$1/description.phon"
    printf 'var f = File("%s", "a")\nwrite_line(f, "%s")\nclose(f)\n' "$LOG" "$1" > "$P/$1/Scripts/run.phon"
}
plugin Alpha
plugin Beta
plugin Gamma
plugin Delta
echo 'var broken = (' > "$P/Gamma/initialize.phon"
touch "$P/Delta/ignore.txt"
# Delta has another command, which modifies the description of Beta.
sed -i 's/\[ {/[ { "name": "Delta edit", "target": "edit.phon" }, {/' "$P/Delta/description.phon"
sed 's/Beta run/Beta again/' "$P/Beta/description.phon" > "$WORK/beta.phon"
printf "var f = File('%s', 'w')\nwrite_line(f, '%s')\nclose(f)\n" "$P/Beta/description.phon" "$(cat "$WORK/beta.phon")" \
    > "$P/Delta/Scripts/edit.phon"

cat > "$WORK/steps1.txt" <<EOT
action Manage plugins...
select Gamma
shot dialog=$SHOTS/manager-start.png
toggle Alpha
toggle Gamma
toggle Delta
select Alpha
shot dialog=$SHOTS/manager-disabled.png
click Close
action Alpha run
action Beta run
action Delta run
action Gamma (failed to load)
EOT
cat > "$WORK/steps2.txt" <<EOT
action Alpha run
action Delta edit
action Beta again
action Manage plugins...
toggle Alpha
toggle Gamma
shot dialog=$SHOTS/manager-enabled.png
select Beta
click Reload
click Close
action Beta again
action Gamma (failed to load)
EOT
cat > "$WORK/steps3.txt" <<EOT
action Alpha run
action Delta run
action Manage plugins...
select Omega
shot dialog=$SHOTS/manager-invalid.png
select Delta
toggle Delta
select Beta
click Uninstall...
shot dialog=$SHOTS/manager-uninstall.png
click Uninstall
click Close
action Beta again
EOT

run_app() { # run_app <number>
    status=0
    HOME="$WORK/home" XDG_CONFIG_HOME="$WORK/home/.config" QT_QPA_PLATFORM=offscreen PHON_GUI_SMOKE=10 \
        PHON_GUI_STEPS="$WORK/steps$1.txt" timeout 60 "$BIN" > "$WORK/out$1.txt" 2>&1 || status=$?
    [ "$status" -eq 0 ] || echo "exit status $status" >> "$WORK/out$1.txt"
}

fails=0
report() { # report <status> <description>
    if [ "$1" -eq 0 ]; then echo "PASS $2"; else echo "FAIL $2"; fails=$((fails + 1)); fi
}
has() { # has <description> <file> <fixed string>
    r=0; grep -qF -- "$3" "$2" 2>/dev/null || r=1; report $r "$1"
}
same() { # same <description> <expected> <actual>
    r=0; [ "$2" = "$3" ] || { r=1; echo "  expected: $2"; echo "  found:    $3"; }; report $r "$1"
}
# The steps find an entry twice, as an object of the window and as an entry of the menu.
undone() { grep -h '^\[steps\]' "$WORK/out$1.txt" | uniq | tr '\n' ';' || true; }
ran() { tr '\n' ' ' < "$LOG"; }

run_app 1
same "1: the commands of enabled plugins, and no others, are in the menu" "Beta Delta " "$(ran)"
same "1: the entries of disabled plugins leave the menu" \
    "[steps] not done: action Alpha run;[steps] not done: action Gamma (failed to load);" "$(undone 1)"
has "1: the choice is saved" "$CONF/settings.phon" '"disabled"'
r=0; [ ! -e "$P/Delta/ignore.txt" ] || r=1; report $r "1: enabling a plugin deletes its file ignore.txt"

: > "$LOG"
run_app 2
r=0; grep -qF "[plugin error]" "$WORK/out2.txt" || r=1; report $r "2: the error of a plugin that is enabled is reported"
same "2: Alpha is not loaded at first, and Gamma's entry is back" \
    "[steps] not done: action Alpha run;[steps] not done: action Beta again;[steps] disabled: Gamma (failed to load);[steps] not done: action Gamma (failed to load);" "$(undone 2)"
same "2: a plugin that was reloaded works" "Beta " "$(ran)"

: > "$LOG"
# A plugin whose description cannot be read is listed too, under the name of its folder.
mkdir "$P/Omega"
echo '{ "name": ' > "$P/Omega/description.phon"
# What is remembered about the plugins.
for name in Alpha Beta Delta Old New; do
    mkdir -p "$WORK/src/$name"
    echo "{ \"name\": \"$name\" }" > "$WORK/src/$name/description.phon"
    mkdir -p "$P/.backup/$name"
done
cat > "$WORK/remember.py" <<'EOT'
import json, sys
path, work, plugins = sys.argv[1:]
lines = open(path).read().split("\n")
start = next(i for i, l in enumerate(lines) if l.startswith("{"))
s = json.loads("\n".join(lines[start:]))
names = ["Alpha", "Beta", "Delta", "Old", "New"]
s["plugin_sources"] = [work + "/src/" + n for n in names]
s["shortcuts"] = { "plugin.%s.run" % n.lower(): "Ctrl+Alt+Shift+F%d" % (i + 1) for i, n in enumerate(names) }
s.setdefault("plugins", {}).update({ "alpha": { "last_check": 1 }, "beta": { "last_check": 1 }, "old": None })
s["align"] = { "dictionary": plugins + "/Beta/Dictionaries/b.dict", "model_path": "/models/m.gguf" }
open(path, "w").write("\n".join(lines[:start]) + "\n" + json.dumps(s))
EOT
python3 -I "$WORK/remember.py" "$CONF/settings.phon" "$WORK" "$P"
run_app 3
same "3: Alpha is enabled after a restart" "Alpha Delta " "$(ran)"
same "3: the command of the uninstalled plugin leaves the menu" "[steps] not done: action Beta again;" "$(undone 3)"
r=0; [ ! -e "$P/Beta" ] || r=1; report $r "3: its folder is deleted"

cat > "$WORK/remembered.py" <<'EOT'
import json, os, sys
text = open(sys.argv[1]).read()
s = json.loads(text[text.index("\n{") + 1:])
print("sources:", *sorted(os.path.basename(p) for p in s["plugin_sources"]), end="; ")
print("keys:", *sorted(k.split(".")[1] for k in s["shortcuts"]), end="; ")
print("settings:", *sorted(s["plugins"]), end="; ")
print("dictionary:", s["align"]["dictionary"], end="; ")
print("model:", s["align"]["model_path"])
EOT
same "3: what is remembered about uninstalled plugins is forgotten, unlike the rest" \
    "sources: Alpha Delta New; keys: alpha delta new; settings: alpha delta gamma; dictionary: ; model: /models/m.gguf" \
    "$(python3 -I "$WORK/remembered.py" "$CONF/settings.phon")"
same "3: the backups too" "Alpha Delta New " "$(ls "$P/.backup" | tr '\n' ' ')"
r=0; [ -e "$WORK/src/Beta/description.phon" ] || r=1; report $r "3: the folder in which it is developed is kept"

for i in 1 2 3; do
    r=0; ! grep -q "^exit status" "$WORK/out$i.txt" || r=1; report $r "$i: the application ends normally"
done

if [ "$fails" -ne 0 ]; then
    for i in 1 2 3; do echo "--- app output $i ---"; cat "$WORK/out$i.txt"; done
    exit 1
fi
echo "smoke_plugin_manager: OK"
