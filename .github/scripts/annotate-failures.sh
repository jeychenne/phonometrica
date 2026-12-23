#!/usr/bin/env bash
# Writes the failures found in a log as error annotations of the job, so that they are shown on the page of the run
# (and through the API) without opening the logs.
#
#     annotate-failures.sh ctest <log>      failed ctest cases, and the output of the first failures
#     annotate-failures.sh suite <log>      failed checks of a statistics suite ("FAIL: ..."), or its last lines
#     annotate-failures.sh lines <log> <extended regular expression>
#
# At most 9 annotations: GitHub shows 10 per step.
set -u

mode="${1:?mode}"
log="${2:?log}"
[ -f "$log" ] || { echo "::error title=No log::$log was not written"; exit 0; }

# One annotation. A message may hold several lines: they are joined with %0A, as the workflow commands require.
annotate() {
    local title="$1" text="$2"
    text="${text:0:3000}"
    text="${text//'%'/%25}"
    text="${text//$'\r'/}"
    text="${text//$'\n'/%0A}"
    echo "::error title=${title}::${text}"
}

case "$mode" in
ctest)
    failed="$(sed -n '/The following tests FAILED:/,$p' "$log" | grep -aE '^[[:space:]]*[0-9]+ - ' || true)"
    [ -n "$failed" ] && annotate "Failed tests" "$failed"
    # The output of the failures: the lines around the first marks of a failed assertion, an exception or a crash.
    context="$(grep -anE -m 6 -A 8 'FAILED:|\*\*\*Failed|\*\*\*Timeout|\*\*\*Exception|terminate called|Assertion .* failed|what\(\):|error:' \
        "$log" | head -n 60 || true)"
    [ -n "$context" ] && annotate "Output of the failed tests" "$context"
    [ -z "$failed$context" ] && annotate "ctest failed" "$(tail -n 20 "$log")"
    ;;
suite)
    checks="$(grep -a 'FAIL: ' "$log" || true)"
    if [ -n "$checks" ]; then
        total="$(grep -ac 'FAIL: ' "$log")"
        n=0
        while IFS= read -r line; do
            n=$((n + 1))
            [ "$n" -gt 8 ] && break
            annotate "Failed check $n of $total" "${line#"${line%%[![:space:]]*}"}"
        done <<< "$checks"
    else
        annotate "Suite stopped" "$(tail -n 15 "$log")"
    fi
    ;;
lines)
    # Each line once, in as many annotations of 3000 characters as needed (9 at most).
    found="$(grep -aE "${3:?pattern}" "$log" | tr -d '\r' | awk '!seen[$0]++' | cut -c1-600 || true)"
    if [ -n "$found" ]; then
        block="" n=0
        while IFS= read -r line; do
            if [ -n "$block" ] && [ $((${#block} + ${#line})) -gt 2900 ]; then
                n=$((n + 1)); annotate "Failures ($n)" "$block"; block=""
                [ "$n" -ge 9 ] && break
            fi
            block="$block$line"$'\n'
        done <<< "$found"
        [ -n "$block" ] && annotate "Failures" "$block"
    else
        annotate "Failure" "$(tail -n 15 "$log")"
    fi
    ;;
*)
    echo "unknown mode: $mode" >&2
    exit 2
    ;;
esac
exit 0
