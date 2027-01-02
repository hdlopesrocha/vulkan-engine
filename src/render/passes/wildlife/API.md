# `src/render/passes/wildlife/` API

```cpp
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
