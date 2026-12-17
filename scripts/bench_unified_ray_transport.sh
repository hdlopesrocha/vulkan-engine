#!/usr/bin/env bash
# Unified ray transport A-F benchmark matrix.
#
# Runs each selected configuration across the eight reference scenarios with
# identical camera/weather/resolution/frame count and captures the shutdown
# [Bench] line plus the exit screenshot. Configurations are runtime-selected
# (VULKAN_RAY_TRANSPORT):
#   A = reference (flags 0)
#   B = unified traversal (1)
#   C = adaptive bounded medium (2)
#   D = traversal interval merging (4)
#   E = contribution-aware rejection/termination (8)
#   F = combined (15)
#
# Optional environment:
#   OUT=<dir>        result directory (default logs/unified-ray-transport/bench)
#   FRAMES=<n>       ready frames per run (default 16)
#   MODES="A B C D E F"
#   CASES="main test lisbon madeira main_cork transparency water volumetric"
#   FAST_LOAD=1      set VULKAN_NO_INLAND_WATER=1 for lisbon/madeira so the
#                    CPU-only OSM inland-water stamping does not dominate the
#                    run time (same setting is applied to every configuration).
#   WARMUP=1         run one Test frame first to warm the pipeline cache.
set -u

ROOT=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
OUT="${OUT:-$ROOT/logs/unified-ray-transport/bench}"
FRAMES="${FRAMES:-16}"
MODES="${MODES:-A B C D E F}"
CASES="${CASES:-main test lisbon madeira main_cork transparency water volumetric}"
FAST_LOAD="${FAST_LOAD:-0}"
WARMUP="${WARMUP:-0}"
APP="${APP:-$ROOT/bin/app}"

mkdir -p "$OUT"
RUN="${RUN_DIR:-$ROOT/logs/unified-ray-transport/run-cwd}"
if [ ! -e "$RUN/app" ]; then
  rm -rf "$RUN"
  mkdir -p "$RUN"
  for e in "$ROOT"/bin/*; do
    n=$(basename "$e")
    case "$n" in screenshot.png|pipeline_cache.bin|lab_presets) continue;; esac
    ln -sfn "$(realpath "$e")" "$RUN/$n"
  done
fi

case_args() {
  local name="$1"
  CASE_ENV=()
  CASE_ARGS=()
  local skip_inland=0
  case "$name" in
    main)
      CASE_ARGS=(VULKAN_GENERATE_SCENE=main) ;;
    test)
      CASE_ARGS=(VULKAN_GENERATE_SCENE=test VULKAN_TEST_SCENE_CLEAN=1 VULKAN_NO_TREES=1) ;;
    lisbon)
      CASE_ARGS=(VULKAN_GENERATE_SCENE=lisbon VULKAN_NO_TREES=1)
      skip_inland=1 ;;
    madeira)
      CASE_ARGS=(VULKAN_GENERATE_SCENE=madeira VULKAN_NO_TREES=1)
      skip_inland=1 ;;
    main_cork)
      CASE_ARGS=(VULKAN_GENERATE_SCENE=main VULKAN_NO_TREES=1
                 VULKAN_CAMERA="-1102,300,850,0,-15,0") ;;
    transparency)
      CASE_ARGS=(VULKAN_VISIBILITY_TEST=1) ;;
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
    *)
      echo "unknown case: $name" >&2
      return 1 ;;
  esac
  if [ "$skip_inland" = "1" ] && [ "$FAST_LOAD" = "1" ]; then
    CASE_ENV+=("VULKAN_NO_INLAND_WATER=1")
  fi
  return 0
}

run_one() {
  local mode="$1" name="$2" extra="${3:-}"
  local dir="$OUT/$mode"
  mkdir -p "$dir"
  local log="$dir/$name.log"
  local label="mode=$mode case=$name"
  local mode_value="$mode"
  if [ "$extra" = "warmup" ]; then
    dir="$OUT/_warmup"
    mkdir -p "$dir"
    log="$dir/$name.log"
  fi
  echo "=== $label ==="
  case_args "$name" || return 1
  local env_cmd=(env VULKAN_HIDE_UI=1 VULKAN_REMOTE=off
    VULKAN_CAMERA_PATH=static VULKAN_BENCH_REPORT=1
    VULKAN_CLOUD_TIME=0 VULKAN_BENCH_EXIT_AFTER="$FRAMES")
  if [ "$extra" != "warmup" ]; then
    env_cmd+=("VULKAN_RAY_TRANSPORT=$mode_value")
  fi
  # Warm-up uses reference configuration with 1 frame.
  if [ "$extra" = "warmup" ]; then
    env_cmd=(env VULKAN_HIDE_UI=1 VULKAN_REMOTE=off
      VULKAN_CAMERA_PATH=static VULKAN_BENCH_REPORT=1 VULKAN_CLOUD_TIME=0
      VULKAN_BENCH_EXIT_AFTER=1 VULKAN_RAY_TRANSPORT=A)
  fi
  (cd "$RUN" && rm -f screenshot.png &&
    timeout 2400 "${env_cmd[@]}" "${CASE_ENV[@]}" "${CASE_ARGS[@]}" \
      "$APP" --local > "$log" 2>&1)
  local rc=$?
  if [ -s "$RUN/screenshot.png" ] && [ "$extra" != "warmup" ]; then
    cp "$RUN/screenshot.png" "$dir/$name.png"
  fi
  local line
  line=$(grep '^\[Bench\] frames=' "$log" | tail -1 || true)
  if [ -n "$line" ]; then
    if [ "$extra" != "warmup" ]; then
      printf '%s\n' "$line" > "$dir/$name.bench"
    fi
    echo "$line"
  else
    echo "rc=$rc (no [Bench] line)"
    tail -5 "$log"
  fi
  if grep -nE 'Validation Error|VUID-|DEVICE_LOST' "$log" >/dev/null; then
    echo "VALIDATION ERROR mode=$mode case=$name"
  fi
  return "$rc"
}

if [ "$WARMUP" = "1" ]; then
  run_one A test warmup || exit 1
fi

for mode in $MODES; do
  for name in $CASES; do
    run_one "$mode" "$name" || true
  done
done

echo "BENCH DONE ($OUT)"
