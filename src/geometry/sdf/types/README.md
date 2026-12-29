# `src/geometry/sdf/types/`

Canonical data records for the GPU SDF path, plus the CPU-side scene builder and
authoring/tuning structs that feed it. The scene records are stored in their
upload layout, so the renderer copies the vectors straight into storage buffers
without a conversion pass.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
| --- | --- |
| `SdfInstance.hpp`, `SdfDefinition.hpp`, `SdfMaterial.hpp`, `SdfContainer.hpp`, `SdfGridCell.hpp` | std430-compatible scene records: placed instance with world AABB and `glyphIdx`, primitive definition (tagged `params0/params1`), material, uniform-grid container (with shader hint flags) and grid cell. Sizes/offsets are `static_assert`ed. |
| `SdfGlyphRecord.hpp`, `SdfGlyphAtlas.hpp` | Font-to-SDF text records: per-unique-glyph atlas rectangle/local bounds/range/tight outline extents, and the R16_UNORM glyph atlas pixels uploaded to set=1 binding=12. |
| `SdfPrimitiveType.hpp`, `SdfOpType.hpp`, `SdfMaterialType.hpp`, `SdfDeformFlags.hpp` | Enums for primitive id, CSG/blend operator, shading mode and deformation bits; values mirror the GLSL `SDF_*` constants. `SdfPrimitiveType` includes active `Grass = 11` (wind-reactive SDF-repetition grass/flower/small-plant patch), `LeafCluster = 13` (wind-reactive repeated leaf crown) and `PitchGrass = 14` (dedicated football-pitch mown blades + painted turf base), with parameters documented in `SdfDefinition.hpp` and evaluated by `shaders/includes/sdf/SdfVegetation.glsl` / `SdfPitchGrass.glsl`. |
| `Smoke.hpp`, `Bullet.hpp`, `SmokeFragBullet.hpp` | Smoke-bomb state block: tuning, the eight bullet slots, the smoke-local world transform and the compacted tracer sphere. |
| `SdfSmokeConfig.hpp`, `SdfBulletConfig.hpp`, `SdfLavaConfig.hpp`, `SdfEffectConfig.hpp` | CPU-only tuning aggregates for smoke, bullets, lava-anchored fire and the whole effect module. Main-scene defaults keep smoke and auto bullets disabled; Animation Studio owns them through `effects.*` tracks and snapshots/restores the whole config. |
| `SdfFlameAnchor.hpp`, `SdfFlameShape.hpp` | CPU authoring input for fire: per-anchor transform/seed and the tapered flame profile packed into a definition. |
| `SdfPitchGrassConfig.hpp`, `SdfPitchGrass.hpp` / `SdfPitchGrass.cpp` | Dedicated football-pitch SDF grass authoring config and CPU twin: `sceneConfiguration.pitch`/`pitchGrass` parsing, sanitisation, 48 B `SdfDefinition`/`SdfMaterial` packing (bit-packed byte records), analytic football marking mask (`lineMask`) and mowing stripes, blade density, deterministic `buildScene()` (one PitchGrass instance covering the 105 x 68 m pitch at `surfaceY + baseLift` in a tight opaque container). |
| `ContourRainbowConfig.hpp` | Shared appearance-only rainbow contour config used by a material's `contourRainbow` block, the SDF brush painter and the impostor tint path. |
| `SdfScene.hpp` / `SdfScene.cpp` | CPU scene builder (`sdf_gpu::SdfScene`): definitions, materials, glyph records/atlas, containers, instances, cell/index grids, world-AABB rebuild, scene merge with glyph-index remap, smoke-bomb and fire-scene factories. `computeInstanceBounds()`/`localHalfExtents()` give `Grass` a finite footprint (`params0.x` XZ half extent, `params0.y` height) with minimal padding (no generic noise inflation that would overlap grid cells), `PitchGrass` its rectangular footprint (`params0.x` half length, `params0.y` half width, `params0.z` max blade height / 2 cm slab) with the same small padding, and `LeafCluster` lean-padded bounds covering the `params1.x` rigid wind lean (`rad + hh*sin(lean)` plus margins). |
| `SdfStats.hpp`, `SdfProfileCounters.hpp` | CPU diagnostics (`SdfStats`) and the six-uint GPU march counter block consumed by the SDF fragment shader. |
| `SdfProxyVertex.hpp` | CPU-side proxy-cube vertex used to rasterize SDF containers; positions are unit-cube coordinates mapped onto each container AABB. |

## Notes

- Every GPU-layout record must match its GLSL declaration: the per-type twins live in `shaders/types/`, and `SdfProfileCounters` is declared in `shaders/renderer/sdf/SdfRenderer.frag`. Changing a field, size or enum value requires updating the shader side in the same change.
- `SdfScene` depends only on standard C++/GLM and `src/core/math/geometry/BoundingBox.hpp` — it does not include Vulkan, `src/geometry/octree/Octree` or the CPU SDF primitive classes.
- The `Sdf*Config` structs are plain tuning data, not uploaded state: the renderer packs them into the smoke/bullet buffers and rebuilds scenes from them.
- `SdfPrimitiveType::Grass = 11`, `LeafCluster = 13` and `PitchGrass = 14` are consumed by `SdfRenderer`/`SdfVegetation.glsl`/`SdfPitchGrass.glsl` and by `app::SdfVegetationSceneBuilder`; `Grass` was retired/unused before the SDF-repetition pipeline and is active again, while id 10 (`Rock`) remains retired. Parameter packing: Grass `params0 = (patchHalfExtentXZ, maxPlantHeight, cellSize, coverage)`, `params1 = (maxLeanRad, leanGain, flowerProbability, smallPlantProbability)`; LeafCluster `params0 = (crownRadiusXZ, crownHalfHeight, leafCellSize, cellDensity)`, `params1 = (maxLeanRad, leanGain, leafSize, shapeId 0 ellipsoid / 1 cone)`; PitchGrass `params0 = (halfLengthX, halfWidthZ, maxBladeLength, requestedCellSize)`, `params1.x = maxBladeRadius`, `params1.yzw = packed byte records` (see `SdfPitchGrass.hpp`). The PitchGrass material reinterprets `baseColor`/`emission`/`density`/`absorption`/`scattering` as stripe/paint colours and keeps `turbulence = 0`.
- `SdfProfileCounters` requires fragment stores and atomics; it is only enabled by the renderer when the device supports them.
