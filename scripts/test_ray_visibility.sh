#!/usr/bin/env bash
# Validation sweep for the ray visibility map, opacity accumulation and early
# termination system.
#
# Runs the real application headlessly through VULKAN_BENCH_EXIT_AFTER, checks
# validation cleanliness, opacity/visibility counters and image A/B differences:
#   1. Visibility Test scene (three overlapping alpha-textured solid plates
#      in front of an opaque backdrop): default visibility ON vs VULKAN_VISIBILITY=0.
#   2. Opaque Displacement Test scene: ON vs OFF must stay visually identical
#      (original renderer preserved for opaque materials).
#   3. Threshold sweep: VULKAN_OPACITY_THRESHOLD=1.0 vs default.
#
# Usage: scripts/test_ray_visibility.sh
# VULKAN_TEST_FRAMES tunes the ready-frame count (default 2).
set -euo pipefail
cd "$(dirname "$0")/.."

FRAMES="${VULKAN_TEST_FRAMES:-2}"
OUT="logs/ray_visibility"
mkdir -p "$OUT"
OUT_ABS="$(realpath "$OUT")"
RUN_CWD="/tmp/opencode/vulkan-ray-visibility-cwd"
rm -rf "$RUN_CWD"
mkdir -p "$RUN_CWD"
for entry in bin/*; do
    name="$(basename "$entry")"
    case "$name" in
        screenshot.png|pipeline_cache.bin) continue ;;
    esac
    ln -sfn "$(realpath "$entry")" "${RUN_CWD}/${name}"
done
if [ -f bin/pipeline_cache.bin ]; then
    cp -f bin/pipeline_cache.bin "${RUN_CWD}/pipeline_cache.bin"
fi

run_case() {
    local name="$1"; shift
    local log="${OUT_ABS}/${name}.log"
    echo "=== ray visibility case: ${name} ==="
    (cd "$RUN_CWD" && rm -f screenshot.png && \
        timeout 1800 env VULKAN_HIDE_UI=1 VULKAN_NO_VEG=1 \
            VULKAN_CAMERA_PATH=static VULKAN_BENCH_EXIT_AFTER="${FRAMES}" \
            "$@" ./app > "${log}" 2>&1)
    if grep -nE 'Validation Error|VUID-|ERROR: |DEVICE_LOST|device lost|context is lost' "$log" >/dev/null; then
        echo "FAIL: validation error/device loss in ${name}" >&2
        grep -nE 'Validation Error|VUID-|ERROR: |DEVICE_LOST|device lost|context is lost' "$log" | head -20 >&2
        exit 1
    fi
    if [ ! -s "${RUN_CWD}/screenshot.png" ]; then
        echo "FAIL: ${name} produced no screenshot" >&2
        exit 1
    fi
    cp "${RUN_CWD}/screenshot.png" "${OUT_ABS}/${name}.png"
    echo "ok: ${name}"
}

# 1. Transparent/opacity validation scene, visibility ON with stats.
run_case visibility_on VULKAN_VISIBILITY_TEST=1 VULKAN_VISIBILITY_STATS=1
grep -q 'visibility map enabled=1' "${OUT}/visibility_on.log" || {
    echo "FAIL: visibility map not enabled" >&2; exit 1; }
grep -q 'visibility stats:' "${OUT}/visibility_on.log" || {
    echo "FAIL: visibility stats missing" >&2; exit 1; }
python3 - "${OUT}/visibility_on.log" <<'PY'
import re, sys
log = open(sys.argv[1], errors='replace').read()
total = re.search(r'visibility totals: generated=(\d+) rejected=(\d+) entered=(\d+) terminatedEarly=(\d+) steps=(\d+)', log)
if not total:
    print('FAIL: visibility totals line missing'); sys.exit(1)
gen, rej, ent, term, steps = map(int, total.groups())
if gen == 0:
    print('FAIL: no visibility rays generated'); sys.exit(1)
if rej + ent != gen:
    print(f'FAIL: totals mismatch generated={gen} rejected={rej} entered={ent}'); sys.exit(1)
for m in re.finditer(r'visibility class=(\w+) generated=(\d+) rejected=(\d+) entered=(\d+) terminatedEarly=(\d+) steps=(\d+)', log):
    name, g, r, e, t, s = m.group(1), *map(int, m.groups()[1:])
    if r + e != g:
        print(f'FAIL: class {name} mismatch generated={g} rejected={r} entered={e}'); sys.exit(1)
print(f'ok: visibility counters generated={gen} rejected={rej} entered={ent} steps={steps}')
PY

# 2. Same scene with the visibility/opacity feature disabled: must differ
#    visibly because the alpha-textured plates become opaque single-layer.
run_case visibility_off VULKAN_VISIBILITY_TEST=1 VULKAN_VISIBILITY=0
DIFF=$(python3 scripts/png_diff.py "${OUT}/visibility_on.png" "${OUT}/visibility_off.png")
echo "  on/off diff: ${DIFF}"
python3 - "$DIFF" <<'PY'
import re, sys
m = re.search(r'mean=([0-9.]+)', sys.argv[1])
if not m or float(m.group(1)) < 0.25:
    print('FAIL: transparent scene unchanged when visibility is disabled'); sys.exit(1)
PY

# 3. Opaque displacement scene: default and visibility-off must agree.
run_case opaque_on VULKAN_DISPLACEMENT_TEST=1
run_case opaque_off VULKAN_DISPLACEMENT_TEST=1 VULKAN_VISIBILITY=0
DIFF=$(python3 scripts/png_diff.py "${OUT}/opaque_on.png" "${OUT}/opaque_off.png")
echo "  opaque on/off diff: ${DIFF}"
python3 - "$DIFF" <<'PY'
import re, sys
m = re.search(r'mean=([0-9.]+)', sys.argv[1])
if not m or float(m.group(1)) > 0.05:
    print('FAIL: opaque scene changed with visibility handling'); sys.exit(1)
PY

# 4. Threshold sweep (default vs threshold 1.0): both validation clean.
run_case threshold_one VULKAN_VISIBILITY_TEST=1 VULKAN_OPACITY_THRESHOLD=1.0
DIFF=$(python3 scripts/png_diff.py "${OUT}/visibility_on.png" "${OUT}/threshold_one.png")
echo "  threshold default vs 1.0 diff: ${DIFF}"

echo "ok: ray visibility validation sweep passed"
