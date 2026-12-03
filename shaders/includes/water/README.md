# `shaders/includes/water/`

Water surface geometry and shading normal. `Gerstner.glsl` is the pure wave train used by the water surface: the wind-driven directional swell with crest sharpening, the horizontal pinch, the exact analytic normal of the displaced surface, the shore swell profile and a per-pixel fBm ripple normal. The shared wind field supplies direction and amplitude; this file evaluates the resulting geometry only.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---------------|---------|
| `Gerstner.glsl` | Gerstner sum returning a `WaterWaveField` (height, exact gradient, horizontal displacement, swell profile/slope, calm mask) plus `waterRippleNormal()` for the sub-tessellation shading normal. Wave direction and amplitude are caller-supplied, already wind-blended. |

## Notes

- Consumer: [`includes/octree/RaymarchPrelude.glsl`](../octree/RaymarchPrelude.glsl) for the water surface composed by the octree raymarcher; the result type is [`../../types/WaterWaveField.glsl`](../../types/WaterWaveField.glsl).
- The train generates no foam: `foam` and `contact` are returned as 0 and the comment states that wind/pressure growth is the caller's responsibility. Do not document or use them as produced here.
- Parameters are read through the named view of the packed water material ([`../../types/WaterParamsNamed.glsl`](../../types/WaterParamsNamed.glsl), CPU twin `vulkan/ssbo/WaterParams.hpp`); fields ending in `Scale` are 1/period and are converted at the upload boundary.
- The normal comes from the inverse-transpose Jacobian of the Gerstner sum, not finite differences, and `waterRippleNormal()` builds its tangent frame from the undisplaced base normal so the raster and raymarched water paths match.
