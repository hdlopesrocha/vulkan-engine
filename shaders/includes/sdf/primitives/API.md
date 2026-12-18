# `shaders/includes/sdf/primitives/` API

One function per SDF primitive plus the typed dispatcher; all share `float sdfX(vec3 p, vec4 p0, vec4 p1)` and are evaluated in the primitive's local frame.

## Entry points / bindings

None. `Dispatcher.glsl` includes every primitive and [`../../../types/SdfPrimitiveType.glsl`](../../../types/SdfPrimitiveType.glsl); `SdfPrimitives.glsl` is the umbrella include. No descriptor bindings.

## Functions

- `float sdfPrimitive(vec3 p, uint primType, vec4 p0, vec4 p1)` — dispatch over `SDF_PRIM_*`; unknown ids return `1e5`.
- `float sdSphere(vec3 p, vec4 p0, vec4 p1)` — sphere; `p0.x` = radius.
- `float sdBox(vec3 p, vec4 p0, vec4 p1)` — axis-aligned box; `p0.xyz` = half extents.
- `float sdRoundedBox(vec3 p, vec4 p0, vec4 p1)` — box with rounded corners; `p0.xyz` = outer half extents, `p1.x` = corner radius.
- `float sdCapsule(vec3 p, vec4 p0, vec4 p1)` — Y-aligned capsule; `p0.x` = radius, `p0.y` = half height of the cylindrical section.
- `float sdCylinder(vec3 p, vec4 p0, vec4 p1)` — Y-aligned capped cylinder; `p0.x` = radius, `p0.y` = height parameter (the code uses `p0.y * 0.5` as the half-height).
- `float sdCone(vec3 p, vec4 p0, vec4 p1)` — Y-aligned round cone; `p0.x` = base radius, `p0.y` = full height, base at `-h/2`, apex at `+h/2`. Squat cones (`r >= h`) fall back to a bounding capped cylinder.
- `float sdTorus(vec3 p, vec4 p0, vec4 p1)` — torus around Y; `p0.xy = (major R, minor r)`.
- `float sdPlane(vec3 p, vec4 p0, vec4 p1)` — plane; `p0.xyz` = normal (normalized internally), `p0.w` = offset, distance = `dot(p, n) - offset`.
- `float sdTaperedFlame(vec3 p, vec4 p0, vec4 p1)` — base-anchored round cone with two cap radii; `p0.x` = base radius, `p0.y` = height, `p1.x` = tip radius.
- `float sdSmoke(vec3 p, vec4 p0, vec4 p1)` — static maximum-radius sphere (`p0.x` = radius); growth is applied by `smokeMarchSDF()`, not here.
- `float sdTextGlyph(vec3 p, SdfGlyphRecord rec, float halfDepth, vec3 axisScale, sampler2D atlas)` — samples the R16 glyph atlas at the record rectangle, decodes `d2`, scales the 2D term by `min(axisScale.xy)` and the Z slab by `axisScale.z`, and combines them. Called from `SdfRenderer.frag` for `SDF_PRIM_TEXT_GLYPH`, not through `sdfPrimitive()`. `halfDepth` is `SdfDefinition::params0.x`; `p` is glyph-local (em); the result is a world-unit distance.

## Types

No structs; parameter packing per primitive:

| Primitive | `p0` | `p1` |
|-----------|------|------|
| Sphere | `.x` radius | unused |
| Box | `.xyz` half extents | unused |
| Rounded box | `.xyz` outer half extents | `.x` corner radius |
| Capsule | `.x` radius, `.y` half height of the cylindrical section | unused |
| Cylinder | `.x` radius, `.y` height parameter | unused |
| Cone | `.x` base radius, `.y` full height | unused |
| Torus | `.xy` major/minor radii | unused |
| Plane | `.xyz` normal, `.w` offset | unused |
| Flame | `.x` base radius, `.y` height | `.x` tip radius |
| Smoke | `.x` maximum radius | unused |
| Text glyph | `.x` local half depth | unused; `SdfGlyphRecord` (binding 11) + atlas (binding 12) supply geometry |

## Contracts

- Primitive ids are `SDF_PRIM_*` from [`../../../types/API.md`](../../../types/API.md); ids are stable and retired values (10, old rock) remain gaps.
- Primitives never transform points themselves. The evaluator maps world → local with `SdfModel` first; all `p` inputs here are local.
- Parameter packing must match `src/geometry/sdf/types/SdfDefinition.hpp` / `src/geometry/sdf/types/SdfScene.cpp`; unused components are ignored and degenerate parameters are clamped so the field stays usable.
- Consumers: the generic SDF renderer and the volumetric cloud shader through [`../SdfPrimitives.glsl`](../SdfPrimitives.glsl), plus the brush stack for its brush shape. Related API: [`../API.md`](../API.md), [`../operations/API.md`](../operations/API.md), [`../../../types/API.md`](../../../types/API.md).
