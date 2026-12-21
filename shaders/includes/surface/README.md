# `shaders/includes/surface/`

Shared GPU runtime primitives for the unified procedural surface evaluation:
mapping contexts, geometry-result/request masks and layer pattern-coordinate
helpers used by geometry-only tracing, primary/secondary marching, Surface
Effects geometry and solid/water shading. The CPU sidecar model and packer live
in [`../../../../src/geometry/materials/`](../../../../src/geometry/materials/README.md);
Surface Effects shader modules live in
[`../surfaceeffects/`](../surfaceeffects/README.md) and the octree field
consumer in [`../octree/`](../octree/README.md).

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
| --- | --- |
| `SurfaceRuntime.glsl` | Include-guarded runtime header: material property masks (`SURF_PROP_*`), geometry flags/classes (`SURF_GEO_*`, `SURF_FIELD_*`), evaluation policy bits (`SURF_EVAL_*`), `SurfaceGeometryResult`, `SurfaceMappingContext` and `SurfaceEvaluationContext` structs; deterministic tangent frame (`surfBuildFrame`), continuous triplanar weights/coordinate (`surfTriplanarWeights`, `surfTriplanarCoord`), authored Lab object/local coordinate (`surfObjectCoord`), field-safe mapping/evaluation context builders (`surfBuildMappingContext`, `surfBuildEvaluationContext`), unified layer pattern coordinate (`surfLayerPatternCoord`) and graph presence check (`surfGraphPresent`). Includes `../surfaceeffects/SurfaceEffectCommon.glsl` and `../procedural/ProceduralSdfGraph.glsl`. |

## Contracts

- `SurfaceRuntime.glsl` requires `SceneBindings.glsl` (`ubo`, `proceduralLab`,
  `brushBaseIndex` helpers) before inclusion; it has one include guard.
- Including `ProceduralSdfGraph.glsl` here means flat and geometry-only octree
  modules compile the Graph runtime even with `OCTREE_NO_PROCEDURAL_SDF`; only
  legacy `Proc3` is excluded from the flat path. Geometry-only trace builds
  still compile out the Graph value interpreter (`OCTREE_PROCEDURAL_GEOMETRY_ONLY`)
  while keeping `procGraphEvaluateGeometrySdf()`.
- `surfBuildMappingContext()` is field-safe and independent of screen
  derivatives, tangent buffers and cached chart/SDF mapping tables: World uses
  world position, Object uses the authored `proceduralLab` object inverse
  rotation/scale when `mapping.x > 0.5` (identity fallback), Triplanar uses
  continuous geometric-normal weights, and Surface uses a field-safe
  normal-projected triplanar coordinate. Cached chart coordinates may still
  override visual Surface layers in `SurfaceEffectShading.glsl::seLayerCoord()`
  when prepared per hit.
- Geometry-only trace/telemetry modules still define `SURFACE_MAPPING_DISABLED`
  and `OCTREE_NO_MAPPING_FIELD`; legacy cached chart SDF and legacy/procedural
  texture displacement point mapping remain disabled there (partial gap).
- `SurfaceEvaluationContext` and `SURF_EVAL_*` are declared for the planned
  per-operation policy runtime but are currently unused by shaders;
  `SURF_PROP_*` masks are consumed only by additional-material-source sampling
  in `SurfaceEffectShading.glsl`.
- `SurfaceGeometryResult` is produced by `rmEvaluateSurfaceGeometry()` in
  `../octree/RaymarchField.glsl`; `rmFieldExLip()` is its compatibility wrapper.
- Consumers: `../octree/SurfaceEffectField.glsl`,
  `../octree/RaymarchField.glsl`/`RaymarchCompactTrace.glsl` and
  `../surfaceeffects/SurfaceEffectShading.glsl`. Design reference:
  `docs/unified_procedural_surface_evaluation.tex`.
