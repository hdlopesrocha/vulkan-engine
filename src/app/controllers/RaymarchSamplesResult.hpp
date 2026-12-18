#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "src/app/controllers/VegetationSampler.hpp"

namespace app {

// Stage-2 result: counts and the immutable bucket set produced from a published
// raymarch revision.
struct RaymarchSamplesResult {
    uint64_t generation = 0;
    double sampleMs = 0.0;
    size_t totalSamples = 0;
    size_t grassPatches = 0;
    size_t sampledPatches = 0;
    size_t dirtyBuckets = 0;
    size_t replacedBuckets = 0;
    size_t bucketCount = 0;
    bool reusedPrevious = false;
    std::shared_ptr<const std::vector<VegetationBucket>> buckets;
};

} // namespace app
