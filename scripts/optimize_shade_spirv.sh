#!/usr/bin/env bash
# Shrink the large octree solid-shading SPIR-V modules without pruning
# fragment outputs. glslc's built-in -O/-Os optimizer trips an SSA-rewrite
# assertion on these modules, so run a conservative, semantics-preserving
# pass pipeline instead. Function OpNames are kept for the live-module
# symbol checks in scripts/test_stadium_live_procedural_pipeline.sh.
set -euo pipefail
if [ "$#" -ne 1 ] && [ "$#" -ne 2 ]; then
    echo "usage: $0 <input.spv> [output.spv]" >&2
    exit 2
fi
in="$1"
out="${2:-$1}"
if ! command -v spirv-opt >/dev/null 2>&1; then
    [ "$in" != "$out" ] && cp "$in" "$out"
    exit 0
fi
tmp1="${out}.shade-opt.$$.1"
tmp2="${out}.shade-opt.$$.2"
trap 'rm -f "$tmp1" "$tmp2"' EXIT
passes=(
    --compact-ids
    --eliminate-dead-functions
    --ccp
    --eliminate-dead-branches
    --simplify-instructions
    --redundancy-elimination
    --combine-access-chains
    --eliminate-local-single-block
    --eliminate-local-single-store
    --eliminate-dead-code-aggressive
    --eliminate-dead-const
    --remove-duplicates
    --vector-dce
    --eliminate-dead-inserts
    --copy-propagate-arrays
    --merge-blocks
    --cfg-cleanup
)
# A second pass lets merge-blocks/cfg-cleanup expose further dead branches
# and constants; the pipeline reaches a fixed point after two runs.
spirv-opt "${passes[@]}" "$in" -o "$tmp1"
spirv-opt "${passes[@]}" "$tmp1" -o "$tmp2"
# Flat human/exterior modules do not carry the live procedural/stadium
# symbols checked by the stadium pipeline gate. Strip their debug/OpName table
# (fragment entry points still validate) to keep the RADV cold-compile memory
# bounded; full procedural and compact-stadium modules keep their OpNames.
if command -v spirv-dis >/dev/null 2>&1 && \
   ! spirv-dis "$tmp2" 2>/dev/null | \
     grep -qE 'OpName.*(proc3StadiumApplyWeathering|procGraphEvaluateValueLod)'; then
    spirv-opt --strip-debug "$tmp2" -o "$tmp1"
    mv "$tmp1" "$tmp2"
fi
mv "$tmp2" "$out"
trap - EXIT
