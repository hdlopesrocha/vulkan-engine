#!/usr/bin/env bash
# Rendering-optimization benchmark harness (Release builds, deterministic
# camera/weather clock, isolated warm-cache CWD, validation scan, [Bench] CSV).
#
# Usage:
#   scripts/bench_rendering_optimization.sh [case ...]
# Environment:
#   OUT=logs/rendering-optimization/bench      result directory
#   APP=bin/app                                app binary (absolute or relative)
#   FRAMES=16                                  ready-frame window
#   REPEATS=1                                  interleaved repetitions (median selected)
#   CASES="test main ..."                      default case list
#   BENCH_ENV="VAR=1 VAR2=0"                   extra env passed to every measured run
#   RES="1280x720"                             label recorded in CSV; width/height via
#                                              VULKAN_WINDOW_WIDTH/_HEIGHT inherited env
#   TIMEOUT=1800                               per-run timeout in seconds
#   RUN_CWD=/tmp/opencode/rendering-optimization-cwd
#                                              isolated run directory (set a
#                                              distinct one for a baseline
#                                              binary so its shaders/cache and
#                                              warm pipeline cache are preserved)
#
# Cases: test main main_cork lisbon madeira water volumetric
#        dense_forest dense_vegetation procedural_materials dynamic_materials
set -euo pipefail
cd "$(dirname "$0")/.."

ROOT=$(pwd)
OUT="${OUT:-$ROOT/logs/rendering-optimization/bench}"
APP="${APP:-$ROOT/bin/app}"
FRAMES="${FRAMES:-16}"
REPEATS="${REPEATS:-1}"
TIMEOUT="${TIMEOUT:-1800}"
RES="${RES:-1280x720}"
CASES="${CASES:-}"
if [ "$#" -gt 0 ]; then CASES="$*"; fi
if [ -z "$CASES" ]; then
  CASES="test main main_cork lisbon madeira water volumetric procedural_materials dynamic_materials dense_forest dense_vegetation"
fi
APP_ABS="$(realpath "$APP")"
[ -x "$APP_ABS" ] || { echo "FAIL: app missing: $APP_ABS" >&2; exit 1; }
mkdir -p "$OUT"
OUT_ABS="$(realpath "$OUT")"

RUN_CWD="${RUN_CWD:-/tmp/opencode/rendering-optimization-cwd}"
if [ ! -e "$RUN_CWD/app" ] || [ "$(readlink -f "$RUN_CWD/app" 2>/dev/null || true)" != "$APP_ABS" ]; then
  rm -rf "$RUN_CWD"
  mkdir -p "$RUN_CWD"
  for e in "$ROOT"/bin/*; do
    n=$(basename "$e")
    case "$n" in
      screenshot.png|pipeline_cache.bin|app|lab_presets) continue;;
    esac
    ln -sfn "$(realpath "$e")" "$RUN_CWD/$n"
  done
  ln -sfn "$APP_ABS" "$RUN_CWD/app"
  if [ -f "$ROOT/bin/pipeline_cache.bin" ]; then
    cp -f "$ROOT/bin/pipeline_cache.bin" "$RUN_CWD/pipeline_cache.bin"
  fi
fi

CSV="${OUT_ABS}/results.csv"
if [ ! -f "$CSV" ]; then
  printf '%s\n' "case,rep,frames,gpu_ms,traversal_ms,solid_ms,shade_solid_ms,shade_water_ms,sky_ms,post_ms,veg_ms,cpu_update_ms,cpu_record_ms,gpu_median_ms,gpu_p95_ms,res,status,log,png" > "$CSV"
fi

case_args() {
  local name="$1"
  CASE_ENV=()
  CASE_ARGS=()
  case "$name" in
    main)
      CASE_ARGS=(VULKAN_GENERATE_SCENE=main VULKAN_NO_TREES=1) ;;
    main_cork)
      CASE_ARGS=(VULKAN_GENERATE_SCENE=main VULKAN_NO_TREES=1
                 VULKAN_CAMERA="-1102,300,850,0,-15,0") ;;
    test)
      CASE_ARGS=(VULKAN_GENERATE_SCENE=test VULKAN_TEST_SCENE_CLEAN=1 VULKAN_NO_TREES=1) ;;
    lisbon)
      CASE_ARGS=(VULKAN_GENERATE_SCENE=lisbon VULKAN_NO_TREES=1 VULKAN_NO_INLAND_WATER=1) ;;
    madeira)
      CASE_ARGS=(VULKAN_GENERATE_SCENE=madeira VULKAN_NO_TREES=1 VULKAN_NO_INLAND_WATER=1) ;;
    water)
      CASE_ARGS=(VULKAN_REALISM_TEST=1 VULKAN_REALISM_VIEW=1
                 VULKAN_NO_TREES=1 VULKAN_NO_DROPLETS=1
                 VULKAN_DISPLACEMENT=0 VULKAN_SHADOWS=1
                 VULKAN_REFLECTIONS=1 VULKAN_REFRACTIONS=1
                 VULKAN_CLOUDS=1 VULKAN_ATMOSPHERE=1 VULKAN_SNOW=0) ;;
    volumetric)
      CASE_ARGS=(VULKAN_REALISM_TEST=1 VULKAN_REALISM_VIEW=0
                 VULKAN_NO_TREES=1 VULKAN_NO_DROPLETS=1
                 VULKAN_DISPLACEMENT=0 VULKAN_SHADOWS=1
                 VULKAN_REFLECTIONS=1 VULKAN_REFRACTIONS=1
                 VULKAN_CLOUDS=1 VULKAN_ATMOSPHERE=1
                 VULKAN_ATMOSPHERE_RAYS=1 VULKAN_SNOW=0) ;;
    procedural_materials)
      CASE_ARGS=(VULKAN_PROCEDURAL_TEXTURE_LAB=1 VULKAN_LAB_PRESET="Rock + Moss"
                 VULKAN_LAB_FILL_ENTRIES=8 VULKAN_LAB_MAX_ACTIVE=2
                 VULKAN_NO_TREES=1 VULKAN_NO_VEG=1) ;;
    dynamic_materials)
      CASE_ARGS=(VULKAN_DYNAMIC_MATERIALS=1 VULKAN_NO_TREES=1 VULKAN_NO_INLAND_WATER=1) ;;
    dense_forest)
      CASE_ARGS=(VULKAN_GENERATE_SCENE=main VULKAN_FOREST_DENSITY=verydense
                 VULKAN_CAMERA="-1102,300,850,0,-15,0") ;;
    dense_vegetation)
      CASE_ARGS=(VULKAN_GENERATE_SCENE=main VULKAN_NO_TREES=1 VULKAN_GRASS=1) ;;
    *)
      echo "unknown case: $name" >&2
      return 1 ;;
  esac
}

read -r -a EXTRA_ENV <<< "${BENCH_ENV:-}"

bench_field() {
  printf '%s\n' "$1" | sed -n "s/.* $2=\\([0-9.]*\\).*/\\1/p"
}

run_one() {
  local name="$1" rep="$2"
  local log="${OUT_ABS}/${name}.${rep}.log"
  local png="${OUT_ABS}/${name}.${rep}.png"
  case_args "$name" || return 1
  echo "=== case=$name rep=$rep ==="
  set +e
  (cd "$RUN_CWD" && rm -f screenshot.png && \
    timeout "$TIMEOUT" env VULKAN_HIDE_UI=1 VULKAN_HIDE_WINDOW=1 \
      VULKAN_REMOTE=off \
      VULKAN_CAMERA_PATH=static VULKAN_BENCH_REPORT=1 \
      VULKAN_CLOUD_TIME=0 VULKAN_BENCH_EXIT_AFTER="$FRAMES" \
      "${EXTRA_ENV[@]}" "${CASE_ARGS[@]}" "$APP_ABS" --local > "$log" 2>&1)
  local rc=$?
  set -e
  if [ -s "$RUN_CWD/screenshot.png" ]; then cp -f "$RUN_CWD/screenshot.png" "$png"; fi
  if [ "$rc" -ne 0 ]; then
    echo "FAIL: case=$name rep=$rep exited rc=$rc" >&2
    tail -15 "$log" >&2 || true
    printf '%s\n' "${name},${rep},0,,,,,,,,,,,,,0,0,${RES},rc${rc},${log}," >> "$CSV"
    return 1
  fi
  if grep -nE 'Validation Error|VUID-|DEVICE_LOST|device lost' "$log" >/dev/null; then
    echo "FAIL: validation error in $name rep=$rep" >&2
    grep -nE 'Validation Error|VUID-|DEVICE_LOST|device lost' "$log" | head -10 >&2
    return 1
  fi
  local line
  line=$(grep '^\[Bench\] frames=' "$log" | tail -1 || true)
  if [ -z "$line" ]; then
    echo "FAIL: missing [Bench] line in $name rep=$rep" >&2
    return 1
  fi
  printf '%s\n' "$line" > "${OUT_ABS}/${name}.${rep}.bench"
  local frames gpu trav solid ss sw sky post veg cupd cprec med p95
  frames=$(bench_field "$line" frames)
  gpu=$(bench_field "$line" gpu)
  trav=$(bench_field "$line" traversal)
  solid=$(bench_field "$line" solid)
  ss=$(bench_field "$line" shade_solid)
  sw=$(bench_field "$line" shade_water)
  sky=$(bench_field "$line" sky)
  post=$(bench_field "$line" post)
  veg=$(bench_field "$line" veg)
  cupd=$(bench_field "$line" cpu_update)
  cprec=$(bench_field "$line" cpu_record)
  med=$(bench_field "$line" gpu_median)
  p95=$(bench_field "$line" gpu_p95)
  printf '%s\n' "${name},${rep},${frames},${gpu},${trav},${solid},${ss},${sw},${sky},${post},${veg},${cupd},${cprec},${med},${p95},${RES},ok,${log},${png}" >> "$CSV"
  printf '  %-22s rep=%s gpu=%s trav=%s solid=%s med=%s p95=%s\n' "$name" "$rep" "$gpu" "$trav" "$solid" "$med" "$p95"
}

for rep in $(seq 1 "$REPEATS"); do
  for name in $CASES; do
    run_one "$name" "$rep" || true
  done
done
echo "ok: results in $CSV"
