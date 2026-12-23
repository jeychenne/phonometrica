#!/bin/sh
# Offscreen GUI smoke test for the GUI view functions (view, get_selection, set_selection...).
#
# Usage: test/gui/run_smoke_view.sh <path-to-phonometrica-binary>
# (PHON_SHOT=<file.png> also saves a screenshot of the window before it quits.)
#
# Sound formats are only registered during GUI initialization, so this
# has to drive the real app: it builds a throwaway profile whose
# Scripts directory contains smoke_view.phon (startup scripts are
# auto-run), launches the app offscreen with PHON_GUI_SMOKE, and greps
# the probe's result file for "ALL OK".

set -eu

BIN=${1:?usage: $0 <path-to-phonometrica-binary>}
HERE=$(cd "$(dirname "$0")" && pwd)
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT

mkdir -p "$WORK/home/.config/phonometrica/Scripts"
cp "$HERE/../data/vowel_f500_1500_2500.wav" "$WORK/"
# The text of the template, without the line that opens the C++ string (but with its first comment) and the one that closes it.
sed -n '/ANNOTATION_TEMPLATE = R"(/,/^)";$/p' "$HERE/../../phon/gui/script_templates.cpp" \
    | sed -e '1s/.*R"(//' -e '$d' > "$WORK/template.phon"
grep -q "^view(concordance)$" "$WORK/template.phon" || { echo "FAIL: template not found" >&2; exit 1; }
sed -e "s|__BASE__|$WORK|" -e "/^__TEMPLATE__$/r $WORK/template.phon" -e "/^__TEMPLATE__$/d" "$HERE/smoke_view.phon" \
    > "$WORK/home/.config/phonometrica/Scripts/zz_smoke_view.phon"

# The timeout is a backstop: if a stray modal dialog ever blocks the
# smoke quit, the probe result below still decides pass/fail.
if HOME="$WORK/home" QT_QPA_PLATFORM=offscreen PHON_GUI_SMOKE=20 \
       env ${PHON_SHOT:+PHON_GUI_SCREENSHOT="$PHON_SHOT"} timeout 60 "$BIN" > /dev/null 2>&1; then
    :
else
    status=$?
    if [ "$status" -eq 124 ]; then
        echo "WARNING: app did not quit within the smoke window (killed)" >&2
    else
        echo "FAIL: app exited with status $status" >&2
        exit 1
    fi
fi

if [ ! -f "$WORK/probe_result.txt" ]; then
    echo "FAIL: probe produced no result file (startup script did not run?)" >&2
    exit 1
fi

cat "$WORK/probe_result.txt"
grep -q "^ALL OK$" "$WORK/probe_result.txt" || {
    echo "FAIL: see probe output above" >&2
    exit 1
}
echo "smoke_view: OK"
