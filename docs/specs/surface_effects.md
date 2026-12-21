# GPU SDF Surface Effects System

## Scope

Any material slot (conventional texture material or procedural/lab material) may
own an ordered `SurfaceEffectStack` of post-hit appearance layers and geometric
SDF layers. The system is GPU-only evaluation and reuses the existing material
palette, texture arrays, Procedural SDF Studio graph tables, octree field
evaluator, compact water secondary shading and Texture & Material Editor. It
does not introduce a second material table, renderer or graph interpreter.

The existing 320-byte `Material` SSBO record is unchanged. All effect state
lives in two new set-0 sidecar SSBOs whose capacities are planned
dynamically (see "CPU model" and "Storage and synchronization"):

| Binding | Record | Size | Capacity | Purpose |
| --- | --- | --- | --- | --- |
| 47 | `SurfaceEffectStackGpu` | 32 B | page-grown, 256-stack pages (minimum 2 pages; bounded by device storage range) | Per-material stack directory: layer offset/count, geometry layer count, flags, conservative geometry bound/lipschitz/wavelength/active |
| 48 | `SurfaceEffectLayerGpu` | 352 B | page-grown, 1024-layer pages (minimum 1 page; bounded by device storage range) | Ordered layer records shared by all stacks |

`SurfaceEffectPackLimits` defaults to 65,536 stacks/layers for deterministic
CPU pack calls; `MaterialManager` additionally clamps every allocation/plan to
`VkPhysicalDeviceLimits::maxStorageBufferRange` and rejects over-range packs
while preserving the last valid GPU state.

## Execution invariants

1. **Appearance effects are post-hit only.** They evaluate after the geometric
   hit in `evaluateCornerMix()` and modify albedo, normal, roughness, metallic,
   AO, height, emissive, wetness and reflection response. They never enter the
   raymarch field, hit depth, silhouette, shadow field or AO probes.
2. **Geometric effects modify the shared combined field.** They are appended to
   the existing material field inside `rmBaseFieldExLip()` via
   `SurfaceEffectField.glsl`, so primary rays, directional/point/Moon shadows,
   SDF AO probes, water reflection/refraction lobes, one-bounce GI and
   transparent continuation all sample the same expression. The snow shadow
   exception is preserved: shadows skip dynamic snow but include geometric
   effect layers.
3. **Combined-field normals.** Materials with active geometric effects use
   `rmCsgNormal()` (regular-tetrahedron finite difference of the combined
   field) for acceptance and shading; hit resolve treats them as true geometry
   (no inverse displacement reconstruction) and includes their bound in shadow
   bias, AO radius and GI/continuation offsets. Geometry activation uses the
   dedicated `ubo.surfaceRuntime.x` gate, independent of the legacy
   displacement master.
4. **Compact secondary parity.** `rmShadeSolidHit()` and `rmShadeSolidSurface()`
   both build `CornerMix` through `evaluateCornerMix()`, so appearance effects
   apply identically to direct and water-lobe/continuation shading. The compact
   path also carries metallic energy split and emissive output. Under the
   RADV/Rembrandt water-pipeline workaround (`OCTREE_WATER_ONLY_SHADE`),
   `SurfaceEffectShading.glsl` compiles out the live Graph appearance request
   loop: non-Graph Surface Effects still apply on water secondary hits, while
   Graph-backed appearance layers/masks/source modifiers fail safe (skipped)
   only there; Graph geometry intersections still use the Graph geometry
   interpreter.
5. **Reference material layers never recurse.** Sampling another material via
   `MaterialLayer` or a per-channel material override reads only its base
   PBR/texture/procedural record and never evaluates that material's stack.
   `SurfaceEffectStore::validate()` rejects self-references and cycles across
   all source and channel references.
6. **Graph and geometry-only modules.** `SurfaceRuntime.glsl` includes
   `ProceduralSdfGraph.glsl`, so flat and geometry-only modules compile the
   Graph interpreter even with `OCTREE_NO_PROCEDURAL_SDF`; only legacy `Proc3`
   is excluded (`OCTREE_NO_LEGACY_PROCEDURAL` in base procedural variants and
   `OCTREE_NO_PROCEDURAL_SDF` in flat variants). Geometry-only trace builds
   use the structural `procGraphEvaluateGeometrySdf()` path (their
   `OCTREE_PROCEDURAL_GEOMETRY_ONLY` build compiles out material/realism
   branches); flat shading compiles the full value interpreter. Graph masks
   are accepted on geometric layers, and Graph-driven geometric layers are
   validated and evaluated as bounded signed displacements. The unified
   `SurfaceEffectShading.glsl` request queue uses one
   `procGraphEvaluateStudioLod()` call site per layer for Graph effects,
   masks, and Graph-backed additional material sources (`seSourceGraphRequest`).

## CPU model

`src/geometry/materials/` (Vulkan-free, one type per header):

- `SurfaceEffectType` (Scratches, Erosion, Polish, Cracks, Rust, Corrosion,
  Dirt, Pores, Moss, Lichen, WetFilm, Weathering, Chips, Grain, PaintWear,
  Mineral, Graph, MaterialLayer, SmoothSdf), `SurfaceEffectMode` (Visual,
  Geometric), `SurfaceEffectSpace` (World=0, Surface=1, Object=2, Triplanar=3),
  `SurfaceEffectMaskType`
  (None, primitive SDFs Sphere/Capsule/RoundedBox/Box/Cylinder/Cone/Torus/
  Segment/RepeatedPrimitive, noise masks Voronoi/Worley/Perlin/Fbm/Ridged/
  Directional/Anisotropic/Fracture, Graph), `SurfaceEffectBlendMode` (Normal,
  Multiply, Add, Overlay, Screen, Replace, MaskedMaterial),
  `SurfaceEffectGeometryOperation` (Displace, SmoothCarve, SmoothProtrude,
  SmoothUnion, SmoothIntersection, SmoothSubtraction).
- `SurfaceEffectChannelSettings` / `SurfaceEffectChannels`: per-channel enable,
  intensity, blend, coverage, scale and material index for Albedo, Normal,
  Roughness, Metallic, AO, Height, Emissive and Wetness.
- `SurfaceEffectLayer`: stable id/name/type/enabled/mode, intensity, spatial
  scale/frequency/threshold/edge, direction/orientation/seed, layer blend,
  mask settings, graph/material references, channels, geometric
  depth/maxBound/wavelength/lipschitz/smoothness/heightScale, LOD scale/bias,
  tint and emissive colour. `setTypeDefaults()` provides all 19 operator
  defaults; `clamp()` sanitises ranges/non-finite values; `validate()` checks
  enum/value ranges and geometry constraints and accepts Graph masks on
  geometric layers (smooth CSG accepts a primitive SDF or Graph mask); Graph
  geometric layers are valid bounded signed displacements; `contentHash()` is
  deterministic; `writeJson`/`readJson` use schema version 1.
- `SurfaceEffectStack`: ordered layers with add/remove/duplicate/move/reorder/
  enable/clear/reset, stable IDs, transient preview state (`previewBypass`,
  `previewDisableGeometry`, `previewOnlyLayer`, `previewMaskOnly`), stack
  validation, content hash and JSON. Preview fields are not serialized and do
  not affect the content hash.
- `SurfaceEffectPreset`: 20 built-in presets (Fine Metal Scratches, Heavy Metal
  Scratches, Brushed Steel, Aged Steel, Rusted Metal, Corroded Industrial
  Metal, Polished Granite, Eroded Limestone, Weathered Rock, Cracked Concrete,
  Dry Mud, Weathered Wood, Worn Paint, Wet Stone, Mossy Rock, Chipped Stone,
  Deep Rock Fractures, Fine Surface Abrasion, Polished Marble, Aged Concrete),
  apply/append/replace, JSON files and `surface_presets/` listing.
- `SurfaceEffectStore`: per-material stack vector, revision, aggregate queries,
  versioned JSON/file persistence, read/write JSON strings for scene bundles,
  and cross-material reference-cycle validation. `readJson()` increments the
  revision on success; the GPU publication gate compares revision and content
  hash.
- `SurfaceEffectGpuPack`: deterministic packing with preview/enable filtering,
  capacity/reference validation, -1 material-index encoding as `0xFFFFFFFF`,
  conservative stack geometry bound/lipschitz/min wavelength (Graph geometry/
  masks apply a documented 2x conservative Lipschitz allowance), optional
  `SurfaceEffectPackLimits` (default 65,536 stacks/layers), and static layout
  assertions for both GPU records.
- `SurfaceEffectStoragePlan` (`SurfaceEffectStoragePlan.hpp/.cpp`): pure CPU
  page planner with 256-stack / 1024-layer pages, initial minimum 2 stack
  pages / 1 layer page, whole-page growth, `generation`, and device
  `maxStorageBufferRange` rejection (`planGrowth()` returns false with
  "surface effect sidecar exceeds device storage buffer range").
- `MaterialManager` (`src/render/gpu/resources/MaterialManager.cpp`): owns the
  sidecar buffers, validates/packs before allocation, allocates both new
  buffers before publication on growth, populates the full new generation,
  calls `deviceWaitIdle()` before destroying grown buffers, otherwise writes
  only changed stack/layer runs and removed-tail zeros, caches rejected
  revision+content hash, updates active-stack/layer/geometry counters, and
  marks buffers dirty for descriptor refresh. Remaining gap: incremental
  writes into the shared host-visible buffer across frames have no explicit
  `HOST_WRITE -> SHADER_STORAGE_READ` barrier and no fence-based
  retirement/double generation (growth is a major rebuild).

## Shader layout and operators

- `shaders/ssbo/SurfaceEffectStack.glsl` defines the std430 mirrors and bindings
  47/48, included by `SceneBindings.glsl`.
- `shaders/includes/surface/SurfaceRuntime.glsl` defines the unified runtime
  primitives: `SurfaceGeometryResult`, `SurfaceMappingContext`,
  `SurfaceEvaluationContext`, `SURF_GEO_*`/`SURF_FIELD_*`/`SURF_PROP_*`/
  `SURF_EVAL_*` masks, `surfBuildFrame`, `surfTriplanarWeights`,
  `surfTriplanarCoord`, `surfObjectCoord`, `surfBuildMappingContext`,
  `surfBuildEvaluationContext`, `surfLayerPatternCoord` and
  `surfGraphPresent`; it includes `SurfaceEffectCommon.glsl` and
  `ProceduralSdfGraph.glsl`. `SurfaceEvaluationContext`/`SURF_EVAL_*` are
  declared but currently unused; property masks are used only for
  additional-source sampling.
- `shaders/includes/surfaceeffects/SurfaceEffectCommon.glsl` has enum constants
  (including `SE_SPACE_OBJECT=2`, `SE_SPACE_TRIPLANAR=3`) and stack/layer/
  channel accessors.
- `SurfaceEffectMaskCore.glsl` contains the compact local hash/value-noise/fBm/
  ridged/Voronoi/primitive/SDF-mask/scratch/pattern core shared by the field
  and shading paths.
- `SurfaceEffectMask.glsl` is the appearance-pattern facade over the unified
  pattern generator; `SurfaceEffectShading.glsl` performs the per-contribution
  channel composition (blend modes, Graph masks/sources, live Graph additional
  material sources via the unified request queue, RNM normal blending,
  combined-height derivative bump, wetness/reflection, mask-only preview and
  diagnostics). The queue keeps one `procGraphEvaluateStudioLod()` call site
  per layer; under `OCTREE_WATER_ONLY_SHADE` that loop is compiled out
  (Graph-backed appearance layers/masks/sources fail safe on water secondary
  hits).
- `shaders/includes/octree/SurfaceEffectField.glsl` evaluates geometric layers
  in the combined field: signed `Displace`, smooth carve/protrude and smooth
  CSG union/intersection/subtraction with primitive or Graph masks, plus
  Graph-driven geometric layers as bounded signed displacements. It uses
  `surfBuildMappingContext()`/`surfLayerPatternCoord()` (World/Surface/Object/
  Triplanar field-safe coordinates) and one static Graph geometry evaluator
  call site (`procGraphEvaluateGeometrySdf` via `seEvaluateLayerGraphGeometry`);
  missing/invalid/non-finite Graph results fail safe. The outside-band early-out
  uses the widened `extraBand`/`extraLip` passed into
  `rmBaseFieldExLipMaterial()`.
- `shaders/includes/octree/RaymarchField.glsl` exposes canonical
  `rmEvaluateSurfaceGeometry(id, p, material, waterRoot, geometryFlags)`
  returning `SurfaceGeometryResult`; `rmFieldExLip()` is a compatibility
  wrapper. The aggregate `SURF_GEO_*` mask is passed by compact callers but
  `rmEvaluateSurfaceGeometry()` currently only tests `SURF_GEO_SNOW`.
- `MaterialMixSample.glsl` includes `SurfaceEffectShading.glsl` and applies
  effects at the per-contribution level in `evaluateCornerMix()` before
  hierarchical mixing, so an effect never leaks across mixed contributions.
  Height/normal composition uses the accumulated visual height and screen-space
  derivatives (no additional pattern/graph evaluations beyond one coverage
  sample per layer).
- `RaymarchCompactTrace.glsl` (`rmMarchIndirectRay`) provides
  `rmIndirectGeometryAware()`, `rmIndirectGeoField()` and
  `rmIndirectGeoNormal()`. When geometry-aware, `rmIndirectGeoField()` calls
  the canonical `rmEvaluateSurfaceGeometry()` with
  `SURF_GEO_SNOW|EFFECTS|PROCEDURAL|GRAPH|PATTERN_CSG|DISPLACEMENT` and uses
  conservative clearance/Lipschitz stepping; accepted front crossings get a
  compact tetrahedral combined-field gradient normal. Unmodified materials
  keep the trilinear/compressed fast path. RADV/Rembrandt workaround: the
  procedural/compressed solid-shading variant
  (`OCTREE_NO_LEGACY_PROCEDURAL && !OCTREE_NO_PROCEDURAL_SDF &&
  !OCTREE_PROCEDURAL_GEOMETRY_ONLY`) returns false from
  `rmIndirectGeometryAware()` and therefore uses the historical compact
  base-field approximation for GI and transparent continuation; flat solid
  shade keeps the canonical branch (geometry-only traces do not launch
  GI/continuation).
  `RaymarchGI.glsl` and `RaymarchShadeBody.glsl` share one static
  `rmMarchIndirectRay()` call site for GI bounce rays and transparent
  continuation.

## UI, lab and persistence

- `SurfaceEffectStackEditor` (header-only ImGui component) is embedded in the
  Textures tab for the selected material slot: preset browser (built-in +
  user JSON presets), preview controls, layer list and type-aware inspector.
  Edits mark the store changed and upload only changed stack/layer ranges via
  `MaterialManager::syncSurfaceEffects()`.
- `surface-effects-lab` (`SurfaceEffectsLabLoader.hpp`, type id
  `surface-effects-lab`) demonstrates the system with 33 dedicated material
  slots (254..286): 5 material columns × 6 effect rows (Original, Appearance,
  Multi-layer, Extra Material + Graph overlay, Geometric SDF, Secondary Rays)
  plus two flat comparison boards and a floor. `VULKAN_SURFACE_EFFECTS_LAB=1`
  / `VULKAN_SURFACE_EFFECT_SCENE` / `VULKAN_GENERATE_SCENE=surface-effects-lab`
  select it; `VULKAN_SURFACE_EFFECT_DISABLE=1` clears all stacks for A/B.
- Debug views 148–167 are appended after existing IDs (no existing ID changed):
  stack overview, layer mask, raw mask distance, coverage, scratch/erosion/
  crack/polish fields, additional material, composed albedo/normal/roughness/
  height/AO, LOD filtering, geometric displacement, combined field, Lipschitz,
  clearance and ray consistency.
- Persistence: app-level `surface_effects.json` (schema version 1) is loaded at
  startup and saved at shutdown when non-empty. `.scene` V8 bundles append a
  length-prefixed SurfaceEffectStore JSON document after the V7 compression
  block; UI save and agent `scene.save` populate it, and `LocalScene::load`
  hands it to `MyApp` for main-thread restoration. Legacy V1–V7 bundles resolve
  to empty stacks without altering the 320-byte Material layout.

## Environment controls

| Variable | Effect |
| --- | --- |
| `VULKAN_SURFACE_EFFECTS_LAB=1` / `VULKAN_SURFACE_EFFECT_SCENE` | Generate the `surface-effects-lab` scene at startup |
| `VULKAN_GENERATE_SCENE=surface-effects-lab` | Same via the generic scene generator hook |
| `VULKAN_SURFACE_EFFECT_DISABLE=1` | Keep lab materials but clear all surface-effect stacks (baseline A/B) |
| `VULKAN_DEBUG_MODE=148..167` | Surface-effect debug view |
| `VULKAN_SCENE=<file>.scene` | Load a V8 (or legacy) scene bundle including its effect store |

## Verification

- `scripts/test_surface_effects.sh` runs the current **607-check** CPU contract
  test (`tests/surface_effect_test.cpp`, includes Graph masks/geometric Graph
  layers, dynamic packing above the old 4096/1024 caps and storage-plan
  growth/rejection) plus (unless `SURFACE_EFFECTS_SKIP_GPU=1`) the octree trace
  SPIR-V guard (600,000/740,000 B; measured 554,388 B flat / 616,156 B
  procedural) and Maximum-quality headless lab captures, debug views
  148/157/164, validation-clean log checks and A/B image statistics.
- `scripts/test_surface_runtime.sh` compiles/runs `tests/surface_runtime_test.cpp`
  (**13 checks**: Graph compiler DCE/remap/determinism, Object/Triplanar space
  parsing/packing, Graph geometry validation and storage page sizes). Logs
  from the current CPU verification:
  `logs/unified-surface/resume/cpu_effect_run.log`,
  `cpu_runtime_run.log` (both 0 failures).
- Historical pre-implementation laboratory evidence: the 2026-12-21 run
  `logs/sdf-surface-effects/acceptance3.log` passed with rc=0 and reported 26
  active stacks / 64 layers / 7 geometry layers, a 96.1046% differing-pixel
  A/B result (mean 21.7623) and no validation errors; it predates the unified
  runtime changes and is not a post-change parity run.
- Current GPU evidence covers Maximum-mode startup
  (`logs/vkscene/gpu-lighting-fixed.log`, exit 0, no validation errors) and a
  `sdf-materials.vkscene` run that compiled procedural trace (38.4 s) and
  procedural solid shade (173.8 s), selected
  `trace=procedural shade=procedural` and rendered frames without validation
  errors until the 300 s capture timeout
  (`logs/vkscene/gpu-sdf-materials.log`). Full Surface Effects Lab visual/GPU
  parity across every mode is not yet claimed.
- `scripts/bench_surface_effects.sh` runs the measured Maximum-quality
  benchmark matrix under `logs/sdf-surface-effects/bench/` (14 cases,
  `results.csv`; see the main report for the table and caveats).
- Trace SPIR-V guards in the existing procedural/universal/visual-realism
  scripts cover the shared geometric field core; see the main report
  `docs/sdf_surface_effects_and_raymarch.tex` and `shaders/renderer/octree/`
  for current sizes and timings.
