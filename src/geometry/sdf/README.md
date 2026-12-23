# `src/geometry/sdf/`

Signed distance field library. CPU-side classes implement `SignedDistanceFunction`
for the octree build (terrain sculpting, brushes, procedural props), while
`sdf/types` holds the CPU scene builder and the std430 GPU-layout records used by
the raymarched SDF renderer. Shapes are composed as fields; distances are
negative inside the solid.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
| --- | --- |
| `core/` | `SignedDistanceFunction` (distance, bounds, cube containment, infinite and heightfield capabilities), `SignedDistance2D` profiles, `HeightFieldSurface`, and the `SDF` lattice helpers (mass-point vertex, trilinear sampling, child corners, Empty/Surface/Solid classification). |
| `primitives/` | Concrete fields: box, sphere (`SphereDistanceFunction::getSphere()` bounds anisotropic ellipsoids by the max semi-axis + max(bias,0)), capsule, cylinder, cone, torus, capped torus, chain link, triangular/hexagonal prisms, generic N-sided prism (N >= 3), tapered capsule/cylinder, pyramid, tetrahedron, octahedron, dodecahedron, icosahedron, convex and stellated polyhedra, triangle/triangle-strip, crenellated curtain walls, revolved vesica, extruded SVG polygons, road splines, heightmap terrain and octree-difference volumes; plus 2D box/circle/vesica profiles and shared mesh/spline/SVG helpers. |
| `operations/` | Per-corner CSG operations (`Add`, `Delete`, `Paint`) and wrapper fields: `Interpolated`, `Intersected`, `Subtracted`, `United`, `MultiUnion`, `Sweep`, `Extrude`, `Revolve` (arbitrary local axis), `Bend`, `Twist` (arbitrary local axis). |
| `composition/` | Recursive editable composite brushes (primitives + nested union/intersection/subtraction with per-operation parameters), recursive evaluation, validation, CPU→GPU flattening, serialization and caching. See [`docs/specs/composite_brush.md`](../docs/specs/composite_brush.md). |
| `effects/` | `SignedDistanceEffect` base plus Perlin distort/carve, ridged-noise distort/carve, sine distort, Voronoi carve and seeded rock-chop displacement fields. |
| `src/core/types/` | Canonical GPU-layout records (`SdfInstance`, `SdfDefinition`, `SdfMaterial`, `SdfContainer`, `SdfGridCell`, smoke/bullet state), the CPU `SdfScene` builder, flame/lava/smoke/bullet tuning and SDF diagnostics. |

## Notes

- Runtime frames evaluate the GPU SDF scene in `shaders/renderer/sdf/`, while the octree build evaluates these CPU fields corner by corner. The GPU scene includes the wind-reactive SDF-repetition vegetation primitives (`Grass = 11`, `LeafCluster = 13`, evaluated by `shaders/includes/sdf/SdfVegetation.glsl` and built by `src/app/controllers/SdfVegetationSceneBuilder`), the dedicated football-pitch turf (`PitchGrass = 14`, dense mown SDF blades + painted flat turf with analytic markings from `SdfPitchGrass`/`shaders/includes/sdf/SdfPitchGrass.glsl`), text glyphs and fire/smoke effects.
- The `sdf/types` records are uploaded verbatim and have GLSL twins in `shaders/types/`; sizes and offsets are pinned with `static_assert`.
- Effect and operation wrappers reference their operands; the caller must keep them alive for the lifetime of the wrapper.
- Infinite heightfields are clipped by composing `IntersectedDistanceFunction` with a finite shape, and the octree caches one column sample per (x, z).
- Font glyphs are a text-subsystem model (`src/geometry/text/GlyphDistanceFunction`,
  `src/geometry/text/TextDistanceFunction`) that implements this same CPU
  `SignedDistanceFunction` contract, and `src/geometry/text/GlyphProfile2D` exposes a
  finalized outline as a `SignedDistance2D` profile for `RevolveDistanceFunction`;
  the GPU text path adds `SdfPrimitiveType::TextGlyph`, per-glyph containers and
  the R16 glyph atlas to the existing `SdfScene`/`SdfRenderer`. See [`../docs/specs/text-sdf.md`](../docs/specs/text-sdf.md).
- See `docs/handbook/chapters/geometry/09-octree-and-meshing.tex`, `docs/specs/raymarch-displacement.md`, `docs/specs/secondary_sdf_blending.md` and `docs/specs/text-sdf.md` for the terrain, in-shader displacement and font-to-SDF text paths.
- See [`docs/handbook/chapters/quality/26-decision-register.tex`](../docs/handbook/chapters/quality/26-decision-register.tex) for the feasibility analysis of true analytic gradients (`SignedDistanceFunction::normal`) versus the current lattice, heightfield and fragment finite differences, including per-primitive formulae.
