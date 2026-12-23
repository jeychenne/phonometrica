#!/usr/bin/env bash
# =====================================================================
# run_export_r.sh -- self-test for "Export to R".
#
#     test/statistics/export_r/run_export_r.sh [options] [path/to/phon_stats]
#
# 1. Runs test_export_r.phon under the headless statistics host, which
#    fits one model per case and exports each to out/<case>/ (and checks
#    that unsupported models are refused).
# 2. Runs every generated fit.R in R via check_export.R and fails if any
#    estimate disagrees beyond the script's own tolerance.
# 3. Runs the checks of every generated fit_bayes.R that need no sampling
#    and compares the estimates of the Bayesian models with the stored
#    results of Stan (stan_store/), via check_export_bayes.R. Stan is not
#    run: a model whose program or data have changed since its last run, or
#    that has never been sampled, is reported as "not checked".
#
# Options, which only concern step 3:
#
#   --strict   a model that is not checked is a failure (before a release).
#   --sample   samples the models that are not checked with Stan and stores
#              the results (about a minute per model of the default half).
#   --refresh, --bayes
#              sample every model and store the results (over an hour).
#   --long     also runs export_bayes_references.phon (the brms references
#              of the Bayesian suite that have random effects), and step 3 on
#              its exports, in the same mode. With --sample or --refresh, this
#              adds several hours.
#
# --sample, --refresh and --bayes compile Stan programs, which takes up to
# 5 GB of memory: run them under a memory cap, one heavy job at a time. The
# environment variables of check_export_bayes.R (PHON_STAN_CACHE,
# PHON_STAN_CORES, ...) apply.
#
# Requirements: R with glmmTMB (>= 1.1.8), mgcv (>= 1.9) and jsonlite; to
# sample, rstan (>= 2.32) and posterior. phon_stats defaults to $PHON_STATS,
# then to phon_stats on the PATH.
# =====================================================================
set -u

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
lib="$here/../lib"
modes=()
long=0
while [ $# -gt 0 ]; do
    case "$1" in
        --bayes) modes+=(--refresh) ;;
        --strict | --sample | --refresh) modes+=("$1") ;;
        --long) long=1 ;;
        --*) echo "error: unknown option $1" >&2; exit 2 ;;
        *) break ;;
    esac
    shift
done
phon_stats="${1:-${PHON_STATS:-phon_stats}}"

if ! command -v "$phon_stats" >/dev/null 2>&1; then
    echo "error: phon_stats not found (pass its path, or set PHON_STATS)" >&2
    exit 2
fi
if ! command -v Rscript >/dev/null 2>&1; then
    echo "error: Rscript not found" >&2
    exit 2
fi

rm -rf "$here/out"

echo "== Phonometrica: fit and export"
log="$(mktemp)"
trap 'rm -f "$log"' EXIT
"$phon_stats" -I "$lib" "$here/test_export_r.phon" | tee "$log"
phon_status=${PIPESTATUS[0]}
if [ "$phon_status" -ne 0 ] || ! grep -q "Results: .* 0 failed" "$log"; then
    echo "FAIL: the Phonometrica side of the self-test failed" >&2
    exit 1
fi

echo
echo "== R: run each generated fit.R and compare"
n=0
failed=0
for dir in "$here"/out/*/; do
    dir="${dir%/}"
    case "$(basename "$dir")" in blocked_*) continue ;; esac
    # Exports of Bayesian models only have no fit.R (their half is check_export_bayes.R).
    [ -f "$dir/fit.R" ] || continue
    n=$((n + 1))
    # R's stderr (package start-up chatter, system warnings) is shown only on failure.
    if ! Rscript "$here/check_export.R" "$dir" 2>"$log"; then
        failed=$((failed + 1))
        sed 's/^/     | /' "$log"
    fi
done

echo
if [ "$n" -eq 0 ]; then
    echo "FAIL: no exports were produced" >&2
    exit 1
fi
echo "Export to R: $((n - failed)) of $n exports agree with R"
status=0
[ "$failed" -eq 0 ] || status=1

# The data of some exports have non-ASCII levels, hence the locale.
echo
LC_ALL=C.UTF-8 Rscript "$here/test_stan_store.R" || status=1
echo
LC_ALL=C.UTF-8 Rscript "$here/check_export_bayes.R" ${modes[@]+"${modes[@]}"} "$here/out" || status=1

if [ "$long" -eq 1 ]; then
    echo
    echo "== Phonometrica: export the brms references with random effects"
    "$phon_stats" -I "$lib" "$here/export_bayes_references.phon" | tee "$log"
    if [ "${PIPESTATUS[0]}" -ne 0 ] || ! grep -q "Results: .* 0 failed" "$log"; then
        echo "FAIL: export_bayes_references.phon failed" >&2
        exit 1
    fi
    echo
    LC_ALL=C.UTF-8 Rscript "$here/check_export_bayes.R" ${modes[@]+"${modes[@]}"} "$here/out" long || status=1
fi
exit "$status"
