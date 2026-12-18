# `shaders/includes/sdf/operations/` API

CSG and space operations for signed distance fields, plus the `SDF_OP_*` dispatcher and the shared Euler rotation.

## Entry points / bindings

None. `Combine.glsl` includes every operation and [`../../../types/SdfOpType.glsl`](../../../types/SdfOpType.glsl); `SdfOps.glsl` is the umbrella that adds `Repeat.glsl` and `EulerMat.glsl`.

## Functions

- `float opUnion(float d1, float d2)` — hard union (`min`).
- `float opIntersection(float d1, float d2)` — hard intersection (`max`).
- `float opSubtraction(float d1, float d2)` — hard subtraction (`max(d2, -d1)`).
- `float opSmoothUnion(float d1, float d2, float k)` — polynomial smooth union; `k` clamped to [0,2], `k <= 0` falls back to `opUnion`.
- `float opSmoothIntersection(float d1, float d2, float k)` — smooth intersection with the same `k` clamp/fallback.
- `float opSmoothSubtraction(float d1, float d2, float k)` — smooth subtraction with the same `k` clamp/fallback.
- `float opInterpolation(float d1, float d2, float k)` — `mix(d1, d2, clamp(k, 0, 1))`.
- `float sdfCombine(float a, float b, uint op, float k)` — dispatch over `SDF_OP_*`; unknown ids default to union.
- `vec3 opRepeat(vec3 p, vec3 rep)` — tile space; a non-positive component disables tiling on that axis.
- `mat3 sdfEulerMat(vec3 euler)` — `R = Rx * Ry * Rz` (intrinsic XYZ), the single rotation convention for `SdfModel`.

## Types

None. The operation selector is the canonical `SDF_OP_*` id set from [`../../../types/API.md`](../../../types/API.md): `UNION 0`, `INTERSECTION 1`, `SUBTRACTION 2`, `SMOOTH_UNION 3`, `SMOOTH_INTERSECTION 4`, `SMOOTH_SUBTRACTION 5`, `INTERPOLATION 6`.

## Contracts

- All combinators take two distances and return a distance; smooth variants take a blend radius `k`. Keeping the result 1-Lipschitz is required for safe sphere tracing, hence the `k` clamps.
- `sdfEulerMat()` is the only rotation convention used by `SdfModel`; do not introduce a second Euler order.
- Operator ids mirror `src/geometry/sdf/types/SdfOpType.hpp`; adding an operator means updating the header, the dispatcher and the CPU side together.
- Consumers: [`../SdfOps.glsl`](../SdfOps.glsl), [`../SdfModel.glsl`](../SdfModel.glsl), the generic SDF renderer and the cloud shader. Related API: [`../API.md`](../API.md), [`../primitives/API.md`](../primitives/API.md), [`../../../types/API.md`](../../../types/API.md).
