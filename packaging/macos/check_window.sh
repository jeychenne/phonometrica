#!/usr/bin/env bash
# Opens the main window of the application, which must quit by itself after 5 seconds, and writes the time it took.
#
#     check_window.sh <application> <folder of the logs>
#
# If it has not quit after 5 minutes, it is stopped and the check fails. The folder then contains the functions where it
# was waiting (window-stack-<seconds>.txt, window-stack.log for the last ones) and a picture of the screen
# (window-screen.png), which shows a question asked by macOS, for example.
set -u

app="${1:?application}"
logs="${2:?folder of the logs}"
limit="${PHON_WINDOW_LIMIT:-300}"
mkdir -p "$logs"

# Seconds before the application quits
export PHON_GUI_SMOKE=5
"$app/Contents/MacOS/Phonometrica" > "$logs/window.log" 2>&1 &
pid=$!

stack() {
    sudo -n sample "$pid" 2 -file "$logs/window-stack-$1.txt" > /dev/null 2>&1 || true
}

# Two looks at the application: a slow start moves between them, a deadlock does not.
SECONDS=0
early=$((limit / 5)) late=$((limit - 10)) looks=0
while kill -0 "$pid" 2> /dev/null && [ "$SECONDS" -lt "$limit" ]; do
    if [ "$looks" -eq 0 ] && [ "$SECONDS" -ge "$early" ]; then looks=1; stack "$early"; fi
    if [ "$looks" -eq 1 ] && [ "$SECONDS" -ge "$late" ]; then looks=2; stack "$late"; fi
    sleep 1
done

if kill -0 "$pid" 2> /dev/null; then
    screencapture -x "$logs/window-screen.png" 2> /dev/null || true
    kill -9 "$pid"
    wait "$pid" 2> /dev/null
    cat "$logs/window.log"
    echo "error: the application did not quit after $limit seconds" | tee -a "$logs/window.log"
    # The main thread comes first. The marks that draw the tree are left out.
    if [ -f "$logs/window-stack-$late.txt" ]; then
        sed -n '/^Call graph:/,/^Total number/p' "$logs/window-stack-$late.txt" | sed -E 's/^[ +!:|]+//' | head -n 150 \
            > "$logs/window-stack.log"
    fi
    exit 1
fi

wait "$pid"
status=$?
cat "$logs/window.log"
echo "Main window: exit status $status after $SECONDS seconds" | tee -a "$logs/window.log"
exit "$status"
