# Persistent global Earth representation and camera-driven terrain refinement

TASK 03 implements Earth as a persistent global planetary body with an
always-available complete spherical representation and progressive
camera-driven regional/local SDF octree refinement. It reuses the existing
`Octree`/`OctreeNode` payload format, SDF corner conventions, pure SDF noise,
`ChunkResidencyManager`/`ChunkStore`/`ChunkPager`/`OCTREE_GZIP`, Task 01
coordinate/frame/trajectory foundation, the existing octree raymarcher/shadows
and Animation Lab `.vkanim` infrastructure. It does not implement the complete
Moon-to-Earth cinematic, atmospheric entry or the final botanical destination.
The Earth geography is **deterministic procedural data** (a fictional
continental layout plus seeded noise), not a measured Earth dataset.

## Ownership and coordinates

- `EarthPlanetaryBody` (`src/world/planetary/`) owns the stable Earth body
  identity (`PlanetaryBodyId::Earth`, `persistentBodyId = "earth"`), the
  6,371,000 m reference radius (`kEarthPhysicalRadiusMeters`), planet-fixed
  physical coordinates (+Y spin axis, +X longitude 0, +Z longitude +90 deg,
  matching `PlanetaryGeodeticCoordinate`), independent body-fixed orientation,
  spin rotation state (`rotationAngleRad`, `rotationRateRadPerSec`, composed as
  `baseOrientation * Ry(angle + rate * t)`), astronomical centre, double
  precision rigid transforms and geodetic conversions. The Earth world id is
  `earth-body:Earth:terrain-v1:<seed>:<hash>` derived only from body identity
  and the deterministic terrain recipe.
- `EarthTerrainOctree` owns (or non-owningly wraps a live scene layer) one
  persistent Earth-local root cube:
  `[-8,388,608, +8,388,608]^3 m` (length 16,777,216 m = `2^24`, half extent
  `2^23`), chunk lattice cell 524,288 m (`2^19`, 512 km), `kMaxChunkLevel = 16`.
  The root is seeded with a finite positive empty sentinel field: initialization
  produces **one root node and zero surface/terrain chunks**. All octree nodes,
  SDF corners and chunk keys are Earth-fixed metres; astronomical centre,
  orientation and rotation never appear in terrain data.
- Updating `EarthPlanetaryBody`/`EarthTerrainOctree` orbital position,
  orientation or rotation state only updates the separate double-precision
  transform. It never resets, rebuilds, regenerates, re-evaluates or pages the
  global representation or octree: node pointers, `structureGeneration`, node
  fields and SDF content remain bit-identical. Moving the camera likewise
  keeps the Earth body/global representation and existing resident terrain;
  paging/eviction uses durable persisted chunks, never destruction on
  invisibility.

## Level-A global spherical representation

`EarthGlobalRepresentation` is the persistent Level-A representation,
independent of the octree, camera and residency:

- `sampleDirection(dir, computeNormal)` evaluates the exact
  `EarthTerrainSdf` at any direction (finite everywhere, stable outward normal
  from central differences with 8 m step at planetary scale, surface point,
  elevation, land/ocean flag, water depth, moisture and `EarthSurfaceClass`).
- `buildGlobalMap(width, height)` deterministically fills the compact
  equirectangular RGBA float map (default 512x256; test 256x128) from the exact
  field: `R = elevation metres`, `G = surface class id`, `B = water depth
  metres`, `A = moisture`. It records `EarthGlobalStats`: all-texels-finite,
  complete 360x180 coverage, land/ocean fractions, elevation/radius bounds,
  per-class counts and build time. The map is lightweight (2 MiB for 512x256
  RGBA32F on GPU) and rebuilt only when parameters change, never per camera or
  body transform.
- `EarthGlobeRenderer` (`src/render/passes/earth/`) renders the complete planet
  from that map in the existing solid color+depth scope through a full-screen
  analytic radial-graph ray march and existing lighting UBO values. Ocean
  classes below sea level are placed on the curved 6,371 km sea-level sphere;
  land follows the elevation field; normals come from the map gradient;
  material classes use the stable `EarthSurfaceClass` palette. Depth test
  `LESS` + depth write lets closer local refined octree/water terrain stay and
  fills every pixel without local chunks, so complete Earth is visible from
  space with **zero detailed terrain chunks**. No triangle mesh or flat disc /
  disconnected impostor is used. `EarthGlobeRenderer` is driven by the scene's
  global representation and only uploads the map when its revision/dimensions
  change.

## Deterministic procedural Earth terrain SDF

`EarthTerrainSdf` is a pure planet-fixed `SignedDistanceFunction` radial graph:

```
u = normalize(p),  f(p) = (|p| - R_earth - h(u)) / L
```

- **Continents/islands:** 14 deterministic compact spherical blob regions
  (`ContinentBlob`, fixed fictional/procedural layout) summed with two
  seed-offset low-frequency `stb_perlin_noise3` octaves; a smooth threshold
  defines the land mask and irregular coastlines.
- **Ocean floor:** shelf/slope/abyss depth from shore distance (20 m to
  ~8,400 m before scale) with two low-frequency ocean-noise octaves.
- **Plains/plateaus/valleys/mountains:** three base fBm octaves, smooth
  plateau mask (+1,400 m tablelands), ridged `(1-|n|)^2` mountains (three
  octaves masked by an orogeny field and land interior), valley channels,
  polar ice caps (+300 m), and seven seeded detail octaves down to ~22 km
  wavelength.
- **Rivers and lakes:** two smooth channel fields carved on land (river
  channels -130 m, lake basins -260 m) with land-interior masks.
- **Biomes/classes:** `Ocean`, `ShallowWater`, `Beach`, `Grassland`, `Forest`,
  `Desert`, `MountainRock`, `SnowIce`, `Plateau`, `River`, `Lake` derived from
  elevation, polar mask/moisture field and latitude. Land is `elevation >
  seaLevel`; coastlines follow the elevation field; rivers/lakes are water
  classes on land; ocean water depth is `-elevation`.
- **Lipschitz safety:** `buildNoiseAndSlopeBounds()` computes a conservative
  analytic slope bound from every noise octave (including ridged 2x and mask
  smoothstep derivatives), `L = sqrt(1 + maxSlope^2)` (default 1.263). Existing
  sphere tracing/octree half-diagonal pruning/corner interpolation remain
  valid; CPU tests check sampled scaled ratio <= 1.
- No Marching Cubes, Surface Nets, Dual Contouring, QEF or authoritative
  triangle mesh is generated or consulted.

## Global-to-local hierarchy and refinement

Four representation levels:

| Level | Implementation | Trigger / bounds |
|---|---|---|
| A Global | `EarthGlobalRepresentation` + `EarthGlobeRenderer` | always available immediately; complete spherical coverage with zero terrain chunks |
| B Regional | Earth octree regional patches (`regionalCellSizeMeters = 32,768 m`, radius 131,072 m) | camera altitude selecting Regional or visible/predicted regional regions |
| C Local | Earth octree local patches (`localCellSizeMeters = 2,048 m`, radius 16,384 m) | projected screen-space error selects Local |
| D Camera vicinity | Earth octree maximum patches (`maximumCellSizeMeters = 32 m`, radius 1,024 m) | near-camera projected error selects Maximum |

`EarthLodPolicy` maps Earth-fixed camera altitude above the actual terrain
surface, vertical FOV and viewport height to the finest tier whose projected
cell error `cell * focal / (altitude + cell)` is within its pixel budget, with
1.2 hysteresis against the previous tier. `EarthRefinementPlanner` builds a
bounded, strictly priority-ordered region list (`maxRegions = 8`):
1 `CurrentVicinity`, 2 `PredictedTrajectory` (Task 01 camera trajectory
samples transformed to Earth-fixed), 3 `VisibleRegion` (camera look ray / limb
direction), 4 `SeamNeighborhood` (four tangent-offset patches around the
current region). Each region keeps its own tier radius/cell so a predicted
near-surface target never requests a maximum-resolution field over a wide
patch. Total planned area is a tiny fraction of the sphere.

`EarthTerrainOctree::refineForCamera` applies regions through the existing
`Octree::apply` path with `EarthTerrainRegionSdf` (exact Earth SDF inside the
region sphere, `+INFINITY` outside) and `EarthReplaceSampledOperation` (write
finite shape values, keep existing values outside). `Octree::shape` has two
clipped-shape fixes: (1) an all-INFINITY seed cell that still intersects the
clipped shape checks `function.check()` instead of classifying Empty
immediately; (2) the finite empty-root sentinel path lets a regional sphere
descend through the huge root cube without generating whole-Earth surface
nodes. After each regional apply, `sanitizeAncestorFields()` resets every non-leaf
(ancestor/path) node field to a constant positive empty sentinel while keeping
its children; exact sampled Earth SDF corners exist only on the refined leaf
cells. This avoids mixed sentinel/exact trilinear ancestor surfaces that would
otherwise create false coarse geometry/z-fighting in the raymarcher and CPU
interpolation. The renderer receives the active refined region spheres (up to
8) in its UBO and suppresses compact global land fragments inside them (never
global ocean), so exact local octree terrain owns refined land without double
surfaces while the global sea-level sphere still covers local ocean-floor
terrain. Leaf cells at the tier cell size store exact Earth SDF corner values
(`sdf[8]`) with existing node fields (`brushIndex`, `hsv`, `blockId`, `bits`,
`lod`, `chunkLod`, `version`); existing leaf/parent nodes outside the region
are retained, and stationary camera/region is a deterministic no-op. Existing
resident nodes are never deleted because the camera moves away.

Continuity is structural: the global map/sample and octree corners sample the
same `EarthTerrainSdf`; tests verify local octree zero-surface radius and
normals converge to global samples, refined leaf corners equal exact SDF
values, material classification agrees, and global map/statistics stay
unchanged while local chunks generate. The GPU globe pass remains the stable
fallback under local terrain (or above it where local interpolation bulges);
no whole-planet fade is used.

## Camera and ray precision at planet-fixed scale

Earth scene cameras live in planet-fixed coordinates around 6.37e6 m. Two
float32 hazards are handled explicitly:

- `Camera::getViewMatrix()` builds the view basis directly from the stored
  orientation instead of `glm::lookAt(position, position + forward, up)`;
  adding `forward` to a 6.37e6 m position quantizes it to the float ULP and
  rotates the whole view. The direct basis keeps rotation exact and rounds only
  the translation dot products.
- The primary octree trace (`OctreeRaymarchTrace.frag`) reconstructs camera
  rays with its local `rmTraceCameraRayDirection(ndc)` helper from the rotation
  rows/scales of `ubo.viewProjection` instead of `inverse(viewProjection) *
  vec4(ndc, 1, 1)`. The inverse far-point subtraction cancels planet-scale
  translations in float32 (and returns NaN beyond the far-plane precision
  limit); the row-based basis matches the explicit Earth globe camera basis and
  stays exact from space to the 32 m maximum tier. The trace budget module
  (`RaymarchPrimary.glsl`) raises `RM_PRIMARY_MAX_STEPS` to 16384 (renderer
  `kPrimaryStepsMax/Default = 16384`) because a dense 32 m maximum-tier Earth
  patch exhausted the legacy 1024-step primary budget on grazing rays; the
  shading continuation keeps its legacy 1024 clamp. `SkyRendererFullscreen.vert`
  also reconstructs sky view directions from the same view-projection rows,
  removing banded sky rays at planet-fixed camera positions. The Earth globe
  shader keeps its own explicit camera basis/tan-half-FOV UBO fields. The
  shading passes (`OctreeRaymarchShade.frag` / `OctreeRaymarchWaterShade.frag`)
  still reconstruct the camera direction through `ubo.invViewProjection`; a
  future change should derive it from the stored hit record (`hitPos - camera`)
  and rebuild those shading pipelines when the RADV cold-compile environment is
  stable.

Refined Earth octree surface leaves are painted with existing
`SceneMaterialTable` indices selected from the shared deterministic
`EarthSurfaceClass` (grass/forest/sand/rock/snow/canyon) and neutral HSV
pigment `(0,0.5,0.5)`, so local detailed terrain keeps the loaded terrain
texture colours and the compact globe map's land-biome language; ancestor path
nodes get the same palette for hit-ring fallback, and ocean-floor leaves use the
submerged rock base under the global sea-level sphere. The globe shader adds a
small ocean-scatter term and brighter ocean classes so the curved sea reads as
blue from near-surface altitudes.

Known visual limits of the current implementation: local patches are clipped
to their refinement spheres, so the cartographic globe -> local handover shows
hard circular patch boundaries at regional/local altitudes; thin one-pixel
cell-boundary holes/seams can remain in extreme 32 m maximum-tier close-ups
(the primary trace now reaches almost all rays, but a few lattice-edge rays are
still lost); and the local shading pass has the inverse-matrix direction
limitation noted above. These are recorded as follow-up work rather than
claimed as seamless production LOD.

## Ocean and land

The global representation distinguishes ocean/shallow/land/river/lake classes
from the same elevation field. Global ocean uses the curved sea-level sphere
(cheap regardless of ocean-floor resolution); coastlines follow the elevation
zero crossing. Local octree terrain refines ocean floor/land wherever the
camera approaches (including underwater) while the GPU globe fallback skips
itself when the camera is below the global surface so local underwater detail
is visible. The existing procedural material palette/lighting and depth scope
are reused; no separate water engine is introduced.

## Residency, prediction and memory

`EarthChunkResidency` reuses the existing `ChunkResidencyManager`,
`ChunkStore`, `ChunkPager`, `ChunkOctreeAttachment` and exact `OCTREE_GZIP`
codec (no parallel manager/format):

- Manifest uses the Earth-stable `worldId`/`worldIdHash`,
  `chunkSize = 524,288 m`, `DyadicSubdivision` levels `0..16`, layer 0
  `earth-surface`. Keys are stable integer `(worldIdHash, layerId=0,
  gridX/Y/Z, chunkLevel)` under the Earth-fixed lattice.
- `discoverSurfaceChunks` and `registerNearbyChunks` find live surface chunks
  and persisted files around the camera sub-surface point without duplicate
  registration. `registerPredictedChunks` and
  `registerPredictedTrajectoryChunks` evaluate Task 01 trajectory samples in
  Earth-fixed coordinates and register persistent candidate chunks around
  predicted positions; `updateCamera(..., predicted)` prefetches them with
  `ChunkPriority::Prefetch`.
- Save/page-out/page-in use the existing asynchronous bounded pager and
  transactional detach/attach; restored chunks preserve identical node fields
  and versions (no regeneration). Reopening the store against the same Earth
  world id restores persisted chunks. `EarthQuiescenceGate` can refuse
  transitions while external consumers are active. Local refinement regions
  and the compact global map are far below the 32 GB RAM/shared GPU class
  envelope; tests measure concrete values.

## Scene, renderer and Animation Lab integration

- `assets/scenes/earth-global.vkscene` (`sceneType`/`sceneKind
  = "earth-global"`) drives `EarthGlobalScene`
  (`src/world/scenes/components/`): it reads terrain seed/relief/LOD/global
  map/residency config from `sceneConfiguration`, builds the persistent
  `EarthPlanetaryBody` and global map immediately, wraps the live opaque layer
  `Octree` non-owningly as `EarthTerrainOctree`, keeps zero terrain chunks for
  a global-tier camera, and refines regionally/locally on `CameraMovedEvent`
  through the existing post-frame event hook. `VULKAN_EARTH_SCENE=1` selects
  the scene; `VULKAN_EARTH_VIEW=space|globe|regional|local|surface|ocean|coast`
  frames its views.
- `MyApp` prepares `EarthGlobeRenderer` per frame from the active Earth
  scene's body/global representation/lighting UBO and records the globe pass
  in the existing solid shading command buffer after local octree shading;
  no new render pass stack or separate terrain renderer exists.
- `EarthBodyReference` is an optional top-level `.vkanim` block written only
  when enabled: body identity `earth`, persistent body id, 6,371 km radius,
  terrain seed/relief scales, LOD cell sizes/radii, refinement requirement flag,
  base orientation quaternion, rotation angle/rate, start and destination
  geodetic coordinates. Camera approach trajectory remains
  `AnimationSequence::planetaryTrajectory` (Task 01). Generated octree nodes,
  SDF arrays, global map pixels, GPU buffers, residency records and geometry
  keys are never serialized and are rejected on read. `.vkanim` stays
  byte-compatible when disabled. Plan/direct-seek evaluation is deterministic
  and order-independent.

## Validation and evidence

- `scripts/test_earth_global.sh` builds/runs `tests/earth_global_test.cpp`
  (CPU, no Vulkan device): deterministic procedural terrain features and
  Lipschitz bound; complete spherical global coverage/silhouette via CPU SDF
  ray casting; map stats/classes; geodetic/Cartesian and Task 01 frame
  transforms; rotation state; LOD policy tiers/hysteresis; planner priority
  ordering/bounds/predicted prefetch; root-only zero-chunk Earth octree;
  regional/local/maximum refinement/bounds/no-op/retention; global-to-local
  continuity/normals/exact leaf corners; planet transform invariance of
  global/octree data; real `ChunkResidencyManager` `OCTREE_GZIP`
  save/page-out/page-in/reopen/gate/budget and trajectory predictive
  registration; `EarthBodyReference`/`AnimationProject` round-trip,
  validation, forbidden-geometry rejection, direct seek vs sequential
  playback; measured CPU timings; mandatory final complete-Earth-with-zero-
  detailed-chunks check.
- `scripts/capture_earth_global.sh` performs Maximum graphics quality
  (`VULKAN_GRAPHICS_QUALITY=maximum`) headless Vulkan captures of the space,
  regional, local, surface and ocean views with validation-clean logs under
  `logs/earth-global-planetary-representation/`; the space capture asserts the
  scene reports zero terrain chunks and no octree initialization.
- `tests/animation_project_test.cpp` / `scripts/test_animation_studio.sh`
  cover the `.vkanim` Earth reference round-trip/content hash/tamper
  rejection.
- Implementation report:
  `docs/reports/earth_global_planetary_representation_implementation.tex`.

## Out of scope / limits

Earth spherical atmosphere, volumetric clouds, deterministic Earth weather
states and continuous atmospheric entry rendering are implemented by TASK 04
in the same `EarthGlobeRenderer`/`EarthGlobalScene` path (`src/world/planetary/
EarthAtmosphere*`, `EarthCloud*`, `EarthWeather*`;
`docs/specs/earth-atmosphere-volumetric-clouds.md`). The complete
Moon-to-Earth cinematic camera film, measured real-world Earth
geodata/coastlines, a whole-planet cube-sphere quadtree page forest, GPU-side
runtime terrain refinement scheduling (refinement planning/residency is
CPU-side integrated with the existing renderer upload path) and final
botanical destination are subsequent tasks / out of scope. The GPU globe uses Earth-local float
coordinates with CPU double physical transforms; the shader's global map is a
compact 512x256 representation whose gradient-based normals/detail are visual
fallbacks converging to the exact procedural field only at the octree/map
sampling scale.
