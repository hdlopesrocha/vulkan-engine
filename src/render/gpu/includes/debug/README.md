# `vulkan/includes/debug/`

Debug-view identifiers shared by the renderer settings UI and the shader shading paths. The enum is the host-side source of truth; the fragment and raymarch shaders dispatch on the same integer values through `../../../shaders/includes/DebugModes.glsl`.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `DebugMode.hpp` | `enum class DebugMode : int` covering normals, material channels, lighting/shadow, reflection, water diagnostics, vegetation LoD, cloud volumes, tessellation heat and octree raymarch/displacement views; also provides `kDebugModeNames`, `debugModeFromInt()` and `isVirtualSdfDebugMode()`. Values 129–133 are the Procedural Texture Lab shader-evaluated preview views (metallic, material distribution, SDF geometry, noise visualization, height/relief); 134–137 are unified ray transport diagnostics (`TransportLayers`, `TransportContribution`, `TransportMedium`, `TransportTraversal`); 138–147 are experimental Shared Virtual SDF Octree diagnostics (`VirtualSdfDepth` through `VirtualSdfBoundsUnavailable`). |

## Notes

- `DebugMode::None` is 0 and means normal shading; the octree raymarch view forces the raymarch path when selected.
- Views without meaning on a surface fall through to that surface's normal shading, so the same enum is safe to pass to every pipeline.
- `PrimaryMarchIterations` (64) renders the split trace's recorded march-step count and runs the split pair. The five true-displacement march counters (52, 53, 55–57) use the small telemetry-only octree shader; the monolithic full-shading fallback no longer exists (see `src/render/passes/octree/`).
- `MaterialGroup`…`MaterialVariation` (65–69) diagnose the hierarchical terrain mixing; `VegetationGrassDensity`…`VegetationType` (70–75) show the material-driven vegetation signals; `ForestCoverage`/`HitLod` (76–77) inspect the forest/LOD path; `VisibilityState`/`VisibilityOpacity` (78–79) visualize the per-pixel ray visibility map in both split shading pipelines; `SurfaceMapping*` (80–94) and `Sdf*` (95–112) cover the per-material surface mapping (dominant corner's mode) and SDF material diagnostics; `SnowWetness`, `SurfaceWetness` and `VegetationClump` (113–115) show the shading-only snow melt-crust mask, combined wetness mask and world-space vegetation clump field. `MoonPhysicalDiameter`…`MoonBoundary` (116–128) show the derived physical/apparent diameter, artistic magnification, elevation, refraction lift, vertical compression, atmospheric transmittance, illuminated fraction, Moonlight intensity/direction, solid shadow contribution, halo radiance and the physical-vs-apparent boundary rings; `LabMetallic`…`LabHeightRelief` (129–133) are the Procedural Texture Lab's shader-evaluated metallic, distribution, SDF geometry, noise and height/relief previews. `TransportLayers`/`TransportContribution`/`TransportMedium`/`TransportTraversal` (134–137) are the unified ray transport layer/transmittance, contribution/rejection, adaptive-medium segment usage and traversal flag/flags diagnostics; `VirtualSdfDepth`…`VirtualSdfBoundsUnavailable` (138–147) are the experimental SVSO depth, cell boundary, outside/inside pruning, subdivision, cache hit/miss/collision, fallback and bounds-unavailable views; `Count = 148`. See `docs/specs/material_mixing.md`, `docs/specs/surface_texture_mapping.md`, `docs/specs/weather.md` and `docs/handbook/chapters/geometry/12-ray-visibility-and-transport.tex`.
- Order and values must match `../../../shaders/includes/DebugModes.glsl` exactly.
