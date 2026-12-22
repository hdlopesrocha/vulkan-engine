# `shaders/renderer/sdf/` API

Instanced unit-cube proxy and fullscreen SDF raymarch interface for generic SDF content (fire, smoke, font-to-SDF text and SDF-repetition vegetation) with surface, volume, emissive and transparent render modes.

## Entry points

| File | Stage | Defines/variants | Interface |
|------|-------|------------------|-----------|
| `SdfRenderer.vert` | Vertex | none | Attribute `ATTR_POS` (0, vec3 unit-cube position in `[0,1]^3`); instance index `gl_InstanceIndex`. Set 0 scene layout; set 1 `SdfContainerBuffer` (binding 3). Outputs: `VARY_POSWORLD` (9, vec3), `VARY_BRUSHPATCH` (10, flat int container index). |
| `SdfRenderer.frag` | Fragment | `SDF_VARIANT` 0 (default generic) or 1 (surface; built as `SdfRendererSurface.frag.spv`); `SDF_STRIP_DEBUG` 0 (default) or 1 (strips debug ramps) | Inputs: `VARY_POSWORLD`, `VARY_BRUSHPATCH`; set 0 scene layout including the shared wind field (binding 27); set 1 `SdfInstanceBuffer` (0), `SdfDefinitionBuffer` (1), `SdfMaterialBuffer` (2), `SdfContainerBuffer` (3), `SdfGridCellBuffer` (4), `SdfGridIndexBuffer` (5), `SdfParamsBlock` (6), `sdfSceneDepth` (7), `SmokeBlock` (8), `sdfWaterDepth` (9), `SdfProfileBuffer` (10), `SdfGlyphBuffer` (11), `sdfGlyphAtlas` (12); push constant `SdfProfilerPC`. Outputs: `FRAG_OUT_COLOR` (0, vec4) and `gl_FragDepth`; rays whose accumulated alpha stays below 0.01 `discard`. |

## Parameters

- Set 1 binding 6, `layout(std140) SdfParamsBlock` (`SdfParamsUBO`, 80 B): `time`, `maxSteps`, `safety`, `minStep`, `maxStep`, `epsilon`, `earlyTerm`, `renderMode` (0 surface, 1 volume, 2 emissive, 3 transparent), `debugFlags`, `waterDepthEnabled`, `invScreenSize` (xy), `raycastPixelSize`, `impostorStart`, `impostorFull`, `grassImpostorDistance`, `sdfLodNear`, `sdfLodFar`, `smokeSamples`, `maxTurbulence`. Canonical layout and offsets: [`../../ubo/SdfParamsUBO.glsl`](../../ubo/SdfParamsUBO.glsl).
- Push constant `SdfProfilerPC`: `uint profilerEnabled`; the counter buffer at set 1 binding 10 is `uint sdfCounters[]` (`0 rays`, `1 steps`, `2 cellVisits`, `3 candidates`, `4 hits`, `5 enabled`).
- Element layouts: [`../../types/SdfContainer.glsl`](../../types/SdfContainer.glsl), [`SdfInstance.glsl`](../../types/SdfInstance.glsl), [`SdfDefinition.glsl`](../../types/SdfDefinition.glsl), [`SdfMaterial.glsl`](../../types/SdfMaterial.glsl), [`SdfGridCell.glsl`](../../types/SdfGridCell.glsl), [`SdfGlyphRecord.glsl`](../../types/SdfGlyphRecord.glsl). Material helpers: [`../../includes/sdf/SdfMaterial.glsl`](../../includes/sdf/SdfMaterial.glsl). Text primitive: [`../../includes/sdf/primitives/TextGlyph.glsl`](../../includes/sdf/primitives/TextGlyph.glsl). Vegetation primitives: [`../../includes/sdf/SdfVegetation.glsl`](../../includes/sdf/SdfVegetation.glsl).
- Text: `SDF_PRIM_TEXT_GLYPH` is evaluated by `sdTextGlyph()` (not `sdfPrimitive()`) using `SdfInstance::glyphIdx`, the record at binding 11 and the R16 atlas at binding 12. Text containers set `SDF_CONTAINER_TEXT`, so the smoke march-start dither is skipped; text hits are opaque in every render mode.
- Vegetation: `SdfRenderer.frag` includes `includes/noise/Perlin.glsl`, `includes/weather/WindField.glsl` and `includes/sdf/SdfVegetation.glsl`. `sdfEvalInstance()` routes `SDF_PRIM_GRASS` to `sdGrassPatch()` and `SDF_PRIM_LEAF_CLUSTER` to `sdLeafCluster()` (not `sdfPrimitive()`); the shared `windSVF()` field is resolved once per instance into local XZ wind direction and clamped lean (per-ray 4-slot cache, also resolved per normal reconstruction), and grass/leaf hits shade opaquely in every render mode with dedicated colour helpers and a grass root-to-tip gradient.
- Depth clamps: `sdfSceneDepth` (binding 7) and, when `waterDepthEnabled` is set, `sdfWaterDepth` (binding 9). `SmokeBlock` (binding 8) is the `std430` `SmokeFragBullet` runtime state from [`../../types/SmokeFragBullet.glsl`](../../types/SmokeFragBullet.glsl).

## Contracts

- The vertex stage expands one unit-cube instance per `SdfContainer` to `mix(boundsMin, boundsMax, inPosition)`; the fragment stage traverses the container's uniform grid and evaluates definitions/materials/instances.
- `SDF_VARIANT=1` compiles out the smoke two-phase resolve and is bound for Surface/Transparent modes; `SDF_VARIANT=0` serves Volume/Emissive and remains the fallback. `SDF_STRIP_DEBUG=0` keeps the smoke/fire debug ramps; `=1` strips them.
- The pass renders into its own dynamic-rendering colour+depth targets and writes `gl_FragDepth` from the ray hit distance. Post-process composites the colour/depth pair as the fire/smoke/text layer: [`../post/API.md`](../post/API.md).
- CPU owner: [`../../../vulkan/renderer/sdf/SdfRenderer.hpp`](../../../vulkan/renderer/sdf/SdfRenderer.hpp), which selects the generic or surface fragment variant.
