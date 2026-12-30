#pragma once

#include <cstdint>
#include <string>

#include "src/core/character/CharacterRegion.hpp"

enum class SkinAppendageType : uint32_t {
    HairFollicle = 0,
    SebaceousGland,
    EccrineSweatGland,
    ApocrineSweatGland,
    NailBed,
    NailFold,
    Count
};

const char* skinAppendageTypeName(SkinAppendageType type);

// Regional skin appendage descriptor: distribution density, depth in dermis,
// size, orientation and hair-bearing status. It is the foundation for
// appendage geometry and future detailed hair/gland shading.
struct SkinAppendage {
    std::string id;
    std::string displayName;
    SkinAppendageType type = SkinAppendageType::HairFollicle;
    CharacterRegion region = CharacterRegion::Head;
    bool left = false;
    float densityPerCm2 = 10.0f;
    float depthMm = 1.0f;
    float sizeMm = 0.15f;
    float orientationDeg = 30.0f;
    bool hairBearing = true;
    std::string description;

    bool valid() const;
};
