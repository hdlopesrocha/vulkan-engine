# `shaders/includes/procedural/`

Shared procedural material definitions and 3D SDF library. Every procedural
material in the 113-entry catalogue is a true volumetric 3D SDF composition of
four components (primary, secondary, joint/crevice, accent), evaluated live by
the octree raymarcher and solid shading path and evaluated at a representative
slice by the GPU texture generator for preview/fallback.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `ProceduralSdf.glsl` | Pure seamless 3D primitive/noise library: periodic 3D gradient noise/fBm (`procTilePerlin3`, `procTileFbm3`), periodic 3D Voronoi (`procTileVoronoi3`), SDF primitives (`procSdRoundBox`, `procSdSphere`, `procSdEllipsoid`, `procSdCapsule`, `procSdVerticalCapsule`, `procSdCylinder`, `procSdTorus`, `procSdHexPrism`, `procSdHexagon2`), smooth CSG operators and analytic top/AO helpers. |
| `ProceduralMaterial3D.glsl` | Pure binding-free true 3D composite evaluator: `Proc3Cell`/`Proc3Fields`/`Proc3Sample`, integer-periodic 3D cell lattice (`proc3Cell`), cheap analytic periodic 3D wave field (`proc3Wave`) for structural geometry plus one periodic 3D fBm for shading detail (the grain channel uses `proc3Wave1`), 13 family recipes (Ground, Grass, Rock, Sand, Mud, Gravel, Masonry, Tile, Wood, Bark, Metal, Coating, Organic), accent compositing, component percentage weighting (`proc3ComponentWeights`), `procMaterial3DSolidWorld()` (world-metre 3D solid/gap SDF for raymarch CSG), scalar `procMaterial3DField()`/`procMaterial3DHeight()` slice helpers and full `procEvaluateMaterial3D()`. `OCTREE_PROCEDURAL_GEOMETRY_ONLY` compiles out the shading-only functions/fields and fBm for the march-only trace/telemetry variant; `procEvaluateMaterial3D` builds `Proc3Fields` once for all outputs. |
| `ProceduralMaterialScene.glsl` | Scene-side bridge requiring `SceneBindings.glsl`: `proc3BrushParams()`, `proc3BrushEnabled()`, `proc3WorldScale()`/`proc3TileCoord()`, `proc3ReliefMeters()`, `proc3DisplacementMeters()` and `proc3NormalizedHeight()`. Reads the scene-wide profile table at set 0 binding 45. The scalar displacement/height helpers are compiled out under `OCTREE_PROCEDURAL_GEOMETRY_ONLY` (the geometry CSG path only needs params/relief/world scale). |
| `ProceduralTextureFields.glsl` | Binding-free generator adapter over `procEvaluateMaterial3D(p, vec3(uv, 0.5))` returning `ProcTexSample` for the surface -> normal -> preview stages and the material-picker thumbnail pass; callers declare the profile binding (`procTex` or the 113-record array). |
| `ProceduralPreview.glsl` | Shared fixed-light preview used by `ProceduralTexturePreview.comp` and `ProceduralTextureThumbnail.comp`: `kProceduralPreviewNormalScale` and `procPreviewLighting()` (normal normalization, ndl/specular, AO ambient, display gamma). |

## Notes

- The 3D definition is the single source of truth. All structural shapes are 3D
  SDF primitives/CSG on integer-periodic lattices; components are selected by
  the profile's primary/secondary/joint/accent percentages and `organicBlend`.
  No family is a painted 2D pattern or fixed-depth 2D substitute.
- `q = worldPos * worldUVScale` gives a world-anchored isotropic 3D tile
  coordinate, so shapes are coherent across octree cells and independent of UV
  charts; all noise/lattices wrap exactly at tile boundaries.
- The octree raymarch field composes `procMaterial3DSolidWorld()` with the base
  terrain through real union/carve CSG inside a bounded shell, so protruding
  bricks/pebbles/leaves and carved mortar/joints change silhouettes, cast
  shadows and use the combined-field SDF normal; shading uses
  `procEvaluateMaterial3D()` for world-space albedo/roughness/AO/component
  weights. The generator bakes the `z = 0.5` slice into the existing five
  texture arrays for preview/fallback only.
- `ProceduralMaterial3D.glsl`, `ProceduralTextureFields.glsl` and
  `ProceduralMaterialScene.glsl` are pure except for the binding-45 table
  declared by `SceneBindings.glsl`; the generator compute stages bind their
  profile payloads in their own shaders rather than through
  `ProceduralTextureFields.glsl`. The normal stage and thumbnail pass share
  `ProceduralPreview.glsl`'s slope constant and preview lighting.
- Subtype ids decode `header.z` inside each family and mirror
  `services/ProceduralTextureFamily.hpp`.
- **Geometry-only variant (`OCTREE_PROCEDURAL_GEOMETRY_ONLY`)**: procedural trace and march-telemetry shaders include only the structural solid/gap path (`proc3FamilyFields` geometry outputs, `proc3BuildAccent` SDF, `procMaterial3DSolidWorld`). Shading-only outputs/helpers (`proc3Fbm`, `Proc3Sample`, `proc3ReliefField`, `proc3ComponentWeights`, `procEvaluateMaterial3D`, `procMaterial3DField`/`Height`, scalar scene helpers) and bump/accent-mask styling branches are compiled out, so the trace never evaluates shading fBm. Full procedural shading (`OctreeRaymarchShade.frag`/`OctreeRaymarchWaterShade.frag`) keeps the complete evaluator and evaluates `proc3FamilyFields` once per `procEvaluateMaterial3D` call, reusing that result for weights, relief, albedo, roughness and AO; the grain channel is the analytic periodic `proc3Wave1`, leaving one 2-octave 3D fBm for detail.
- **Flat variant (`OCTREE_NO_PROCEDURAL_SDF`)**: octree flat modules completely exclude this folder's evaluator and all procedural branches.
