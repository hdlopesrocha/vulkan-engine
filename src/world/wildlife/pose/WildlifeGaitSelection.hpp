#pragma once

#include <array>
#include <cstdint>

#include "src/world/wildlife/anatomy/WildlifeGaitFamily.hpp"
#include "src/world/wildlife/pose/WildlifePoseLimits.hpp"

// Deterministic result of species gait selection: up to two active gait modes
// with normalized weights, the remaining idle/rest weight, flight blend weight
// and normalized phase. Computed purely from the snapshot-derived
// WildlifePoseInput and anatomy gait profile.
struct WildlifeGaitSelection {
    std::array<WildlifeGaitFamily, kWildlifePoseMaxActiveModes> families{{
        WildlifeGaitFamily::Idle, WildlifeGaitFamily::Idle}};
    // Index into anatomy.gait.modes; 255 selects the built-in fallback mode for
    // that family (used only when a custom anatomy has no matching mode).
    std::array<std::uint8_t, kWildlifePoseMaxActiveModes> modeIndices{{
        255u, 255u}};
    std::array<float, kWildlifePoseMaxActiveModes> weights{{0.0f, 0.0f}};
    std::uint8_t activeModeCount = 0u;
    float idleWeight = 1.0f;

    bool flightActive = false;
    std::uint8_t flightModeIndex = 255u;
    float flightWeight = 0.0f;

    float phaseRad = 0.0f;
    float cycleFraction = 0.0f;
    float speedNorm = 0.0f;
    float gaitStrength = 0.0f;
    bool moving = false;
};
