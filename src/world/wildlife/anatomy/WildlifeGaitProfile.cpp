#include "src/world/wildlife/anatomy/WildlifeGaitProfile.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

constexpr float kPi = 3.14159265358979323846f;

float finiteOr(float value, float fallback) {
    return std::isfinite(value) ? value : fallback;
}

void clampFinite(float& value, float fallback, float lo, float hi) {
    value = std::clamp(finiteOr(value, fallback), lo, hi);
}

std::uint64_t hashCombine(std::uint64_t h, std::uint64_t v) {
    h ^= v + 0x9E3779B97F4A7C15ull + (h << 6u) + (h >> 2u);
    return h;
}

std::uint64_t hashBits(float value) {
    std::uint32_t bits = 0u;
    const float sanitized = std::isfinite(value) ? value : 0.0f;
    std::memcpy(&bits, &sanitized, sizeof(bits));
    return static_cast<std::uint64_t>(bits);
}

std::uint64_t hashFloat(std::uint64_t h, float value) {
    return hashCombine(h, hashBits(value));
}

WildlifeGaitMode defaultWalkMode() {
    WildlifeGaitMode mode;
    mode.family = WildlifeGaitFamily::QuadrupedWalk;
    mode.cycleSeconds = 1.0f;
    mode.speedStartNorm = 0.0f;
    mode.speedEndNorm = 1.0f;
    mode.limbPhaseRad = {{0.0f, kPi * 0.5f, 0.0f, 0.0f}};
    mode.stanceFraction = {{0.62f, 0.62f, 0.62f, 0.62f}};
    mode.strideScale = {{1.0f, 1.0f, 1.0f, 1.0f}};
    mode.liftScale = {{1.0f, 1.0f, 1.0f, 1.0f}};
    mode.sidePhaseRad = kPi;
    mode.footLiftNorm = 0.08f;
    mode.bodyBobNorm = 0.012f;
    mode.bodyBobFrequency = 2.0f;
    mode.headStabilisation = 0.65f;
    mode.tailAmpDeg = 5.0f;
    mode.tailLateralFraction = 0.35f;
    mode.earSecondaryDeg = 3.0f;
    return mode;
}

void sanitizeMode(WildlifeGaitMode& m) {
    const std::uint32_t family = static_cast<std::uint32_t>(m.family);
    if (family >= static_cast<std::uint32_t>(WildlifeGaitFamily::Count) ||
        m.family == WildlifeGaitFamily::Idle)
        m.family = WildlifeGaitFamily::QuadrupedWalk;
    clampFinite(m.cycleSeconds, 1.0f, 0.08f, 4.0f);
    clampFinite(m.speedStartNorm, 0.0f, 0.0f, 1.0f);
    clampFinite(m.speedEndNorm, 1.0f, 0.0f, 1.0f);
    if (m.speedEndNorm < m.speedStartNorm + 0.01f)
        m.speedEndNorm = std::min(1.0f, m.speedStartNorm + 0.01f);
    if (m.speedEndNorm <= m.speedStartNorm)
        m.speedStartNorm = std::max(0.0f, m.speedEndNorm - 0.01f);
    for (std::uint8_t p = 0; p < kWildlifeMaxLimbPairs; ++p) {
        clampFinite(m.limbPhaseRad[p], 0.0f, -12.5663706f, 12.5663706f);
        clampFinite(m.stanceFraction[p], 0.62f, 0.22f, 0.88f);
        clampFinite(m.strideScale[p], 1.0f, 0.0f, 3.0f);
        clampFinite(m.liftScale[p], 1.0f, 0.0f, 3.0f);
    }
    clampFinite(m.sidePhaseRad, kPi, -12.5663706f, 12.5663706f);
    clampFinite(m.footLiftNorm, 0.08f, 0.0f, 0.6f);
    clampFinite(m.footSwingPitchDeg, 10.0f, 0.0f, 60.0f);
    clampFinite(m.bodyBobNorm, 0.0f, 0.0f, 0.4f);
    clampFinite(m.bodyBobFrequency, 2.0f, 0.0f, 8.0f);
    clampFinite(m.bodyBobPhaseRad, 0.0f, -12.5663706f, 12.5663706f);
    clampFinite(m.bodyPitchAmpDeg, 0.0f, -45.0f, 45.0f);
    clampFinite(m.bodyPitchBaseDeg, 0.0f, -30.0f, 30.0f);
    clampFinite(m.bodyPitchPhaseRad, 0.0f, -12.5663706f, 12.5663706f);
    clampFinite(m.bodyRollAmpDeg, 0.0f, -35.0f, 35.0f);
    clampFinite(m.bodyRollPhaseRad, 0.0f, -12.5663706f, 12.5663706f);
    clampFinite(m.bodySwayLateralNorm, 0.0f, -0.4f, 0.4f);
    clampFinite(m.bodyCrouchNorm, 0.0f, 0.0f, 0.4f);
    clampFinite(m.bodyCrouchPulseNorm, 0.0f, 0.0f, 0.4f);
    clampFinite(m.shoulderDipDeg, 0.0f, -20.0f, 20.0f);
    clampFinite(m.undulationAmpNorm, 0.0f, 0.0f, 0.4f);
    clampFinite(m.undulationYawDeg, 0.0f, -30.0f, 30.0f);
    clampFinite(m.undulationPhaseLagRad, 0.7f, 0.0f, 6.2831853f);
    clampFinite(m.neckPitchAmpDeg, 0.0f, -45.0f, 45.0f);
    clampFinite(m.neckPitchBaseDeg, 0.0f, -45.0f, 45.0f);
    clampFinite(m.neckPitchPhaseRad, 0.0f, -12.5663706f, 12.5663706f);
    clampFinite(m.headStabilisation, 0.0f, 0.0f, 1.0f);
    clampFinite(m.headPitchAmpDeg, 0.0f, -35.0f, 35.0f);
    clampFinite(m.headPitchPhaseRad, 0.0f, -12.5663706f, 12.5663706f);
    clampFinite(m.headYawAmpDeg, 0.0f, -35.0f, 35.0f);
    clampFinite(m.tailAmpDeg, 0.0f, -60.0f, 60.0f);
    clampFinite(m.tailLateralFraction, 0.5f, 0.0f, 1.0f);
    clampFinite(m.tailDelayRad, 0.5f, 0.0f, 3.1415926f);
    clampFinite(m.tailDamping, 0.28f, 0.0f, 0.85f);
    clampFinite(m.earSecondaryDeg, 0.0f, 0.0f, 30.0f);
    clampFinite(m.antennaSecondaryDeg, 0.0f, 0.0f, 30.0f);
    clampFinite(m.abdomenSecondaryDeg, 0.0f, 0.0f, 20.0f);
    clampFinite(m.wingFlapAmpDeg, 0.0f, 0.0f, 85.0f);
    clampFinite(m.wingFrequencyScale, 2.0f, 0.25f, 8.0f);
    clampFinite(m.wingLagDeg, 0.0f, 0.0f, 45.0f);
    for (std::uint8_t w = 0; w < 2u; ++w) {
        clampFinite(m.wingPairPhaseRad[w], 0.0f, -12.5663706f, 12.5663706f);
        clampFinite(m.wingPairAmplitudeScale[w], 1.0f, 0.0f, 1.5f);
    }
    clampFinite(m.wingBaseElevationDeg, 0.0f, -45.0f, 45.0f);
    clampFinite(m.legTuckDeg, 0.0f, 0.0f, 120.0f);
}

} // namespace

void WildlifeGaitProfile::sanitize() {
    if (modeCount > kWildlifeMaxGaitModes) modeCount = kWildlifeMaxGaitModes;
    if (modeCount == 0u) {
        modes[0] = defaultWalkMode();
        modeCount = 1u;
    }
    for (std::uint8_t i = 0; i < modeCount; ++i)
        sanitizeMode(modes[i]);
    for (std::uint8_t i = modeCount; i < kWildlifeMaxGaitModes; ++i)
        modes[i] = WildlifeGaitMode{};
    clampFinite(transitionWidthNorm, 0.12f, 0.01f, 0.4f);
    clampFinite(bodyPitchLimitDeg, 18.0f, 1.0f, 45.0f);
    clampFinite(bodyRollLimitDeg, 18.0f, 1.0f, 45.0f);
    clampFinite(hipSwingLimitDeg, 55.0f, 5.0f, 110.0f);
    clampFinite(kneeMinInteriorDeg, 20.0f, 2.0f, 120.0f);
    clampFinite(kneeMaxInteriorDeg, 178.0f, 60.0f, 179.0f);
    if (kneeMinInteriorDeg >= kneeMaxInteriorDeg - 5.0f)
        kneeMinInteriorDeg = std::max(2.0f, kneeMaxInteriorDeg - 5.0f);
    clampFinite(ankleLimitDeg, 30.0f, 2.0f, 80.0f);
    clampFinite(neckLimitDeg, 35.0f, 5.0f, 75.0f);
    clampFinite(headPitchLimitDeg, 35.0f, 5.0f, 75.0f);
    clampFinite(headYawLimitDeg, 30.0f, 5.0f, 75.0f);
    clampFinite(headRollLimitDeg, 20.0f, 2.0f, 45.0f);
    clampFinite(tailBendLimitDeg, 24.0f, 2.0f, 60.0f);
    clampFinite(wingFlapLimitDeg, 70.0f, 5.0f, 110.0f);
    clampFinite(antennaLimitDeg, 25.0f, 1.0f, 60.0f);
}

std::uint64_t WildlifeGaitProfile::contentHash() const {
    std::uint64_t h = hashCombine(0u, modeCount);
    for (std::uint8_t i = 0; i < modeCount && i < kWildlifeMaxGaitModes; ++i) {
        const WildlifeGaitMode& m = modes[i];
        h = hashCombine(h, static_cast<std::uint64_t>(m.family));
        h = hashFloat(h, m.cycleSeconds);
        h = hashFloat(h, m.speedStartNorm);
        h = hashFloat(h, m.speedEndNorm);
        for (std::uint8_t p = 0; p < kWildlifeMaxLimbPairs; ++p) {
            h = hashFloat(h, m.limbPhaseRad[p]);
            h = hashFloat(h, m.stanceFraction[p]);
            h = hashFloat(h, m.strideScale[p]);
            h = hashFloat(h, m.liftScale[p]);
        }
        h = hashFloat(h, m.sidePhaseRad);
        h = hashFloat(h, m.footLiftNorm);
        h = hashFloat(h, m.footSwingPitchDeg);
        h = hashFloat(h, m.bodyBobNorm);
        h = hashFloat(h, m.bodyBobFrequency);
        h = hashFloat(h, m.bodyBobPhaseRad);
        h = hashFloat(h, m.bodyPitchAmpDeg);
        h = hashFloat(h, m.bodyPitchBaseDeg);
        h = hashFloat(h, m.bodyPitchPhaseRad);
        h = hashFloat(h, m.bodyRollAmpDeg);
        h = hashFloat(h, m.bodyRollPhaseRad);
        h = hashFloat(h, m.bodySwayLateralNorm);
        h = hashFloat(h, m.bodyCrouchNorm);
        h = hashFloat(h, m.bodyCrouchPulseNorm);
        h = hashFloat(h, m.shoulderDipDeg);
        h = hashFloat(h, m.undulationAmpNorm);
        h = hashFloat(h, m.undulationYawDeg);
        h = hashFloat(h, m.undulationPhaseLagRad);
        h = hashFloat(h, m.neckPitchAmpDeg);
        h = hashFloat(h, m.neckPitchBaseDeg);
        h = hashFloat(h, m.neckPitchPhaseRad);
        h = hashFloat(h, m.headStabilisation);
        h = hashFloat(h, m.headPitchAmpDeg);
        h = hashFloat(h, m.headPitchPhaseRad);
        h = hashFloat(h, m.headYawAmpDeg);
        h = hashFloat(h, m.tailAmpDeg);
        h = hashFloat(h, m.tailLateralFraction);
        h = hashFloat(h, m.tailDelayRad);
        h = hashFloat(h, m.tailDamping);
        h = hashFloat(h, m.earSecondaryDeg);
        h = hashFloat(h, m.antennaSecondaryDeg);
        h = hashFloat(h, m.abdomenSecondaryDeg);
        h = hashFloat(h, m.wingFlapAmpDeg);
        h = hashFloat(h, m.wingFrequencyScale);
        h = hashFloat(h, m.wingLagDeg);
        for (std::uint8_t w = 0; w < 2u; ++w) {
            h = hashFloat(h, m.wingPairPhaseRad[w]);
            h = hashFloat(h, m.wingPairAmplitudeScale[w]);
        }
        h = hashFloat(h, m.wingBaseElevationDeg);
        h = hashFloat(h, m.legTuckDeg);
    }
    h = hashFloat(h, transitionWidthNorm);
    h = hashFloat(h, bodyPitchLimitDeg);
    h = hashFloat(h, bodyRollLimitDeg);
    h = hashFloat(h, hipSwingLimitDeg);
    h = hashFloat(h, kneeMinInteriorDeg);
    h = hashFloat(h, kneeMaxInteriorDeg);
    h = hashFloat(h, ankleLimitDeg);
    h = hashFloat(h, neckLimitDeg);
    h = hashFloat(h, headPitchLimitDeg);
    h = hashFloat(h, headYawLimitDeg);
    h = hashFloat(h, headRollLimitDeg);
    h = hashFloat(h, tailBendLimitDeg);
    h = hashFloat(h, wingFlapLimitDeg);
    h = hashFloat(h, antennaLimitDeg);
    return h;
}
