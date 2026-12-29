# `src/render/passes/insects/` API

```cpp
class InsectRenderer {
public:
    struct Stats {
        uint32_t totalSnapshotItems = 0u;
        uint32_t visibleItems = 0u;
        uint32_t culledItems = 0u;
        uint32_t nearLodItems = 0u;
        uint32_t midLodItems = 0u;
        uint32_t farLodItems = 0u;
        uint32_t colonyMarkers = 0u;
        uint32_t swarmMarkers = 0u;
        uint32_t bodyCount = 0u;
        uint32_t updatedItems = 0u;
        uint32_t reusedItems = 0u;
        uint32_t capSkippedItems = 0u;
    };

    void build(const InsectRenderSnapshot& snapshot,
               const std::vector<InvertebrateSpeciesProfile>& profiles,
               const glm::mat4& viewProj,
               const glm::vec3& cameraPosition,
               std::vector<DynamicSdfBodyGpu>& outBodies);

    const Stats& stats() const;
    void reset();
};
```

- `build()` clears `outBodies`, culls snapshot items against the view frustum,
  selects near/mid/far LOD by distance/render quality, sorts individuals before
  colony entrance and swarm/aggregate markers (distance then stable id), builds
  or reuses cached procedural `DynamicSdfBodyGpu` primitives, enforces
  `snapshot.maxRenderBodies()` and updates `stats()`.
- Bodies use `DynamicSdfBodyGpu::kCapsule`/`kEllipsoid` with finite
  position/rotation/bounds/shape/meta records.
- `reset()` clears the pose cache and statistics.
