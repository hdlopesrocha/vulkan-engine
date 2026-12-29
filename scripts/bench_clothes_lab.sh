#!/usr/bin/env bash
# Reproducible Clothes Lab benchmark runner.
# Usage: scripts/bench_clothes_lab.sh [cpu|gpu|all]
# CPU measurements are deterministic local work (fitting, deformation,
# validation, packing memory, SDF evaluation, catalogue/UI operations).
# GPU measurements require the exclusive shared build/GPU lock and a fresh
# Maximum-quality binary; they are never fabricated when not run.
set -euo pipefail
cd "$(dirname "$0")/.."
MODE="${1:-cpu}"
mkdir -p logs/clothes-lab/benchmarks

if [[ "$MODE" == "cpu" || "$MODE" == "all" ]]; then
    scripts/test_clothes_lab.sh phase9-bench
    python3 - <<'PY'
import json, pathlib
p = pathlib.Path("logs/clothes-lab/benchmarks/clothes_lab_cpu_benchmark.json")
d = json.loads(p.read_text())
print("Clothes Lab CPU benchmark:")
for s in d["scenarios"]:
    print(f"  {s['key']}: fit={s['fitMs']:.2f} ms, deform={s['deformMeanMs']:.3f} ms/frame, "
          f"prims={s['primitiveCount']}, GPU-data={s['totalGarmentBytes']} B, "
          f"validate={s['validateMs']:.2f} ms")
a = d["animated"]
print(f"  animated: optimized={a['optimizedDeformMeanMs']:.3f} ms/frame, "
      f"forced-fit={a['forcedPerFrameFitDeformMeanMs']:.3f} ms/frame, "
      f"ratio={a['speedupRatio']:.2f}x, same-pose={a['samePoseDeformMeanMs']:.3f} ms")
print(f"  catalogue: {d['catalogue']['registeredEntries']} entries, "
      f"filter={d['catalogue']['filterMeanUs']:.1f} us/query, "
      f"preview={d['catalogue']['previewMeanMs']:.2f} ms, "
      f"equip/remove={d['catalogue']['equipRemoveMeanMs']:.2f} ms")
print(f"  SDF: {d['sdf']['samples']} samples, {d['sdf']['meanUsPerEval']:.1f} us/eval, "
      f"groups={d['sdf']['averageGroupsEvaluated']:.2f}")
PY
fi

if [[ "$MODE" == "gpu" || "$MODE" == "all" ]]; then
    if [[ ! -x bin/app ]]; then
        echo "bin/app missing; build with: flock -w 7200 /tmp/opencode/vulkan-build-gpu.lock make -j8 debug" >&2
        exit 1
    fi
    OUT="logs/clothes-lab/benchmarks/gpu_clothes_lab.log"
    echo "Running GPU smoke/benchmark under shared lock; log: $OUT"
    flock -w 7200 /tmp/opencode/vulkan-build-gpu.lock bash -c '
        cd bin
        timeout 180s env DISPLAY="${DISPLAY:-:0}" VULKAN_HIDE_UI=1 \
            VULKAN_NO_VIDEO=1 VULKAN_GRAPHICS_QUALITY=maximum \
            VULKAN_GENERATE_SCENE=clothes-lab VULKAN_BENCH_EXIT_AFTER=3 \
            ../bin/app
    ' > "$OUT" 2>&1 || true
    if grep -nE "Validation Error|VUID-|VK_ERROR_DEVICE_LOST|device lost" "$OUT" >/dev/null; then
        echo "GPU validation error detected in $OUT" >&2
        grep -nE "Validation Error|VUID-|VK_ERROR_DEVICE_LOST|device lost" "$OUT" | head >&2
        exit 1
    fi
    grep -nE "\[ClothesLab\]|\[gpu\]|frames=|shading pipeline=" "$OUT" | tail -40 || true
    echo "Note: GPU timings are reported only when actually captured in the log; no GPU numbers are synthesized."
fi
