#!/usr/bin/env bash
# Opens the main window of the application, which must quit by itself after 5 seconds, and writes the time it took.
#
#     check_window.sh <application> <folder of the logs>
#
# If it has not quit after 2 minutes, it is stopped and the check fails. The folder then contains the functions where it
# was waiting (window-stack-<attempt>.txt, window-stack.log for the main thread) and a picture of the screen
# (window-screen-<attempt>.png), which shows a question asked by macOS, for example.
#
# One case is not a failure of the application. When its first window gets the focus, Qt asks macOS for the icon of the application
# (QCocoaIntegration::focusWindowChanged), and on the Intel machines of GitHub the service that draws the icons may never
# answer. The service is then started again, for a second attempt. If it still does not answer, the check ends with a
# warning: the window was not checked, and must be on a real Mac.
set -u

app="${1:?application}"
logs="${2:?folder of the logs}"
limit="${PHON_WINDOW_LIMIT:-120}"
mkdir -p "$logs"

# Seconds before the application quits
export PHON_GUI_SMOKE=5

# Returns 0 if the application has quit normally, 2 if it was waiting for the icon service, 1 otherwise.
attempt() {
    local number="$1" pid status
    local stack="$logs/window-stack-$number.txt"
    rm -f "$logs/window-stack.log"
    "$app/Contents/MacOS/Phonometrica" > "$logs/window.log" 2>&1 &
    pid=$!
    SECONDS=0
    while kill -0 "$pid" 2> /dev/null && [ "$SECONDS" -lt "$limit" ]; do sleep 1; done

    if ! kill -0 "$pid" 2> /dev/null; then
        wait "$pid"
        status=$?
        cat "$logs/window.log"
        echo "Main window: exit status $status after $SECONDS seconds" | tee -a "$logs/window.log"
        [ "$status" -eq 0 ]
        return
    fi

    sudo -n sample "$pid" 2 -file "$stack" > /dev/null 2>&1 || true
    screencapture -x "$logs/window-screen-$number.png" 2> /dev/null || true
    kill -9 "$pid"
    wait "$pid" 2> /dev/null
    cat "$logs/window.log"
    echo "error: the application did not quit after $limit seconds" | tee -a "$logs/window.log"
    [ -f "$stack" ] || return 1
    # The main thread, which comes first. The marks that draw the tree are left out.
    awk '/^Call graph:/ { on = 1; next } /^Total number/ { exit } on && / Thread_/ && ++threads > 1 { exit } on' "$stack" \
        | sed -E 's/^[ +!:|]+//' > "$logs/window-stack.log"
    if grep -q 'processFocusWindowEvent' "$logs/window-stack.log" && grep -q '(in IconServices)' "$logs/window-stack.log"; then
        return 2
    fi
    return 1
}

attempt 1
result=$?
if [ "$result" -eq 2 ]; then
    echo "The icon service of macOS does not answer: it is started again, for a second attempt"
    sudo -n killall iconservicesagent iconservicesd 2> /dev/null || true
    sleep 5
    attempt 2
    result=$?
fi
if [ "$result" -eq 2 ]; then
    message="The icon service of this machine does not answer: open the application on a real Mac before the release"
    echo "::warning title=Main window not checked::$message"
    [ -z "${GITHUB_STEP_SUMMARY:-}" ] || echo "- **Main window not checked.** $message" >> "$GITHUB_STEP_SUMMARY"
    exit 0
fi
exit "$result"
