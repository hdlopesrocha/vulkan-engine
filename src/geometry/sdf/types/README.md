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
| `SdfPrimitiveType.hpp`, `SdfOpType.hpp`, `SdfMaterialType.hpp`, `SdfDeformFlags.hpp` | Enums for primitive id, CSG/blend operator, shading mode and deformation bits; values mirror the GLSL `SDF_*` constants. |
| `Smoke.hpp`, `Bullet.hpp`, `SmokeFragBullet.hpp` | Smoke-bomb state block: tuning, the eight bullet slots, the smoke-local world transform and the compacted tracer sphere. |
| `SdfSmokeConfig.hpp`, `SdfBulletConfig.hpp`, `SdfLavaConfig.hpp`, `SdfEffectConfig.hpp` | CPU-only tuning aggregates for smoke, bullets, lava-anchored fire and the whole effect module. Main-scene defaults keep smoke and auto bullets disabled; Animation Studio owns them through `effects.*` tracks and snapshots/restores the whole config. |
| `SdfFlameAnchor.hpp`, `SdfFlameShape.hpp` | CPU authoring input for fire: per-anchor transform/seed and the tapered flame profile packed into a definition. |
| `SdfScene.hpp` / `SdfScene.cpp` | CPU scene builder (`sdf_gpu::SdfScene`): definitions, materials, glyph records/atlas, containers, instances, cell/index grids, world-AABB rebuild, scene merge with glyph-index remap, smoke-bomb and fire-scene factories. |
| `SdfStats.hpp`, `SdfProfileCounters.hpp` | CPU diagnostics (`SdfStats`) and the six-uint GPU march counter block consumed by the SDF fragment shader. |
| `SdfProxyVertex.hpp` | CPU-side proxy-cube vertex used to rasterize SDF containers; positions are unit-cube coordinates mapped onto each container AABB. |

## Notes

- Every GPU-layout record must match its GLSL declaration: the per-type twins live in `shaders/types/`, and `SdfProfileCounters` is declared in `shaders/renderer/sdf/SdfRenderer.frag`. Changing a field, size or enum value requires updating the shader side in the same change.
- `SdfScene` depends only on standard C++/GLM and `src/core/math/geometry/BoundingBox.hpp` — it does not include Vulkan, `src/geometry/octree/Octree` or the CPU SDF primitive classes.
- The `Sdf*Config` structs are plain tuning data, not uploaded state: the renderer packs them into the smoke/bullet buffers and rebuilds scenes from them.
- `SdfProfileCounters` requires fragment stores and atomics; it is only enabled by the renderer when the device supports them.
