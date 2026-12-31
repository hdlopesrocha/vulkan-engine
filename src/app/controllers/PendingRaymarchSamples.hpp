#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

#include "src/geometry/octree/raymarch/OctreeRaymarchTable.hpp"
#include "src/geometry/octree/raymarch/RaymarchDirtyRegion.hpp"
#include "src/app/controllers/VegetationSampler.hpp"
#include "src/world/ecosystem/EcosystemField.hpp"
#include "src/world/ecology/EcologicalRenderSnapshot.hpp"
#include "src/world/linear/LinearFeatureNetwork.hpp"
#include "src/world/vegetation/VegetationDensityField.hpp"

namespace app {

// An in-flight stage-2 sampling job: the table revision it samples, the
// previous immutable buckets to reuse outside the dirty region, and the dirty
// region itself. A newer table supersedes the pending job.
struct PendingRaymarchSamples {
    std::shared_ptr<const OctreeRaymarchTable> table;
    std::shared_ptr<const std::vector<VegetationBucket>> previous;
    std::shared_ptr<const VegetationDensityField> densityField;
    std::shared_ptr<const LinearFeatureNetwork> linearFeatures;
    std::shared_ptr<const EcosystemField> ecosystemField;
    std::shared_ptr<const EcologicalRenderSnapshot> ecologicalSnapshot;
    RaymarchDirtyRegion dirty;
    uint64_t generation = 0;
    bool scoped = false;
    // Optional per-scene grass mask override: the Football Stadium uses
    // dedicated material slots 199..252 outside the legacy terrain-mix mask
    // bits, so its sampler supplies zero legacy bits plus only the dedicated
    // stadium grass material bases (mapped from profile slots 143/144, i.e.
    // material bases 229/230). Other scenes keep the default
    // sceneGrassBrushMask().
    bool overrideGrassMask = false;
    std::array<uint64_t, 2> grassMask{{0u, 0u}};
    std::vector<uint32_t> extraGrassMaterials;
};

} // namespace app
