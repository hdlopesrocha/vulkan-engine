#!/usr/bin/env bash
# Maximum-quality Surface Effects System benchmark matrix.
#
# Runs deterministic lab profiles (baseline, 1/4/8 stacked appearance layers,
# material layers, Graph layers, geometric SDF layers, combined) plus GI/shadow
# and distant-camera variants, and realism shoreline water cases. Uses the
# persistent warm pipeline cache under /tmp/opencode; each run self-exits via
# VULKAN_BENCH_EXIT_AFTER. Outputs logs/sdf-surface-effects/bench/results.csv
# and per-case logs; fails on validation/device errors.
#
# Usage:
#   scripts/bench_surface_effects.sh
#   CASES="baseline visual4 geometry" scripts/bench_surface_effects.sh
#   FRAMES=12 REPEATS=3 scripts/bench_surface_effects.sh
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="logs/sdf-surface-effects/bench"
mkdir -p "$OUT"
BIN="./bin/app"
[ -x "$BIN" ] || { echo "FAIL: bin/app missing (run 'make -j8 debug')" >&2; exit 1; }
APP_ABS="$(realpath "$BIN")"

RUN_CWD="/tmp/opencode/surface-effects-bench-cwd"
mkdir -p "$RUN_CWD"
for entry in bin/*; do
    name="$(basename "$entry")"
    case "$name" in
        screenshot.png|pipeline_cache.bin|procedural_materials.bin|surface_effects.json) continue ;;
    esac
    ln -sfn "$(realpath "$entry")" "${RUN_CWD}/${name}"
done
[ -f "${RUN_CWD}/pipeline_cache.bin" ] || cp -f bin/pipeline_cache.bin "${RUN_CWD}/pipeline_cache.bin"

FRAMES="${FRAMES:-12}"
REPEATS="${REPEATS:-1}"
CASES="${CASES:-baseline visual1 visual4 visual8 material graph geometry combined combined_gi shadows_off distant_combined water_baseline water_visual4 water_geometry}"

run_case() {
    local name="$1"; shift
    local log="${OUT}/${name}.log"
    rm -f "${RUN_CWD}/screenshot.png" "${RUN_CWD}/surface_effects.json"
    if ! ( cd "$RUN_CWD" && env \
        DISPLAY="${DISPLAY:-:0}" \
        VULKAN_HIDE_UI=1 VULKAN_NO_VEG=1 VULKAN_NO_TREES=1 VULKAN_NO_VIDEO=1 \
        VULKAN_NO_DROPLETS=1 \
        VULKAN_GRAPHICS_QUALITY=maximum \
        VULKAN_BENCH_REPORT=1 \
        VULKAN_BENCH_EXIT_AFTER="$FRAMES" \
        "$@" "$APP_ABS" ) > "$log" 2>&1; then
        echo "FAIL: $name exited non-zero; see $log" >&2
        tail -30 "$log" >&2 || true
        exit 1
    fi
    if grep -nE "Validation Error|VUID-|DEVICE_LOST|Segmentation fault|Aborted" "$log" >/dev/null; then
        echo "FAIL: validation/device error in $log" >&2
        grep -nE "Validation Error|VUID-|DEVICE_LOST|Segmentation fault|Aborted" "$log" >&2
        exit 1
    fi
    if ! grep -q "\[Bench\] frames=" "$log"; then
        echo "FAIL: missing [Bench] summary in $log" >&2
        exit 1
    fi
    if [ -f "${RUN_CWD}/screenshot.png" ]; then
        cp "${RUN_CWD}/screenshot.png" "${OUT}/${name}.png"
    fi
    echo "ok: $name"
}

run_lab() {
    local name="$1"; local profile="$2"; shift 2
    run_case "$name" VULKAN_SURFACE_EFFECTS_LAB=1 \
        VULKAN_SURFACE_EFFECT_BENCH="$profile" "$@"
}

case_selected() {
    local name="$1"
    case " ${CASES} " in
        *" ${name} "*) return 0 ;;
        *) return 1 ;;
    esac
}

for rep in $(seq 1 "$REPEATS"); do
    suffix=""
    [ "$REPEATS" -gt 1 ] && suffix="_r${rep}"
    case_selected baseline && run_lab "baseline${suffix}" baseline
    case_selected visual1 && run_lab "visual1${suffix}" visual1
    case_selected visual4 && run_lab "visual4${suffix}" visual4
    case_selected visual8 && run_lab "visual8${suffix}" visual8
    case_selected material && run_lab "material${suffix}" material
    case_selected graph && run_lab "graph${suffix}" graph
    case_selected geometry && run_lab "geometry${suffix}" geometry
    case_selected combined && run_lab "combined${suffix}" combined
    case_selected combined_gi && run_lab "combined_gi${suffix}" combined VULKAN_DIFFUSE_GI=1
    case_selected shadows_off && run_lab "shadows_off${suffix}" combined VULKAN_SHADOWS=0
    case_selected distant_combined && run_lab "distant_combined${suffix}" combined \
        VULKAN_CAMERA="0,14,32,0,-20,0"
    case_selected water_baseline && run_case "water_baseline${suffix}" \
        VULKAN_REALISM_TEST=1 VULKAN_REALISM_VIEW=1 \
        VULKAN_SURFACE_EFFECT_BENCH=baseline
    case_selected water_visual4 && run_case "water_visual4${suffix}" \
        VULKAN_REALISM_TEST=1 VULKAN_REALISM_VIEW=1 \
        VULKAN_SURFACE_EFFECT_BENCH=visual4
    case_selected water_geometry && run_case "water_geometry${suffix}" \
        VULKAN_REALISM_TEST=1 VULKAN_REALISM_VIEW=1 \
        VULKAN_SURFACE_EFFECT_BENCH=geometry
done

python3 - "$OUT" "$REPEATS" <<'PY'
import csv, glob, os, re, sys
out, repeats = sys.argv[1], int(sys.argv[2])
rows = []
keys = ["frames","gpu","post","sky","cpu_update","cpu_record","cull","brush",
        "video","cards","impostors","traversal","solid","veg","gpu_median",
        "gpu_p95","cpu_update_median","cpu_update_p95","cpu_record_median",
        "cpu_record_p95","shade_solid","shade_water"]
for path in sorted(glob.glob(os.path.join(out, "*.log"))):
    name = os.path.basename(path)[:-4]
    text = open(path, errors="replace").read()
    m = None
    for line in text.splitlines():
        if line.startswith("[Bench] frames="):
            m = line
    if not m:
        continue
    vals = {}
    for k in keys:
        mm = re.search(rf"\b{k}=([0-9.]+)", m)
        if mm:
            vals[k] = mm.group(1)
    case = re.sub(r"_r\d+$", "", name)
    scene = "realism" if case.startswith("water_") else "surface-effects-lab"
    profile = case.replace("water_", "") if case.startswith("water_") else case
    if case in ("combined_gi",):
        profile = "combined+GI"
    elif case in ("shadows_off",):
        profile = "combined(no shadows)"
    elif case in ("distant_combined",):
        profile = "combined(distant)"
    row = {"case": name, "scene": scene, "profile": profile,
           "repeat": (name.rsplit("_r",1)[1] if "_r" in name and name.rsplit("_r",1)[1].isdigit() else "1")}
    row.update(vals)
    rows.append(row)
if not rows:
    raise SystemExit("no [Bench] rows parsed")
cols = ["case","scene","profile","repeat"] + keys
with open(os.path.join(out, "results.csv"), "w", newline="") as f:
    w = csv.DictWriter(f, fieldnames=cols)
    w.writeheader()
    w.writerows(rows)
print(f"wrote {os.path.join(out, 'results.csv')} ({len(rows)} runs)")
for r in rows:
    print(f"{r['case']:24s} gpu={r.get('gpu','?'):>8s} median={r.get('gpu_median','?'):>8s} "
          f"traversal={r.get('traversal','?'):>8s} solid={r.get('solid','?'):>8s} "
          f"shade_solid={r.get('shade_solid','?'):>8s} shade_water={r.get('shade_water','?'):>8s}")
PY
