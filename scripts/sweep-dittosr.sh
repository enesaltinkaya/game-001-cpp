#!/usr/bin/env bash
# Run the DittoSR translation harness N times and byte-compare every dump
# against the first run. This is the DETERMINISM check — it is a different
# question from scripts/dittosr_diff.py, which compares the GLSL port against
# the upstream HLSL reference in a single run.
#
# Anything this prints is a nondeterministic channel: the same inputs, the same
# pipelines and the same command produced different bytes. See
# docs/dittosr.md "Open: a rare nondeterministic channel on the GLSL side".
#
#   ./scripts/sweep-dittosr.sh                          # CAS scenario, 4 runs
#   ./scripts/sweep-dittosr.sh "ENGINE_DITTO_SR_DIFF_FUSED=1" fused 6
#   ./scripts/sweep-dittosr.sh "ENGINE_DITTO_SR_DIFF_FRAMES=12" soak 4
#
# Caveat worth knowing before trusting a clean sweep: the harness is insensitive
# to MISSING barriers (deleting a load-bearing one changes nothing), so this
# detects flake, not absent synchronization.
set -u -o pipefail

cd "$(dirname "$0")/.."

SCENARIO="${1:-}"
TAG="${2:-sweep}"
RUNS="${3:-4}"

WORK="${TMPDIR:-/tmp2}/dittosr_sweep_$TAG"
rm -rf "$WORK"
mkdir -p "$WORK"

run_once() { # run_once <dir>
    local dir="$1"
    rm -rf "$dir"; mkdir -p "$dir"
    # TERM must be a real terminal type for run.sh's `clear`; `hidden` keeps the
    # run off the user's screen (see AGENTS.md).
    env $SCENARIO TERM=xterm ENGINE_DITTO_SR_DIFF="$dir" \
        ./scripts/run.sh play hidden log 40000 >"$dir/run.log" 2>&1
    if [ ! -f "$dir/manifest.txt" ]; then
        echo "RUN FAILED (no manifest — see $dir/run.log)" >&2
        return 1
    fi
}

REF="$WORK/ref"
echo "reference run -> $REF"
run_once "$REF" || exit 1

fail=0
for i in $(seq 2 "$RUNS"); do
    DIR="$WORK/run$i"
    run_once "$DIR" || exit 1
    bad=""
    for f in "$REF"/dittosr_*; do
        b=$(basename "$f")
        cmp -s "$f" "$DIR/$b" || bad="$bad $b"
    done
    if [ -n "$bad" ]; then
        echo "run $i DIFFERS:$bad"
        fail=1
    else
        echo "run $i identical"
    fi
done

if [ "$fail" -eq 0 ]; then
    echo "deterministic across $RUNS runs ($TAG)"
else
    echo "NONDETERMINISTIC ($TAG)"
fi
exit "$fail"
