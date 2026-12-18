# `shaders/includes/sdf/`

Generic SDF framework shared by the SDF raymarcher, the procedural cloud shader and the brush preview. It provides the primitive and operation libraries, the model transform that maps local SDF space to world space, cheap deformation noise, material/volume shading and the smoke-bomb field. Type definitions live in [`../../types/`](../../types/); the CPU scene builder twins live in [`src/geometry/sdf/types/`](../../../sdf/types/).

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---------------|---------|
| `SdfPrimitives.glsl` | Umbrella include for the primitive library; pulls `primitives/Dispatcher.glsl` and documents the shared `float sdfX(vec3 p, vec4 p0, vec4 p1)` signature. |
| `SdfOps.glsl` | Umbrella include for CSG operations (`operations/Combine.glsl`), repetition and the shared Euler rotation. |
| `SdfModel.glsl` | Model transform helpers: `sdfModelFromInstance`, `sdfModelToLocal`, `sdfModelDirToLocal`; every primitive is evaluated in its own local frame. |
| `SdfNoise.glsl` | Integer-hash noise for deformation: `sdfHash`, `sdfNoise`, `sdfFbmOct`, `sdfFlameDeform`, `sdfFlameSpikes` and the 4D variants used by the smoke field. |
| `SdfMaterial.glsl` | Material and volume shading helpers: smooth-`k` unpacking, temperature colour ramp and `sdfEvaluateVolume` for smoke-like participating media. |
| `SdfSmoke.glsl` | Procedural smoke-bomb domain and bullet interaction: growth envelope, layered density, wind, tunnel/wake/ripple/shock fields and per-bullet time state. |
| `effects/` | CPU brush effect mirrors (Perlin/Voronoi carve, Perlin/Sine distort). |
| `operations/` | One file per CSG/blend operation plus `Repeat`, `EulerMat` and the `Combine` dispatcher. |
| `primitives/` | One file per primitive plus the typed `Dispatcher`; `TextGlyph.glsl` is a special atlas-backed primitive called directly by the SDF renderer. |

## Notes

- Primitives never transform points themselves: `SdfModel` maps world to local and the evaluator passes local coordinates down; `SdfInstance` carries position, euler rotation and scale.
- Operator, primitive, deform and material ids come from [`../../types/SdfOpType.glsl`](../../types/SdfOpType.glsl), [`SdfPrimitiveType.glsl`](../../types/SdfPrimitiveType.glsl), [`SdfDeformFlags.glsl`](../../types/SdfDeformFlags.glsl) and [`SdfMaterialType.glsl`](../../types/SdfMaterialType.glsl).
- Consumers: [`renderer/sdf/SdfRenderer.frag`](../../renderer/sdf/SdfRenderer.frag), [`includes/weather/Clouds.glsl`](../weather/Clouds.glsl) and [`includes/brush/BrushSdf.glsl`](../brush/BrushSdf.glsl).
- Descriptor layout for the generic renderer is declared by its own shaders: set 0 camera UBO, set 1 scene SSBOs, params UBO, scene/water depth, the smoke block, glyph records (binding 11) and the glyph SDF atlas (binding 12).
