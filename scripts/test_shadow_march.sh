#!/usr/bin/env bash
# Directional SDF shadow-march regression.
#
# Captures the controlled Lighting scene from a fixed top-down camera with
# hard (softness 0) and default soft shadows ON and OFF. The scene places a
# ground slab under a sphere, boxes, capsule, cylinder and torus, so the sun
# shadow march must darken a bounded set of pixels on the slab:
#   * a sign-only shadow march misses smooth front-face crossings (the
#     conservative step approaches the zero set without sampling d <= 0);
#   * a bare positive epsilon band makes whole coarse cells self-shadow.
# The checks require enough darkened cast-shadow pixels to prove occluders are
# detected, reject region-wide self-shadowing, require the darkened pixels to
# actually be darker with shadows on, and verify validation-clean logs.
#
# Usage: scripts/test_shadow_march.sh
# Output: logs/shadow-march/{hard,soft}_{on,off}.{png,log} plus run.log copies
set -euo pipefail
cd "$(dirname "$0")/.."

ROOT=$(pwd)
APP="$ROOT/bin/app"
[ -x "$APP" ] || { echo "FAIL: bin/app missing (run 'make -j8 debug' first)" >&2; exit 1; }

OUT="$ROOT/logs/shadow-march"
RUN_CWD="$OUT/run-cwd"
mkdir -p "$OUT" "$RUN_CWD"
# Isolated CWD under logs/ so captures never touch bin/screenshot.png; symlink
# the runtime resources and copy the mutable caches/presets.
for entry in "$ROOT"/bin/*; do
  name=$(basename "$entry")
  case "$name" in
    app|screenshot.png|pipeline_cache.bin|procedural_materials.bin|lab_presets|imgui.ini) continue ;;
  esac
  ln -sfn "$(realpath "$entry")" "$RUN_CWD/$name"
done
ln -sfn "$APP" "$RUN_CWD/app"
[ -f "$ROOT/bin/pipeline_cache.bin" ] && cp -f "$ROOT/bin/pipeline_cache.bin" "$RUN_CWD/pipeline_cache.bin"
[ -f "$ROOT/bin/procedural_materials.bin" ] && cp -f "$ROOT/bin/procedural_materials.bin" "$RUN_CWD/procedural_materials.bin"
[ -d "$ROOT/bin/lab_presets" ] && cp -R "$ROOT/bin/lab_presets" "$RUN_CWD/lab_presets"

run_capture() {
  local name="$1" softness_env="$2" shadows_env="$3"
  local log="$OUT/$name.log"
  echo "=== shadow capture: $name ==="
  (
    cd "$RUN_CWD"
    rm -f screenshot.png
    # shellcheck disable=SC2086
    timeout 300 env \
      VULKAN_HIDE_UI=1 VULKAN_HIDE_WINDOW=1 VULKAN_REMOTE=off \
      VULKAN_CAMERA_PATH=static VULKAN_BENCH_REPORT=1 \
      VULKAN_CLOUD_TIME=0 VULKAN_BENCH_EXIT_AFTER=4 \
      VULKAN_WINDOW_WIDTH=480 VULKAN_WINDOW_HEIGHT=270 \
      VULKAN_GENERATE_SCENE=lighting VULKAN_LIGHT_PROFILE=directional \
      VULKAN_CAMERA="0,900,-800,180,-42,0" \
      VULKAN_NO_TREES=1 VULKAN_NO_VEG=1 VULKAN_NO_DROPLETS=1 \
      $softness_env $shadows_env \
      "$APP" --local > "$log" 2>&1
  )
  if [ ! -f "$RUN_CWD/screenshot.png" ]; then
    echo "FAIL: $name produced no screenshot (see $log)" >&2
    return 1
  fi
  cp -f "$RUN_CWD/screenshot.png" "$OUT/$name.png"
  if grep -nE 'Validation Error|VUID-|DEVICE_LOST|device lost' "$log" >/dev/null; then
    echo "FAIL: validation error in $name (see $log)" >&2
    grep -nE 'Validation Error|VUID-|DEVICE_LOST|device lost' "$log" | head >&2
    return 1
  fi
  grep -q 'headless scene generation requested: lighting' "$log" || {
    echo "FAIL: $name did not load the lighting scene" >&2; return 1;
  }
  grep -q 'exact optimizations flags=' "$log" || {
    echo "FAIL: $name did not run the octree raymarch renderer" >&2; return 1;
  }
}

run_capture hard_on  "VULKAN_SHADOW_SOFTNESS=0" "VULKAN_SHADOWS=1"
run_capture hard_off "VULKAN_SHADOW_SOFTNESS=0" "VULKAN_NO_SHADOWS=1"
run_capture soft_on  "" "VULKAN_SHADOWS=1"
run_capture soft_off "" "VULKAN_NO_SHADOWS=1"

# Dependency-free pixel comparison via scripts/png_diff.py's PNG reader.
python3 - "$OUT" <<'PY'
import sys
sys.path.insert(0, "scripts")
from png_diff import read_png

out = sys.argv[1]
for tag in ("hard", "soft"):
    w, h, ch, on = read_png(f"{out}/{tag}_on.png")
    w2, h2, ch2, off = read_png(f"{out}/{tag}_off.png")
    if (w, h, ch) != (w2, h2, ch2):
        raise SystemExit(f"FAIL: {tag} image size mismatch")
    n = w * h
    total = 0
    shadow_px = 0
    lum_on = 0.0
    lum_off = 0.0
    darker = 0
    for i in range(0, n * ch, ch):
        d = (abs(on[i] - off[i]) + abs(on[i + 1] - off[i + 1]) +
             abs(on[i + 2] - off[i + 2])) / 3.0
        total += d * 3.0
        if d > 20.0:
            shadow_px += 1
            lo = (on[i] + on[i + 1] + on[i + 2]) / 3.0
            lf = (off[i] + off[i + 1] + off[i + 2]) / 3.0
            lum_on += lo
            lum_off += lf
            if lo < lf:
                darker += 1
    mean = total / (n * 3.0)
    mean_on = lum_on / max(shadow_px, 1)
    mean_off = lum_off / max(shadow_px, 1)
    darker_frac = darker / max(shadow_px, 1)
    print(f"{tag}: mean={mean:.4f} shadow_pixels={shadow_px} "
          f"luma_on={mean_on:.1f} luma_off={mean_off:.1f} "
          f"darker_frac={darker_frac:.4f}")
    if shadow_px < 1500:
        raise SystemExit(f"FAIL: {tag} shadow march found too few cast-shadow pixels ({shadow_px})")
    if shadow_px > 25000:
        raise SystemExit(f"FAIL: {tag} shadow covers too much of the frame ({shadow_px} px)")
    if mean > 15.0:
        raise SystemExit(f"FAIL: {tag} frame mean difference too large ({mean:.3f})")
    if mean_off - mean_on < 15.0 or darker_frac < 0.9:
        raise SystemExit(f"FAIL: {tag} changed pixels are not shadow darkening "
                         f"(drop={mean_off - mean_on:.1f}, darker={darker_frac:.3f})")
PY

echo "ok: directional shadow-march regression passed"
echo "Logs/frames: logs/shadow-march/"
