# `mapping/`

CPU preprocessing, incremental caches, GPU table packing and runtime control
for the per-material surface texture mapping algorithms. Per-vertex
`TextureType::Triplanar` corners normally project with weighted triplanar
sampling; each material can select its own mode: **Triplanar**, **SDF
Surface-Following** (Implicit UVs) or **Smoothed Geodesic Splines** (Madan &
Levin 2025), or inherit the global `Settings::surfaceMappingMode` default.
Organic/natural scene materials default to SDF Surface-Following. Explicit
`ProjectionX/Y/Z`, `Angular` and `Custom` corners keep their own mapping
semantics regardless of the mode.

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
| `detail/SurfaceMappingBuild.hpp/.cpp` | Candidate placement and pruning, seed adjacency graph construction and frame/offset alignment, chart overlap sampling and UV alignment, GPU seed/chart table packing, combined seed+chart publication (rebased chart header/spline/grid offsets), spatial-grid linked-list publication, incremental dirty-box rebuild helpers. |

## Data flow

1. `MyApp::refreshRaymarchTable()` publishes a new octree raymarch revision and
   calls `SurfaceMappingManager::notifySceneRevision()` with the enabled Solid
   octrees, whether the change is full or a scoped dirty world AABB, and the
   revision number.
2. `MyApp` computes the requested non-triplanar mode bitmask from the current
   material table (resolving each material's per-material/global selector),
   passes it to `SurfaceMappingManager::setRequestedModes()`, and
   `SurfaceMappingManager::update()` clamps all exposed settings, polls the
   background future and discards stale results whose generation, revision or
   mode is no longer requested.
3. A background worker (one mode at a time) snapshots the SDF trees and builds
   the seed graph (`updateSeedCache`) and/or spline chart cache
   (`updateChartCache`) for the requested modes. Per-mode pending dirty state
   lets both caches reuse scoped dirty boxes; full builds place candidates
   nearest the camera first, and incremental edits rebuild only records
   intersecting the dirty box while keeping unaffected fixed records so their
   coordinates do not jump.
4. The finished caches are packed into compact std430 tables and combined into
   one publication: binding 42 (`vec4` words: 11 words per seed, then chart
   headers at `mappingChartMeta.x` and 16 words per chart spline cell) and
   binding 43 (uint grid cell heads: seed grid at offset 0, chart grid at
   `mappingChartGridDim.x`). Both tables can be live simultaneously. The
   manager uploads them into persistent storage buffers (binding 44 is the
   optional atomic GPU statistics buffer).
5. The packed metadata fills the appended `UniformObject` fields (global
   default mode, data counts, grid origins/cell sizes/dimensions/offsets,
   walk/inverse parameters) and `shaders/includes/SurfaceMapping.glsl` resolves
   each material's mode from `Material::normalParams.w` (0..2 explicit, 3 =
   global default), evaluating the hit's requested modes once from a per-hit
   mode mask and serving each contribution's coherent UV and tangent frame.
6. Until a request is ready for a material's selected non-triplanar mode, that
   mode publishes zero counts so the shader takes the original untouched
   Triplanar path for it; materials selecting Triplanar or another ready mode
   are unaffected.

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
