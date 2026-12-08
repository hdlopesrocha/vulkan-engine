# `shaders/includes/brush/`

GLSL mirror of the CPU brush stack. A brush is a signed distance function built from a primitive plus distance effects and sweeps, and this library rebuilds the same field on the GPU so the brush preview raymarcher and the paint/remove intersection tests agree with the CPU evaluation.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---------------|---------|
| `BrushSdf.glsl` | Declares the `BrushSdfBlock` UBO (set 1 binding 0) and evaluates the brush primitive, its effect stack and the sweep. Shares the primitive and effect formulas from [`../sdf/`](../sdf/), which are included here. |
| `CompositeBrushSdf.glsl` | Linear interpreter for a compiled recursive composition (set 1 bindings 1..3); no recursion or pointer traversal. Included by `BrushSdf.glsl` and the compute evaluator. |

## Notes

- Consumers: [`renderer/brush/BrushSdf.frag`](../../renderer/brush/BrushSdf.frag) (preview raymarch into the offscreen brush targets) and [`includes/octree/RaymarchPrelude.glsl`](../octree/RaymarchPrelude.glsl) for the solid shader's PAINT/REMOVE intersection test.
- The field mirrors `sdf/primitives/*DistanceFunction`, `sdf/effects/*DistanceEffect` and `SweepSignedDistanceFunction` on the CPU, with documented approximations: effects use the engine's classic gradient noise instead of `stb_perlin`, and the sweep matches the CPU only for uniform scale.
- The uniform block mirrors `vulkan/ubo/BrushSdfUBO.hpp`; effect parameters are documented next to each helper.
