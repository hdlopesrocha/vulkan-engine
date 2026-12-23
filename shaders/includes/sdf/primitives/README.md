# `shaders/includes/sdf/primitives/`

One file per SDF primitive plus the typed dispatcher. Every primitive shares the signature `float sdfX(vec3 p, vec4 p0, vec4 p1)` so `sdfPrimitive()` can evaluate any `SdfDefinition` from its packed parameter blocks; the packing convention is documented in the umbrella include and mirrors the CPU scene builder.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---------------|---------|
| `Dispatcher.glsl` | `sdfPrimitive(p, primType, p0, p1)` switch over the `SDF_PRIM_*` ids; includes every primitive below. |
| `Sphere.glsl` | Sphere, `p0.x = radius`; also the base of `Smoke.glsl`. |
| `Box.glsl` / `RoundedBox.glsl` | Axis-aligned box (half extents) and box with a clamped corner radius. |
| `Capsule.glsl` / `Cylinder.glsl` / `Cone.glsl` | Y-aligned capsule, cylinder and round cone; the cone falls back to a bounding capped cylinder for squat proportions so the bound stays safe for sphere tracing. |
| `Torus.glsl` / `Plane.glsl` | Torus around Y (major/minor radii) and a normal/offset plane. |
| `Flame.glsl` | Tapered base-anchored flame: round cone with two different cap radii, used by the flame instances. |
| `Smoke.glsl` | Smoke's static maximum-radius sphere; growth over time is applied by the smoke march, not the primitive. |
| `TextGlyph.glsl` | `sdTextGlyph(p, record, halfDepth, axisScale, atlas)`: samples the R16 glyph SDF atlas through `SdfGlyphRecord`, scales the 2D/Z terms per axis into a world-unit distance and combines them with the local-Z slab. Not part of `sdfPrimitive()` (it needs the record + sampler bound in `SdfRenderer.frag`). |

`SDF_PRIM_GRASS` (11), `SDF_PRIM_LEAF_CLUSTER` (13) and `SDF_PRIM_PITCH_GRASS` (14) are also intentionally not dispatched by `Dispatcher.glsl`: they are wind-reactive vegetation/turf primitives implemented in [`../SdfVegetation.glsl`](../SdfVegetation.glsl) and [`../SdfPitchGrass.glsl`](../SdfPitchGrass.glsl) and called directly from `sdfEvalInstance()` in `SdfRenderer.frag`.

## Notes

- Primitive ids live in [`../../../types/SdfPrimitiveType.glsl`](../../../types/SdfPrimitiveType.glsl) (`SDF_PRIM_*`) and mirror `src/geometry/sdf/types/SdfPrimitiveType.hpp`; ids are stable, and retired values such as the old rock primitive are left as gaps.
- Parameter packing (`p0`/`p1` per primitive) matches `src/geometry/sdf/types/SdfDefinition.hpp` and `src/geometry/sdf/types/SdfScene.cpp`; each file documents its own component letters.
- Consumers: the generic SDF renderer and the volumetric cloud shader through [`../SdfPrimitives.glsl`](../SdfPrimitives.glsl), plus the brush stack for its brush shape. `TextGlyph.glsl` is included directly by `SdfRenderer.frag` after the set=1 binding 11/12 declarations.
