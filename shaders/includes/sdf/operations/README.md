# `shaders/includes/sdf/operations/`

One file per CSG or space operation, plus the dispatcher that maps the `SDF_OP_*` ids to them. All combinators take two distances and return a distance; smooth variants take a blend radius `k`. The operators are IQ-style exact or polynomial formulas with no textures and no vendor-specific behaviour.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---------------|---------|
| `Combine.glsl` | `sdfCombine(a, b, op, k)` dispatcher; includes every operation below and the id header [`../../../types/SdfOpType.glsl`](../../../types/SdfOpType.glsl). |
| `Union.glsl` / `Intersection.glsl` / `Subtraction.glsl` | Hard `min`, `max` and `max(d2, -d1)` combinators. |
| `SmoothUnion.glsl` / `SmoothIntersection.glsl` / `SmoothSubtraction.glsl` | Polynomial smooth variants; `k` is clamped to [0, 2] and `k <= 0` falls back to the hard operation. |
| `Interpolation.glsl` | Linear blend `mix(d1, d2, clamp(k, 0, 1))`, keeping the result 1-Lipschitz when both operands are distance fields. |
| `Repeat.glsl` | `opRepeat(p, rep)` tiles space; a non-positive component disables tiling on that axis. |
| `EulerMat.glsl` | `sdfEulerMat(euler)` builds `R = Rx * Ry * Rz` (intrinsic XYZ), the single rotation convention for `SdfModel`. |

## Notes

- Operator ids live in [`../../../types/SdfOpType.glsl`](../../../types/SdfOpType.glsl) and mirror `src/geometry/sdf/types/SdfOpType.hpp`; adding an operator means updating both and the dispatcher.
- Smooth operations clamp `k` so a material's stored value can never invert the field or break the sphere-tracing bound.
- Consumers: [`../SdfOps.glsl`](../SdfOps.glsl) umbrella, the generic SDF renderer, the cloud shader and `SdfModel`.
