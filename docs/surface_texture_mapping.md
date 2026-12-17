# Surface texture mapping

Per-material selector and GPU/CPU implementation of three coordinate-generation
algorithms for per-vertex `TextureType::Triplanar` corners:

| Mode | Enum value | Coordinate source |
|---|---|---|
| **Triplanar** (default / fallback) | `0` | Original weighted world-space X/Y/Z projections, unchanged. |
| **SDF Surface-Following** (Implicit UVs) | `1` | Pointwise logarithmic maps over a CPU-built geodesic seed graph, parallel transport and geodesic Voronoi blending. |
| **Smoothed Geodesic Splines** (Madan & Levin 2025) | `2` | CPU-traced radial geodesic charts with curvature-sensitive substepping, holonomy smoothing, periodic/natural cubic splines and a bounded GPU inverse query. |

The algorithm is selected **per material** through
`MaterialProperties::surfaceMappingMode` (type
`SurfaceMappingMode` from [`types/SurfaceMappingMode.hpp`](../types/SurfaceMappingMode.hpp))
plus `MaterialProperties::surfaceMappingUseGlobal`. A non-Triplanar material
value is an explicit override; a Triplanar material follows the global default
`Settings::surfaceMappingMode` when `surfaceMappingUseGlobal` is true and stays
explicit Triplanar when it is false. The Textures **Materials** tab exposes
this as **Surface Mapping** (`Use Global Setting` / `Triplanar` / `SDF
Surface-Following` / `Smoothed Geodesic Splines`), and the per-material mode
and inherit flag are uploaded in `Material::normalParams.w` (0..2 explicit, 3 =
inherit global).

Organic and natural source families (**Ground**, **Grass**, **Rock**, **Sand**,
**Mud**, **Gravel**, **Wood**, **Bark**, **Organic / Crystal**) and the
terrain-mix layers built from them default to
`SurfaceMappingMode::SdfSurfaceFollowing` with `surfaceMappingUseGlobal =
false`. Man-made families (**Masonry**, **Tile / Roof / Ceramic**, **Metal /
Tech**, **Coating / Floor**), app-only slots and video materials keep
`Triplanar` + `surfaceMappingUseGlobal = true`, so they follow the global
selector, which defaults to `Triplanar`. The global selector in the Settings
widget **Surface Texture Mapping** section applies to materials that inherit
it, is saved with the scene settings, and resets to `Triplanar` by **Reset to
Defaults**; changing it or a per-material selector updates the next frame
without rebuilding the scene or restarting.

Headless overrides: `VULKAN_SURFACE_MAPPING_MODE=triplanar|sdf|spline` sets the
global selector **and** switches every material in the table to inherit it, so
the dedicated benchmark scene can compare all three algorithms globally.
`VULKAN_SURFACE_MAPPING_MATERIAL_MODE="<material>:<mode>[,<...>]"` overrides
individual material selectors headlessly (`-1` = inherit global, `0` =
Triplanar, `1` = SDF Surface-Following, `2` = Smoothed Geodesic Splines), e.g.
to verify a mixed hit with one SDF material and one spline material published
together. `VULKAN_SURFACE_MAPPING_STATS=1` enables the optional atomic GPU
counters.

Only vertices whose per-vertex `TextureType` is `Triplanar` use the selected
algorithm. Explicit `ProjectionX/Y/Z`, `Angular` and `Custom` vertices keep
their existing semantics. `SurfaceMappingManager` keeps independent seed (SDF)
and chart (spline) caches/tables and can publish both at once for different
materials; while a requested non-triplanar cache is stale or missing, that
mode publishes zero counts and the shader takes the unchanged Triplanar
fallback path for materials selecting it. A hit that cannot find a valid
seed/chart patch also falls back to Triplanar and is counted in the
diagnostics.

## One coherent mapping per material contribution

For an active hit each material contribution resolves **one** world-metre
coordinate `uv` and one right-handed tangent frame `(T, B, N = cross(T, B))`
for its own effective mode. The per-hit cache is prepared once per hit with
the union of mode bits reachable by the corner brushes' material mixes
(`surfaceMappingModeMaskForBrush()`, which scans the direct/group/terrain/
texture-mix tables without evaluating noise), evaluates each requested mode
once (seed and/or chart through one raw-evaluator call site), and material
indices pass through `brushBaseIndex()` (procedural MSB preserved); mixed
corners/mixers keep per-contribution modes and scales, so an organic SDF
contribution and a man-made Triplanar or spline contribution on one hit each
sample with their own coordinate generator.

- `computeMaterialUVs()` returns the raw per-vertex technique projection
  (Triplanar, single projection, Angular or Custom); `MaterialMixSample`
  overrides Triplanar-mode contributions with their material's cached mapped
  UV scaled by the per-vertex UV scale and contribution mix scale, while the
  hierarchical material mixer keeps its bump-driven dominance, group
  variations and organic transitions.
- Albedo/opacity, normal, roughness, ambient occlusion, height/bump and
  displacement use that same coordinate. Normal maps decode through the
  material's existing convention (`applyNormalConvention`) and are transformed
  with `(T, B, N)`, so `+x` follows `dS/du` and `+y` follows `dS/dv`.
- The height-map UV invert flags are applied consistently through
  `mappingHeightUV()`; derivative/unwrapped behaviour of the generated
  coordinate is preserved in the albedo/normal/UV/density debug views.
- Dynamic snow uses the mode of `SNOW_MATERIAL_INDEX` (`Snow_001`, an
  organic/natural SDF default): `surfaceMappingGetForMode(...).uv * snowScale`
  and the mapped tangent frame for the albedo, normal, roughness and AO snow
  samples, both in the primary solid pass and in the compact secondary solid
  shading used behind water; missing snow patches fall back to Triplanar.
- Screen-space derivatives of the generated UV feed the UV-density and
  distortion diagnostics; the geometry normal always comes from the canonical
  undisplaced hit, so displaced/material-normal perturbation never changes the
  parameterization.
- For true raymarched geometric displacement the traversal field retains the
  Triplanar height projection (`OCTREE_NO_MAPPING_FIELD` in
  `RaymarchPrelude.glsl`) to keep the traversal shader within RADV
  cold-compile limits; material height/bump shading and the raster/TES
  displacement helpers (`Displacement.glsl`) route each material through its
  own selected mapping. The displacement debug views and secondary-SDF
  displacement modes remain unchanged.

## SDF Surface-Following (Implicit UVs)

### CPU preprocessing (`mapping/detail/SurfaceMappingBuild.cpp`)

1. `SurfaceMappingManager::notifySceneRevision()` snapshots the enabled Solid
   octrees. `SurfaceMappingSdf` samples their union field with the same
   trilinear finite-corner reconstruction as the GPU raymarch
   (`Octree::getSdfAt` / `Octree::getSdfAndGradient`).
2. A deterministic world-space lattice with spacing
   `sdfMappingSeedSpacing` (default 30 m) is projected onto the SDF zero set with bounded
   Newton projection. Candidates outside the working root/region or failed
   projections are counted as rejected. Up to 1024 seeds are kept, nearest to
   the camera with a deterministic cell-key tie break.
3. Adjacent seeds within `sdfMappingMaxPatchRadius` get directed logarithmic
   maps in both directions. Each edge stores geodesic distances, the signed
   frame angle between the two reference tangent frames and the log-map
   coordinates in each seed reference frame.
4. Each seed's frame angle and UV offset are solved by BFS initialization plus
   weighted Gauss-Seidel relaxation over the seed adjacency graph. Connected
   components anchor on an incremental fixed seed when present, otherwise on
   the smallest cell key, removing the global gauge freedom. Incremental dirty
   regions keep unaffected seeds fixed, so their coordinates do not jump.
5. The cache is packed into 11 `vec4` words per seed (position/max walk,
   `e1`/valid, UV offset/linked-list next, up to 8 adjacency records) and a
   spatial hash grid of linked-list heads.

### GPU query (`shaders/includes/SurfaceMapping.glsl`)

- `smSdfValueGradient()` descends the octree raymarch table to the stored cell
  containing the point and reconstructs the SDF value/gradient, matching the
  CPU trilinear/finite-difference sampler. When a point falls just across a
  cell boundary into an omitted Empty/Solid child, the sampler snaps to the
  nearest stored Surface sibling, evaluates that local field at the boundary
  and extrapolates the signed value back with its gradient; this avoids the
  coarse parent-field gradient on surfaces aligned with cell boundaries.
- `smComputeLogMap()` walks from the query point toward a seed with a bounded
  `sdfMappingIntegrationSteps` loop, curvature-aware second-order step
  (`sdfMappingCurvatureAware`), Newton projection back to the zero set,
  normal-alignment sharp-feature guard, accumulated arc length and minimal-
  rotation parallel transport.
- A two-pass grid query first finds the nearest Euclidean seed in range and
  evaluates logarithmic maps only for seeds within `nearest + 2 *
  sdfMappingBlendWidth`; if none converges, a second pass evaluates the
  remaining seeds within their max walk. Up to neighboring seeds in blending
  range are evaluated; the Implicit-UVs weighting function blends the seed's
  own log-map coordinate with up to two graph neighbors (using the geodesic
  frontier width `sdfMappingBlendWidth`), then the transported `e1` frames are
  averaged and orthogonalized to obtain `T`, with `B = cross(N, T)`.
- Bounded candidate loops, grid guards and strict finite checks prevent NaNs.
  A failed or missing patch returns the invalid/fallback result.

## Smoothed Geodesic Splines (Madan & Levin 2025)

### CPU chart construction (`mapping/detail/SurfaceMappingChartBuilder.cpp`)

1. Chart origins are projected from a world lattice with spacing
   `splineMappingMaxRadius`/placement spacing, nearest-camera first up to 1024
   charts. Failed projections/builds are counted as rejected.
2. For each origin an even bundle of `splineMappingRadialCurves` radial curves
   is traced for up to `splineMappingMaxRadialSteps` steps of
   `splineMappingRadialStep` metres. Every step uses curvature-sensitive
   substepping: the candidate end normal is compared with the current normal
   (`cos >= splineMappingNormalAlignment`); violations bisect the step along
   the chord, then Newton-project the end point back to the zero set and
   parallel-transport the tangent direction.
3. After each completed radial front the ring tangents are smoothed for
   holonomy with the Madan & Levin cyclic tridiagonal regularizer
   `(Laplacian + kappa I) theta = (a_i - a_{i+1})`, with
   `kappa = splineMappingHolonomyStrength`.
4. Natural cubic radial splines are built per sector (through the opposite
   side + origin + forward radial points) and periodic angular cubic splines
   are built for the radial spline coefficients. The chart stores
   `radialSegments x radialCurves x 16` `vec4` cells (four spline functions x
   base/B/C/D coefficients) evaluated as
   `S(r, theta) = C0 + C1 r + C2 r^2 + C3 r^3`.
5. Overlapping charts are found by spatial hash, sampled with
   `splineMappingSampleDensity`, inverted in the neighbor chart, and their
   frame rotation/offset is aligned by weighted Gauss-Seidel over the overlap
   graph. Unaffected charts stay fixed during incremental dirty-box updates.

### GPU query

- A spatial hash finds charts whose origin is within `validityRadius`.
- `smInvertChart()` runs a bounded Gauss-Newton solve on the spline surface
  starting from the origin tangent-plane projection, with analytic `dS/dr` and
  `dS/dtheta` derivatives, clamped radial/angular steps and a residual/tolerance
  gate (`mappingParams.z/w`). Failed inverses are counted as chart rejects.
- Every valid overlapping chart contributes its UV
  `R(uvCos,uvSin) * (r cos theta, r sin theta) + uvOffset` and world tangent
  frame, weighted by the smooth overlap band `splineMappingOverlapBlend` near
  the validity radius. The blended UV and right-handed frame are returned;
  no valid chart produces the explicit invalid/fallback result.

## Incremental caching and async safety

- `SurfaceMappingManager` snapshots the SDF trees when a raymarch revision is
  published. A revision with a scoped dirty world AABB requests an incremental
  rebuild per requested mode when that mode's cache revision matches the
  previous revision; full rebuilds clear the cache. Camera/LoD changes alone
  do not publish a new mapping revision and therefore do not invalidate chart
  or seed coordinates.
- Each background job carries a generation, requested revision, mode and
  settings copy. Results whose generation/revision/mode is no longer requested
  are discarded (`Stats::discards`); stale futures can never overwrite newer
  revisions. One worker runs at a time; when both modes are requested the
  manager builds SDF seeds before the costlier spline charts (global default
  first when applicable).
- Changing the material table's effective modes calls
  `setRequestedModes()`: cached tables whose revision matches are republished
  immediately (both seed and chart data are combined into one data buffer and
  one grid buffer with `mappingChartMeta.x` / `mappingChartGridDim.x` offsets),
  otherwise zero counts fall back to Triplanar for the missing mode until its
  worker finishes. Changing the advanced SDF/spline parameters changes the
  build-settings hash and schedules a full rebuild for that mode; camera
  position and LoD are deliberately excluded from that hash.
- GPU buffers are persistent host-mapped storage buffers with
  `SHADER_DEVICE_ADDRESS_BIT` so both classic descriptor writes and the
  descriptor-buffer path can rewrite them after a resize. The mapping UBO
  fields are appended after the lighting block (2080 → 2208 bytes); all old
  offsets remain unchanged.

## Dedicated test scene

Scene type `surface-mapping` (`VULKAN_SURFACE_MAPPING_SCENE=1` or
`VULKAN_GENERATE_SCENE=surface-mapping`) builds in one ±512 m root cube:

- **A** sphere — closed surface, local orientation and chart coverage.
- **B** torus — curved topology, geodesic transport and angular continuity.
- **C** complex rock/Perlin terrain box — high curvature irregular surface.
- **D** recursive composite SDF CSG — smooth union/subtraction/intersection,
  thin capsule and cave overhang.
- **E** wide wavy terrain slab — 16 m tiles across chunk/LoD boundaries.

All five objects share one material (`Triplanar` per-vertex mode); the default
material 7 (`Rough_rock_021`) is organic/natural and therefore uses per-material
SDF Surface-Following unless overridden. Set
`VULKAN_TEST_MATERIAL_BASE=6` to use the checkerboard-like
`Linoleum_Floor_001` source material for continuity checks. The benchmark
harness sets `VULKAN_SURFACE_MAPPING_MODE=triplanar|sdf|spline`, which switches
every material to inherit the global selector so all three modes can be
compared on the same geometry/material. The scene camera looks at the objects
from `(0, 175, 480)`.

## Diagnostics

New canonical debug IDs (appended after 0–79; mirror in
`DebugModes.glsl` / `DebugMode.hpp`) and the mapping widget shortcut:

| ID | Name | Shows |
|---|---|---|
| 80 | Mapping Checkerboard (UV) | 1 m world-metre checkerboard of the generated UV; magenta in invalid regions. |
| 81 | Mapping UV Density | screen-space derivative density heatmap. |
| 82–84 | Mapping Tangent / Bitangent / Normal | world-space mapping frame encoded as RGB. |
| 85 | Mapping Seeds | hash color per nearest seed + seed position marker. |
| 86 | Mapping Chart Origins | hash color per winning chart + chart origin marker. |
| 87 | Mapping Chart Boundaries | `r / validityRadius` contour near chart edges. |
| 88 | Mapping Chart Overlap | number of valid blended chart candidates. |
| 89 | Mapping Chart IDs | stable hash color per winning chart id. |
| 90 | Mapping Invalid Regions | green valid, red invalid/no patch. |
| 91 | Mapping Fallback Regions | dark valid, yellow Triplanar fallback. |
| 92 | Mapping Step Count | geodesic walk / inverse iteration heat. |
| 93 | Mapping Curvature | SDF directional curvature estimate heat. |
| 94 | Mapping UV Distortion | UV Jacobian anisotropy / distortion heat. |

The mapping debug views describe the dominant corner's effective material
mode. The Settings widget also reports the global default and per-material
requested SDF/Spline flags, active/valid/invalid seed/chart counts,
accepted/rejected candidates, full/incremental build counts, CPU SDF
evaluations, preprocessing ms (last/average), GPU buffer memory and optional
GPU counters: SDF evaluations, walk steps, seed candidates, walk failures,
chart evaluations, inverse iterations/valid inverses, valid/invalid/fallback
hits, overlap candidates, chart rejects, texture fetches and walk failure
breakdowns (started, init SDF failures, step SDF failures, non-finite, sharp
normal, max-walk and convergence failures).

## CPU tests

`scripts/test_surface_mapping.sh` builds and runs
`tests/surface_mapping_test.cpp` without a Vulkan device. It checks minimal
rotation/parallel transport (including antipodal safety), periodic tridiagonal
solves against dense matrix products, planar chart evaluation/derivatives and
bounded inverse recovery, out-of-domain rejection and overlapping chart UV
alignment.

## Benchmarks and validation

Measured with the debug build on an AMD Ryzen 9 6900HX / Radeon 680M
(RADV, LLVM 18.1.7, Linux 6.8), `VULKAN_SURFACE_MAPPING_SCENE=1` (the A–E
scene), `VULKAN_BENCH_REPORT=1`, 12 ready frames per timing row and
`VULKAN_SURFACE_MAPPING_STATS=0` (the optional atomic counters materially slow
the mapping shaders; counter runs turn them on separately). The resolution is
the real swapchain client size (`1280x720` default; `1920x1080` via the
benchmark harness' fullscreen primary-monitor path). Build/preprocessing time
is the CPU worker generation time reported by the manager; the per-run GPU
counters are accumulated from the ready-frame window of the
`VULKAN_SURFACE_MAPPING_STATS=1` counter runs (720p).

| Resolution | Mode | GPU mean ms | CPU update / record ms | Build ms | Seeds / charts | Data + grid bytes | Valid / invalid / fallback hits | Invalid+fallback rate | GPU SDF evals | GPU walk steps / chart evals |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 1280×720 | Triplanar | 98.75 | 0.339 / 3.311 | 0 | 0 / 0 | 16 + 4 | n/a | n/a | 0 | 0 |
| 1280×720 | SDF Surface-Following | 147.70 | 0.553 / 3.788 | 971 (stats run 1018) | 995 / 0 | 175,120 + 6,552 | 617,512 / 2,014 / 2,014 | 0.33% | 27,622,106 | 25,882,536 / 0 |
| 1280×720 | Smoothed Geodesic Splines | 120.41 | 0.588 / 3.621 | 4,596–5,016 | 0 / 868 | 20,510,528 + 9,660 | 586,228 / 33,298 / 33,298 | 5.37% | 0 | 0 / 11,627,830 |
| 1920×1080 | Triplanar | 217.86 | 0.374 / 4.099 | 0 | 0 / 0 | 16 + 4 | n/a | n/a | 0 | 0 |
| 1920×1080 | SDF Surface-Following | 320.27 | 0.427 / 4.578 | 980 | 995 / 0 | 175,120 + 6,552 | not re-counted | — | — | — |
| 1920×1080 | Smoothed Geodesic Splines | not captured | — | — | 0 / 868 | 20,510,528 + 9,660 | not re-counted | — | — | — |

SDF counter run details (720p, 1-frame window): 1,654,488 walks started,
113,508 failures (56,878 sharp-normal, 28,204 max-walk, 28,426 convergence),
19,198,176 seed candidates, 145,610 CPU SDF evals during generation, 0 input
walk/step failures after the sibling-cell SDF fallback. Spline counter run
details (720p, 1-frame window): 1,751,936 valid inverses, 1,208,530 inverse
iterations, 2,315,804 overlap candidates, 563,868 chart rejects, 295,816 CPU
SDF evals during chart construction, 868/868 valid cached charts, 35,069
rejected chart candidates. Memory: SDF 175,120 B data + 6,552 B grid + 128 B
stats; Spline 20,510,528 B data (868 charts × 8 radial segments × 12 curves ×
16 `vec4` cells + headers) + 9,660 B grid + 128 B stats; Triplanar needs no
mapping data (16 B + 4 B dummy descriptors).

The 1920×1080 spline timing and the 1080p counter runs could not be captured
cleanly in this desktop session: the high-resolution swapchain path
intermittently stalls in the first frame during setup (the same fullscreen
window path was also affected on retry even for Triplanar), so no value is
reported instead of an estimate. Reproduce timings with:

```sh
RESOLUTIONS="1280x720 1920x1080" MODES="triplanar sdf spline" FRAMES=12 \
    scripts/bench_surface_mapping.sh
# counter run (single frame window, timing not meaningful with atomics):
OUT_DIR=logs/surface_mapping_bench_stats VULKAN_SURFACE_MAPPING_STATS=1 \
    RESOLUTIONS="1280x720" MODES="sdf spline" FRAMES=1 \
    scripts/bench_surface_mapping.sh
```

All logged runs were checked for `Validation Error`, `VUID-` and
`GPU-assisted validation` findings; the tested Triplanar, SDF, Spline,
material-picker (`VULKAN_TEST_MATERIAL_BASE=6`) and dynamic-snow
(`VULKAN_SNOW=1 VULKAN_SNOW_AMOUNT=1`) configurations produced no validation
errors. The dedicated checkerboard debug captures (view 80) showed continuous
mapped checker coordinates across the A–E scene with explicit magenta
invalid/fallback regions (SDF ~0.3% of visible hits; Spline concentrated on
the complex CSG/rock and sharp chart boundaries).

## Interaction with live 3D procedural materials

Procedural brushes (`brushIndex` MSB set) now evaluate their true volumetric
four-component 3D SDF material directly at a world-anchored isotropic tile
coordinate (`q = worldPos * worldUVScale`) in both the ray-march displacement
field and solid shading. That coordinate is inherently continuous across
octree cells and charts, so the per-material surface-mapping selectors remain
applied to loaded textures, dynamic snow, raster TES displacement helpers and
debug views without affecting the procedural 3D field. The baked procedural
slice maps still resolve through `BrushMap` as the preview/fallback when the
live 3D SDF path (`componentB.w`) or global displacement is disabled. The
`SurfaceMapping` cache resolves modes from the base material index (MSB
cleared), so procedural brushes keep their base material's default mode.
