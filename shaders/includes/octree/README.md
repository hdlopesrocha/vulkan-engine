# `shaders/includes/octree/`

GPU-side infrastructure for the octree renderer: the raymarch node table, shared traversal and shading bodies, the true-displacement field, terrain material classification and bit-exact cell math. The same headers are included by the three octree fragment entry points in [`renderer/octree/`](../../renderer/octree/) and by the topology/derive compute passes, so the raster, raymarch and build paths cannot drift apart.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---------------|---------|
| `RaymarchTable.glsl` | Bindings for the flat node table (set 2 binding 0), per-layer roots (1) and derived QEF payloads (2); declares `RaymarchRoot`. Mirrors `utils/OctreeRaymarchTable.hpp`. |
| `RaymarchNodeRecord.glsl` | The 96-byte node record shared by the march and `OctreeDerive.comp`; documents the child header, presence mask and `RM_FLAG_LEAF` / `RM_FLAG_PAYLOAD` / `RM_FLAG_QEF` bits. |
| `RaymarchPayload.glsl` | 32-byte device-only derived payload (QEF position and normal), one sector per node; mirrors `utils/OctreeRaymarchPayload.hpp`. |
| `RaymarchPrelude.glsl` | Shared state and traversal: bindings/push constants, globals, node-table helpers, the base field plus the weather snow offset, `rmTraversePrimary`, the LOD-locked shadow march and the water-surface helper. |
| `RaymarchShadeBody.glsl` | Post-hit shading (`rmShadeResolvedHit`): water normal blend, solid material/ring reconstruction, displacement diagnostics, sun shadow march and water composition. The two water secondary lobes are distance bounded (T2, `RM_WATER_*`), so far water takes the sky fallback / unshadowed value while the near water is unchanged. |
| `RaymarchMaterial.glsl` | Material resolution helpers (`rmResolveMaterialAtCorners`, `rmLipBound`) shared by the march and `OctreeDerive.comp`, so cached and fallback payloads agree. |
| `DisplacementField.glsl` | The `F(p) = d_original(p) - h(p)` displaced field, material height-map sampling, pattern/CSG displacement and the conservative bounds used by the march and its shadow ray. |
| `SdfCell.glsl` | Bit-exact ports of the CPU cell functions: `sdfEvalType`, `sdfCellPosition`, `sdfCellNormal` and `sdfSolveLinearSystem`; the runtime's only Cartesian cell solver. |
| `LandBrush.glsl` | GPU port of `utils/LandBrush.cpp`: height/slope/biome classification to a material index, the land layer table, normal-brush sentinel and underground/rock constants. |

## Notes

- Consumers: `OctreeRaymarch.frag` (single-pass fallback), `OctreeRaymarchTrace.frag` + `OctreeRaymarchShade.frag` (split passes), `OctreeDerive.comp`, `OctreeTriangles.comp` and `OctreeVirtualRefine.comp`.
- Primary camera-ray budget: `rmTraversePrimary` reads `pc.primarySteps` instead of the hard-coded `RM_MAX_STEPS`, so `VULKAN_PRIMARY_STEPS` (clamped 64..1024 by `OctreeRaymarchRenderer`) can A/B the trace cost without a shader edit. The default push is 1024 = `RM_MAX_STEPS`, so an unset run is byte-identical to the historical march. Displaced solid roots use `min(RM_DISPLACEMENT_STEPS, primarySteps)`; the shadow/reflection marchers keep their own budgets.
- `rmDebugIterations` is the only telemetry value that crosses the split: the trace writes it into the hit record's `meta.w` and the shading pass restores it (view 64, `DEBUG_MODE_PRIMARY_MARCH_ITERATIONS`). The other counters remain march-local and single-pass.
- `RaymarchPrelude.glsl` and `RaymarchShadeBody.glsl` require `Locations.glsl`, `SceneBindings.glsl`, the texture bindings and the solid/water helpers; include order is spelled out at the top of each file.
- The weather snow layer is included from `../weather/Snow.glsl`; `rmFieldEx` adds its height to every solid field, and `rmHitAllowed`/`rmResolveHitShading` fold its gradient into the hit normal and its coverage into the shading globals. The SDF shadow march skips the snow shell (`rmShadowFieldPass`), starts from the snow hit with a coarse-cell bias, and skips the first shadow cell after a near-origin negative sample so the offset shell cannot produce cell-shaped self-shadow blocks.
- `SdfCell.glsl` marks sensitive expressions `precise` so results are bit-identical to the CPU walker rather than merely close; `LandBrush.glsl` layer indices mirror `scenes/SceneMaterialTable.cpp`.
- Design notes: [`docs/raymarch-octree.tex`](../../../docs/raymarch-octree.tex), [`docs/raymarch-displacement.md`](../../../docs/raymarch-displacement.md), [`docs/qef_gpu.tex`](../../../docs/qef_gpu.tex).
