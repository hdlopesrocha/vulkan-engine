# `src/geometry/materials/`

Vulkan-free authoring and evaluation library for the hierarchical terrain
material mixing. It is the CPU half of a system whose GPU half lives in
[`../vulkan/resources/MaterialMixManager.hpp`](../vulkan/resources/README.md)
and [`../vulkan/ssbo/`](../vulkan/ssbo/README.md); the shading core is
[`../shaders/includes/solid/MaterialMixCore.glsl`](../shaders/README.md).

Mixing has **exactly two levels**:

1. **Group Texture Mixer (level 1)** — a `MaterialGroup` blends its explicitly
   authored `MaterialVariation` list with a noise-driven partition. The Land
   Brush assignment stays authoritative: the group remembers which variation
   the brush assigned and pins it, so the mixer adds natural variation around
   that assignment instead of replacing it.
2. **Terrain Group Mixer (level 2)** — a `TerrainGroupMixer` blends the final
   contributions of several Material Groups with its own independent noise
   field. It never bypasses a group mixer: every participating group runs its
   level-1 mixer first.

There is no random texture selection and no pre-combined texture. Variations
are authored data; both levels only interpolate between existing entries using
precomputed seamless noise slices.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `GroupMixerSettings.hpp` | Shared settings for one mixing level: noise layer/scale/offset, intensity/contrast/width, octaves/persistence, height gate, plus `noiseType` (Perlin or analytic Voronoi with cell scale/jitter/border/metric) and `blendMode` (Noise or Bump height with region centre/width/influence); `active()` reports spatial variation. |
| `MixingNoiseType.hpp`, `MixerBlendMode.hpp` | Enums selecting the mask source and whether bump maps decide which texture is visible. |
| `MaterialVariation.hpp` | One explicitly authored member of a Material Group: existing `materialIndex`, relative `weight`, signed `bias` and reserved `flags`. |
| `MaterialGroup.hpp` | Level-1 family (Grass, Rock, Soil, Sand, Mud, Forest Floor, Moss, Gravel, Leaves, Snow, Paving, ...): authored `variations`, its `mixer`, `variationInfluence`, `textureScale`, stable group `id`, aggregate `vegetationDensity` and `vegetationTint`/canopy vector. |
| `TerrainGroupEntry.hpp` | One participating Material Group in a Terrain Group Mixer: `group`, pinned `primaryMaterial`, relative `weight`, reserved `flags`. |
| `TerrainGroupMixer.hpp` | Level-2 mixer: up to `kMaxGroups` (4) `TerrainGroupEntry` entries and its own `GroupMixerSettings` noise. |
| `TextureSetDocument.hpp/.cpp`, `MixerSetDocument.hpp/.cpp` | Versioned `.vktextures`/`.vkmixers` documents (`assets/materials/`): ordered 113 source texture triples and ordered 33 terrain-mixer brush descriptors; validation, `.vktextures` -> `SceneTextureTriple` / `.vkmixers` -> `SceneMixerDesc`, deterministic JSON, atomic save/load and asset path resolution. |
| `MaterialMixDefinition.hpp` | Compact reusable definition used by brush registration: `terrainMixer`, `fallbackMaterial`, reserved `flags`, stable `id` and a name. |
| `MaterialMixMode.hpp` | Resolution paths (`Direct`, `Group`, `TerrainMix`, `TextureMix`). |
| `TextureMaterialMixer.hpp` / `.cpp` | Reusable explicit-weight blend of existing material ids (≤4 contributions), with add/remove/weight/normalize/query/merge/replace and content-key dedup. No texture data. |
| `MaterialMixReference.hpp` | CPU resolution record `MaterialMixReference` (`mode`, `index`, `primary`, `flags`, `direct()`). |
| `MaterialMixLibrary.hpp` / `MaterialMixLibrary.cpp` | Authoring registry of groups, terrain mixers, mix definitions and shared Texture Material Mixers, the per-brush resolution table, `find*`, `bindTextureMixer`, `revision()`/`touch()` change tracking and `validate()`. |
| `MaterialMixContributionCpu.hpp` | One resolved CPU contribution (`material`, `group`, `weight`, `scale`). |
| `MaterialMixSampleCpu.hpp` | Up to four normalized CPU contributions. |
| `MaterialMixEvaluator.hpp` / `MaterialMixEvaluator.cpp` | CPU twin of `MaterialMixCore.glsl`: evaluates the same two-level hierarchy from `MaterialMixLibrary` and `NoiseFieldCpu`, returning up to four normalized contributions. |
| `SurfaceEffectType.hpp`, `SurfaceEffectMode.hpp`, `SurfaceEffectSpace.hpp`, `SurfaceEffectMaskType.hpp`, `SurfaceEffectBlendMode.hpp`, `SurfaceEffectGeometryOperation.hpp` | Single-value enums for the GPU SDF Surface Effects System: effect operators (Scratches through SmoothSdf), appearance vs geometric execution, coordinate domains, reusable SDF mask selectors, blend modes and geometric CSG/displacement operations; each enum owns its name/from-name helper in `SurfaceEffectLayer.cpp`. |
| `SurfaceEffectChannelSettings.hpp`, `SurfaceEffectChannels.hpp` | Per-channel enable/intensity/blend/coverage/scale/material-override settings for Albedo, Normal, Roughness, Metallic, AO, Height, Emissive and Wetness, plus indexed access. |
| `SurfaceEffectLayer.hpp` / `.cpp` | One ordered stack layer: stable id/name/type/enabled/mode, intensity, spatial scale/frequency/threshold/edge, direction/orientation/seed, blend, coordinate `space` (World/Surface/Object/Triplanar), SDF mask parameters, graph/material references, per-channel controls, geometric depth/bound/wavelength/Lipschitz/smoothness/height scale, LOD scale/bias, tint and emissive colour; type defaults, clamping, validation, deterministic content hash and versioned JSON (`schemaVersion` 1). Graph masks are accepted on geometric layers, Graph geometric layers validate as bounded signed displacements, and Smooth CSG requires a primitive or Graph mask. |
| `SurfaceEffectStack.hpp` / `.cpp` | Ordered layer list (`addLayer`, `removeLayer`, `duplicateLayer`, `moveLayer*`, `reorder`, enable flags, clear/reset), transient preview flags (bypass, disable geometry, per-layer preview, mask-only), content hash, cross-reference validation and JSON. |
| `SurfaceEffectPreset.hpp` / `.cpp` | Data-driven preset record + 20 built-in presets, append/replace application with fresh stable ids, versioned JSON and user-preset directory helpers (`surface_presets/`). |
| `SurfaceEffectStore.hpp` / `.cpp` | Per-material stack vector with revision, versioned JSON (`toJsonString`/`loadFromJsonString`, `surface_effects.json`), file persistence, material/graph reference validation including self-reference and cross-material cycle rejection, geometry/graph/procedural-source queries and aggregate geometry bounds. Successful `readJson()` increments the revision; the GPU sync gate compares revision and content hash. |
| `SurfaceEffectStoragePlan.hpp` / `.cpp` | Vulkan-free page-granular sidecar planner: 256-stack / 1024-layer pages, initial minimums (2 stack pages / 1 layer page), whole-page growth, generation tracking and device `maxStorageBufferRange` rejection. |
| `SurfaceEffectGpuPack.hpp` / `.cpp`, [`gpu_types/`](gpu_types/README.md) (`SurfaceEffectStackGpu.hpp`, `SurfaceEffectLayerGpu.hpp`; [API](gpu_types/API.md)) | Deterministic CPU→GPU packer and std430 mirror records: 32-byte per-material stack directory (layer offset/count, geometry layer count/flags, conservative bound/lip/wavelength/active) and 352-byte flat layer pool, with disabled/preview filtering, `SurfaceEffectPackLimits` (default 65,536 stacks/layers; runtime clamps to device storage range), conservative Graph geometry/mask 2x Lipschitz allowance and static layout/offset assertions. |

## Surface effects

`SurfaceEffectLayer` / `SurfaceEffectStack` model reusable, ordered post-hit
appearance effects and geometric SDF layers independent of the existing
320-byte `Material` record (automotive slots reuse the four `videoBumpParams` vec4s when active, so the SSBO record never grows). Reserved slots 287..547 carry automotive studio/vehicle PBR entries (`kStudioMaterialBase` 287, `kVehicleMaterialBase` 292, 256 vehicle slots) configured by `sceneMaterialProperties` (studio blockers) and `MyApp::uploadVehicleLabMaterials` (vehicle roles); `MyApp` raises the material table count to `kAutomotiveMaterialLimit` (548). Visual layers never enter the field march; their
shader composition lives in `shaders/includes/surfaceeffects/` and is applied
per material contribution in `MaterialMixSample.glsl::evaluateCornerMix()`.
Geometric layers (`SurfaceEffectMode::Geometric` or `SmoothSdf`), including
Graph-driven geometric layers and primitive/Graph masks, are appended to the
shared combined SDF field via `shaders/includes/octree/SurfaceEffectField.glsl`
inside `rmBaseFieldExLip()`; primary rays, shadows, AO probes, water secondary
rays, GI and transparent continuation all evaluate the same field through the
canonical `rmEvaluateSurfaceGeometry()` closure (with the procedural solid-shade
compact-trace RADV workaround documented in the unified-surface report).
Geometry activation is gated by `ubo.surfaceRuntime.x`, not the legacy
displacement master. Coordinate spaces World, Surface, Object and Triplanar
resolve through `surface/SurfaceRuntime.glsl`'s field-safe
`SurfaceMappingContext`; legacy cached chart SDF mapping and texture
displacement point mapping remain disabled in geometry-only trace/telemetry.
The Graph interpreter is compiled into flat and geometry-only paths through
`SurfaceRuntime.glsl`; only legacy `Proc3` is excluded from flat/base-procedural
variants.
The GPU sidecar is stored at set 0 bindings 47 (stack directory) and 48 (flat
layer pool) and is owned by `src/render/gpu/resources/MaterialManager`, which
grows the buffers in pages via `SurfaceEffectStoragePlan`, publishes new
generations transactionally (required new buffers allocated before publication,
`deviceWaitIdle()` on growth, changed-range/tail writes for incremental edits),
caches rejected revision+hash and preserves the last valid GPU state. The
`SurfaceEffectShading.glsl` request queue evaluates Graph layers/masks and
Graph-backed additional material sources through one
`procGraphEvaluateStudioLod()` call site; property masks select
additional-source channels only. `SurfaceEffectStore` validates references
across materials (including per-channel overrides) and rejects cycles;
`SurfaceEffectGpuPack` produces deterministic, preview-filtered stack/layer
records with conservative geometry bounds. Presets and per-material stores
serialize to versioned JSON; `MyApp` persists the app-level store in
`surface_effects.json` and embeds it in `.scene` V8 bundles.

## Brush resolution contract

The octree still stores **one `int` per vertex** (`Vertex::brushIndex`). No
per-vertex weights, mix ids or noise coordinates are added. The brush index
selects its material for the brush map and shading parameters, and a small
table resolves it to one of three modes:

| Mode | Table contents | Evaluation |
|---|---|---|
| `Direct` | material index | Samples the material's own texture layer; the legacy one-material path. |
| `Group` | group id + primary material | Runs the group's level-1 mixer only. |
| `TerrainMix` | terrain mixer id + fallback material | Runs the level-2 mixer, which runs each group's level-1 mixer internally. |
| `TextureMix` | shared explicit mixer id | Uses authored material weights directly; position-independent, continuous across nodes and LODs. |

The same resolution exists on both sides: `MaterialMixLibrary::resolve()` on the
CPU and `MaterialMixRefGpu` (set 0, binding 17) on the GPU. Mix definitions can
be reused when binding many brushes, and terrain mixers are shared: every brush
bound to the same mixer resolves through the same small record, so editing a
mixer rewrites a few host-visible SSBO entries through `MaterialMixManager` and
never touches geometry or the octree. Explicit `TextureMix` records are shared
the same way (set 0, binding 18); consecutive Land Brush strokes blend with the
node's existing mixer and the combined weights are deduplicated into the same
bounded table, so no per-node material data is allocated.

## Invariants

- **Two levels, no shortcuts.** A Terrain Group Mixer evaluates every
  participating group's own `GroupMixerSettings` first; it only combines the
  resulting contributions.
- **The brush assignment stays authoritative.** A group's pinned variation is
  kept at a minimum weight of `0.5` (after per-variation weight/bias) before
  `variationInfluence` scales the other variations; the assigned material is
  always present. `variationInfluence = 0` reproduces the legacy single
  material while a Terrain Group Mixer can still blend the family result with
  another family.
- **Noise is precomputed and shared.** Both levels select a slice of the R8
  noise array (`../services/NoiseTextureLibrary`) by `noiseLayer`; groups and
  mixers never evaluate Perlin in the shader. Two mixers sharing a slice differ
  through `noiseScale`/`noiseOffset`, not by allocating another image.
- **Level 1 and level 2 use independent settings.** Each has its own
  `GroupMixerSettings`, so the family transition (level 2) can be broader and
  softer than the variation breakup (level 1).
- **Budgets are fixed and validated.** A group uploads at most
  `MaterialGroup::kMaxVariations` (4) variations and a terrain mixer at most
  `TerrainGroupMixer::kMaxGroups` (4) groups. More may be authored on the CPU;
  `validate()` reports that the authored count exceeds the upload budget (and
  the uploader truncates to the fixed record) instead of failing silently.
- **Energy-preserving partitions.** `MaterialMixEvaluator` partitions one or two
  shaped noise coordinates into 1/2/3/4-way weights that sum to one, then
  normalizes the final contribution list. The GPU core does the same. At most
  four contributions are kept (strongest wins; ties keep the earlier entry), so
  a corner samples at most four materials.
- **Deterministic fallbacks.** On the CPU an unregistered or out-of-range brush
  resolves to `Direct(brush)`; the GPU shader clamps the index into the table,
  and `MaterialMixManager` pads the table with `Direct` self-references so the
  addressable range agrees. A disabled mixer (`blendIntensity = 0`,
  `blendWidth = 0` or `octaves = 0`) contributes the assigned/primary material
  with weight 1. Both evaluators follow the same fallback order; see the
  edge-case note in [API.md](API.md#contracts).
- **Stable ids within a build.** `addGroup` / `addTerrainMixer` /
  `addMixDefinition` assign ids in registration order. Ids are used by
  vegetation rules and debug views but are **not serialized**; consumers that
  persist configuration look groups up by name (`findGroup`) instead.
- **Grow-only brush table.** `resizeBrushes` preserves existing entries and
  initializes new ones to `Direct(i)`; the setters resize on demand. Brushes
  past `brushCount()` resolve to `Direct(brush)`.
- **Change tracking.** Structural mutators (`addGroup`/`addTerrainMixer`/
  `addMixDefinition`, a growing `resizeBrushes`, and the `setBrush*` calls)
  increment `revision()`; call `touch()` after editing through the mutable
  accessors. `setMaterialCount` is validation metadata and does not touch the
  revision, and a `resizeBrushes` that does not grow is a no-op. The renderer
  only re-uploads when the revision changes; the steady state performs no
  writes.

## Built-in configuration

The app builds the default library in `MyApp::setupTexturesFinish` through
[`../scenes/SceneMaterialGroups.hpp`](../scenes/README.md):
15 Material Groups and 37 Terrain Group Mixers (33 on the legacy mixer brush
slots plus four reusable extras), all sharing one noise slice family. `MaterialMixLibrary::validate()` is
run against the configured noise-slice count before upload. `VULKAN_MATERIAL_MIX=0`
collapses both levels to the assigned material for the legacy A/B (see the
scenes documentation).

## Cross-links

- GPU data owner: [`../vulkan/resources/MaterialMixManager.hpp`](../vulkan/resources/README.md)
- SSBO mirrors: [`../vulkan/ssbo/`](../vulkan/ssbo/README.md) —
  `GroupMixerGpu` (64 B), `MaterialVariationGpu` (16 B), `MaterialGroupGpu`
  (192 B), `TerrainGroupEntryGpu` (16 B), `TerrainMixerGpu` (144 B),
  `MaterialMixRefGpu` (16 B)
- Noise generation: [`../math/TileablePerlinNoise.hpp`](../math/README.md) and
  [`../math/NoiseFieldCpu.hpp`](../math/README.md)
- GPU noise upload: [`../services/NoiseTextureLibrary.hpp`](../services/README.md)
- Material-driven vegetation: [`../vegetation/README.md`](../vegetation/README.md)
- Shader core: `../shaders/includes/solid/MaterialMixCore.glsl`,
  `MaterialMixSample.glsl` and `../shaders/includes/noise/MixNoise.glsl`
- Tests: [`../tests/README.md`](../tests/README.md) and
  [`../scripts/test_material_mix.sh`](../scripts/README.md)
- Design note: [`../docs/specs/material_mixing.md`](../docs/specs/material_mixing.md)
- Organisation rules: [`../docs/specs/coding-rules.md`](../docs/specs/coding-rules.md)

| `SurfaceEffectLabSetup.hpp/.cpp` | Dedicated Surface Effects Lab material-slot and stack preset setup (`configureLabMaterials`, `configureStacks`) shared with the app; lab geometry is authored in `assets/scenes/surface-effects-lab.vkscene`. |
