#pragma once

#include <cstdint>
#include <string>

#include "src/geometry/procedural/ProceduralTextureQualityTier.hpp"

// Quality and validation summary attached to every studio texture definition.
struct ProceduralTextureQualityInfo {
    ProceduralTextureQualityTier tier = ProceduralTextureQualityTier::Standard;
    uint32_t targetResolution = 1024u;
    uint32_t minResolution = 256u;
    uint32_t graphNodeBudget = 24u;
    uint32_t graphNodeCount = 0u;
    uint32_t geometryNodes = 0u;
    uint32_t noiseNodes = 0u;
    uint32_t csgNodes = 0u;
    uint32_t realismNodes = 0u;
    uint32_t materialNodes = 0u;
    uint32_t materialSlotsUsed = 0u;
    uint32_t mapCount = 5u;
    uint32_t mapAnomalyCount = 0u;
    uint32_t anomalyFlagCount = 0u;
    float authoringScore = 0.0f;
    float referenceMatchTarget = 0.85f;
    bool structurallyValid = false;
    bool complete = false;
    std::string validationSummary;
};
