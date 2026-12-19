#!/usr/bin/env bash
# Acceptance test for the rendering-optimization pass (19 December 2026).
# Runs the Release binary headlessly with hidden window/UI and a frozen clock:
#   * exact optimization A/B: VULKAN_RAYMARCH_OPT=0 vs all on Test, Realism
#     water/volumetric and (optional) Lisbon/Madeira;
#   * depth-rejection A/B: VULKAN_SHADE_DEPTH_REJECT=0 vs 1 on the same cases,
#     including far-water horizon pixels;
#   * validation-clean log checks and png_diff statistics against a defined
#     noise floor (the engine already has ~0.002 mean / ~0.02% pixel run-to-run
#     variation on Test because of async presentation/readback timing).
#
# Usage: scripts/test_rendering_optimization.sh [--quick]
#   TEST_CASES="test water" limits the run to the listed cases (or use --quick
#   for test water volumetric displacement_snow without Lisbon/Madeira).
# Output: logs/rendering-optimization/test/<case>/{ref,full,dr_off,dr_on}/...
set -euo pipefail
cd "$(dirname "$0")/.."

ROOT=$(pwd)
APP_ABS="$(realpath bin/app)"
[ -x "$APP_ABS" ] || { echo "FAIL: bin/app missing (run make -j8 all or debug)" >&2; exit 1; }
OUT="$ROOT/logs/rendering-optimization/test"
mkdir -p "$OUT"
RUN_CWD="/tmp/opencode/rendering-optimization-cwd"
if [ ! -e "$RUN_CWD/app" ]; then
  mkdir -p "$RUN_CWD"
  for e in "$ROOT"/bin/*; do
    n=$(basename "$e")
    case "$n" in screenshot.png|pipeline_cache.bin|app|lab_presets) continue;; esac
    ln -sfn "$(realpath "$e")" "$RUN_CWD/$n"
  done
  ln -sfn "$APP_ABS" "$RUN_CWD/app"
  [ -f "$ROOT/bin/pipeline_cache.bin" ] && cp -f "$ROOT/bin/pipeline_cache.bin" "$RUN_CWD/pipeline_cache.bin"
fi

case_args() {
  case "$1" in
    test)
      CASE_ARGS=(VULKAN_GENERATE_SCENE=test VULKAN_TEST_SCENE_CLEAN=1 VULKAN_NO_TREES=1) ;;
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
    displacement_snow)
      CASE_ARGS=(VULKAN_GENERATE_SCENE=test VULKAN_TEST_SCENE_CLEAN=1
                 VULKAN_NO_TREES=1 VULKAN_DISPLACEMENT=1
                 VULKAN_TESSELLATION=1 VULKAN_SHADOWS=1 VULKAN_SNOW=1
                 VULKAN_SNOW_AMOUNT=1 VULKAN_SNOW_HEIGHT=1.5
                 VULKAN_SNOW_TEMP=-12) ;;
    lisbon)
      CASE_ARGS=(VULKAN_GENERATE_SCENE=lisbon VULKAN_NO_TREES=1 VULKAN_NO_INLAND_WATER=1) ;;
    madeira)
      CASE_ARGS=(VULKAN_GENERATE_SCENE=madeira VULKAN_NO_TREES=1 VULKAN_NO_INLAND_WATER=1) ;;
    *) echo "unknown case: $1" >&2; return 1 ;;
  esac
}

run_case() {
  local case_name="$1" variant="$2" envstr="$3"
  local dir="$OUT/$case_name/$variant"
  mkdir -p "$dir"
  case_args "$case_name"
  read -r -a extra <<< "$envstr"
  echo "=== test case=$case_name variant=$variant ==="
  (cd "$RUN_CWD" && rm -f screenshot.png && \
    timeout 1800 env VULKAN_HIDE_UI=1 VULKAN_HIDE_WINDOW=1 VULKAN_REMOTE=off \
      VULKAN_CAMERA_PATH=static VULKAN_BENCH_REPORT=1 VULKAN_CLOUD_TIME=0 \
      VULKAN_BENCH_EXIT_AFTER=4 "${extra[@]}" "${CASE_ARGS[@]}" \
      "$APP_ABS" --local > "$dir/run.log" 2>&1)
  local rc=$?
  if [ "$rc" -ne 0 ]; then
    echo "FAIL: $case_name/$variant exited $rc" >&2; tail -20 "$dir/run.log" >&2; exit 1
  fi
  if grep -nE 'Validation Error|VUID-|DEVICE_LOST|device lost' "$dir/run.log" >/dev/null; then
    echo "FAIL: validation error in $case_name/$variant" >&2
    grep -nE 'Validation Error|VUID-|DEVICE_LOST|device lost' "$dir/run.log" | head >&2
    exit 1
  fi
  cp -f "$RUN_CWD/screenshot.png" "$dir/frame.png"
  grep '^\[Bench\] frames=' "$dir/run.log" | tail -1 > "$dir/bench.txt" || true
  # PASS 1 must still be trace-only and the split shading state must be logged.
  grep -q 'exact optimizations flags=' "$dir/run.log" || { echo "FAIL: missing optimization log"; exit 1; }
}

compare_images() {
  local a="$1" b="$2" label="$3" max_mean="$4" max_diff_pct="$5"
  local out
  out=$(python3 scripts/png_diff.py "$a" "$b")
  echo "  $label: $out"
  python3 - "$out" "$max_mean" "$max_diff_pct" "$label" <<'PY'
import re, sys
out, mm, mp, label = sys.argv[1], float(sys.argv[2]), float(sys.argv[3]), sys.argv[4]
m = re.search(r'mean=([0-9.]+)', out)
d = re.search(r'differing=([0-9.]+)', out)
if not m or not d:
    print(f"FAIL: cannot parse png_diff for {label}: {out}"); sys.exit(1)
mean, pct = float(m.group(1)), float(d.group(1))
if mean > mm or pct > mp:
    print(f"FAIL: {label} image difference too large: mean={mean} differing={pct}% (limits {mm}/{mp}%)")
    sys.exit(1)
PY
}

QUICK=0
[ "${1:-}" = "--quick" ] && QUICK=1
CASES="test water volumetric displacement_snow"
if [ "$QUICK" = "0" ]; then CASES="$CASES lisbon madeira"; fi
if [ -n "${TEST_CASES:-}" ]; then CASES="$TEST_CASES"; fi

for case_name in $CASES; do
  run_case "$case_name" ref "VULKAN_RAYMARCH_OPT=0 VULKAN_SHADE_DEPTH_REJECT=0"
  run_case "$case_name" full "VULKAN_RAYMARCH_OPT=all VULKAN_SHADE_DEPTH_REJECT=1"
  run_case "$case_name" dr_off "VULKAN_RAYMARCH_OPT=all VULKAN_SHADE_DEPTH_REJECT=0"
  run_case "$case_name" dr_on "VULKAN_RAYMARCH_OPT=all VULKAN_SHADE_DEPTH_REJECT=1"
  # Exact optimizations + depth rejection combined vs reference. The run-to-run
  # noise floor is ~0.002-0.01 mean on Test; allow up to 0.12 mean / 0.6 % for
  # water/cloud animated scenes where async presentation/timing shifts edges.
  compare_images "$OUT/$case_name/ref/frame.png" "$OUT/$case_name/full/frame.png" \
                 "$case_name ref-vs-full" 0.12 0.6
  # The displacement+snow Test scene has an inherent run-to-run shading floor
  # of ~0.054 mean / ~0.22% differing (async procedural/weather resource
  # settling; two reference runs measured 0.0543/0.2167%); its depth-reject
  # A/B uses the same floor-aware limit as the ref-vs-full check.
  if [ "$case_name" = "displacement_snow" ]; then
    compare_images "$OUT/$case_name/dr_off/frame.png" "$OUT/$case_name/dr_on/frame.png" \
                   "$case_name depth-reject A/B" 0.12 0.6
  else
    compare_images "$OUT/$case_name/dr_off/frame.png" "$OUT/$case_name/dr_on/frame.png" \
                   "$case_name depth-reject A/B" 0.04 0.1
  fi
done
echo "ok: rendering optimization acceptance test passed"
