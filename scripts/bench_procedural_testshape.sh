#!/usr/bin/env bash
# Headless TestShape Cube benchmark + shader-variant guard.
#
# Runs the real app (VULKAN_BENCH_REPORT=1, hidden UI, clean Test scene) for
# loaded and procedural material base 57 (Pavement_Brick_001), Minimal flat and
# VULKAN_DISPLACEMENT=1, with the default camera and a close/fullscreen camera.
# Asserts the flat-path budgets, validation cleanliness, flat/procedural shader
# variant selection, and the octree trace SPIR-V size guard.
#
# Usage:
#   scripts/bench_procedural_testshape.sh            # full 8-case matrix + guard
#   scripts/bench_procedural_testshape.sh --size-only
#   FRAMES=8 scripts/bench_procedural_testshape.sh
#
# Environment overrides:
#   FRAMES                     ready-frame count (default 8)
#   OUT                        log/screenshot directory (default logs/procedural_testshape)
#   TRACE_FLAT_MAX_BYTES       flat trace SPIR-V size cap (default 600000)
#   TRACE_PROC_MAX_BYTES       procedural trace SPIR-V size cap (default 740000; raised for Procedural Texture Lab + Surface Effects field helpers)
#   DEFAULT_TRACE_MAX_MS       default-camera loaded Minimal flat trace cap (default 25)
#   DEFAULT_GPU_MAX_MS         default-camera loaded Minimal flat GPU cap (default 45)
#   DEFAULT_PROC_TRACE_MAX_MS  default-camera procedural Minimal flat trace cap (default 30)
#   DEFAULT_PROC_GPU_MAX_MS    default-camera procedural Minimal flat GPU cap (default 55)
#   FULLSCREEN_TRACE_MAX_MS    fullscreen Minimal flat trace cap (default 30)
#   FULLSCREEN_GPU_MAX_MS      fullscreen Minimal flat GPU cap (default 70)
#   BENCH_TIMEOUT              per-run wall timeout seconds (default 1200)
set -euo pipefail
cd "$(dirname "$0")/.."

TRACE_FLAT_MAX_BYTES="${TRACE_FLAT_MAX_BYTES:-600000}"
TRACE_PROC_MAX_BYTES="${TRACE_PROC_MAX_BYTES:-740000}"

TRACE_FLAT="bin/shaders/renderer/octree/OctreeRaymarchTraceFlat.frag.spv"
TRACE_PROC="bin/shaders/renderer/octree/OctreeRaymarchTrace.frag.spv"
TRACE_TELEM_FLAT="bin/shaders/renderer/octree/OctreeRaymarchTelemetryFlat.frag.spv"
SHADE_FLAT="bin/shaders/renderer/octree/OctreeRaymarchShadeFlat.frag.spv"

# ── 0. SPIR-V size guard around the trace module ─────────────────────────────
missing=0
for file in "$TRACE_FLAT" "$TRACE_PROC" "$TRACE_TELEM_FLAT" "$SHADE_FLAT"; do
    if [ ! -f "$file" ]; then
        echo "FAIL: missing compiled shader $file (run 'make -j8 debug')" >&2
        missing=1
    fi
done
[ "$missing" -eq 0 ] || exit 1
flat_bytes=$(stat -c %s "$TRACE_FLAT")
proc_bytes=$(stat -c %s "$TRACE_PROC")
telem_flat_bytes=$(stat -c %s "$TRACE_TELEM_FLAT")
shade_flat_bytes=$(stat -c %s "$SHADE_FLAT")
echo "[shader-guard] OctreeRaymarchTrace flat=${flat_bytes} B (cap ${TRACE_FLAT_MAX_BYTES}) procedural=${proc_bytes} B (cap ${TRACE_PROC_MAX_BYTES}) telemetry_flat=${telem_flat_bytes} B shade_flat=${shade_flat_bytes} B"
if [ "$flat_bytes" -gt "$TRACE_FLAT_MAX_BYTES" ]; then
    echo "FAIL: flat octree trace SPIR-V ${flat_bytes} B exceeds ${TRACE_FLAT_MAX_BYTES} B (procedural evaluator leaked into the flat variant?)" >&2
    exit 1
fi
if [ "$proc_bytes" -gt "$TRACE_PROC_MAX_BYTES" ]; then
    echo "FAIL: procedural octree trace SPIR-V ${proc_bytes} B exceeds ${TRACE_PROC_MAX_BYTES} B" >&2
    exit 1
fi
if [ "$flat_bytes" -ge "$proc_bytes" ]; then
    echo "FAIL: flat trace (${flat_bytes} B) is not smaller than procedural trace (${proc_bytes} B)" >&2
    exit 1
fi
echo "ok: octree trace SPIR-V size guard"

if [ "${1:-}" = "--size-only" ]; then
    exit 0
fi
if [ "$#" -gt 0 ]; then
    echo "usage: scripts/bench_procedural_testshape.sh [--size-only]" >&2
    exit 2
fi

FRAMES="${FRAMES:-${VULKAN_BENCH_EXIT_AFTER:-8}}"
OUT="${OUT:-logs/procedural_testshape}"
BENCH_TIMEOUT="${BENCH_TIMEOUT:-1200}"
DEFAULT_TRACE_MAX_MS="${DEFAULT_TRACE_MAX_MS:-25}"
DEFAULT_GPU_MAX_MS="${DEFAULT_GPU_MAX_MS:-45}"
DEFAULT_PROC_TRACE_MAX_MS="${DEFAULT_PROC_TRACE_MAX_MS:-30}"
DEFAULT_PROC_GPU_MAX_MS="${DEFAULT_PROC_GPU_MAX_MS:-55}"
FULLSCREEN_TRACE_MAX_MS="${FULLSCREEN_TRACE_MAX_MS:-30}"
FULLSCREEN_GPU_MAX_MS="${FULLSCREEN_GPU_MAX_MS:-70}"
BIN="./bin/app"
if [ ! -x "$BIN" ]; then
    echo "FAIL: $BIN missing — run 'make -j8 debug' first" >&2
    exit 1
fi
APP_ABS="$(realpath "$BIN")"
mkdir -p "$OUT"
OUT_ABS="$(realpath "$OUT")"

# Isolated CWD (like scripts/test_procedural_materials.sh): symlink bin entries
# and keep a persistent warm pipeline cache across cases/runs so procedural
# pipeline cold compiles (RADV can take minutes on the first use) never land in
# a measured benchmark frame.
RUN_CWD="/tmp/opencode/procedural-testshape-bench-cwd"
mkdir -p "$RUN_CWD"
for entry in bin/*; do
    name="$(basename "$entry")"
    case "$name" in
        screenshot.png|pipeline_cache.bin) continue ;;
    esac
    ln -sfn "$(realpath "$entry")" "${RUN_CWD}/${name}"
done
if [ ! -f "${RUN_CWD}/pipeline_cache.bin" ] && [ -f bin/pipeline_cache.bin ]; then
    cp -f bin/pipeline_cache.bin "${RUN_CWD}/pipeline_cache.bin"
fi

CSV="${OUT}/results.csv"
printf '%s\n' "case,viewport,material,mode,frames,gpu_ms,traversal_ms,solid_ms,status,log,png" > "$CSV"

# Optional warm-up is kept in the persistent cache; two short runs cover the
# procedural shading (Minimal flat) and procedural CSG trace (displacement)
# variants when the cache is cold. Timings from warm-up runs are discarded.
# warm_variant_cache <name> <viewport: default|fullscreen>
#                     <material: loaded|procedural> <proc: 0|1>
#                     <mode: flat|displacement>
warm_variant_cache() {
    local name="$1" viewport="$2" material="$3" proc="$4" mode="$5"
    local camera_env=()
    if [ "$viewport" = "fullscreen" ]; then
        camera_env+=(VULKAN_CAMERA="0,0,160,0,0,0")
    fi
    local env_args=(
        VULKAN_TEST_SCENE=1
        VULKAN_TEST_SCENE_CLEAN=1
        VULKAN_HIDE_UI=1
        VULKAN_NO_VEG=1
        VULKAN_NO_TREES=1
        VULKAN_TEST_MATERIAL_BASE=57
        "VULKAN_TEST_MATERIAL_PROC=${proc}"
        VULKAN_GRAPHICS_QUALITY=minimal
        VULKAN_BENCH_EXIT_AFTER=3
    )
    if [ "$mode" = "displacement" ]; then
        env_args+=(VULKAN_DISPLACEMENT=1)
    fi
    local log="${OUT_ABS}/warmup_${name}.log"
    echo "--- warming shader variant cache: ${name} ---"
    rm -f "${RUN_CWD}/screenshot.png"
    (
        cd "$RUN_CWD"
        env "${env_args[@]}" "${camera_env[@]}" \
            timeout "$BENCH_TIMEOUT" "$APP_ABS" > "$log" 2>&1
    ) || {
        echo "FAIL: warm-up ${name} failed" >&2
        tail -20 "$log" >&2 || true
        exit 1
    }
    if grep -nE 'Validation Error|VUID-|DEVICE_LOST|device lost|context is lost' "$log" >/dev/null; then
        echo "FAIL: validation error / device loss in warm-up ${name}" >&2
        grep -nE 'Validation Error|VUID-|DEVICE_LOST|device lost|context is lost' "$log" | head >&2
        exit 1
    fi
    local expected_variant='shader variant trace=flat shade=flat selected'
    if [ "$proc" = "1" ]; then
        if [ "$mode" = "displacement" ]; then
            expected_variant='shader variant trace=procedural shade=procedural selected'
        else
            expected_variant='shader variant trace=flat shade=procedural selected'
        fi
    fi
    if ! grep -q "$expected_variant" "$log"; then
        echo "FAIL: warm-up ${name} did not select '${expected_variant}'" >&2
        grep -n 'shader variant' "$log" >&2 || true
        exit 1
    fi
}

parse_bench() {
    python3 - "$1" <<'PY'
import re
import sys
text = open(sys.argv[1], "r", encoding="utf-8", errors="replace").read()
matches = re.findall(r"\[Bench\] frames=(\d+)([^\n]*)", text)
if not matches:
    print("0 0 0 0")
    raise SystemExit(0)
frames, rest = matches[-1]
kv = dict(re.findall(r"([A-Za-z_][A-Za-z0-9_]*)=([-+0-9.eE]+)", rest))
print(f"{frames} {kv.get('gpu', '0')} {kv.get('traversal', '0')} {kv.get('solid', '0')}")
PY
}

# run_case <name> <viewport: default|fullscreen> <material: loaded|procedural>
#          <mode: flat|displacement> <proc: 0|1>
run_case() {
    local name="$1" viewport="$2" material="$3" mode="$4" proc="$5"
    local camera_env=()
    if [ "$viewport" = "fullscreen" ]; then
        camera_env+=(VULKAN_CAMERA="0,0,160,0,0,0")
    fi
    local log="${OUT_ABS}/${name}.log"
    local png="${OUT_ABS}/${name}.png"
    local log_rel="${OUT}/${name}.log"
    local png_rel="${OUT}/${name}.png"
    local env_args=(
        VULKAN_TEST_SCENE=1
        VULKAN_TEST_SCENE_CLEAN=1
        VULKAN_HIDE_UI=1
        VULKAN_NO_VEG=1
        VULKAN_NO_TREES=1
        VULKAN_TEST_MATERIAL_BASE=57
        "VULKAN_TEST_MATERIAL_PROC=${proc}"
        VULKAN_GRAPHICS_QUALITY=minimal
        VULKAN_BENCH_REPORT=1
        "VULKAN_BENCH_EXIT_AFTER=${FRAMES}"
    )
    if [ "$mode" = "displacement" ]; then
        env_args+=(VULKAN_DISPLACEMENT=1)
    fi
    echo "=== ${name}: viewport=${viewport} material=${material} mode=${mode} ==="
    rm -f "${RUN_CWD}/screenshot.png" "$png"
    set +e
    (
        cd "$RUN_CWD"
        env "${env_args[@]}" "${camera_env[@]}" \
            timeout "$BENCH_TIMEOUT" "$APP_ABS" > "$log" 2>&1
    )
    local rc=$?
    set -e
    if [ "$rc" -ne 0 ]; then
        echo "FAIL: ${name} exited with status ${rc}" >&2
        tail -30 "$log" >&2 || true
        exit 1
    fi
    if grep -nE 'Validation Error|VUID-|DEVICE_LOST|device lost|context is lost' "$log" >/dev/null; then
        echo "FAIL: validation error / device loss in ${name}" >&2
        grep -nE 'Validation Error|VUID-|DEVICE_LOST|device lost|context is lost' "$log" | head >&2
        exit 1
    fi
    if [ -s "${RUN_CWD}/screenshot.png" ]; then
        cp "${RUN_CWD}/screenshot.png" "$png"
    fi
    local frames gpu traversal solid
    read -r frames gpu traversal solid <<< "$(parse_bench "$log")"
    if [ "$frames" -le 0 ]; then
        echo "FAIL: ${name} produced no [Bench] frames" >&2
        tail -20 "$log" >&2 || true
        exit 1
    fi

    local status="ok"
    if [ "$mode" = "flat" ]; then
        local tmax="$DEFAULT_TRACE_MAX_MS" gmax="$DEFAULT_GPU_MAX_MS"
        if [ "$viewport" = "fullscreen" ]; then
            tmax="$FULLSCREEN_TRACE_MAX_MS"
            gmax="$FULLSCREEN_GPU_MAX_MS"
        elif [ "$proc" = "1" ]; then
            tmax="$DEFAULT_PROC_TRACE_MAX_MS"
            gmax="$DEFAULT_PROC_GPU_MAX_MS"
        fi
        awk -v t="$traversal" -v gt="$gpu" -v tmax="$tmax" -v gmax="$gmax" \
            'BEGIN { exit !(t <= tmax && gt <= gmax) }' || status="over-budget"
    fi

    # Variant-binding assertions from the renderer log.
    if [ "$proc" = "0" ]; then
        if ! grep -q 'shader variant trace=flat shade=flat selected' "$log"; then
            echo "FAIL: ${name} did not select the flat/flat variant" >&2
            grep -n 'shader variant' "$log" >&2 || true
            exit 1
        fi
        if grep -qE 'shader variant trace=procedural|shader variant .*shade=procedural|traversal pipeline=.*procedural|shading pipeline=.*procedural' "$log"; then
            echo "FAIL: loaded-only case ${name} selected/bound the procedural shader variant" >&2
            grep -nE 'shader variant|procedural' "$log" | head >&2
            exit 1
        fi
        if grep -q 'compiling split traversal pipeline (procedural)\|compiling split shading pipeline (procedural)\|compiling split water shading pipeline (procedural)' "$log"; then
            echo "FAIL: loaded-only case ${name} lazily compiled the procedural pipeline" >&2
            exit 1
        fi
    elif [ "$mode" = "flat" ]; then
        if ! grep -q 'shader variant trace=flat shade=procedural selected' "$log"; then
            echo "FAIL: ${name} procedural Minimal flat did not select trace=flat shade=procedural" >&2
            grep -n 'shader variant' "$log" >&2 || true
            exit 1
        fi
        if grep -q 'compiling split traversal pipeline (procedural)' "$log"; then
            echo "FAIL: ${name} compiled the procedural trace module without CSG geometry" >&2
            exit 1
        fi
    else
        if ! grep -q 'shader variant trace=procedural shade=procedural selected' "$log"; then
            echo "FAIL: ${name} active procedural CSG did not select trace=procedural shade=procedural" >&2
            grep -n 'shader variant' "$log" >&2 || true
            exit 1
        fi
    fi

    printf '%s\n' "${name},${viewport},${material},${mode},${frames},${gpu},${traversal},${solid},${status},${log_rel},${png_rel}" >> "$CSV"
    printf '  frames=%s gpu=%.3f ms traversal=%.3f ms solid=%.3f ms [%s]\n' "$frames" "$gpu" "$traversal" "$solid" "$status"
    if [ "$status" != "ok" ]; then
        echo "FAIL: ${name} exceeded the flat-path budget (gpu=${gpu} ms traversal=${traversal} ms)" >&2
        exit 1
    fi
}

warm_variant_cache default_procedural_flat    default    procedural 1 flat
warm_variant_cache fullscreen_procedural_displacement fullscreen procedural 1 displacement

run_case default_loaded_flat        default    loaded      flat          0
run_case default_procedural_flat    default    procedural  flat          1
run_case fullscreen_loaded_flat     fullscreen loaded      flat          0
run_case fullscreen_procedural_flat fullscreen procedural  flat          1
run_case default_loaded_displacement        default    loaded      displacement 0
run_case default_procedural_displacement    default    procedural  displacement 1
run_case fullscreen_loaded_displacement     fullscreen loaded      displacement 0
run_case fullscreen_procedural_displacement fullscreen procedural  displacement 1

# Loaded and procedural TestShape images must differ (live procedural shading).
if cmp -s "${OUT}/default_loaded_flat.png" "${OUT}/default_procedural_flat.png"; then
    echo "FAIL: loaded and procedural Minimal flat screenshots are identical" >&2
    exit 1
fi
if [ ! -s "${OUT}/fullscreen_procedural_displacement.png" ]; then
    echo "FAIL: missing procedural displacement screenshot" >&2
    exit 1
fi
echo "ok: procedural TestShape benchmark + shader variant guard"
