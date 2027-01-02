# `src/render/passes/wildlife/` API

```cpp
`Stats` additionally exposes Task 05 terrain diagnostics: `groundQueries`, `groundQuerySuccess`, `groundQueryFailures`, `duplicateGroundQueriesSaved`, `planarContacts`, `terrainContacts`, `midTangentContacts`, `invalidTargets`, `unreachableTargets`, `solverIterations`, `jointLimitClamps`, `jointLimitViolations`, `maxSegmentLengthError`, `contactChanges`, `cacheFastPathReuses`, `cachePoseHashReuses`, `cacheInvalidations`, `nearGroundQueries`, `midGroundQueries`, `farGroundQueries`, `aggregateGroundQueries`, `terrainContactAnimals`, `planarFallbackAnimals`, `groundProviderActive`.

class WildlifeRenderer {
public:
    struct Stats {
        uint32_t totalSnapshotAnimals = 0u;
        uint32_t visibleAnimals = 0u;
        uint32_t culledAnimals = 0u;
        uint32_t nearLodAnimals = 0u;
        uint32_t midLodAnimals = 0u;
        uint32_t farLodAnimals = 0u;
        uint32_t aggregateMarkers = 0u;
        uint32_t bodyCount = 0u;
        uint32_t updatedAnimals = 0u;
        uint32_t reusedAnimals = 0u;
        uint32_t capSkippedAnimals = 0u;
        uint32_t poseSolves = 0u; // actual procedural pose evaluations this frame
    };

    void build(const WildlifeRenderSnapshot& snapshot,
               const std::vector<WildlifeSpeciesProfile>& profiles,
               const glm::mat4& viewProj,
               const glm::vec3& cameraPosition,
               std::vector<DynamicSdfBodyGpu>& outBodies);

    // Resolves profile RGB palette slot with finite [0,1] sanitization.
    static glm::vec3 resolvePaletteColor(const WildlifeSpeciesProfile& profile,
                                         WildlifePaletteSlot slot);

    const Stats& stats() const;
    std::size_t bodyCacheCapacityBytes() const;
    std::size_t poseCacheEntryCount() const;
    void reset();
};
```

- `build()` clears `outBodies`, resolves effective species anatomy
  (`resolveWildlifeSpeciesAnatomy(profile, anatomyOverrides?[index]:nullptr)`
  including explicit profile flags and `contentHash()`), culls out-of-frustum
  animals, selects LOD by distance/render quality, sorts visible candidates
  (detailed before aggregate, then distance, then stable id), builds/reuses
  cached `DynamicSdfBodyGpu` primitive bodies through `WildlifeAnatomyBuilder`,
  respects `snapshot.maxRenderBodies()` and updates `stats()`. Optional
  `anatomyOverrides` is indexed like `profiles` and is intended for tests/
  tools: edits to anatomy fields invalidate cached bodies without changing
  animal/profile identity; profile flags are still applied.
- Task 04 pose pipeline per visible non-aggregate animal:
  `WildlifePoseInput::extract()` -> `WildlifeGaitController::select()` ->
  `WildlifePoseSolver::solve()` -> `WildlifeAnatomyBuilder::build()` with
  `context.articulatedPose` (inactive rest pose selects exact Task 03 legacy
  output). The pose cache stores both a raw snapshot-input signature fast path
  and the effective `poseSignature()` (shared world/profile/anatomy inputs +
  `WildlifeArticulatedPose::cacheHash()`); unchanged raw inputs reuse without a
  pose solve, changed raw inputs re-solve and reuse when the effective pose is
  unchanged. `poseSolves` counts actual solves; culled/capped/aggregate items
  are not solved. `bodyCacheCapacityBytes()` sums cached body-vector
  capacities; `poseCacheEntryCount()` reports cached animal entries.
- Bodies use `DynamicSdfBodyGpu::kCapsule`/`kEllipsoid` with finite
  position/rotation/bounds/shape/meta records. Wildlife palette records set
  `home = (rgb, 1.0)`, `meta.y = WildlifePaletteSlot`, and keep the profile
  neutral wildlife palette style `DynamicSdfBodyGpu::kWildlifePaletteStyle`
  (63) in `meta.z`; `hasWildlifePalette()` identifies them.
- Geometry is data-driven from `WildlifeSpeciesAnatomy`
  (`src/world/wildlife/anatomy/`); wing geometry is generated from `hasWings`
  (suppressed when false; folded/extended configs), flight pose/flap
  additionally requires `canFly` and altitude/escape state. Geometry uses
  normalized species-relative schema dimensions and only the `1e-4` numerical
  SDF floor; primitive AABBs use tight rotated ellipsoid support / capsule
  endpoint-sphere extents with a 2% relative and `1e-5 m` numerical safety pad.
- Reusable builder layer: see `anatomy/API.md`
  (`WildlifeAnatomyBuilder::build()` and per-feature operations,
  `WildlifeAnatomyBuildContext`, `WildlifeAnatomyBuildStats`).
- `reset()` clears the pose cache and statistics.
