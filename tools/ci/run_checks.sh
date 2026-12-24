#!/usr/bin/env bash
# Runs every Redline*Checks program in the current folder (the build's bin):
# the timing-sensitive ones one at a time first, then the rest JOBS at a time
# (default: one per core), longest first so the slow ones don't finish last.
# Each check's output is printed as one group when it ends, with its time.
# Exits 1 if any check failed. Used by the Linux CI job (.github/workflows/windows.yml).
#
#   tools/ci/run_checks.sh            # from out/build/<preset>/bin
#   JOBS=2 tools/ci/run_checks.sh
set -u

# Checks that measure time or share the machine badly run alone (the same
# list as the Windows job's $alone).
alone="RedlineAcousticsChecks RedlineSimBudgetChecks RedlineRoadChecks RedlineClusterChecks RedlineTreeChecks
RedlineParallelChecks RedlineStreamingChecks RedlineCrashChecks RedlineCityServicesChecks RedlineDestructionChecks
RedlineStreamRequestChecks RedlineTitleMontageChecks RedlineFightChecks"
# The slowest checks on the runner (seconds, main 12-22): started first.
slow="RedlineMissionChecks RedlineEncounterChecks RedlineBoatChecks RedlineDiceChecks RedlineServicesChecks
RedlineAmbientChecks RedlineNewsCrewChecks RedlinePursuitChecks"

jobs=${JOBS:-$(nproc)}
results=$(mktemp -d)
all=$(ls Redline*Checks 2>/dev/null | sort)
[ -n "$all" ] || { echo "::error::no Redline*Checks programs here"; exit 1; }

run_one() { # name -> $results/name.code, name.secs; output in name.log
    local t=$1 start code=0
    start=$(date +%s)
    "./$t" < /dev/null > "$t.log" 2>&1 || code=$?
    echo "$code" > "$results/$t.code"
    echo "$(( $(date +%s) - start ))" > "$results/$t.secs"
    { # one group at a time, so parallel checks' output doesn't interleave
        flock 9
        echo "::group::$t (exit $code, $(cat "$results/$t.secs") s)"
        cat "$t.log"
        echo "::endgroup::"
    } 9> "$results/print.lock"
}
export -f run_one
export results

is_in() { case " $(echo $2) " in *" $1 "*) return 0;; esac; return 1; }

serial=() ; first=() ; rest=()
for t in $all; do
    if is_in "$t" "$alone"; then serial+=("$t")
    elif is_in "$t" "$slow"; then first+=("$t")
    else rest+=("$t"); fi
done
# Slow ones in the listed order, then the rest.
ordered=()
for s in $slow; do is_in "$s" "${first[*]:-}" && ordered+=("$s"); done
ordered+=("${rest[@]}")

echo "Running ${#serial[@]} checks alone, then ${#ordered[@]} checks $jobs at a time"
for t in "${serial[@]}"; do run_one "$t"; done
printf '%s\n' "${ordered[@]}" | xargs -P "$jobs" -I{} bash -c 'run_one "$@"' _ {}

failed=""
for t in $all; do
    code=$(cat "$results/$t.code" 2>/dev/null || echo missing)
    echo "$t: exit $code in $(cat "$results/$t.secs" 2>/dev/null || echo ?) s"
    if [ "$code" != 0 ]; then failed="$failed $t"; echo "::error::$t failed (exit $code)"; fi
done
rm -rf "$results"
[ -z "$failed" ] || { echo "Failed:$failed"; exit 1; }
