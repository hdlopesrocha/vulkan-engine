# Persistent lunar octree and navigable Moon surface

TASK 02 implements the Moon as a persistent, navigable, Moon-local SDF octree
surface on top of the existing octree, SDF, chunk-residency, persistence and
Animation Lab foundations. It does not implement Earth terrain, atmospheric
descent, a separate lunar renderer, triangle terrain or the complete
Moon-to-Earth cinematic journey.

## Ownership and coordinates

- `MoonTerrainOctree` belongs to the stable Moon body identity
  (`PlanetaryBodyId::Moon`, `kMoonPhysicalRadiusMeters = 1,737,400 m`), not to
  the camera, scene layer or Moon orbital position.
- The complete Moon volume is one octree root cube centred on the Moon-local
  origin: half extent `2,097,152 m` (`2^21`), length `4,194,304 m`, chunk
  lattice cell `262,144 m` (`256 km`). Root min/length are exact powers of two.
- All terrain, octree nodes, SDF corner values and chunk keys are expressed in
  Moon-fixed/local metres (`+Y` spin axis, `+X` longitude 0, `+Z` longitude
  +90 degrees, matching `PlanetaryGeodeticCoordinate`).
- Orbital/body state is a separate double-precision `CelestialBodyState`
  (astronomical centre and body-fixed-to-astronomical quaternion).
  `setBodyState`, `setOrbitalPosition` and `setOrientation` update only this
  transform. They never reset, rebuild, regenerate, re-evaluate or page the
  octree; node pointers, `structureGeneration`, node fields and SDF content are
  bit-identical before and after movement.
- `MoonTerrainOctree::worldId()` is derived only from Moon body identity and
  deterministic terrain parameters, so a chunk store remains valid across
  Moon movement and process restart.

## Lunar terrain SDF

`MoonTerrainSdf` is a pure `SignedDistanceFunction` over Moon-local space:

```
u = normalize(p)
h(u) = base(u) * (0.68 + 0.32 * highland(u)) + mareBias * mare(u)
     + ridged(u) * highland(u) + fine(u) + craters(u)
f(p) = (|p| - R_moon - h(u)) / L
```

- `base`/`fine`: deterministic seed-offset `stb_perlin_noise3` fBm octaves for
  maria/lowlands, highlands, broad roughness and fine-scale displacement down
  to hundreds-of-metres surface wavelengths. `ridged` uses
  `(1 - |n|)^2` mountain octaves in highland regions. `mare` is a smooth
  threshold of a low-frequency field producing low, smooth lunar maria.
- Craters: deterministic scale-class catalogue (large, medium, small) from a
  splitmix64 seed state. Each crater has a seed-based sphere direction, radius,
  bowl depth (`clamp(0.16 r, 20, 9000) m`), Gaussian raised rim
  (`clamp(0.22 depth, 8, 2400) m`) and `1.8 r` support radius. Placement
  rejects overlapping support discs, so at most one crater contributes at a
  point and the crater slope bound is exact rather than a worst-case sum.
- Lipschitz safety: `L = sqrt(1 + S^2) * 1.02`, where `S` is the conservative
  analytic slope bound from all Perlin/ridged octaves and the largest crater
  profile derivative (divided by `R_moon` for the radial graph). The returned
  field therefore satisfies `|grad f| <= 1`, preserving existing sphere tracing,
  octree half-diagonal pruning and trilinear interpolation. The zero set is
  unchanged by the positive scaling.
- No Marching Cubes, Surface Nets, Dual Contouring, QEF or generated triangle
  mesh is used or consulted. The octree stores only existing
  `OctreeNode`/`OctreeNodePayload` SDF corner values (`sdf[8]`) and existing
  material fields (`brushIndex`, `hsv`, `blockId`, `bits`, `lod`, `chunkLod`,
  `version`); brush index 8 is the lunar rock material.

## Progressive LOD and regional refinement

`MoonLodPolicy` selects one of four tiers from radial altitude above the
actual terrain direction, focal length (vertical FOV and viewport pixels) and
maximum projected cell pixel budgets, with a configurable hysteresis ratio:

| Tier | Default cell size | Refinement region radius | Purpose |
|---|---|---|---|
| `Global` | 131,072 m | whole Moon | always-present whole-Moon coarse representation |
| `Regional` | 32,768 m | 131,072 m | medium-resolution regional view |
| `Local` | 4,096 m | 16,384 m | high-resolution local area |
| `Maximum` | 32 m | 1,024 m | fine displacement near the camera |

The built-in `moon-terrain.vkscene` overrides the scene cells to Global 65,536 m and Local 2,048 m for visual framing; the table and CPU tests use the defaults.

Tier altitude thresholds solve `cell * focal / (altitude + cell) <=
maxProjectedPixels`. Hysteresis prevents boundary flicker; direct transitions
between tiers are allowed so a scene/camera can refine immediately.

`MoonTerrainOctree::refineForCamera(cameraMoonLocal, ...)` computes the actual
surface point below the camera and applies a clipped `MoonTerrainRegionSdf`
sphere through the existing `Octree::apply` path with a region-preserving
replace operation (`exact SDF where sampled, existing value otherwise`).
`Octree::shape` descends when a shape-centre sample is the `INFINITY` sentinel
and the shape's conservative `check(cube)` reports the cube not disjoint,
which lets a small region sphere refine inside the large Moon root. Solid
interior cells are preserved, surface cells are refined to the tier cell size
and nodes outside the region keep their existing values/identity. A stationary
camera and unchanged tier/region is a deterministic no-op. Refinement never
deletes the global representation, so the Moon cannot disappear.

## Residency, paging and memory

`MoonChunkResidency` reuses `ChunkResidencyManager`, `ChunkStore`, `ChunkPager`,
`ChunkOctreeAttachment` and the exact `OCTREE_GZIP` codec; it does not create a
parallel manager or format.

- The store manifest uses the Moon-stable `worldId`/`worldIdHash`, chord root
  cube, `chunkSize = 262,144 m`, `DyadicSubdivision` levels `0..12` and layer 0
  `lunar-surface`.
- A chunk key is the stable integer `(worldIdHash, layerId=0, gridX/Y/Z,
  chunkLevel)` under the Moon-local lattice. `discoverSurfaceChunks` finds
  existing surface chunk subtrees at the requested level sorted by camera
  distance; `registerNearbyChunks` also considers persisted files around the
  camera's sub-surface point (for chunks detached in an earlier session) and
  registers up to the requested count without duplicates.
- `updateCamera` refreshes distances, saves/page-outs distant clean chunks and
  requests nearby paged-out chunks with priorities, polling completions
  without blocking. Disk IO/compression runs on the existing bounded pager
  worker threads. `MoonQuiescenceGate` is the CPU external-consumer gate and
  can refuse transitions while preserving residency.
- A saved chunk becomes `CleanPersisted` `ExactOctree`; page-out detaches the
  chunk subtree transactionally (the persistent root and other nodes remain);
  page-in restores exact node fields and versions; duplicate page-in requests
  coalesce; reopening the store restores persisted chunks without
  regeneration.
- Constrained residency uses the existing `MemoryBudgetController`; local
  maximum-resolution refinement is bounded to a local sphere, never whole-Moon
  32 m resolution, and remains far below the 32 GB RAM class envelope.

## Renderer and Animation Lab integration

- `MoonTerrainScene` (`sceneKind = "moon-terrain"`) is a generic document
  component used by `assets/scenes/moon-terrain.vkscene`. It wraps the live
  opaque layer `Octree` non-owningly as the persistent lunar octree (no node
  copy), and refines on `CameraMovedEvent` through the existing post-frame
  event hook. The scene feeds the existing octree raymarch trace/shade pass,
  SDF shadows, lighting and material path; no separate lunar renderer exists.
  `VULKAN_MOON_SCENE=1` selects the scene and `VULKAN_MOON_VIEW=far|regional|
  local|surface` chooses its initial framing; `VULKAN_CAMERA` overrides.
- `LunarBodyReference` is an optional top-level `.vkanim` block written only
  when enabled: body identity `moon`, persistent body id, 1,737.4 km radius,
  terrain seed/crater counts/relief scales, LOD cell sizes and starting
  geodetic coordinate. Camera trajectory remains
  `AnimationSequence::planetaryTrajectory` (Task 01). Generated octree nodes,
  SDF arrays, chunk payloads and GPU buffers are never serialized; forbidden
  geometry keys are rejected on read. `.vkanim` stays byte-compatible when the
  block is disabled.

## Validation

- `scripts/test_moon_persistent_octree.sh` builds/runs
  `tests/lunar_octree_test.cpp` (no Vulkan device): SDF spherical/crater/
  determinism/Lipschitz checks, global root coverage, existing node fields,
  orbital-movement identity/content invariance over 12 orbital/orientation
  states, deterministic rebuild, four-tier progressive refinement/bounds/
  normal continuity/shared-idempotence/hysteresis/projected-error, real
  disk-backed save/page-out/paging-in/coalescing/reopen/priority/gate/budget
  residency using `ChunkResidencyManager`, Task 01 trajectory navigation from
  lunar surface to space without teleport, and `LunarBodyReference`
  serialization/forbidden-geometry rejection.
- `tests/animation_project_test.cpp` adds `lunarBody` `.vkanim` omission/
  round-trip/content-hash/validation/direct-seek checks.
- `scripts/capture_moon_octree.sh` performs Maximum-quality headless captures
  of the four view tiers with validation-clean logs under
  `logs/moon-persistent-octree/`.
- Implementation report: `docs/reports/moon_persistent_octree_implementation.tex`.

## Out of scope / limits

TASK 03 implements the persistent global Earth representation and its
procedural terrain refinement in `docs/specs/earth-global-planetary-representation.md`;
Earth spherical atmosphere/volumetric clouds (TASK 04, see `docs/specs/earth-atmosphere-volumetric-clouds.md`), complete orbiter/descent cinematic playback,
double-precision GPU camera-relative rendering of both bodies through a full
multi-body render graph, GPU-side paging/quiescence provider in the Moon scene,
and cube-sphere/quadtree global partition are not part of this task. The Moon
scene renders in Moon-local float coordinates inside the existing renderer;
CPU physical transforms and chunk keys remain double/Moon-local as specified.
