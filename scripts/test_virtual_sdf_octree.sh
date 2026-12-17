#!/usr/bin/env bash
# Correctness / validation acceptance for the experimental Shared Virtual SDF
# Octree (SVSO).
#
# 1. Checks shader presence and the flat/procedural SPIR-V size guards.
# 2. Runs Proc Texture Lab, SDF Materials and Visibility Test scenes with the
#    exact baseline vs local hierarchy vs local+shared hierarchy; checks
#    validation cleanliness, [SVSO] counters, and bounded image differences.
# 3. Runs representative SVSO diagnostic views (138..147) through the separate
#    virtual trace pipeline and checks validation clean captures.
#
# Usage: scripts/test_virtual_sdf_octree.sh
# Env: FRAMES=3, MAX_DIFF_MEAN=0.35, SKIP_GPU=1, WIDTH=320, HEIGHT=180,
#      TEXTURE_ARRAY_SIZE=256, SEED_CACHE=<pipeline_cache.bin>
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="${OUT:-logs/virtual-sdf-octree/test}"
FRAMES="${FRAMES:-3}"
MAX_DIFF_MEAN="${MAX_DIFF_MEAN:-0.35}"
RUN_CWD="${RUN_CWD:-logs/virtual-sdf-octree/test-cwd}"
APP_TIMEOUT="${APP_TIMEOUT:-1800}"
WIDTH="${WIDTH:-320}"
HEIGHT="${HEIGHT:-180}"
TEXTURE_ARRAY_SIZE="${TEXTURE_ARRAY_SIZE:-256}"
BIN="./bin/app"

for shader in \
    bin/shaders/renderer/octree/OctreeRaymarchTrace.frag.spv \
    bin/shaders/renderer/octree/OctreeRaymarchTraceFlat.frag.spv \
    bin/shaders/renderer/octree/OctreeRaymarchVirtualTrace.frag.spv \
    bin/shaders/renderer/octree/OctreeRaymarchShade.frag.spv \
    bin/shaders/renderer/octree/OctreeRaymarchWaterShade.frag.spv; do
    if [ ! -f "$shader" ]; then
        echo "FAIL: missing compiled shader $shader (run 'make -j8 debug')" >&2
        exit 1
    fi
done
flat=$(stat -c %s bin/shaders/renderer/octree/OctreeRaymarchTraceFlat.frag.spv)
proc=$(stat -c %s bin/shaders/renderer/octree/OctreeRaymarchTrace.frag.spv)
virt=$(stat -c %s bin/shaders/renderer/octree/OctreeRaymarchVirtualTrace.frag.spv)
if [ "$flat" -gt 340000 ] || [ "$proc" -gt 600000 ] || [ "$flat" -ge "$proc" ]; then
    echo "FAIL: octree trace SPIR-V guards flat=${flat} proc=${proc}" >&2
    exit 1
fi
echo "ok: shader guards flat=${flat} proc=${proc} virtual=${virt}"

mkdir -p "$OUT"
OUT_ABS="$(realpath "$OUT")"
CPU_BIN="${OUT_ABS}/virtual_sdf_octree_test"
g++ -std=c++23 -O2 -Wall -Wextra -I. \
    tests/virtual_sdf_octree_test.cpp -o "$CPU_BIN"
"$CPU_BIN" | tee "${OUT_ABS}/cpu_test.log"

if [ "${SKIP_GPU:-0}" = "1" ]; then
    exit 0
fi
if [ ! -x "$BIN" ]; then
    echo "FAIL: $BIN missing - run 'make -j8 debug' first" >&2
    exit 1
fi
APP_ABS="$(realpath "$BIN")"
rm -rf "$RUN_CWD"
mkdir -p "$RUN_CWD"
for entry in bin/*; do
    name="$(basename "$entry")"
    case "$name" in
        screenshot.png|pipeline_cache.bin|procedural_materials.bin) continue ;;
    esac
    ln -sfn "$(realpath "$entry")" "${RUN_CWD}/${name}"
done
if [ -f bin/pipeline_cache.bin ]; then
    cp -f bin/pipeline_cache.bin "${RUN_CWD}/pipeline_cache.bin"
fi
if [ "${SEED_CACHE:-}" != "" ] && [ -f "${SEED_CACHE}" ]; then
    cp -f "${SEED_CACHE}" "${RUN_CWD}/pipeline_cache.bin"
fi

run_app() {
    local name="$1"; shift
    local log="${OUT_ABS}/${name}.log"
    set +e
    (cd "$RUN_CWD" && rm -f screenshot.png && \
        timeout "$APP_TIMEOUT" env \
            VULKAN_HIDE_UI=1 VULKAN_NO_VEG=1 VULKAN_NO_TREES=1 \
            VULKAN_WINDOW_WIDTH="${WIDTH}" VULKAN_WINDOW_HEIGHT="${HEIGHT}" \
            VULKAN_TEXTURE_ARRAY_SIZE="${TEXTURE_ARRAY_SIZE}" \
            VULKAN_CAMERA_PATH=static VULKAN_BENCH_REPORT=1 \
            "$@" "./app" > "$log" 2>&1)
    local rc=$?
    set -e
    if [ "$rc" -ne 0 ]; then
        echo "FAIL: '${name}' exited ${rc}" >&2
        tail -25 "$log" >&2 || true
        exit 1
    fi
    if grep -nE 'Validation Error|VUID-|DEVICE_LOST|device lost|context is lost|ERROR: ' "$log" >/dev/null; then
        echo "FAIL: validation error in '${name}'" >&2
        grep -nE 'Validation Error|VUID-|DEVICE_LOST|device lost|context is lost|ERROR: ' "$log" | head -20 >&2
        exit 1
    fi
    if [ ! -s "${RUN_CWD}/screenshot.png" ]; then
        echo "FAIL: '${name}' produced no screenshot" >&2
        exit 1
    fi
    cp -f "${RUN_CWD}/screenshot.png" "${OUT_ABS}/${name}.png"
}

warm_log="${OUT_ABS}/warmup.log"
echo "=== warmup (persistent pipeline cache) ==="
run_app warmup \
    VULKAN_BENCH_EXIT_AFTER=2 \
    VULKAN_PROCEDURAL_TEXTURE_LAB=1 "VULKAN_LAB_PRESET=Rock + Moss" \
    VULKAN_LAB_MAX_ACTIVE=2 VULKAN_DISPLACEMENT=1 \
    VULKAN_PROCEDURAL_VIRTUAL_OCTREE=1 \
    VULKAN_PROCEDURAL_VIRTUAL_SHARED_CACHE=1 \
    VULKAN_PROCEDURAL_VIRTUAL_DEPTH=3 \
    VULKAN_PROCEDURAL_VIRTUAL_MAX_NODES=16 \
    VULKAN_PROCEDURAL_VIRTUAL_STRATEGY=6

diff_mean() {
    python3 scripts/png_diff.py "$1" "$2" | sed -n 's/.* mean=\([0-9.]*\).*/\1/p'
}

check_stats() {
    local log="$1"
    python3 - "$log" <<'PY'
import re, sys
text = open(sys.argv[1], encoding="utf-8", errors="replace").read()
m = re.search(r"^\[SVSO\] stats: (.*)$", text, re.M)
if not m:
    print("FAIL: missing [SVSO] stats line"); sys.exit(1)
kv = {k: float(v) for k, v in re.findall(r"([A-Za-z0-9_]+)=([-+0-9.eE]+)", m.group(1))}
for key in ("exact_sdf_evals", "virtual_sample_evals", "virtual_node_visits", "fallback"):
    if key not in kv:
        print(f"FAIL: missing SVSO stat {key}"); sys.exit(1)
if kv["exact_sdf_evals"] <= 0 or kv["virtual_node_visits"] <= 0:
    print(f"FAIL: SVSO path inactive: {m.group(1)}"); sys.exit(1)
if kv.get("virtual_sample_evals", 0) <= 0:
    print("FAIL: no virtual cell sample evaluations"); sys.exit(1)
print("ok: [SVSO] stats " + " ".join(f"{k}={int(v) if v.is_integer() else v}"
      for k, v in sorted(kv.items()) if k in (
      "total_sdf_evals", "exact_sdf_evals", "virtual_sample_evals",
      "virtual_node_visits", "pruned_outside", "pruned_inside",
      "cache_hits", "cache_misses", "cache_collisions", "fallback",
      "bounds_unavailable", "max_subdiv_depth", "field_evals_saved")))
PY
}

compare() {
    local base="$1" test="$2" tag="$3"
    local mean
    mean="$(diff_mean "${OUT_ABS}/${base}.png" "${OUT_ABS}/${test}.png")"
    echo "  ${tag} diff mean=${mean}"
    python3 - "$tag" "$mean" "$MAX_DIFF_MEAN" <<'PY'
import sys
tag, mean, limit = sys.argv[1], float(sys.argv[2]), float(sys.argv[3])
if mean > limit:
    print(f"FAIL: {tag} image diff mean {mean} > {limit}")
    sys.exit(1)
PY
}

# 1) Procedural Texture Lab multi-material composition.
for mode in baseline local shared; do
    ident=()
    if [ "$mode" = "local" ]; then
        ident=(VULKAN_PROCEDURAL_VIRTUAL_OCTREE=1 VULKAN_PROCEDURAL_VIRTUAL_STRATEGY=6)
    elif [ "$mode" = "shared" ]; then
        ident=(VULKAN_PROCEDURAL_VIRTUAL_OCTREE=1 VULKAN_PROCEDURAL_VIRTUAL_SHARED_CACHE=1
               VULKAN_PROCEDURAL_VIRTUAL_STRATEGY=6)
    fi
    run_app "lab_${mode}" \
        VULKAN_BENCH_EXIT_AFTER="${FRAMES}" \
        VULKAN_PROCEDURAL_TEXTURE_LAB=1 "VULKAN_LAB_PRESET=Rock + Moss" \
        VULKAN_LAB_MAX_ACTIVE=2 VULKAN_DISPLACEMENT=1 \
        VULKAN_PROCEDURAL_VIRTUAL_DEPTH=3 \
        VULKAN_PROCEDURAL_VIRTUAL_MAX_NODES=16 \
        VULKAN_PROCEDURAL_VIRTUAL_STATS=1 "${ident[@]}"
    if [ "$mode" != "baseline" ]; then
        check_stats "${OUT_ABS}/lab_${mode}.log"
        compare lab_baseline "lab_${mode}" "lab_${mode}"
    fi
done

# 2) SDF Materials brick scene (procedural CSG + shading).
for mode in baseline local shared; do
    ident=()
    if [ "$mode" = "local" ]; then
        ident=(VULKAN_PROCEDURAL_VIRTUAL_OCTREE=1 VULKAN_PROCEDURAL_VIRTUAL_STRATEGY=2)
    elif [ "$mode" = "shared" ]; then
        ident=(VULKAN_PROCEDURAL_VIRTUAL_OCTREE=1 VULKAN_PROCEDURAL_VIRTUAL_SHARED_CACHE=1
               VULKAN_PROCEDURAL_VIRTUAL_STRATEGY=2)
    fi
    run_app "sdf_${mode}" \
        VULKAN_BENCH_EXIT_AFTER="${FRAMES}" \
        VULKAN_SDF_MATERIALS_TEST=0 VULKAN_DISPLACEMENT=1 \
        VULKAN_PROCEDURAL_VIRTUAL_DEPTH=3 \
        VULKAN_PROCEDURAL_VIRTUAL_MAX_NODES=16 \
        VULKAN_PROCEDURAL_VIRTUAL_STATS=1 "${ident[@]}"
    if [ "$mode" != "baseline" ]; then
        check_stats "${OUT_ABS}/sdf_${mode}.log"
        compare sdf_baseline "sdf_${mode}" "sdf_${mode}"
    fi
done

# 3) Visibility Test transparent scene (opacity accumulation preserved).
for mode in baseline local shared; do
    ident=()
    if [ "$mode" = "local" ]; then
        ident=(VULKAN_PROCEDURAL_VIRTUAL_OCTREE=1 VULKAN_PROCEDURAL_VIRTUAL_STRATEGY=6)
    elif [ "$mode" = "shared" ]; then
        ident=(VULKAN_PROCEDURAL_VIRTUAL_OCTREE=1 VULKAN_PROCEDURAL_VIRTUAL_SHARED_CACHE=1
               VULKAN_PROCEDURAL_VIRTUAL_STRATEGY=6)
    fi
    run_app "visibility_${mode}" \
        VULKAN_BENCH_EXIT_AFTER="${FRAMES}" \
        VULKAN_VISIBILITY_TEST=1 VULKAN_DISPLACEMENT=1 VULKAN_VISIBILITY_STATS=1 \
        VULKAN_PROCEDURAL_VIRTUAL_STATS=1 "${ident[@]}"
    if [ "$mode" != "baseline" ]; then
        # Visibility Test uses the loaded alpha-textured material (no
        # procedural field), so SVSO has no eligible region to accelerate; the
        # exact march/transparency path must remain unchanged.
        compare visibility_baseline "visibility_${mode}" "visibility_${mode}"
    fi
done

# 4) Diagnostic views 138..147 through the separate SVSO trace pipeline.
# Uses the continuous Sand_007 procedural profile on the Test Cube: no material
# lattice blocks the interval proof, so the views show real pruning/fallback.
for id in 138 139 140 141 142 143 144 145 146 147; do
    run_app "debug_view_${id}" \
        VULKAN_BENCH_EXIT_AFTER=2 \
        VULKAN_TEST_SCENE=1 VULKAN_TEST_SCENE_CLEAN=1 \
        VULKAN_TEST_MATERIAL_BASE=8 VULKAN_TEST_MATERIAL_PROC=1 \
        VULKAN_GRAPHICS_QUALITY=minimal VULKAN_DISPLACEMENT=1 \
        VULKAN_DEBUG_MODE="${id}" \
        VULKAN_PROCEDURAL_VIRTUAL_OCTREE=1 \
        VULKAN_PROCEDURAL_VIRTUAL_SHARED_CACHE=1 \
        VULKAN_PROCEDURAL_VIRTUAL_DEPTH=6 \
        VULKAN_PROCEDURAL_VIRTUAL_MAX_NODES=64 \
        VULKAN_PROCEDURAL_VIRTUAL_STRATEGY=6
    if ! grep -q "SVSO virtual trace pipeline" "${OUT_ABS}/debug_view_${id}.log" &&
       ! grep -q "virtual-svso" "${OUT_ABS}/debug_view_${id}.log"; then
        echo "FAIL: debug view ${id} did not use/request the SVSO trace pipeline" >&2
        exit 1
    fi
    if ! grep -q "SVSO debug display pipeline=" "${OUT_ABS}/debug_view_${id}.log"; then
        echo "FAIL: debug view ${id} did not use the SVSO debug display pipeline" >&2
        exit 1
    fi
done

echo "ok: virtual SDF octree correctness/validation sweep passed"
