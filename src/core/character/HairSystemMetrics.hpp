#pragma once

#include <cstdint>
#include <string>

#include <glm/glm.hpp>

// Derived readout metrics for the Human Character Studio Hair Editor and
// reports. Values are deterministic estimates from the authoring profile,
// never measured population statistics or runtime GPU queries.
struct HairSystemMetrics {
    uint32_t estimatedScalpStrands = 0u;
    uint32_t estimatedFacialStrands = 0u;
    uint32_t estimatedBodyStrands = 0u;
    uint32_t estimatedExistingGeometryStrands = 0u; // brows/lashes SDF
    uint32_t estimatedTotalStrands = 0u;
    float averageDiameterMicrometres = 0.0f;
    float averageLengthMm = 0.0f;
    float effectiveEumelanin = 0.0f;
    float effectivePheomelanin = 0.0f;
    float effectiveGreyFraction = 0.0f;
    glm::vec3 linearRgb{0.0f};
    glm::vec3 srgb{0.0f};
    uint32_t emittedStrandCount = 0u;
    uint32_t gpuStrandRecords = 0u;
    uint32_t gpuBvhNodeCount = 0u;
    uint32_t gpuWordCount = 0u;
    uint32_t gpuBytes = 0u;
    uint32_t gpuPeakCapacityStrands = 0u;
    uint32_t gpuPeakCapacityBytes = 0u;
    uint32_t currentLodLevel = 0u; // 0 near, 1 medium, 2 far (cap-only)
    std::string currentLodLabel = "near";
};
