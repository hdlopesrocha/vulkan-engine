# `src/world/wildlife/ground/`

Vulkan-free, read-only ground-query boundary for Task 05 terrain-conforming
wildlife locomotion. The pose solver depends only on
`WildlifeGroundProvider`; it never includes Octree, LocalScene, scene
ownership, renderer or Vulkan types. Provider adapters own or share immutable
backing data and never mutate terrain, octree topology, environment fields,
ecology or wildlife simulation state.

**API reference:** [API.md](API.md)  
**Pose integration:** [`../pose/README.md`](../pose/README.md)  
**Renderer integration:** [`../../../../render/passes/wildlife/README.md`](../../../../render/passes/wildlife/README.md)

## Files

| File | Role |
|---|---|
| `WildlifeGroundStatus.hpp` | Explicit query status enum (`Valid`, `InvalidQuery`, `OutOfBounds`, `NoSurface`, `InvalidSurface`, `Unavailable`) and stable names. Failed queries are never fabricated as valid results. |
| `WildlifeGroundSample.hpp` | World-space surface `position` (m), unit outward/upward `normal`, `status`, and `valid()` predicate. |
| `WildlifeGroundProviderKind.hpp` | Stable provider-kind diagnostic tag. |
| `WildlifeGroundProvider.hpp` | Pure virtual read-only provider contract: `sampleGround(worldX, worldZ)`, `revision()`, `surfaceIdentity()`, `kind()`, `name()`, `authoritative()`. |
| `WildlifeHeightFunctionGroundProvider.hpp/.cpp` | Adapter over an existing authoritative `HeightFunction` (`OpenWorldSurface`, `FibonacciTerrainSurface`, geological/erosion/road wrappers or analytic test heightfields). Uses `getHeightAt` plus central finite-difference normal and an optional map `BoundingBox`; rejects non-finite/out-of-bounds/degenerate results. |
| `WildlifeColumnGridGroundProvider.hpp/.cpp` | Adapter over the shared `TerrainColumnGrid` bilinear height grid (`heightAt` only; never mutates the grid). |
| `WildlifeSdfOctreeGroundProvider.hpp/.cpp` | Generic SDF octree adapter for arbitrary layers (not heightfield-only): scans downward inside the layer root cube under a per-query shared `treeMutex`, detects air→solid crossings (negative inside solid, positive outside), refines by bounded bisection, uses the trilinear gradient as outward normal, rejects ceilings/undersides and missing nodes, and returns steep wall normals as valid surface samples for the pose layer to classify untraversable. Holds a `shared_ptr<const Octree>` (no copy, no scene/Octree raw pointer) and never holds the lock across rendering or unrelated work. |
| `WildlifeTerrainShape.hpp` | Analytic diagnostic/test terrain families: flat, uphill, downhill, cross-slope, uneven, small step. |
| `WildlifeAnalyticTerrain.hpp/.cpp` | Deterministic analytic `HeightFunction` used by the Task 05 diagnostic validation scene (rendered through existing `HeightMap`/`HeightMapDistanceFunction` SDF) and CPU tests. Not a second production terrain generator. |
| `WildlifeTerrainPatchProvider.hpp/.cpp` | Immutable diagnostic/test provider exposing the six analytic patches at the exact scene layout; same formulas as the rendered SDF patches. Revision/surface identity support cache invalidation; invalid queries are explicit. |

## Contract and limits

- Successful `sampleGround(x, z)` returns `status=Valid`, finite world surface
  `position` and normalized world `normal`; arbitrary world X/Z is supported
  within the provider's documented domain. There is no shared-elevation or
  zero-normal assumption.
- Invalid/out-of-range/missing/steep data is explicit
  (`status != Valid`); steep surfaces may still return their true upward normal
  and are classified untraversable by the pose layer's cut-off
  (`normal.y >= 0.55`, about 56.6 degrees). Ceilings/undersides (downward
  normal) are not ground samples.
- `revision()` must change whenever the backing surface samples change;
  cache keys include both `surfaceIdentity()` and `revision()`.
- The Task 04 planar support-plane fallback is **not** a provider: when no
  provider is injected, the solver reports `planarContacts`/no
  `terrainContactActive` and never claims terrain-aware contact.
- Query cost: HeightFunction/analytic providers are O(1) per query (~0.3 µs in
  the Task 05 measurement host); SDF octree queries take a shared lock and
  perform bounded scan/refinement iterations, intended for non-heightfield or
  layer-owned surfaces rather than hot per-foot locomotion unless configured
  with a tight search range.
- Open World integration uses the authoritative final terrain height surface
  from `OpenWorldTerrain` (`SceneContentBuilder::terrainHeightSurface()`) and
  the map bounds of the shared `EnvironmentalField`. The provider does not
  silently read unrelated scene layers; runtime brush edits to an octree layer
  are not reflected by the height-surface provider (the explicit SDF adapter
  exists for layer/SDF surfaces and documents its resolution/search limits).
- Threading: all shipped providers are read-only and safe for concurrent
  constant calls (immutable shared data; the SDF adapter protects each query
  with one shared tree lock). The renderer remains single-threaded per build;
  providers never hold locks beyond a single query and never copy an octree.
