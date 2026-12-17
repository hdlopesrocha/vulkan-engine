#pragma once

#include <cstdint>

// Authored quality tier for a studio texture definition.
enum class ProceduralTextureQualityTier : uint32_t {
    Draft = 0,
    Standard = 1,
    High = 2,
};

const char* proceduralTextureQualityTierName(ProceduralTextureQualityTier tier);
