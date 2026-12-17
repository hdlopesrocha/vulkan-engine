#!/usr/bin/env bash
# Deterministic A/B benchmark for the experimental Shared Virtual SDF Octree
# (SVSO). Runs the real headless app on procedural compositions with identical
# camera, quality, frame window and persistent warm pipeline cache, then records
# [Bench] GPU/traversal/solid times and optional [SVSO] counters.
#
# Usage:
#   scripts/bench_virtual_sdf_octree.sh
# Env:
#   FRAMES=8                    measured ready frames per run
#   CASES=lab2,sand8,testshape,visibility   (also lab1,lab4,lab8,sdf_brick)
#   MODES=baseline,local_centre,local_adaptive,local_adaptive_reuse,shared_centre,shared_adaptive_reuse
#   WIDTH=320 HEIGHT=180 TEXTURE_ARRAY_SIZE=256
#   CAPTURE_STATS=1             run a short opt-in stats pass per virtual mode
#   CAPTURE_PNG=1               copy the exit screenshot per case/mode
#   OUT=logs/virtual_sdf_octree/bench
set -euo pipefail
cd "$(dirname "$0")/.."

FRAMES="${FRAMES:-8}"
OUT="${OUT:-logs/virtual-sdf-octree/bench}"
CASES="${CASES:-lab2,sand8,testshape,visibility}"
MODES="${MODES:-baseline,local_centre,local_adaptive,local_adaptive_reuse,shared_centre,shared_adaptive_reuse}"
CAPTURE_STATS="${CAPTURE_STATS:-1}"
CAPTURE_PNG="${CAPTURE_PNG:-1}"
RUN_CWD="${RUN_CWD:-logs/virtual-sdf-octree/bench-cwd}"
BENCH_TIMEOUT="${BENCH_TIMEOUT:-1800}"
WIDTH="${WIDTH:-320}"
HEIGHT="${HEIGHT:-180}"
TEXTURE_ARRAY_SIZE="${TEXTURE_ARRAY_SIZE:-256}"

BIN="./bin/app"
if [ ! -x "$BIN" ]; then
    echo "FAIL: $BIN missing - run 'make -j8 debug' first" >&2
    exit 1
fi
APP_ABS="$(realpath "$BIN")"
mkdir -p "$OUT"
OUT_ABS="$(realpath "$OUT")"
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
elif [ -f /tmp/opencode/unified-bench-cwd/pipeline_cache.bin ] && [ "${SEED_GLOBAL_CACHE:-0}" = "1" ]; then
    cp -f /tmp/opencode/unified-bench-cwd/pipeline_cache.bin "${RUN_CWD}/pipeline_cache.bin"
fi
if [ "${SEED_CACHE:-}" != "" ] && [ -f "${SEED_CACHE}" ]; then
    cp -f "${SEED_CACHE}" "${RUN_CWD}/pipeline_cache.bin"
fi

scene_env() {
    local case_name="$1"
    case "$case_name" in
        lab1|lab2|lab4|lab8)
            local n="${case_name#lab}"
            printf '%s\n' \
                VULKAN_PROCEDURAL_TEXTURE_LAB=1 \
                "VULKAN_LAB_PRESET=Rock + Moss" \
                "VULKAN_LAB_MAX_ACTIVE=${n}" \
                VULKAN_DISPLACEMENT=1
            if [ "$n" -gt 2 ]; then
                printf '%s\n' VULKAN_LAB_FILL_ENTRIES="$n"
            fi
            ;;
        sand8)
            printf '%s\n' \
                VULKAN_TEST_SCENE=1 VULKAN_TEST_SCENE_CLEAN=1 \
                VULKAN_TEST_MATERIAL_BASE=8 VULKAN_TEST_MATERIAL_PROC=1 \
                VULKAN_GRAPHICS_QUALITY=minimal \
                "VULKAN_CAMERA=0,0,160,0,0,0" \
                VULKAN_DISPLACEMENT=1
            ;;
        testshape)
            printf '%s\n' \
                VULKAN_TEST_SCENE=1 VULKAN_TEST_SCENE_CLEAN=1 \
                VULKAN_TEST_MATERIAL_BASE=57 VULKAN_TEST_MATERIAL_PROC=1 \
                VULKAN_GRAPHICS_QUALITY=minimal \
                "VULKAN_CAMERA=0,0,160,0,0,0" \
                VULKAN_DISPLACEMENT=1
            ;;
        sdf_brick)
            printf '%s\n' VULKAN_SDF_MATERIALS_TEST=0 VULKAN_DISPLACEMENT=1
            ;;
        visibility)
            printf '%s\n' VULKAN_VISIBILITY_TEST=1 VULKAN_DISPLACEMENT=1
            ;;
        *)
            echo "FAIL: unknown case '${case_name}'" >&2
            exit 2
            ;;
    esac
}

mode_env() {
    local mode="$1"
    case "$mode" in
        baseline)
            :
            ;;
        local_centre)
            printf '%s\n' VULKAN_PROCEDURAL_VIRTUAL_OCTREE=1 \
                VULKAN_PROCEDURAL_VIRTUAL_STRATEGY=0
            ;;
        local_corners)
            printf '%s\n' VULKAN_PROCEDURAL_VIRTUAL_OCTREE=1 \
                VULKAN_PROCEDURAL_VIRTUAL_STRATEGY=1
            ;;
        local_adaptive)
            printf '%s\n' VULKAN_PROCEDURAL_VIRTUAL_OCTREE=1 \
                VULKAN_PROCEDURAL_VIRTUAL_STRATEGY=2
            ;;
        local_adaptive_reuse)
            printf '%s\n' VULKAN_PROCEDURAL_VIRTUAL_OCTREE=1 \
                VULKAN_PROCEDURAL_VIRTUAL_STRATEGY=6
            ;;
        shared_centre)
            printf '%s\n' VULKAN_PROCEDURAL_VIRTUAL_OCTREE=1 \
                VULKAN_PROCEDURAL_VIRTUAL_SHARED_CACHE=1 \
                VULKAN_PROCEDURAL_VIRTUAL_STRATEGY=0
            ;;
        shared_adaptive_reuse)
            printf '%s\n' VULKAN_PROCEDURAL_VIRTUAL_OCTREE=1 \
                VULKAN_PROCEDURAL_VIRTUAL_SHARED_CACHE=1 \
                VULKAN_PROCEDURAL_VIRTUAL_STRATEGY=6
            ;;
        *)
            echo "FAIL: unknown mode '${mode}'" >&2
            exit 2
            ;;
    esac
}

mapfile -t SCENE_LIST < <(printf '%s' "$CASES" | tr ',' '\n')
mapfile -t MODE_LIST < <(printf '%s' "$MODES" | tr ',' '\n')

run_app() {
    local log="$1"; shift
    (
        cd "$RUN_CWD"
        rm -f screenshot.png
        timeout "$BENCH_TIMEOUT" env \
            VULKAN_HIDE_UI=1 VULKAN_NO_VEG=1 VULKAN_NO_TREES=1 \
            VULKAN_WINDOW_WIDTH="${WIDTH}" VULKAN_WINDOW_HEIGHT="${HEIGHT}" \
            VULKAN_TEXTURE_ARRAY_SIZE="${TEXTURE_ARRAY_SIZE}" \
            VULKAN_CAMERA_PATH=static VULKAN_BENCH_REPORT=1 \
            "$@" "./app" > "$log" 2>&1
    )
}

check_log() {
    local log="$1"
    if grep -nE 'Validation Error|VUID-|DEVICE_LOST|device lost|context is lost' "$log" >/dev/null; then
        echo "FAIL: validation error in $log" >&2
        grep -nE 'Validation Error|VUID-|DEVICE_LOST|device lost|context is lost' "$log" | head -10 >&2
        exit 1
    fi
}

echo "=== SVSO warmup (persistent pipeline cache in ${RUN_CWD}) ==="
warm_log="${OUT_ABS}/warmup.log"
set +e
(cd "$RUN_CWD" && rm -f screenshot.png && timeout "$BENCH_TIMEOUT" env \
    VULKAN_HIDE_UI=1 VULKAN_NO_VEG=1 VULKAN_NO_TREES=1 \
    VULKAN_WINDOW_WIDTH="${WIDTH}" VULKAN_WINDOW_HEIGHT="${HEIGHT}" \
    VULKAN_TEXTURE_ARRAY_SIZE="${TEXTURE_ARRAY_SIZE}" \
    VULKAN_CAMERA_PATH=static VULKAN_BENCH_EXIT_AFTER=2 \
    VULKAN_PROCEDURAL_TEXTURE_LAB=1 "VULKAN_LAB_PRESET=Rock + Moss" \
    VULKAN_LAB_MAX_ACTIVE=2 VULKAN_DISPLACEMENT=1 \
    VULKAN_PROCEDURAL_VIRTUAL_OCTREE=1 \
    VULKAN_PROCEDURAL_VIRTUAL_SHARED_CACHE=1 \
    VULKAN_PROCEDURAL_VIRTUAL_DEPTH=3 \
    VULKAN_PROCEDURAL_VIRTUAL_MAX_NODES=16 \
    VULKAN_PROCEDURAL_VIRTUAL_STRATEGY=6 \
    ./app > "$warm_log" 2>&1)
warm_rc=$?
set -e
if [ "$warm_rc" -ne 0 ]; then
    echo "FAIL: warmup exited ${warm_rc}" >&2
    tail -20 "$warm_log" >&2 || true
    exit 1
fi
check_log "$warm_log"

CSV="${OUT_ABS}/results.csv"
echo "case,mode,frames,gpu_ms,traversal_ms,solid_ms,gpu_median_ms,gpu_p95_ms,svso_exact_sdf_evals,svso_virtual_sample_evals,svso_proc_geom_evals,svso_virtual_node_visits,svso_virtual_subdivisions,svso_pruned_outside,svso_pruned_inside,svso_cache_hits,svso_cache_misses,svso_cache_collisions,svso_cache_writes,svso_fallback,svso_bounds_unavailable,svso_avg_subdiv_depth,svso_max_subdiv_depth,svso_field_evals_saved,log" > "$CSV"

for case_name in "${SCENE_LIST[@]}"; do
    mapfile -t CENV < <(scene_env "$case_name")
    for mode in "${MODE_LIST[@]}"; do
        mapfile -t MENV < <(mode_env "$mode")
        log="${OUT_ABS}/${case_name}_${mode}.log"
        echo "=== bench case=${case_name} mode=${mode} frames=${FRAMES} ==="
        set +e
        run_app "$log" "${CENV[@]}" "${MENV[@]}" \
            VULKAN_BENCH_EXIT_AFTER="${FRAMES}" \
            VULKAN_PROCEDURAL_VIRTUAL_STATS=0
        rc=$?
        set -e
        if [ "$rc" -ne 0 ]; then
            echo "FAIL: bench ${case_name}/${mode} exited ${rc}" >&2
            tail -20 "$log" >&2 || true
            exit 1
        fi
        check_log "$log"
        bench="$(grep -m1 '^\[Bench\] frames=' "$log" || true)"
        if [ -z "$bench" ]; then
            echo "FAIL: no [Bench] summary for ${case_name}/${mode}" >&2
            exit 1
        fi
        if [ "$CAPTURE_PNG" = "1" ] && [ -s "${RUN_CWD}/screenshot.png" ]; then
            cp -f "${RUN_CWD}/screenshot.png" "${OUT_ABS}/${case_name}_${mode}.png"
        fi

        stats_args=()
        if [ "$CAPTURE_STATS" = "1" ] && [ "${MENV[0]:-}" != "" ]; then
            sl="${OUT_ABS}/${case_name}_${mode}_stats.log"
            set +e
            run_app "$sl" "${CENV[@]}" "${MENV[@]}" \
                VULKAN_BENCH_EXIT_AFTER=2 \
                VULKAN_PROCEDURAL_VIRTUAL_STATS=1
            src=$?
            set -e
            if [ "$src" -ne 0 ]; then
                echo "FAIL: stats ${case_name}/${mode} exited ${src}" >&2
                exit 1
            fi
            check_log "$sl"
        fi

        python3 - "$case_name" "$mode" "$bench" "$log" "$CSV" "$OUT_ABS" <<'PY'
import csv, os, re, sys
case_name, mode, bench, log, csv_path, out_abs = sys.argv[1:7]
kv = {}
for k, v in re.findall(r"([A-Za-z_][A-Za-z0-9_]*)=([-+0-9.eE]+)", bench):
    kv[k] = v
stats = {}
stats_path = os.path.join(out_abs, f"{case_name}_{mode}_stats.log")
if os.path.exists(stats_path):
    text = open(stats_path, encoding="utf-8", errors="replace").read()
    m = re.search(r"^\[SVSO\] stats: (.*)$", text, re.M)
    if m:
        for k, v in re.findall(r"([A-Za-z_][A-Za-z0-9_]*)=([-+0-9.eE]+)", m.group(1)):
            stats[k] = v
row = [
    case_name, mode, kv.get("frames", "0"),
    kv.get("gpu", ""), kv.get("traversal", ""), kv.get("solid", ""),
    kv.get("gpu_median", ""), kv.get("gpu_p95", ""),
    stats.get("exact_sdf_evals", ""),
    stats.get("virtual_sample_evals", ""),
    stats.get("proc_geom_evals", ""),
    stats.get("virtual_node_visits", ""),
    stats.get("virtual_subdivisions", ""),
    stats.get("pruned_outside", ""),
    stats.get("pruned_inside", ""),
    stats.get("cache_hits", ""),
    stats.get("cache_misses", ""),
    stats.get("cache_collisions", ""),
    stats.get("cache_writes", ""),
    stats.get("fallback", ""),
    stats.get("bounds_unavailable", ""),
    stats.get("avg_subdiv_depth", ""),
    stats.get("max_subdiv_depth", ""),
    stats.get("field_evals_saved", ""),
    log,
]
with open(csv_path, "a", newline="") as f:
    csv.writer(f).writerow(row)
print(f"  gpu={kv.get('gpu','?')} traversal={kv.get('traversal','?')} "
      f"solid={kv.get('solid','?')} median={kv.get('gpu_median','?')} "
      f"virtual_evals={stats.get('virtual_sample_evals','-')} "
      f"pruned={stats.get('pruned_outside','-')}/{stats.get('pruned_inside','-')} "
      f"cache={stats.get('cache_hits','-')}/{stats.get('cache_misses','-')}")
PY
    done
done

echo
echo "Results: ${OUT}/results.csv"
echo "Logs:    ${OUT}/<case>_<mode>.log"
