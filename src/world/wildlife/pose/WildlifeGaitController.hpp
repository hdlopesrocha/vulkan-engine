#pragma once

#include "src/world/wildlife/anatomy/WildlifeSpeciesAnatomy.hpp"
#include "src/world/wildlife/pose/WildlifeGaitSelection.hpp"
#include "src/world/wildlife/pose/WildlifePoseInput.hpp"

// Deterministic species gait selector. Resolves the explicit gait profile
// modes and flight blend from snapshot-derived inputs with smooth speed
// transitions; it keeps no mutable state and never mutates anatomy data.
class WildlifeGaitController {
public:
    static constexpr float kPi = 3.14159265358979323846f;
    static constexpr float kTwoPi = 6.28318530717958647692f;

    static WildlifeGaitSelection select(const WildlifePoseInput& input,
                                        const WildlifeSpeciesAnatomy& anatomy);

    // Bounded smoothstep helper (0 below edge0, 1 above edge1).
    static float smoothstep(float edge0, float edge1, float x);
    static float wrapPhaseFraction(float phaseRad);
};
