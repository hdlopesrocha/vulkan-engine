#pragma once

#include <array>
#include <cstdint>

#include "src/world/wildlife/anatomy/WildlifeAnatomyLimits.hpp"
#include "src/world/wildlife/anatomy/WildlifeGaitMode.hpp"

// Explicit per-species gait profile stored in the anatomy schema. The profile
// declares the bounded gait modes and per-species joint/body rotation limits
// used by WildlifeGaitController and the procedural pose solver. It never
// mutates the rest anatomy descriptors and is hashed into contentHash().
inline constexpr std::uint8_t kWildlifeMaxGaitModes = 4u;

struct WildlifeGaitProfile {
    std::array<WildlifeGaitMode, kWildlifeMaxGaitModes> modes{};
    std::uint8_t modeCount = 0u;

    // Smooth speed transition band in normalized speed units.
    float transitionWidthNorm = 0.12f;

    // Per-species joint rotation limits (degrees) enforced by the solver.
    float bodyPitchLimitDeg = 18.0f;
    float bodyRollLimitDeg = 18.0f;
    float hipSwingLimitDeg = 55.0f;
    float kneeMinInteriorDeg = 20.0f;
    float kneeMaxInteriorDeg = 178.0f;
    float ankleLimitDeg = 30.0f;
    float neckLimitDeg = 35.0f;
    float headPitchLimitDeg = 35.0f;
    float headYawLimitDeg = 30.0f;
    float headRollLimitDeg = 20.0f;
    float tailBendLimitDeg = 24.0f;
    float wingFlapLimitDeg = 70.0f;
    float antennaLimitDeg = 25.0f;

    // Repair/clamp non-finite/out-of-range mode and limit values into a bounded
    // deterministic profile (fills a generic walk mode if modeCount is zero).
    void sanitize();

    // Explicit-field hash of every active mode and limit (no padding bytes).
    std::uint64_t contentHash() const;
};
