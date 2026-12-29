#include "src/geometry/clothing/GarmentClearanceReport.hpp"

#include <algorithm>
#include <limits>

float GarmentClearanceReport::regionClearance(GarmentBodyRegion region) const {
    const size_t index = static_cast<size_t>(region);
    if (index >= kGarmentBodyRegionCount) return 0.0f;
    return regionSamples[index] > 0u ? regionMinClearance[index]
                                     : std::numeric_limits<float>::quiet_NaN();
}

void GarmentClearanceReport::finalize() {
    valid = sampleCount > 0u;
    if (!valid) {
        minClearance = 0.0f;
        maxClearance = 0.0f;
        meanClearance = 0.0f;
        minFabricThickness = 0.0f;
        maxPenetration = 0.0f;
        penetrationCount = 0u;
        return;
    }
    for (size_t i = 0; i < kGarmentBodyRegionCount; ++i) {
        regionMaxPenetration[i] =
            regionSamples[i] > 0u
                ? std::max(0.0f, -regionMinClearance[i])
                : 0.0f;
    }
}
