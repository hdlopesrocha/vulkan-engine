# `shaders/includes/surfaceeffects/`

Reusable GPU SDF Surface Effects library shared by the solid/water shading
modules and the octree geometry field evaluator. The CPU model, presets,
validation and GPU packer live in
[`../../../../src/geometry/materials/`](../../../../src/geometry/materials/README.md);
the sidecar SSBO records are declared in
[`../../ssbo/SurfaceEffectStack.glsl`](../../ssbo/SurfaceEffectStack.glsl).

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
| --- | --- |
| `SurfaceEffectCommon.glsl` | Enum constants (`SE_TYPE_*`, `SE_MODE_*`, `SE_MASK_*`, `SE_BLEND_*`, `SE_GEO_*`, `SE_SPACE_WORLD/SURFACE/OBJECT/TRIPLANAR`, stack flag bits) and lightweight SSBO accessors for the stack directory/layer pool, layer flags, geometry bounds, sources and per-channel enable/blend/intensity/coverage/scale/material settings (set 0 bindings 47/48). `seMaterialGeometryActive()` is gated by `ubo.surfaceRuntime.x`, independent of the legacy displacement master. |
| `SurfaceEffectMaskCore.glsl` | Compact self-contained mask/pattern core shared by geometry-only tracing and shading: local hash/value-noise/fBm/ridged/Voronoi/domain-warp helpers, primitive SDF mask evaluator, SDF-mask coverage sample, cell-hashed scratch coverage and the unified `sePatternCoverage()` operator for all effect types (Scratches, Erosion, Cracks, Pores, Chips, Weathering, Rust/Corrosion, Dirt, Moss/Lichen, WetFilm, Grain, PaintWear, Mineral, Polish, Graph/Material/Smooth passthrough). No procedural material include is pulled in; Graph masks are evaluated outside this core via the Graph runtime. |
| `SurfaceEffectMask.glsl` | Thin appearance-mode facade over `SurfaceEffectMaskCore.glsl` (`seLayerPatternCoverage()` delegates to the unified pattern generator). |
| `SurfaceEffectShading.glsl` | Post-hit per-material contribution composition (`seApplySurfaceEffects()`): layer loop, masks/previews, Graph masks and Graph/MaterialLayer sources, per-channel PBR blends (albedo/normal/roughness/metallic/AO/height/emissive/wetness), RNM normal composition, combined-height screen-space bump, wetness reflection response, mask-only preview and debug counters/composed height. Includes `../surface/SurfaceRuntime.glsl` for field-safe `SurfaceMappingContext` coordinates/spaces and the `procGraphEvaluateStudioLod()` helper. A unified per-layer request queue (`SeGraphSample gslots[11]`, `seBuildLayerGraphRequest()`, `seEvaluateGraphRequest()`) keeps one `procGraphEvaluateStudioLod()` call site for Graph effects, masks, Graph-backed additional sources (`seSourceGraphRequest()`) and channel resamples. Additional material sources evaluate live Graph materials when available through the queue, otherwise sample the existing texture arrays through `brushLayer()`; `SURF_PROP_*` masks select only requested additional-source channels. Under `OCTREE_WATER_ONLY_SHADE` the live Graph request loop is compiled out (Graph-backed appearance layers/masks/sources fail safe on water secondary hits; non-Graph Surface Effects still apply). |

## Contracts

- Single include guard per file; includes `SurfaceEffectCommon.glsl` and
  `SceneBindings.glsl` prerequisites (through the including shading modules).
- `SurfaceEffectShading.glsl` includes `../surface/SurfaceRuntime.glsl`, which
  includes `../procedural/ProceduralSdfGraph.glsl`; flat and geometry-only
  octree modules therefore compile the Graph runtime even with
  `OCTREE_NO_PROCEDURAL_SDF`. Only legacy `Proc3` is excluded from flat/base
  procedural variants. Geometry-only trace builds compile the structural Graph
  evaluator (`procGraphEvaluateGeometrySdf`) and compile out the value
  interpreter under `OCTREE_PROCEDURAL_GEOMETRY_ONLY`.
- `octree/SurfaceEffectField.glsl` evaluates geometric layers with
  `SurfaceMappingContext` spaces World/Object/Triplanar/Surface and supports
  Graph masks and Graph-driven geometric layers through one static
  `seEvaluateLayerGraphGeometry()` -> `procGraphEvaluateGeometrySdf()` path.
- The compact mask core deliberately uses local value noise/Voronoi and
  primitive SDFs instead of pulling the larger procedural material include; the
  patterns remain deterministic functions of world/pattern coordinates, seed
  and effect parameters.
- `SurfaceEffectShading.glsl` is included by
  `solid/MaterialMixSample.glsl` so the full solid pass, flat solid pass and
  compact water secondary shading evaluate the same composition (except the
  explicit water-only Graph appearance skip above).
- Legacy cached chart SDF mapping and legacy/procedural texture displacement
  point mapping remain disabled in geometry-only trace/telemetry
  (`SURFACE_MAPPING_DISABLED`/`OCTREE_NO_MAPPING_FIELD`).
