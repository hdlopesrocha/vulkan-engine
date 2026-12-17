#!/usr/bin/env bash
# Pipeline management benchmark harness (Phase 10 scenarios).
#
# Runs the built app headlessly (same conventions as the other headless
# scripts: isolated CWD, isolated XDG_RUNTIME_DIR, VULKAN_BENCH_EXIT_AFTER;
# the app's fixed /tmp single-instance lock still serializes runs)
# across cold/warm cache and configuration variants, then writes one CSV row
# per run from the [PipelineTiming] / [PipelineStats] log lines.
#
# Scenarios:
#   A  cold_empty         fresh device cache, conventional creation
#   F  warm_cache         same CWD restarted with populated device cache
#   J  cold_registry_off  fresh cache, registry deduplication disabled
#   J  warm_registry_off  warm cache, registry deduplication disabled
#   H  warm_workers2      warm cache, 2 async workers / 2 compile slots
#   F  warm_binaries      warm cache, VK_KHR_pipeline_binary opt-in
#   F  corrupt_cache      warm CWD with corrupted cache (must recover cold)
#   I  warm_gpl           warm cache, VK_EXT_graphics_pipeline_library opt-in
#
# Usage:
#   scripts/bench_pipelines.sh [--frames N] [--out DIR] [--only NAME]
#   scripts/bench_pipelines.sh --cpu    # time the CPU-only unit tests
#
# Results are written to logs/pipeline_bench/summary.csv (or <out>/summary.csv)
# and per-run logs to <out>/<scenario>.log. The script never treats missing
# metrics as zero; unparsed fields remain empty.
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT="$(pwd)"
OUT="${OUT:-$ROOT/logs/pipeline_bench}"
FRAMES="${VULKAN_BENCH_FRAMES:-4}"
ONLY=""
CPU_ONLY=0

while [[ $# -gt 0 ]]; do
    case "$1" in
        --frames) FRAMES="$2"; shift 2 ;;
        --out) OUT="$2"; shift 2 ;;
        --only) ONLY="$2"; shift 2 ;;
        --cpu) CPU_ONLY=1; shift ;;
        -h|--help) sed -n '2,35p' "$0"; exit 0 ;;
        *) echo "unknown argument: $1" >&2; exit 2 ;;
    esac
done

if [[ "$CPU_ONLY" == "1" ]]; then
    mkdir -p "$OUT"
    start=$(date +%s%N)
    bash "$ROOT/scripts/test_pipelines.sh"
    end=$(date +%s%N)
    awk -v s="$start" -v e="$end" 'BEGIN { printf "cpu pipeline_test (compile+run): %.2f ms\n", (e-s)/1e6 }'
    "${TMPDIR:-/tmp}/pipeline_test" --bench | tee "$OUT/cpu_microbench.txt"
    exit 0
fi

BIN="$ROOT/bin/app"
[[ -x "$BIN" ]] || { echo "missing $BIN (run 'make -j8 debug' first)" >&2; exit 1; }
mkdir -p "$OUT"
OUT_ABS="$(realpath "$OUT")"
APP_ABS="$(realpath "$BIN")"
rm -f "$OUT_ABS"/*.rc "$OUT_ABS"/*.log "$OUT_ABS"/summary.csv "$OUT_ABS"/cpu_microbench.txt

# Prepared warm cache directory shared by warm scenarios.
WARM_CWD="/tmp/opencode/vulkan-pipeline-bench-warm"
prepare_cwd() {
    local dir="$1"
    rm -rf "$dir"
    mkdir -p "$dir/xdg"
    chmod 700 "$dir/xdg"
    for entry in "$ROOT"/bin/*; do
        local name
        name="$(basename "$entry")"
        case "$name" in
            pipeline_cache.bin|cache|xdg|screenshot.png) continue ;;
        esac
        ln -sfn "$(realpath "$entry")" "$dir/$name"
    done
}

run_case() {
    local name="$1" cwd="$2"; shift 2
    [[ -z "$ONLY" || "$ONLY" == "$name" ]] || return 0
    local log="$OUT_ABS/$name.log"
    echo "== $name"
    set +e
    (
        cd "$cwd"
        env \
            VULKAN_HIDE_UI=1 VULKAN_HIDE_WINDOW=1 VULKAN_REMOTE=off \
            VULKAN_GENERATE_SCENE=test VULKAN_TEST_SCENE_CLEAN=1 \
            VULKAN_NO_TREES=1 VULKAN_BENCH_EXIT_AFTER="$FRAMES" \
            VULKAN_BENCH_REPORT=1 \
            MESA_SHADER_CACHE_DIR="$cwd/mesa_shader_cache" \
            XDG_RUNTIME_DIR="$cwd/xdg" \
            "$@" timeout 900 "$APP_ABS" > "$log" 2>&1
    )
    local rc=$?
    set -e
    echo "$rc" > "$OUT_ABS/$name.rc"
    return 0
}

# A/F: cold then warm in a dedicated CWD.
COLD_CWD="/tmp/opencode/vulkan-pipeline-bench-cold"
prepare_cwd "$COLD_CWD"
run_case "cold_empty" "$COLD_CWD"
run_case "warm_cache" "$COLD_CWD"

# J: registry deduplication off, cold and warm.
OFF_CWD="/tmp/opencode/vulkan-pipeline-bench-registry-off"
prepare_cwd "$OFF_CWD"
run_case "cold_registry_off" "$OFF_CWD" VULKAN_PIPELINE_REGISTRY=0
run_case "warm_registry_off" "$OFF_CWD" VULKAN_PIPELINE_REGISTRY=0

# Warm shared cache prepared from a clean cold run.
prepare_cwd "$WARM_CWD"
run_case "warm_prepare" "$WARM_CWD"

run_case "warm_workers2" "$WARM_CWD" \
    VULKAN_PIPELINE_WORKERS=2 VULKAN_PIPELINE_COMPILE_CONCURRENCY=2
run_case "warm_binaries" "$WARM_CWD" VULKAN_PIPELINE_BINARIES=1

# Corrupt the device cache in a throwaway copy of the warm CWD.
CORRUPT_CWD="/tmp/opencode/vulkan-pipeline-bench-corrupt"
rm -rf "$CORRUPT_CWD"
cp -a "$WARM_CWD" "$CORRUPT_CWD"
find "$CORRUPT_CWD/cache/pipelines" -type f -name '*.bin' -exec \
    sh -c 'printf "corrupted-not-a-vk-cache" > "$1"' _ {} \; 2>/dev/null || true
run_case "corrupt_cache" "$CORRUPT_CWD"

run_case "warm_gpl" "$WARM_CWD" VULKAN_PIPELINE_LIBRARIES=1

python3 - "$OUT_ABS" <<'PY'
import csv, glob, os, re, sys

out = sys.argv[1]
rows = []
for rc_path in sorted(glob.glob(os.path.join(out, "*.rc"))):
    name = os.path.basename(rc_path)[:-3]
    if name == "warm_prepare":
        continue
    log_path = os.path.join(out, name + ".log")
    if not os.path.exists(log_path):
        continue
    text = open(log_path, "r", errors="replace").read()
    def first(pattern, cast=float):
        m = re.search(pattern, text)
        if not m:
            return ""
        try:
            return cast(m.group(1))
        except Exception:
            return ""
    init_ms = first(r"\[PipelineTiming\] init_vulkan_done=([0-9.]+) ms")
    first_frame_ms = first(r"\[PipelineTiming\] first_frame_start=([0-9.]+) ms")
    scene_ms = first(r"\[PipelineTiming\] scene_pipelines_ready=([0-9.]+) ms")
    first_scene_frame_ms = first(r"\[PipelineTiming\] first_scene_frame_start=([0-9.]+) ms")
    req = first(r"\[PipelineStats\] requests=(\d+)", int)
    uniq = first(r"\[PipelineStats\] requests=\d+ unique=(\d+)", int)
    dedup = first(r"\[PipelineStats\] requests=\d+ unique=\d+ deduplicated=(\d+)", int)
    comp = first(r"\[PipelineStats\][^\n]*\n\s*compile: count=(\d+)", int)
    comp_total = first(r"\[PipelineStats\][^\n]*\n\s*compile: count=\d+ total=([0-9.]+)\s*ms")
    comp_avg = first(r"\[PipelineStats\][^\n]*\n\s*compile: count=\d+ total=[0-9.]+\s*ms avg=([0-9.]+)\s*ms")
    comp_max = first(r"\[PipelineStats\][^\n]*\n\s*compile: count=\d+ total=[0-9.]+\s*ms avg=[0-9.]+\s*ms max=([0-9.]+)\s*ms")
    failures = first(r"\[PipelineStats\][^\n]*\n\s*compile:[^\n]*failures=(\d+)", int)
    queue = first(r"\[PipelineStats\][^\n]*\n\s*compile:[^\n]*queue=(\d+)", int)
    workers = first(r"\[PipelineStats\][^\n]*\n\s*compile:[^\n]*workers=(\d+)", int)
    cache_load = first(r"\n\s*cache: load=\d+ bytes ([0-9.]+)\s*ms")
    cache_save = first(r"\n\s*cache: load=\d+ bytes [0-9.]+\s*ms save=\d+ bytes ([0-9.]+)\s*ms")
    lib_components = first(r"\n\s*libraries:[^\n]*components=(\d+)", int)
    lib_reused = first(r"\n\s*libraries:[^\n]*components=\d+ \(reused (\d+)\)", int)
    lib_linked = first(r"\n\s*libraries:[^\n]*linked=(\d+)", int)
    bin_restored = first(r"\n\s*binaries:[^\n]*restored=(\d+)", int)
    bin_stored = first(r"\n\s*binaries:[^\n]*stored=(\d+)", int)
    validation = len(re.findall(r"Validation Error|VUID-", text))
    rc = open(rc_path).read().strip()
    rows.append({
        "scenario": name,
        "exit_code": rc,
        "init_ms": init_ms,
        "scene_pipelines_ready_ms": scene_ms,
        "first_frame_ms": first_frame_ms,
        "first_scene_frame_ms": first_scene_frame_ms,
        "pipeline_requests": req,
        "unique_pipelines": uniq,
        "deduplicated_requests": dedup,
        "compile_operations": comp,
        "compile_total_ms": comp_total,
        "compile_avg_ms": comp_avg,
        "compile_max_ms": comp_max,
        "compile_failures": failures,
        "queue_size": queue,
        "compile_workers": workers,
        "cache_load_ms": cache_load,
        "cache_save_ms": cache_save,
        "library_components": lib_components,
        "library_components_reused": lib_reused,
        "library_linked_pipelines": lib_linked,
        "binary_restored": bin_restored,
        "binary_stored": bin_stored,
        "validation_errors": validation,
    })

if rows:
    path = os.path.join(out, "summary.csv")
    with open(path, "w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=list(rows[0].keys()))
        writer.writeheader()
        writer.writerows(rows)
    print("wrote", path)
    for r in rows:
        print(f"  {r['scenario']}: rc={r['exit_code']} first_frame={r['first_frame_ms']}ms "
              f"unique={r['unique_pipelines']} dedup={r['deduplicated_requests']} "
              f"compile={r['compile_operations']}/{r['compile_total_ms']}ms "
              f"validation={r['validation_errors']}")
PY

# Refresh the prepared warm cache from the clean cold run so subsequent manual
# iterations start warm (the cold scenario ran before the warm scenarios).
if [[ -d "$COLD_CWD/cache/pipelines" ]]; then
    mkdir -p "$ROOT/bin/cache/pipelines"
    cp -a "$COLD_CWD/cache/pipelines/." "$ROOT/bin/cache/pipelines/" 2>/dev/null || true
fi
