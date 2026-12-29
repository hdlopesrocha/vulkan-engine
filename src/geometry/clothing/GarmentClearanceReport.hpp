#pragma once

#include <array>
#include <cstdint>

#include "src/core/clothing/GarmentBodyRegion.hpp"

// Deterministic fitting-time clearance report comparing a garment SDF against
// a body SDF along anatomical probe rays. Signed clearance is the gap between
// the body surface and the garment inner boundary (negative means
// penetration). Distinct from rendering offsets: gaps are geometric voids.
struct GarmentClearanceReport {
    bool valid = false;
    uint32_t sampleCount = 0u;
    uint32_t penetrationCount = 0u;
    float minClearance = 0.0f;
    float maxClearance = 0.0f;
    float meanClearance = 0.0f;
    float minFabricThickness = 0.0f;
    float maxPenetration = 0.0f;
    std::array<uint32_t, kGarmentBodyRegionCount> regionSamples{};
    std::array<float, kGarmentBodyRegionCount> regionMinClearance{};
    std::array<float, kGarmentBodyRegionCount> regionMaxPenetration{};

    bool hasPenetration() const { return penetrationCount > 0u; }
    float regionClearance(GarmentBodyRegion region) const;
    void finalize();
};
