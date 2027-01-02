#pragma once

#include <array>
#include <cstdint>

#include "src/world/wildlife/anatomy/WildlifeAnatomyLimits.hpp"
#include "src/world/wildlife/anatomy/WildlifeGaitFamily.hpp"

// One explicit species gait mode. Values are normalized/degrees/seconds so the
// pose solver scales them by the sanitized body length/height and never by an
// absolute species assumption. All arrays are fixed capacity.
struct WildlifeGaitMode {
    WildlifeGaitFamily family = WildlifeGaitFamily::QuadrupedWalk;
    float cycleSeconds = 1.0f;
    // Normalized speed range (speed / profile.runSpeedMps) used by the
    // controller's smooth gravity-free blend; ranges may overlap.
    float speedStartNorm = 0.0f;
    float speedEndNorm = 1.0f;

    // Limb swing/stance phase offsets per explicit limb pair and side.
    std::array<float, kWildlifeMaxLimbPairs> limbPhaseRad{{0.0f, 0.0f, 0.0f, 0.0f}};
    std::array<float, kWildlifeMaxLimbPairs> stanceFraction{{0.62f, 0.62f, 0.62f, 0.62f}};
    std::array<float, kWildlifeMaxLimbPairs> strideScale{{1.0f, 1.0f, 1.0f, 1.0f}};
    std::array<float, kWildlifeMaxLimbPairs> liftScale{{1.0f, 1.0f, 1.0f, 1.0f}};
    float sidePhaseRad = 3.14159265358979323846f;
    float footLiftNorm = 0.08f;      // fraction of body height H
    float footSwingPitchDeg = 10.0f;

    // Body/torso articulation.
    float bodyBobNorm = 0.0f;        // fraction of H
    float bodyBobFrequency = 2.0f;   // phase multiplier
    float bodyBobPhaseRad = 0.0f;
    float bodyPitchAmpDeg = 0.0f;
    float bodyPitchBaseDeg = 0.0f;
    float bodyPitchPhaseRad = 0.0f;
    float bodyRollAmpDeg = 0.0f;
    float bodyRollPhaseRad = 0.0f;
    float bodySwayLateralNorm = 0.0f; // fraction of L
    float bodyCrouchNorm = 0.0f;      // fraction of H
    float bodyCrouchPulseNorm = 0.0f; // fraction of H, once per cycle
    float shoulderDipDeg = 0.0f;      // front-torso mass response
    float undulationAmpNorm = 0.0f;   // lateral body wave, fraction of L
    float undulationYawDeg = 0.0f;
    float undulationPhaseLagRad = 0.7f;

    // Neck/head stabilisation and secondary appendages.
    float neckPitchAmpDeg = 0.0f;
    float neckPitchBaseDeg = 0.0f;
    float neckPitchPhaseRad = 0.0f;
    float headStabilisation = 0.0f;   // 0..1 counter body/neck motion
    float headPitchAmpDeg = 0.0f;
    float headPitchPhaseRad = 0.0f;
    float headYawAmpDeg = 0.0f;
    float tailAmpDeg = 0.0f;
    float tailLateralFraction = 0.5f; // 0 pitch wave, 1 lateral wave
    float tailDelayRad = 0.5f;
    float tailDamping = 0.28f;        // per-segment decay fraction
    float earSecondaryDeg = 0.0f;
    float antennaSecondaryDeg = 0.0f;
    float abdomenSecondaryDeg = 0.0f;

    // Wing articulation (Flight mode); folded walking wings stay on the body.
    float wingFlapAmpDeg = 0.0f;
    float wingFrequencyScale = 2.0f;
    float wingLagDeg = 0.0f;
    std::array<float, 2> wingPairPhaseRad{{0.0f, 0.0f}};
    std::array<float, 2> wingPairAmplitudeScale{{1.0f, 1.0f}};
    float wingBaseElevationDeg = 0.0f;
    float legTuckDeg = 0.0f;
};
