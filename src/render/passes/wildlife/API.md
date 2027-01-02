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

- `build()` clears `outBodies`, culls out-of-frustum animals, selects LOD by
  distance/render quality, sorts visible candidates (detailed before aggregate,
  then distance, then stable id), builds/reuses cached procedural
  `DynamicSdfBodyGpu` primitive bodies, respects `snapshot.maxRenderBodies()`
  and updates `stats()`.
- Bodies use `DynamicSdfBodyGpu::kCapsule`/`kEllipsoid` with finite
  position/rotation/bounds/shape/meta records. Wildlife palette records set
  `home = (rgb, 1.0)`, `meta.y = WildlifePaletteSlot`, and keep the profile
  neutral wildlife palette style `DynamicSdfBodyGpu::kWildlifePaletteStyle`
  (63) in `meta.z`; `hasWildlifePalette()` identifies them.
- Wing geometry is generated from `hasWings`; flight pose/flap additionally
  requires `canFly` and altitude/escape state. Geometry uses species-relative
  dimensions and only the `1e-4` numerical SDF floor; AABBs include a 5%
  relative safety pad plus a small numerical pad.
- `reset()` clears the pose cache and statistics.
