#!/usr/bin/env bash
# Headless benchmark for the universal procedural SDF Materials scene
# (conservative Lipschitz bounds + live 3D SDF geometry) on the real GPU.
#
# Each case runs the real app (hidden UI, no src/world/vegetation/trees) with
# VULKAN_BENCH_REPORT=1 and captures the GPU frame/traversal/solid means and
# medians reported by the [Bench] shutdown line, plus a screenshot and log.
# The persistent isolated CWD/cache is reused across cases so first-use RADV
# pipeline compilation is not included in the measured frames.
#
# Usage:
#   scripts/bench_sdf_materials.sh
#   FRAMES=8 scripts/bench_sdf_materials.sh
#   SDF_BENCH_PADS="0 1 4" SDF_BENCH_QUALITIES="performance high" \
#       scripts/bench_sdf_materials.sh
set -euo pipefail
cd "$(dirname "$0")/.."

FRAMES="${FRAMES:-${VULKAN_BENCH_EXIT_AFTER:-8}}"
OUT="${OUT:-logs/sdf_materials_bench}"
BENCH_TIMEOUT="${BENCH_TIMEOUT:-600}"
PADS="${SDF_BENCH_PADS:-0 1 4 5 8}"
QUALITIES="${SDF_BENCH_QUALITIES:-performance balanced high ultra}"

BIN="./bin/app"
[ -x "$BIN" ] || { echo "FAIL: $BIN missing - run 'make -j8 debug' first" >&2; exit 1; }
for shader in \
    bin/shaders/renderer/octree/OctreeRaymarchTrace.frag.spv \
    bin/shaders/renderer/octree/OctreeRaymarchShade.frag.spv \
    bin/shaders/computation/procedural/ProceduralSdfValidation.comp.spv; do
    [ -f "$shader" ] || { echo "FAIL: missing $shader (run 'make -j8 debug')" >&2; exit 1; }
done
mkdir -p "$OUT"
OUT_ABS="$(realpath "$OUT")"
APP_ABS="$(realpath "$BIN")"

RUN_CWD="/tmp/opencode/sdf-materials-bench-cwd"
mkdir -p "$RUN_CWD"
for entry in bin/*; do
    name="$(basename "$entry")"
    case "$name" in
        screenshot.png|pipeline_cache.bin|procedural_materials.bin) continue ;;
    esac
    ln -sfn "$(realpath "$entry")" "${RUN_CWD}/${name}"
done
if [ ! -f "${RUN_CWD}/pipeline_cache.bin" ] && [ -f bin/pipeline_cache.bin ]; then
    cp -f bin/pipeline_cache.bin "${RUN_CWD}/pipeline_cache.bin"
fi

CSV="${OUT}/results.csv"
printf '%s\n' "case,pad,quality,viewport,frames,gpu_ms,traversal_ms,solid_ms,gpu_median_ms,gpu_p95_ms,status,log,png" > "$CSV"

run_case() {
    local name="$1" pad="$2" quality="$3"
    local log="${OUT_ABS}/${name}.log"
    local png="${OUT_ABS}/${name}.png"
    set +e
    (cd "$RUN_CWD" && rm -f screenshot.png && \
        env VULKAN_BENCH_REPORT=1 VULKAN_HIDE_UI=1 VULKAN_NO_VEG=1 \
            VULKAN_NO_TREES=1 VULKAN_SDF_MATERIALS_TEST="${pad}" \
            VULKAN_SDF_QUALITY="${quality}" \
            VULKAN_BENCH_EXIT_AFTER="${FRAMES}" \
            timeout "$BENCH_TIMEOUT" "$APP_ABS" > "$log" 2>&1)
    local rc=$?
    set -e
    if [ "$rc" -ne 0 ]; then
        echo "FAIL: ${name} exited ${rc}" >&2
        tail -20 "$log" >&2 || true
        exit 1
    fi
    if grep -nE 'Validation Error|VUID-|DEVICE_LOST' "$log" >/dev/null; then
        echo "FAIL: validation error in ${name}" >&2
        grep -nE 'Validation Error|VUID-|DEVICE_LOST' "$log" | head >&2
        exit 1
    fi
    if ! grep -q "SDF Materials test scene selected" "$log"; then
        echo "FAIL: SDF Materials scene not selected in ${name}" >&2
        exit 1
    fi
    [ -s "${RUN_CWD}/screenshot.png" ] && cp "${RUN_CWD}/screenshot.png" "$png"
    local line
    line="$(grep '^\[Bench\] frames=' "$log" | tail -1 || true)"
    if [ -z "$line" ]; then
        echo "FAIL: missing [Bench] summary in ${name}" >&2
        exit 1
    fi
    local frames gpu trav solid med p95
    frames="$(sed -n 's/.* frames=\([0-9]*\).*/\1/p' <<<"$line")"
    gpu="$(sed -n 's/.* gpu=\([0-9.]*\).*/\1/p' <<<"$line")"
    trav="$(sed -n 's/.* traversal=\([0-9.]*\).*/\1/p' <<<"$line")"
    solid="$(sed -n 's/.* solid=\([0-9.]*\).*/\1/p' <<<"$line")"
    med="$(sed -n 's/.* gpu_median=\([0-9.]*\).*/\1/p' <<<"$line")"
    p95="$(sed -n 's/.* gpu_p95=\([0-9.]*\).*/\1/p' <<<"$line")"
    printf '%s\n' "${name},${pad},${quality},default,${frames},${gpu},${trav},${solid},${med},${p95},ok,logs/sdf_materials_bench/${name}.log,logs/sdf_materials_bench/${name}.png" >> "$CSV"
    printf '  %-20s gpu=%7.3f ms traversal=%7.3f ms solid=%6.3f ms median=%7.3f ms p95=%7.3f ms\n' \
        "$name" "$gpu" "$trav" "$solid" "$med" "$p95"
}

# One short warm-up keeps the persistent cache warm for the measured frames.
run_case warmup 0 balanced >/dev/null 2>&1 || true
rm -f "${OUT_ABS}/warmup.log" "${OUT_ABS}/warmup.png"
# Reset CSV after the warm-up row if run_case appended it.
printf '%s\n' "case,pad,quality,viewport,frames,gpu_ms,traversal_ms,solid_ms,gpu_median_ms,gpu_p95_ms,status,log,png" > "$CSV"

for pad in $PADS; do
    run_case "pad${pad}_balanced" "$pad" balanced
done
for quality in $QUALITIES; do
    if [ "$quality" = "balanced" ] && [[ " $PADS " == *" 0 "* ]]; then
        continue
    fi
    run_case "pad0_${quality}" 0 "$quality"
done

echo "ok: SDF materials benchmark -> ${CSV}"
