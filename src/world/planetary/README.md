# `src/world/planetary/`

Vulkan-free, Moon-centred domain layer built on the tier-0 planetary
coordinate frames and the existing `Octree`/`OctreeNode`, SDF, chunk storage,
residency manager and paging systems. It implements the persistent lunar
octree and navigable lunar surface for the Moon-to-Earth journey foundation:

- the complete Moon volume is one persistent Moon-local root cube
  (`[-2,097,152, +2,097,152]^3 m`, 4,194,304 m across, 262,144 m chunk lattice)
  owned by the stable Moon body identity;
- terrain is a deterministic pure SDF (no Marching Cubes, Surface Nets, Dual
  Contouring, QEF or authoritative triangle mesh) combining maria/highlands,
  ridged mountains, non-overlapping deterministic impact craters (bowls and
  raised rims), broad roughness and fine-scale displacement;
- camera-dependent progressive LOD refines only a bounded local region near
  the camera through the existing octree `apply` path, keeping the whole-Moon
  coarse representation at all times;
- orbital position and orientation are separate physical transforms; moving
  the Moon never resets, rebuilds, regenerates or pages the octree;
- existing `ChunkResidencyManager` provides camera-dependent registration,
  `OCTREE_GZIP` disk paging, detach/attach restoration and 32 GB-class memory
  budgeting for dyadic lunar chunks.

**API reference:** [API.md](API.md)
**Specification:** [`docs/specs/moon-persistent-octree.md`](../../../docs/specs/moon-persistent-octree.md)
**Implementation report:** [`docs/reports/moon_persistent_octree_implementation.tex`](../../../docs/reports/moon_persistent_octree_implementation.tex)


## Persistent global Earth representation (TASK 03)

The same folder implements the persistent global Earth planetary body and
camera-driven Earth terrain refinement:

- `EarthPlanetaryBody` / `EarthGlobalRepresentation`: stable Earth identity
  (`earth`), 6,371 km radius, planet-fixed coordinates, base orientation,
  spin rotation state, double astronomical transforms/geodetic conversions and
  the always-available Level-A global spherical representation (exact
  `EarthTerrainSdf` sampling + compact deterministic equirectangular RGBA float
  map: elevation, material class, water depth, moisture). The map is
  procedural geography, not measured data, and needs zero octree chunks.
- `EarthTerrainSdf`: deterministic 1-Lipschitz radial-graph procedural Earth
  SDF (continents/islands, ocean shelves/floors, plains, plateaus, valleys,
  ridged mountain ranges, polar ice, river channels, lake basins, fine detail)
  with `EarthSurfaceClass` land/ocean/biome classification and stable normals.
  No triangles/Marching Cubes/Surface Nets/Dual Contouring/QEF are used.
- `EarthTerrainOctree`: persistent Earth-fixed root cube (half extent 2^23 m,
  length 2^24 m, chunk lattice 524,288 m, max chunk level 16). Initialization
  seeds an empty finite root sentinel and generates **zero** surface/chunk
  nodes. `EarthRefinementPlanner`/`EarthLodPolicy`/`EarthRefinementRegion`
  schedule bounded priority-ordered patches (current camera vicinity,
  predicted trajectory, visible region, seam neighborhoods) at
  Global/Regional/Local/Maximum cells/radii; `refineForCamera`/
  `refineRegion` apply them through existing `Octree::apply` with
  `EarthTerrainRegionSdf`. Body orbital/orientation/rotation transforms never
  rebuild or invalidate octree/global data.
- `EarthChunkResidency`: existing `ChunkResidencyManager`/`ChunkStore`/
  `OCTREE_GZIP` reuse with Earth-stable manifest/layer `earth-surface`,
  camera registration, predictive Task-01 trajectory chunk registration and
  `ChunkPriority::Prefetch`, async save/page-out/page-in/reopen, quiescence
  gate and 32 GB-class memory budgeting.
- `EarthQuiescenceGate`: CPU external-consumer gate for Earth page-out.
- `EarthBodyReference` lives in `src/core/animation/` and persists only stable
  Earth identity/terrain/LOD/orientation-rotation/destination/refinement
  fields into `.vkanim` (never octree nodes, map pixels, chunks or GPU data).

| File | Purpose |
|---|---|
| `EarthSurfaceClass.hpp` | Stable ocean/shallow/beach/grassland/forest/desert/mountain-rock/snow-ice/plateau/river/lake material ids + names/water predicates. |
| `EarthSurfaceSample.hpp` | Deterministic planet-fixed sample (elevation, radius, point, normal, class, land/water, depth, moisture). |
| `EarthTerrainParameters.hpp/.cpp` | Validated procedural Earth recipe/global-map dimensions. |
| `EarthTerrainSdf.hpp/.cpp` | Deterministic 1-Lipschitz procedural Earth SDF, classification, normals and feature queries. |
| `EarthGlobalStats.hpp` | Global map coverage/classification/elevation/radius statistics. |
| `EarthGlobalRepresentation.hpp/.cpp` | Persistent Level-A exact sampling, deterministic global map, stats, stable recipe world id. |
| `EarthPlanetaryBody.hpp/.cpp` | Persistent Earth body identity, radius, double astronomical transform, geodetic conversions, orientation/rotation state and global representation. |
| `EarthTerrainRegionSdf.hpp/.cpp` | Spherical regional clip wrapper for Earth octree refinement. |
| `EarthLodTier.hpp`, `EarthLodSettings.hpp/.cpp`, `EarthLodPlan.hpp`, `EarthLodPolicy.hpp/.cpp` | Four-level Earth LOD tiers and screen-space-error/hysteresis policy. |
| `EarthRefinementPriority.hpp`, `EarthRefinementRegion.hpp`, `EarthRefinementStats.hpp`, `EarthRefinementPlanner.hpp/.cpp` | Deterministic bounded priority-ordered refinement region planner and stats. |
| `EarthTerrainOctree.hpp/.cpp` | Persistent Earth-fixed octree (zero-chunk root init, progressive refinement, SDF/surface queries, body transforms, stable world id). |
| `EarthQuiescenceGate.hpp/.cpp` | Earth CPU external-consumer quiescence gate. |
| `EarthChunkResidency.hpp/.cpp` | Camera/predictive Earth dyadic chunk registration, paging, restoration and memory-budget integration. |
| `EarthWeatherState.hpp/.cpp` | Eight deterministic Earth weather state ids, names, slugs and parser. |
| `EarthWeatherProfile.hpp/.cpp` | Continuous Earth weather modulation profiles and interpolation. |
| `EarthAtmosphereOverrides.hpp` | Scalar Animation Lab/headless Earth atmosphere/cloud overrides. |
| `EarthCloudLayerParameters.hpp` | Resolved spherical cloud layer parameter POD. |
| `EarthAtmosphereFrame.hpp/.cpp` | Deterministic renderer-ready Earth atmosphere/cloud frame builder from live WeatherSystem blocks and overrides. |
| `EarthAtmosphereModel.hpp/.cpp` | CPU double-precision spherical Earth atmosphere model (density, optical depth/transmittance, scattering, multiple scattering). |
| `EarthCloudModel.hpp/.cpp` | CPU deterministic spherical cloud layer/rotation/weather model. |

Specification: [`docs/specs/earth-global-planetary-representation.md`](../../../docs/specs/earth-global-planetary-representation.md)
Report: [`docs/reports/earth_global_planetary_representation_implementation.tex`](../../../docs/reports/earth_global_planetary_representation_implementation.tex)

## Earth spherical atmosphere, volumetric clouds and entry (TASK 04)

The same folder owns the deterministic, Vulkan-free Earth atmosphere and
cloud models plus the renderer-ready frame state:

- `EarthWeatherState` / `EarthWeatherProfile`: eight deterministic states
  (clear, thin, dense, storm, rain-bearing, haze, sunrise/sunset, night),
  names/slugs/parser and continuous profile interpolation; deterministic
  cloud/atmosphere/sun modulation, no generated volumes or caches.
- `EarthAtmosphereOverrides`: scalar Animation Lab/headless overrides
  (density, visibility, cloud coverage/altitude/density, Earth weather state).
- `EarthCloudLayerParameters`: resolved spherical cloud layer parameters
  (altitude, thickness, coverage, density, scale, wind, profile, extinction).
- `EarthAtmosphereFrame`: renderer-ready POD built from the live
  WeatherSystem-authored `AtmosphereSettings`/`CloudSettings` plus overrides;
  carries Rayleigh/Mie/ozone/haze coefficients, spherical geometry, cloud
  dynamics, deterministic step/octave budgets and a parameter hash. Nothing
  generated is serialized; GPU memory is only the existing map and three
  960 B UBO slots.
- `EarthAtmosphereModel`: double-precision CPU spherical atmosphere model
  (altitude density, Rayleigh/Mie/ozone/haze extinction, curved-shell view and
  sun optical depth/transmittance, single scattering + bounded multiple
  scattering, night blocking, sunrise reddening), test twin of
  `shaders/includes/weather/EarthAtmosphere.glsl`.
- `EarthCloudModel`: deterministic CPU spherical cloud model (seamless 3D
  noise in planet-fixed coordinates, three layer profiles, weather mod,
  Earth rotation inverse transform, optical depth / sun transmittance),
  test twin of `shaders/includes/weather/EarthClouds.glsl`.

See [`docs/specs/earth-atmosphere-volumetric-clouds.md`](../../../docs/specs/earth-atmosphere-volumetric-clouds.md)
and `scripts/test_earth_atmosphere_clouds.sh` /
`scripts/capture_earth_atmosphere_clouds.sh`.

## Contents

| File | Purpose |
|---|---|
| `MoonTerrainCrater.hpp` | Deterministic crater record (`direction`, `radiusMeters`, `depthMeters`, `rimHeightMeters`, support angular bound). |
| `MoonTerrainParameters.hpp/.cpp` | Validated deterministic terrain parameters (seed, 1737.4 km radius, three crater size classes, relief/roughness scales). |
| `MoonTerrainSdf.hpp/.cpp` | Pure Moon-local `SignedDistanceFunction`: deterministic crater catalogue + existing CPU Perlin/fBm relief, conservative 1-Lipschitz scaling, surface/elevation queries and bounding sphere. |
| `MoonTerrainRegionSdf.hpp/.cpp` | Spherical regional clip wrapper: exact lunar SDF inside a Moon-local sphere and `+INFINITY` outside so octree refinement stays local. |
| `MoonLodTier.hpp` | `Global`, `Regional`, `Local`, `Maximum` progressive representation tiers. |
| `MoonLodSettings.hpp/.cpp` | Validated cell sizes, region radii, screen-error budgets, FOV/viewport and hysteresis. |
| `MoonLodPlan.hpp` | Result of one LOD policy evaluation (tier, cell size, region sphere, altitude, projected pixel error). |
| `MoonLodPolicy.hpp/.cpp` | Pure deterministic distance + projected screen-space-error tier selection with hysteresis. |
| `MoonRefinementStats.hpp` | Per-refinement result (tier, refined flag, nodes/memory/structure generation before/after). |
| `MoonTerrainOctree.hpp/.cpp` | Persistent Moon-local octree: root/global initialization, `refineForCamera`, Moon-local SDF/surface queries, separate double-precision orbital/body transform, stable body world id, optional non-owning wrapper for the live scene layer octree. |
| `MoonQuiescenceGate.hpp/.cpp` | CPU-side non-blocking external-consumer quiescence gate for lunar chunk page-out (switchable allow/quiescent state for tests). |
| `MoonChunkResidency.hpp/.cpp` | Camera-dependent lunar chunk discovery/registration, distance touches, save/page-out/page-in waits and store reopen, integrating `ChunkResidencyManager` with Moon-stable `ChunkKey`/manifest identity. |
| `MoonToEarthJourney.hpp/.cpp` | Task 01 deterministic six-stage Moon-to-Earth coordinate/navigation fixture (unchanged, reused by navigation tests and the animation reference). |

## Behaviour and invariants

- **Moon-local only:** octree nodes and SDF corners never include the Moon's
  astronomical centre or orientation. `setBodyState`, `setOrbitalPosition` and
  `setOrientation` update only the separate `CelestialBodyState`/double rigid
  transform; `refineForCamera` takes a Moon-local camera position.
- **Existing node format:** every node is an existing `OctreeNode` payload
  preserving `sdf[8]`, `brushIndex`, `hsv`, `blockId`, `bits`, `lod`,
  `chunkLod` and `version`; `Octree::getSdfAt`/`getSdfAndGradient` triangulate
  the stored corners unchanged. Brush index 8 marks the lunar rock material.
- **Regional refinement:** `MoonTerrainRegionSdf` returns `+INFINITY` outside
  its sphere and uses the existing `Octree` quadtree/octant traversal; the
  octree applies the exact lunar SDF only inside the region with a
  region-preserving replace operation. The small `Octree::shape` fix lets a
  valid clipped shape descend through cubes whose centre is an infinite
  sentinel but whose bounding volume intersects the cube.
- **No whole-Moon maximum resolution:** default tiers refine global at
  131,072 m, regional at 32,768 m (131,072 m radius), local at 4,096 m
  (16,384 m radius) and maximum at 32 m (1,024 m radius). The built-in
  `moon-terrain.vkscene` raises scene Global to 65,536 m and Local to 2,048 m
  for visual framing; the measured CPU baseline uses the defaults. Measured default
  global init is ~8.9k nodes and max local refinement ~31.5k nodes (~3.1 MiB
  reserved), far below a whole-Moon 32 m field.
- **Residency reuse:** lunar chunks are dyadic cells under the Moon's stable
  `ChunkStoreManifest` (`worldId = moon-body:Moon:terrain-v1:<seed>:<hash>`),
  saved through the existing `ChunkPager`/`OCTREE_GZIP` codec and transactionally
  detached/attached by `ChunkOctreeAttachment`. Duplicate chunk loads coalesce
  in the existing manager; a disabled gate refuses page-out without losing
  residency. Restart/reopen discovers persisted files near the camera and
  restores exact node fields/versions.
- **Determinism and safety:** malformed terrain/LOD parameters fall back or
  reject with diagnostics; all SDF output is finite; the conservative
  Lipschitz divisor bounds `|∇f| <= 1`.
- **Limits:** the octree is a Moon-local single tree (not a cube-sphere page
  forest); the existing SDF renderer consumes the live scene layer in
  Moon-local floats, so the active scene capture demonstrates the octree
  through the real raymarcher/shadows, while full astronomical double-precision
  camera-relative rendering of both Earth and Moon is a later task. Earth
  terrain and its persistent global representation are implemented; Earth
  spherical atmosphere/volumetric clouds are added by TASK 04 (above), while
  the complete cinematic entry and final botanical destination remain TASK 05.
