#!/usr/bin/env bash
# Optional headless renderer integration check for the compressed SDF path.
# Runs bin/app on the Test scene with VULKAN_SDF_COMPRESSION=<algorithm>
# (default recursive, debug view 1 "Compressed Octree") and asserts the live
# compressed scene table revision, compressed-flat shader variant selection,
# a saved screenshot and validation-clean output. Cold compilation of the
# compressed-flat shading module on RADV can take minutes; a persistent run
# CWD under /tmp/opencode keeps the RADV pipeline cache warm between runs.
#
# Usage: scripts/test_sdf_compression_runtime.sh
#   SDF_COMPRESSION_RUNTIME_ALGORITHM=hybrid|recursive|... (default recursive)
#   SDF_COMPRESSION_RUNTIME_DEBUG=1 (Compressed Octree) or 9 (LOD Level), ...
#   SDF_COMPRESSION_RUNTIME_FRAMES=2
#   SDF_COMPRESSION_RUNTIME_TIMEOUT=900
set -euo pipefail
cd "$(dirname "$0")/.."

[ -x bin/app ] || { echo "FAIL: bin/app missing (run 'make -j8 debug')" >&2; exit 1; }
[ -f bin/shaders/renderer/octree/OctreeRaymarchTraceCompressedFlat.frag.spv ] ||
    { echo "FAIL: compressed shader variants missing (run 'make shaders')" >&2; exit 1; }

ALGORITHM="${SDF_COMPRESSION_RUNTIME_ALGORITHM:-recursive}"
DEBUG_VIEW="${SDF_COMPRESSION_RUNTIME_DEBUG:-1}"
FRAMES="${SDF_COMPRESSION_RUNTIME_FRAMES:-2}"
RUNTIME_TIMEOUT="${SDF_COMPRESSION_RUNTIME_TIMEOUT:-900}"

OUT="logs/sdf-compression"
mkdir -p "$OUT"
RUN_CWD="/tmp/opencode/sdf-compression-runtime-cwd"
rm -rf "$RUN_CWD"; mkdir -p "$RUN_CWD"
for entry in bin/*; do
    name="$(basename "$entry")"
    case "$name" in
        screenshot.png|pipeline_cache.bin|procedural_materials.bin|cache) continue ;;
    esac
    ln -sfn "$(realpath "$entry")" "${RUN_CWD}/${name}"
done

LOG="$(realpath -m "${OUT}/runtime_${ALGORITHM}_debug${DEBUG_VIEW}.log")"
SHOT="$(realpath -m "${OUT}/runtime_${ALGORITHM}_debug${DEBUG_VIEW}.png")"
set +e
(cd "$RUN_CWD" && env VULKAN_HIDE_UI=1 VULKAN_NO_VEG=1 VULKAN_NO_TREES=1 \
    VULKAN_TEST_SCENE=1 VULKAN_TEST_SCENE_CLEAN=1 \
    VULKAN_BENCH_EXIT_AFTER="$FRAMES" \
    VULKAN_SDF_COMPRESSION="$ALGORITHM" \
    VULKAN_SDF_COMPRESSION_DEBUG="$DEBUG_VIEW" \
    timeout "$RUNTIME_TIMEOUT" "$(realpath bin/app)") > "$LOG" 2>&1
rc=$?
set -e
if [ "$rc" -ne 0 ]; then
    echo "FAIL: compressed runtime run exited $rc (see $LOG)" >&2
    tail -20 "$LOG" >&2 || true
    exit 1
fi
if grep -nE 'Validation Error|VUID-|DEVICE_LOST' "$LOG" >/dev/null; then
    echo "FAIL: validation error/device loss in compressed runtime run" >&2
    grep -nE 'Validation Error|VUID-|DEVICE_LOST' "$LOG" | head >&2
    exit 1
fi
grep -q "\[raymarch\] compressed GPU table revision" "$LOG" ||
    { echo "FAIL: no compressed GPU table revision logged" >&2; exit 1; }
grep -q "\[OctreeRaymarchRenderer\] compressed table revision" "$LOG" ||
    { echo "FAIL: renderer did not publish a compressed table revision" >&2; exit 1; }
grep -q "shader variant trace=compressed-flat shade=compressed-flat selected" "$LOG" ||
    { echo "FAIL: compressed trace/shade variants were not selected" >&2; exit 1; }
grep -q "\[Bench\] capture frame reached" "$LOG" ||
    { echo "FAIL: headless capture frame was not reached" >&2; exit 1; }
if [ -s "${RUN_CWD}/screenshot.png" ]; then
    cp "${RUN_CWD}/screenshot.png" "$SHOT"
else
    echo "FAIL: exit screenshot missing" >&2; exit 1
fi
echo "ok: compressed runtime integration ($ALGORITHM, debug view $DEBUG_VIEW, validation clean)"
