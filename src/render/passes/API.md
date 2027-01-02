# `src/render/passes/` API

Public header contracts for this module. Include the owning header directly.

| Header | Public types / contract |
|---|---|
| `matrix/MatrixSphereRenderer.hpp` | `MatrixSphereRenderer` — Matrix sphere/rain/glyph-shadow/source-mask pass. See [`matrix/API.md`](matrix/API.md). |
| `volumetric/VolumetricSunlightRenderer.hpp` | `VolumetricSunlightRenderer` — shadow-aware volumetric sunlight pass, HDR history targets and 4-set pipeline layout. See [`volumetric/API.md`](volumetric/API.md). |


## `wildlife/` (Phase 15)

```cpp
class WildlifeRenderer {
public:
    struct Stats {
        uint32_t totalSnapshotAnimals, visibleAnimals, culledAnimals,
                 nearLodAnimals, midLodAnimals, farLodAnimals,
                 aggregateMarkers, bodyCount, updatedAnimals, reusedAnimals,
                 capSkippedAnimals, poseSolves; // Task 05 ground/contact/cache diagnostics see wildlife/API.md
    };
    void build(const WildlifeRenderSnapshot& snapshot,
               const std::vector<WildlifeSpeciesProfile>& profiles,
               const glm::mat4& viewProj, const glm::vec3& cameraPosition,
               std::vector<DynamicSdfBodyGpu>& outBodies,
               const std::vector<WildlifeSpeciesAnatomy>* anatomyOverrides = nullptr,
               const WildlifeGroundProvider* groundProvider = nullptr);
    const Stats& stats() const;
    void reset();
};
```

See [`wildlife/API.md`](wildlife/API.md).


## Phase 16 insect renderer additions

- `src/render/passes/insects/InsectRenderer.hpp`: `InsectRenderer::build()`,
  `stats()`, `reset()` with near/mid/far LOD, colony entrance/swarm markers,
  pose-cache reuse and `snapshot.maxRenderBodies()` enforcement.
