#pragma once

#include <cstdint>

// Data-driven linear landscape feature classification. Geometry uses one curve
// and terrain-adaptation implementation; the type selects a style preset.
enum class LinearFeatureType : std::uint8_t {
    MainRoad = 0,
    SecondaryRoad,
    RuralRoad,
    WalkingPath,
    HikingTrail,
    DirtTrack,
    Count
};

const char* linearFeatureTypeName(LinearFeatureType type);
bool linearFeatureTypeIsRoad(LinearFeatureType type);
