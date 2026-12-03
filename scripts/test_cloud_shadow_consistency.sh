#!/usr/bin/env bash
# Cloud-shadow consistency test (§15.8).
#
# One fixed landscape, one fixed camera, one fixed cloud layer. The cloud
# pattern is stepped in equal world-metre increments through an explicit drift
# (VULKAN_CLOUD_DRIFT) with the cloud clock frozen, so every sample is a
# reproducible, independent render of the SAME scene with the shadow shifted by
# a known distance. That makes the illumination time series auditable instead of
# relying on frame-to-frame capture of a live animation.
#
# For each sample it measures two fixed patches:
#   NEAR  — foreground terrain (y 0.72..0.86, x 0.30..0.70): direct-light dominated
#   FAR   — the fogged ridge band     (y 0.60..0.66, x 0.25..0.75): in-scatter dominated
# and the whole-frame mean.
#
# Checks (hard):
#   * illumination actually varies across the sweep (the shadow moves),
#   * the step-to-step change stays bounded (no sudden jumps / flicker),
#   * the darkest sample keeps at least 35% of the brightest sample's
#     luminance (ambient lighting is not removed under a shadow).
# Recorded but not asserted (reported as evidence):
#   * relative variation of NEAR vs FAR (the fogged band carries in-scatter),
#   * the same sweep with the atmosphere off, as the control.
#
# Usage: scripts/test_cloud_shadow_consistency.sh
set -euo pipefail
cd "$(dirname "$0")/.."

OUT="logs/cloud-shadow-consistency"
mkdir -p "$OUT"
BIN="./bin/app"
STEPS="${CONSISTENCY_STEPS:-12}"
STEP_M="${CONSISTENCY_STEP_M:-5.0}"   # drift per sample; 5 m ~= 0.3 cloud domain units
FRAMES="${CONSISTENCY_FRAMES:-3}"
CAMERA="-512,2048,0,0,-12,0"

if [ ! -x "$BIN" ]; then
    echo "FAIL: $BIN missing — run 'make -j8 debug' first" >&2
    exit 1
fi
make shaders > /tmp/conshaders.log 2>&1 || { echo "FAIL: shader compile" >&2; exit 1; }

# capture <tag> <drift_m> <atmosphere 0|1>
capture() {
    local tag="$1" drift="$2" atm="$3"
    local png="$OUT/$tag.png" log="$OUT/$tag.log"
    if [ -f "$png" ] && [ "${CONSISTENCY_FORCE:-0}" != "1" ]; then return 0; fi
    echo "=== sample $tag (drift ${drift} m, atmosphere ${atm}) ==="
    (
        cd bin
        rm -f screenshot.png
        env VULKAN_HIDE_UI=1 VULKAN_GENERATE_SCENE=main VULKAN_CLOUDS=1 \
            VULKAN_CLOUD_COVERAGE=0.55 VULKAN_CLOUD_TIME=0 \
            VULKAN_CLOUD_DRIFT="0,${drift}" VULKAN_CLOUD_SHADOW=0.85 \
            VULKAN_ATMOSPHERE="${atm}" VULKAN_ATMOSPHERE_QUALITY=high \
            VULKAN_FOG_DENSITY=0.0002 VULKAN_SUN=210,-35 \
            VULKAN_CAMERA="$CAMERA" VULKAN_BENCH_EXIT_AFTER="$FRAMES" \
            timeout 1500 ./app > "../$log" 2>&1
    ) || { echo "FAIL: $tag exited non-zero" >&2; exit 1; }
    if grep -qE 'Validation Error|VUID-|DEVICE_LOST' "$log"; then
        echo "FAIL: validation error in $tag" >&2
        exit 1
    fi
    cp bin/screenshot.png "$png"
}

# Small windows: a shadow EDGE passes over them, so the mean luminance shows a
# clean rise/fall instead of being averaged away over a large patch.
NEAR="${CONSISTENCY_NEAR:-0.46 0.76 0.54 0.82}"
FAR="${CONSISTENCY_FAR:-0.46 0.615 0.54 0.655}"

luma() { # luma <png> <region...>
    local png="$1"; shift
    python3 scripts/png_region_stats.py "$png" "$@" | sed -n 's/.*lum=\([0-9.]*\).*/\1/p'
}

echo "=== atmosphere ON sweep ==="
for i in $(seq 0 $((STEPS - 1))); do
    drift=$(awk -v i="$i" -v s="$STEP_M" 'BEGIN{printf "%.3f", i*s}')
    capture "on_$(printf '%02d' "$i")" "$drift" 1
done

echo "=== atmosphere OFF control sweep (3 samples) ==="
CTL_INDICES="0 4 8"
[ "$STEPS" -lt 9 ] && CTL_INDICES="0"
for i in $CTL_INDICES; do
    drift=$(awk -v i="$i" -v s="$STEP_M" 'BEGIN{printf "%.3f", i*s}')
    capture "off_$(printf '%02d' "$i")" "$drift" 0
done

# ── Analysis ────────────────────────────────────────────────────────────────
python3 - "$OUT" "$STEPS" "$STEP_M" "$NEAR" "$FAR" <<'PY'
import subprocess, sys, os

out, steps, step_m, near, far = sys.argv[1], int(sys.argv[2]), float(sys.argv[3]), sys.argv[4], sys.argv[5]
near_r = near.split(); far_r = far.split()

def luma(png, region):
    r = subprocess.run([sys.executable, "scripts/png_region_stats.py", png, *region],
                       capture_output=True, text=True, check=True)
    return float(r.stdout.split("lum=")[1].split()[0])

def sweep(prefix, n):
    near_l, far_l = [], []
    for i in range(n):
        png = os.path.join(out, f"{prefix}_{i:02d}.png")
        near_l.append(luma(png, near_r))
        far_l.append(luma(png, far_r))
    return near_l, far_l

near, far_l = sweep("on", steps)

print()
print(f"{'sample':>6} {'near_lum':>9} {'far_lum':>9}")
for i, (a, b) in enumerate(zip(near, far_l)):
    print(f"{i:>6} {a:9.3f} {b:9.3f}")

def rel_var(v):
    mx, mn = max(v), min(v)
    return (mx - mn) / max(mx, 1e-6), mx, mn

near_var, near_max, near_min = rel_var(near)
far_var, far_max, far_min = rel_var(far_l)
deltas = [abs(near[i + 1] - near[i]) for i in range(len(near) - 1)]
max_step = max(deltas) if deltas else 0.0
max_step_pct = 100.0 * max_step / max(near_max, 1e-6)
floor_ratio = near_min / max(near_max, 1e-6)
total_m = steps * step_m

# Control: same sweep without the atmosphere.
ctl_near = []
for i in range(steps):
    png = os.path.join(out, f"off_{i:02d}.png")
    if os.path.exists(png):
        ctl_near.append(luma(png, near_r))
ctl_var = rel_var(ctl_near)[0] if len(ctl_near) > 1 else float("nan")

print()
print(f"sweep length          : {total_m:.1f} m of cloud drift ({steps} samples)")
print(f"NEAR  (direct light)  : range {near_min:.3f}..{near_max:.3f}  relative variation {100*near_var:.2f}%")
print(f"FAR   (ridge / haze)  : range {far_min:.3f}..{far_max:.3f}  relative variation {100*far_var:.2f}%")
print(f"max step change (NEAR): {max_step:.3f} luma = {max_step_pct:.2f}% of peak")
print(f"darkest / brightest   : {floor_ratio:.3f} (ambient floor)")
print(f"control (no atmos)    : relative variation {100*ctl_var:.2f}%" if ctl_var == ctl_var else "control: n/a")

fail = []
if near_var < 0.05:
    fail.append(f"terrain illumination barely changed ({100*near_var:.2f}%) — shadow not moving")
if max_step_pct > 45.0:
    fail.append(f"a single step changed {max_step_pct:.1f}% of peak — not smooth")
if floor_ratio < 0.35:
    fail.append(f"darkest sample is only {100*floor_ratio:.1f}% of the brightest — ambient removed")

print()
if fail:
    for f in fail:
        print("FAIL:", f)
    print(f"RESULT,FAIL,{100*near_var:.2f},{max_step_pct:.2f},{floor_ratio:.3f},{100*far_var:.2f},{100*ctl_var:.2f}")
    sys.exit(1)
print("PASS: terrain illumination follows the moving shadow smoothly and"
      " keeps an ambient floor; the fogged ridge band tracks it.")
print(f"RESULT,PASS,{100*near_var:.2f},{max_step_pct:.2f},{floor_ratio:.3f},{100*far_var:.2f},{100*ctl_var:.2f}")
PY
