#!/usr/bin/env bash
# GPU performance matrix for thunderstorms / GPU rain / dynamic surface water.
# Runs headless Maximum quality on assets/scenes/surface-water-weather.vkscene
# with VULKAN_BENCH_REPORT=1 and records per-pass GPU timings (ground bake,
# rain advect+collide, accumulation, redistribution), total GPU, solid/post/
# traversal and median/p95 frame times into logs/surface-water-weather/bench/.
#
# Usage: scripts/bench_weather_water.sh
#   BENCH_FRAMES=10   ready frames per run (default 10)
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="logs/surface-water-weather/bench"
mkdir -p "$OUT"
BIN="./bin/app"
FRAMES="${BENCH_FRAMES:-10}"
[ -x "$BIN" ] || { echo "FAIL: $BIN missing — run 'make -j8 debug' first" >&2; exit 1; }

CASES=(
  "disabled|VULKAN_SURFACE_WATER=0 VULKAN_PRECIP=NoRain"
  "no_rain|VULKAN_SURFACE_WATER=1 VULKAN_PRECIP=NoRain"
  "light_rain|VULKAN_SURFACE_WATER=1 VULKAN_PRECIP=LightRain VULKAN_RAIN=0.55"
  "heavy_rain|VULKAN_SURFACE_WATER=1 VULKAN_PRECIP=HeavyRain VULKAN_RAIN=1.7"
  "thunderstorm|VULKAN_SURFACE_WATER=1 VULKAN_PRECIP=Thunderstorm VULKAN_RAIN=2.0"
  "severe|VULKAN_SURFACE_WATER=1 VULKAN_PRECIP=SevereThunderstorm VULKAN_RAIN=3.4"
  "heavy_2m|VULKAN_SURFACE_WATER=1 VULKAN_PRECIP=HeavyRain VULKAN_RAIN=1.7 VULKAN_WATER_CELL=2.0"
  "heavy_0p5m|VULKAN_SURFACE_WATER=1 VULKAN_PRECIP=HeavyRain VULKAN_RAIN=1.7 VULKAN_WATER_CELL=0.5"
)

: > "$OUT/bench.log"
for entry in "${CASES[@]}"; do
  tag="${entry%%|*}"
  vars="${entry#*|}"
  echo "=== bench $tag (frames=$FRAMES) ===" | tee -a "$OUT/bench.log"
  log="$OUT/$tag.log"
  (
    cd bin
    rm -f screenshot.png
    env VULKAN_HIDE_UI=1 VULKAN_GRAPHICS_QUALITY=maximum \
        VULKAN_CAMERA_PATH=static VULKAN_NO_VEG=1 VULKAN_NO_DROPLETS=1 \
        VULKAN_BENCH_REPORT=1 VULKAN_BENCH_EXIT_AFTER="$FRAMES" \
        VULKAN_SCENE=../assets/scenes/surface-water-weather.vkscene \
        $vars timeout 900 ./app > "../$log" 2>&1
  ) || { echo "FAIL: bench $tag exited non-zero (see $log)" >&2; exit 1; }
  if grep -qE 'Validation Error|VUID-|DEVICE_LOST|ERROR: ' "$log"; then
    echo "FAIL: validation error in bench $tag" >&2; exit 1
  fi
  grep '\[Bench\]' "$log" | tail -1 | tee -a "$OUT/bench.log"
done

python3 - "$OUT" <<'PY'
import re, sys, pathlib
out = pathlib.Path(sys.argv[1])
cases = ["disabled","no_rain","light_rain","heavy_rain","thunderstorm","severe","heavy_2m","heavy_0p5m"]
rows = []
for tag in cases:
    text = (out / f"{tag}.log").read_text(errors="replace")
    m = re.findall(r"\[Bench\].*", text)
    if not m:
        continue
    vals = {k: float(v) for k, v in re.findall(r"(\w+)=([0-9.]+)", m[-1])}
    rows.append((tag, vals))
cols = ["gpu","post","sky","solid","traversal","water_ground","water_rain",
        "water_accumulate","water_redistribute","gpu_median","gpu_p95"]
# Cell count is poolTilesX * poolTilesZ * tileCells^2 (65,536 default); the
# cell-size sweep changes the world window (128/256/512 m) at constant cells.
cells = {t: 65536 for t in cases}
windows = {"disabled": 256, "no_rain": 256, "light_rain": 256,
           "heavy_rain": 256, "thunderstorm": 256, "severe": 256,
           "heavy_2m": 512, "heavy_0p5m": 128}
with (out / "summary.csv").open("w") as f:
    f.write("case," + ",".join(cols) + ",cells,window_m\n")
    for tag, v in rows:
        f.write(tag + "," + ",".join(f"{v.get(c,0.0):.4f}" for c in cols) +
                f",{cells[tag]},{windows[tag]}\n")
with (out / "summary.md").open("w") as f:
    f.write("# Surface-water / thunderstorm GPU benchmark\n\n")
    f.write("Maximum graphics, assets/scenes/surface-water-weather.vkscene, "
            "VULKAN_NO_VEG=1, per-frame mean GPU ms (median/p95 for total), "
            "VULKAN_BENCH_REPORT=1.\n\n")
    f.write("| Case | Cells | Window (m) | GPU total | GPU median | GPU p95 | Traversal | Solid | Post | Water ground | Water rain | Accumulate | Redistribute |\n")
    f.write("|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|\n")
    for tag, v in rows:
        f.write(f"| {tag} | {cells[tag]} | {windows[tag]} | " + " | ".join(
            f"{v.get(c,0.0):.3f}" for c in
            ["gpu","gpu_median","gpu_p95","traversal","solid","post",
             "water_ground","water_rain","water_accumulate","water_redistribute"]) + " |\n")
print((out / "summary.md").read_text())
PY
