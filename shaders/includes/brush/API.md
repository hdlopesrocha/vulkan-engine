# `shaders/includes/brush/` API

GPU mirror of the CPU brush stack: a brush UBO plus primitive, effect and sweep evaluation functions.

## Entry points / bindings

No stage entry point. Declares the brush block:

```glsl
layout(std140, set = 1, binding = 0) uniform BrushSdfBlock {
    vec4  xTranslate;      // xyz = world translation
    vec4  xScale;          // xyz = primitive scale
    vec4  xRotation;       // quaternion xyzw
    vec4  xParams0;        // primitive params (prism: sides, radius, halfDepth)
    vec4  xParams1;        // capsule b.xyz / r2 in w
    vec4  xEffect0;        // amplitude, frequency, threshold, cellSize
    vec4  xEffect1;        // brightness, contrast, unused, unused
    vec4  xSweepStart;     // xyz = previous world translation
    vec4  xBounds;         // xyz = world bounding-sphere center, w = radius
    uvec4 xFlags;          // x = sdfType, y = effectType+1 (0 = off), z = material, w = sweep
    vec4  xHsv;            // xyz = paint tint HSV
    vec4  xViewport;       // xy = target size in pixels
    vec4  xInterp;         // x = factor, y = enabled
    vec4  xTargetTranslate;
    vec4  xTargetScale;
    vec4  xTargetRotation; // quaternion xyzw
    vec4  xTargetParams0;
    vec4  xTargetParams1;
    vec4  xTargetSweepStart;
    uvec4 xTargetFlags;    // x = sdfType, w = sweepMode
    vec4  xBevel;          // x = current tetra bevel, y = target tetra bevel
    uvec4 xComposite;      // x = enabled, y = instruction count, z = result slot, w = parameter count
} brush;
```

Composite program buffers declared in `CompositeBrushSdf.glsl` (all `std430`,
set 1): binding 1 `CompositeInstruction[]`, binding 2 `vec4[]` operation (smooth/blend)
parameters, binding 3 `CompositePrimitiveGpu[]`. The three are always bound;
when `xComposite.x == 0` `brushDistance()` keeps the original single-primitive
path.

Include order: `BrushSdf.glsl` pulls `../noise/Perlin.glsl`, `../sdf/SdfNoise.glsl` and `../sdf/effects/Effects.glsl` itself, includes `BrushSdfPrimitives.glsl`, then includes `CompositeBrushSdf.glsl` at the end. It requires no other include.

`BrushSdfPrimitives.glsl` is a pure-function include (guard `BRUSH_SDF_PRIMITIVES_GLSL`, no UBO/binding, no Perlin/effects/composite dependency): transform helpers, primitive distance functions and `brushPrimitiveAt()`. Consumers that only need the shapes (for example `weather/AtmosphericSdf.glsl`) include it directly and supply their own placement transform.

## Functions

### Transform helpers (`BrushSdfPrimitives.glsl`)

- `vec3 brushRotate(vec3 v, vec4 q)` — rotate by a quaternion `(xyz, w)`.
- `vec3 brushRotateInv(vec3 v, vec4 q)` — inverse rotation (conjugate).
- `vec3 brushModelVertex(vec3 local, vec3 xlate, vec3 s, vec4 rot)` — local unit vertex → world: `xlate + brushRotate(local * s, rot)`.

### Primitive distance functions (`BrushSdfPrimitives.glsl`)

- `float brushSdBox(vec3 p, vec3 halfExtents)` — box SDF.
- `float brushSdCapsule(vec3 p, vec3 a, vec3 b, float r)` — capsule between two points.
- `float brushSdTaperedCapsule(vec3 p, vec3 a, vec3 b, float r1, float r2)` — capsule with different end radii.
- `float brushSdTorus(vec3 p, vec2 t)` — torus around Y; `t = (major, minor)`.
- `float brushSdCylinder(vec3 p, float r, float h)` — Y-aligned capped cylinder; `h` is the half height.
- `float brushSdTaperedCylinder(vec3 p, float r1, float r2, float h)` — capped tapered cylinder.
- `float brushSdOctahedron(vec3 p, float s)` — regular octahedron of circumradius `s`.
- `float brushSdConeUnit(vec3 p)` — CPU `SDF::cone`: unit cone, apex at origin, base radius = height = 1.
- `float brushSdSegment(vec3 p, vec3 a, vec3 b)` — distance to a line segment.
- `float brushSdTriangle(vec3 p, vec3 a, vec3 b, vec3 c)` — distance to a triangle; degenerates to its edges.
- `bool brushFaceInside(vec3 p, vec3 a, vec3 b, vec3 c, vec3 geoCenter)` — inside test against a face plane, normal flipped toward the convex centroid.
- `float brushSdPyramidWorld(vec3 p, vec3 xlate, vec3 s, vec4 rot)` — exact world-space pyramid SDF (non-uniform scale included).
- `float brushSdTetrahedronWorld(vec3 p, vec3 xlate, vec3 s, vec4 rot, float bevel)` — exact face-plane tetrahedron with an optional edge bevel; `bevel` is clamped to half the inradius.
- `float brushSdRegularPolygon(vec2 p, float sides, float radius)` — regular N-gon in XY with first vertex on +X and circumradius `radius`; O(1) symmetry fold into one edge sector. Clamps `sides >= 3` and `radius >= 1e-4`.
- `float brushSdPrism(vec3 p, float sides, float radius, float halfDepth)` — generic regular prism: the XY polygon extruded along local Z from `-halfDepth` to `+halfDepth`. Clamps `sides >= 3`, `radius >= 1e-4` and `halfDepth >= 1e-4`.

### Dispatch (`BrushSdfPrimitives.glsl`) and sweep (`BrushSdf.glsl`)

- `float brushPrimitiveAt(vec3 p, vec3 xlate, vec3 scale, vec4 rot, uint type, vec4 params0, vec4 params1, float bevel)` — evaluates one `xFlags.x` primitive in its own frame (pure function; shared by `BrushSdf.glsl` and `weather/AtmosphericSdf.glsl`).
- `float brushRawDistanceShape(vec3 p, vec3 translate, vec3 sweepStart, vec3 scale, vec4 rot, uint type, vec4 params0, vec4 params1, bool sweep, float bevel)` — primitive field with the CPU sweep trail resolved.
- `float brushRawDistance(vec3 p)` — `brushRawDistanceShape()` using the source brush entry.
- `float brushTargetRawDistance(vec3 p)` — target operand for two-SDF interpolation.
- `float brushRawDistanceMixed(vec3 p)` — source field, or `mix(source, target, clamp(xInterp.x, 0, 1))` when `xInterp.y >= 0.5`.
- `void brushEffectWarp(vec3 p, vec3 localP, vec4 effect0, vec4 effect1, uint effect, out vec3 sampleP, out float bias, out float divisor)` — shared effect warp used by both the single brush and composite primitives.
- `float brushDistance(vec3 p)` — world-space brush field with the effect stack and its conservative Lipschitz divisor applied; delegates to `compositeBrushDistance(p)` when `xComposite.x != 0`.
- `float compositeBrushDistance(vec3 p)` — linear evaluation of the compiled instruction buffer over a local `float[256]` stack; reuses `sdfCombine` and `brushRawDistanceShape`.
- `bool brushInsideBounds(vec3 p)` — bounding-sphere early-out; false when `xBounds.w <= 0`.

## Types

`BrushSdfBlock` is the only block; its fields are listed above. `xFlags.x` / `xTargetFlags.x` select the primitive:

| `sdfType` | Primitive |
|-----------|-----------|
| 0 | Sphere (scale = radii) |
| 1 | Box (scale = half extents) |
| 2 | Capsule |
| 3 | Octahedron |
| 4 | Pyramid (exact world space) |
| 5 | Torus |
| 6 | Cone |
| 7 | Cylinder |
| 8 | Tapered cylinder |
| 9 | Tapered capsule (fallback arm) |
| 10 | SVG extrusion (CPU-only; preview uses the tapered-capsule fallback) |
| 11 | Tetrahedron |
| 12 | Prism (generic N-sided regular prism, extruded along local Z) |

`xParams0` / `xTargetParams0` use the same per-`sdfType` packing as the CPU
constructors and `CompositePrimitiveGpu::params0`:
- capsule: `xyz = A`, `w = r1`; `xParams1 = B.xyz, r2`
- torus: `x = major radius`, `y = minor radius`
- tapered cylinder: `x = r1`, `y = r2`
- tapered capsule: `xParams0 = A.xyz, r1`; `xParams1 = B.xyz, r2`
- prism (`sdfType` 12): `x = sides (N >= 3)`, `y = circumradius`, `z = half depth along local Z`, `w = 0`; `xParams1` unused

`xFlags.y` effect ids: 0 off, 1 PerlinDistort, 2 PerlinCarve, 3 SineDistort, 4 VoronoiCarve, 5 RidgedNoiseDistort, 6 RidgedNoiseCarve.

## Contracts

- Layout must stay identical to `src/render/gpu/ubo/BrushSdfUBO.hpp` (std140, 22 × 16 B); the field comments are the offset contract.
- The field mirrors `src/geometry/sdf/primitives/*DistanceFunction`, `src/geometry/sdf/effects/*DistanceEffect` and `SweepSignedDistanceFunction`, with documented approximations: Perlin effects use `Perlin.glsl` instead of `stb_perlin`, Voronoi cell offsets use `sdfHashU`, and SVG extrusion is not representable on the GPU.
- The generic prism (`sdfType` 12) mirrors the CPU prism exactly using the same `-pi/N` fold and local-XY/`+Z` extrusion convention, so the preview and the applied octree field agree.
- Sweep parity holds only for uniform scale; the start/end transforms share scale and rotation.
- Effects return a domain warp or a distance offset; the Lipschitz divisor is applied here, not by the effect.
- `BrushSdfPrimitives.glsl` must stay free of UBO, Perlin, effect and composite references so non-brush stages (the atmospheric SDF post composite) can include it without pulling the brush descriptor set. Its primitives are moved verbatim from `BrushSdf.glsl` and remain the single source of shape definitions.
- Consumers: [`../../renderer/brush/BrushSdf.frag`](../../renderer/brush/BrushSdf.frag), [`../octree/RaymarchPrelude.glsl`](../octree/RaymarchPrelude.glsl), and (via `BrushSdfPrimitives.glsl`) [`../weather/API.md`](../weather/API.md) (`AtmosphericSdf.glsl`). Related API: [`../sdf/effects/API.md`](../sdf/effects/API.md), [`../octree/API.md`](../octree/API.md), [`../../ubo/API.md`](../../ubo/API.md).
