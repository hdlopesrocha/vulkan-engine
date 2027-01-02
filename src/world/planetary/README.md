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
  terrain/atmosphere and complete cinematic animation are not implemented here.
