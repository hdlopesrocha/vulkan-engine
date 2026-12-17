#!/usr/bin/env bash
# Headless benchmark harness for the global surface texture mapping modes.
#
# Runs the dedicated Surface Mapping test scene (A sphere, B torus, C rock,
# D SDF CSG, E terrain slab) in an isolated CWD with a shared warm pipeline
# cache, optionally resizing the real hidden-window X11 surface for 1080p.
# Writes one log per resolution/mode and a summary CSV with the [Bench] frame
# timing plus the last SurfaceMapping stats line.
#
# Usage:
#   scripts/bench_surface_mapping.sh
#   MODES="sdf spline" RESOLUTIONS="1280x720" FRAMES=16 scripts/bench_surface_mapping.sh
#   VULKAN_SURFACE_MAPPING_STATS=1 MODES="sdf" scripts/bench_surface_mapping.sh
#
# Timing runs should leave VULKAN_SURFACE_MAPPING_STATS unset (the optional
# GPU atomics materially slow the mapping shaders); run a separate stats run
# to collect GPU evaluation/walk counters.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
APP="${APP:-$ROOT/bin/app}"
OUT_DIR="${OUT_DIR:-$ROOT/logs/surface_mapping_bench}"
MODES="${MODES:-triplanar sdf spline}"
RESOLUTIONS="${RESOLUTIONS:-1280x720 1920x1080}"
FRAMES="${FRAMES:-16}"
TIMEOUT_SECONDS="${TIMEOUT_SECONDS:-900}"
STATS="${VULKAN_SURFACE_MAPPING_STATS:-0}"

mkdir -p "$OUT_DIR"
TMP_ROOT="${TMPDIR:-/tmp}/opencode"
mkdir -p "$TMP_ROOT" "${XDG_RUNTIME_DIR:-$TMP_ROOT/sm_bench_runtime}"

SUMMARY="$OUT_DIR/summary.csv"
if [[ ! -f "$SUMMARY" ]]; then
    echo "resolution,mode,frames,gpu_ms,cpu_update_ms,cpu_record_ms,post_ms,sky_ms,traversal_ms,solid_ms,builds,build_ms,seeds,charts,data_bytes,grid_bytes,gpu_valid_hits,gpu_invalid_hits,gpu_fallback_hits,gpu_sdf_evals,gpu_walk_steps,gpu_chart_evals,gpu_inverse_iters" > "$SUMMARY"
fi

for resolution in $RESOLUTIONS; do
    width="${resolution%x*}"
    height="${resolution#*x}"
    for mode in $MODES; do
        tag="${resolution}_${mode}"
        log="$OUT_DIR/${tag}.log"
        cwd="$TMP_ROOT/sm_bench_${tag}_$$"
        rm -rf "$cwd"
        mkdir -p "$cwd"
        for entry in "$ROOT"/bin/*; do
            name="$(basename "$entry")"
            case "$name" in
                screenshot.png|pipeline_cache.bin) continue ;;
            esac
            ln -sfn "$entry" "$cwd/$name"
        done
        if [[ -f "$ROOT/bin/pipeline_cache.bin" ]]; then
            cp -f "$ROOT/bin/pipeline_cache.bin" "$cwd/pipeline_cache.bin"
        fi
        rm -f "$log"
        window_env=()
        if [[ "$resolution" != "1280x720" ]]; then
            window_env=(VULKAN_WINDOW_WIDTH="$width" VULKAN_WINDOW_HEIGHT="$height" VULKAN_WINDOW_FULLSCREEN=1)
        fi
        (
            cd "$cwd"
            env XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-$TMP_ROOT/sm_bench_runtime}" \
                DISPLAY="${DISPLAY:-:0}" \
                VULKAN_HIDE_UI=1 VULKAN_NO_VEG=1 VULKAN_NO_TREES=1 \
                "${window_env[@]}" \
                VULKAN_SURFACE_MAPPING_SCENE=1 \
                VULKAN_SURFACE_MAPPING_MODE="$mode" \
                VULKAN_SURFACE_MAPPING_STATS="$STATS" \
                VULKAN_BENCH_REPORT=1 \
                VULKAN_BENCH_EXIT_AFTER="$FRAMES" \
                timeout "$TIMEOUT_SECONDS" "$APP" > "$log" 2>&1
        ) &
        pid=$!
        if ! wait "$pid"; then
            echo "benchmark failed for $tag (see $log)" >&2
            tail -20 "$log" >&2 || true
            exit 1
        fi
        if grep -qE "Validation Error|VUID-" "$log"; then
            echo "validation error in $tag (see $log)" >&2
            exit 1
        fi
        if [[ -f "$cwd/screenshot.png" ]]; then
            cp -f "$cwd/screenshot.png" "$OUT_DIR/${tag}.png"
        fi
        python3 - "$log" "$resolution" "$mode" "$SUMMARY" <<'PY'
import re, sys
log, resolution, mode, summary = sys.argv[1:5]
text = open(log, errors='replace').read()
def kv(line, prefix):
    idx = line.find(prefix)
    if idx < 0: return {}
    out = {}
    for token in line[idx + len(prefix):].split():
        if '=' not in token: continue
        k, v = token.split('=', 1)
        out[k] = v
    return out
bench = {}
stats = {}
built = {}
for line in text.splitlines():
    if '[Bench] frames=' in line:
        bench = kv(line, '[Bench] ')
    elif '[SurfaceMapping] stats tag=shutdown' in line:
        stats = kv(line, '[SurfaceMapping] stats ')
    elif '[SurfaceMapping] built ' in line:
        built = kv(line, '[SurfaceMapping] built ')
def g(d, k, default='0'):
    return d.get(k, default)
row = [
    resolution, mode, g(bench, 'frames'), g(bench, 'gpu'), g(bench, 'cpu_update'),
    g(bench, 'cpu_record'), g(bench, 'post'), g(bench, 'sky'),
    g(bench, 'traversal'), g(bench, 'solid'), g(stats, 'builds'),
    g(stats, 'genMs'), g(stats, 'seeds'), g(stats, 'charts'),
    g(stats, 'dataBytes'), g(stats, 'gridBytes'), g(stats, 'gpuValidHits'),
    g(stats, 'gpuInvalidHits'), g(stats, 'gpuFallbackHits'),
    g(stats, 'gpuSdfEvals'), g(stats, 'gpuWalkSteps'),
    g(stats, 'gpuChartEvals'), g(stats, 'gpuInverseIters'),
]
with open(summary, 'a') as f:
    f.write(','.join(row) + '\n')
print(f"[bench] {resolution} {mode}: gpu={g(bench,'gpu')} ms cpu_update={g(bench,'cpu_update')} "
      f"build={g(stats,'genMs')} ms seeds={g(stats,'seeds')} charts={g(stats,'charts')} "
      f"valid={g(stats,'gpuValidHits')} invalid={g(stats,'gpuInvalidHits')}")
PY
        rm -rf "$cwd"
    done
done
echo "summary: $SUMMARY"
