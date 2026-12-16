# `mapping/`

CPU preprocessing, incremental caches, GPU table packing and runtime control
for the global surface texture mapping algorithms. Per-vertex
`TextureType::Triplanar` corners normally project with weighted triplanar
sampling; the global selector can instead route them through **SDF
Surface-Following** (Implicit UVs) or **Smoothed Geodesic Splines** (Madan &
Levin 2025). Explicit `ProjectionX/Y/Z`, `Angular` and `Custom` corners keep
their own mapping semantics regardless of the global mode.

**API reference:** [API.md](API.md)  
**Design and benchmark notes:** [`../docs/surface_texture_mapping.md`](../docs/surface_texture_mapping.md)

## Contents

| File / folder | Purpose |
|---|---|
| `SurfaceMappingManager.hpp/.cpp` | Owns the active mode state machine, background preprocessing futures, revision/generation acceptance, incremental dirty-region requests, host-mapped GPU mapping tables, optional GPU statistics readback and the `Stats` snapshot consumed by the widget. Creates persistent zero-count fallback buffers so descriptor bindings are complete before the first build. |
| `SurfaceMappingSdf.hpp/.cpp` | CPU union SDF sampler over the enabled Solid octree layers. Mirrors the GPU raymarch field (`Octree::getSdfAt` / `Octree::getSdfAndGradient`, trilinear finite-corner reconstruction) and carries a per-worker evaluation counter for diagnostics. |
| `SurfaceMappingGeodesic.hpp/.cpp` | CPU geodesic math shared by both algorithms: minimal rotation / parallel transport, tangent frames, bounded Newton projection onto the SDF zero set and the curvature-aware logarithmic-map walk. |
| `SurfaceMappingGpuLayout.hpp` | Shared CPU/GPU layout constants for the mapping storage buffers: set 0 bindings 42–44, seed/chart record sizes, caps and spatial-grid constants. |
| `detail/SurfaceMappingRecords.hpp` | Internal cache record types (`SeedRecord`, `SeedEdge`, `ChartRecord`, `SeedCacheData`, `ChartCacheData`) and the stable 21-bit-per-axis cell key. |
| `detail/SurfaceMappingChartBuilder.hpp/.cpp` | Radial chart tracing with curvature-sensitive normal-alignment bisection, holonomy smoothing via a cyclic tridiagonal solve, natural radial / periodic angular cubic spline construction, CPU chart evaluation, bounded Gauss-Newton inverse and the periodic-solver test hook. |
| `detail/SurfaceMappingBuild.hpp/.cpp` | Candidate placement and pruning, seed adjacency graph construction and frame/offset alignment, chart overlap sampling and UV alignment, GPU seed/chart table packing, spatial-grid linked-list publication, incremental dirty-box rebuild helpers. |

## Data flow

1. `MyApp::refreshRaymarchTable()` publishes a new octree raymarch revision and
   calls `SurfaceMappingManager::notifySceneRevision()` with the enabled Solid
   octrees, whether the change is full or a scoped dirty world AABB, and the
   revision number.
2. `SurfaceMappingManager::update()` clamps all exposed settings, detects a
   global mode switch, polls the background future and discards stale results
   whose generation, revision or mode no longer matches the active request.
3. A background worker snapshots the SDF trees and builds either the seed graph
   (`updateSeedCache`) or the spline chart cache (`updateChartCache`). Full
   builds place candidates nearest the camera first; incremental edits rebuild
   only records intersecting the dirty box and keep unaffected fixed records so
   their coordinates do not jump.
4. The finished cache is packed into two compact std430 tables: binding 42
   (`vec4` records: 11 words per seed, 5 header words + 16 words per chart
   spline cell) and binding 43 (uint grid cell heads forming per-cell linked
   lists). The manager uploads them into persistent storage buffers (binding
   44 is the optional atomic GPU statistics buffer).
5. The packed metadata fills the appended `UniformObject` fields (mode, data
   counts, grid origin/cell size/dimensions, walk/inverse parameters) and the
   shader `shaders/includes/SurfaceMapping.glsl` evaluates one coherent UV and
   tangent frame per hit.
6. Until a request is ready for the selected non-triplanar mode, the manager
   publishes zero counts so the shader takes the original untouched Triplanar
   path.

## Modes and fallback

- **Triplanar** needs no preprocessing and keeps the original projection code.
- **SDF Surface-Following** stores up to 1024 deterministic world-space seeds
  with projected positions, normals, reference frames, solved frame angles and
  UV offsets, plus per-seed adjacency records. The GPU evaluates the bounded
  logarithmic map for nearby seeds, blends at most two neighboring seeds with
  the Implicit-UVs frontier weights, and falls back to Triplanar when no seed
  patch covers a hit.
- **Smoothed Geodesic Splines** stores up to 1024 radial charts. Each chart is
  a compact spline surface `S(r, theta)` (periodic angular splines of radial
  spline coefficients) with the aligned UV rotation/offset. The GPU runs a
  bounded Gauss-Newton inverse per overlapping chart, blends chart coordinates
  in the overlap band, and falls back to Triplanar when no chart covers a hit.

Both modes maintain explicit invalid/fallback statistics and debug views
(see [`../shaders/includes/DebugModes.glsl`](../shaders/includes/DebugModes.glsl),
IDs 80–94).
