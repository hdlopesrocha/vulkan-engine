#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include <glm/glm.hpp>

#include "src/geometry/octree/raymarch/OctreeRaymarchTable.hpp"
#include "src/geometry/octree/raymarch/RaymarchDirtyRegion.hpp"
#include "src/world/vegetation/MaterialVegetationContext.hpp"

class MaterialVegetationContext;
class VegetationDensityField;
class LinearFeatureNetwork;
class EcosystemField;
class EcologicalRenderSnapshot;

namespace app {

// One immutable bucket payload, shared between the published snapshot and the
// worker's merge result via shared_ptr (no vector copies at publish time).
struct VegetationBucketData {
    std::vector<glm::vec3> positions;
    std::vector<glm::vec3> normals;
    std::vector<int> brushes;
    // Optional, parallel to positions, only populated when the Phase 3
    // environmental vegetation density field is enabled. Carries the expected
    // local vegetation density for the SDF grass patch density tiers.
    std::vector<float> densities;
};

struct VegetationBucket {
    uint64_t nid = 0;
    std::array<int32_t, 3> chunk{{0, 0, 0}};
    std::shared_ptr<const VegetationBucketData> data;
};

// Pure CPU sampler over the raymarch table. Produces a new immutable bucket set
// and the statistics logged by the host; no Vulkan or MyApp state is touched.
bool buildVegetationSamples(
    const OctreeRaymarchTable& table,
    const std::shared_ptr<const std::vector<VegetationBucket>>& previous,
    const RaymarchDirtyRegion& dirty, bool scoped,
    std::shared_ptr<const std::vector<VegetationBucket>>& bucketsOut,
    size_t& totalSamples, size_t& grassPatches, size_t& sampledPatches,
    size_t& dirtyBuckets, size_t& replacedBuckets, bool& reusedPrevious,
    const MaterialVegetationContext* vegetation,
    const VegetationDensityField* densityField = nullptr,
    const LinearFeatureNetwork* linearFeatures = nullptr,
    const EcosystemField* ecosystemField = nullptr,
    const EcologicalRenderSnapshot* ecologicalSnapshot = nullptr,
    const std::array<uint64_t, 2>* grassMaskOverride = nullptr,
    std::span<const uint32_t> extraGrassMaterials = {});

} // namespace app
