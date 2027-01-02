#include "src/world/wildlife/pose/WildlifeGaitController.hpp"

#include <algorithm>
#include <cmath>

namespace {

struct Candidate {
    WildlifeGaitFamily family = WildlifeGaitFamily::Idle;
    std::uint8_t modeIndex = 255u;
    float weight = 0.0f;
};

float modeMembership(const WildlifeGaitMode& mode, float u, float blend) {
    const float s = std::clamp(mode.speedStartNorm, 0.0f, 1.0f);
    const float e = std::max(s, std::clamp(mode.speedEndNorm, 0.0f, 1.0f));
    const float width = std::max(0.01f, std::min(blend, 0.25f));
    const float lower = (s <= 1.0e-6f)
        ? 1.0f
        : WildlifeGaitController::smoothstep(s - width, s + width, u);
    const float upper = (e >= 1.0f - 1.0e-6f)
        ? 1.0f
        : (1.0f - WildlifeGaitController::smoothstep(e - width,
                                                     e + width, u));
    return std::clamp(lower * upper, 0.0f, 1.0f);
}

} // namespace

float WildlifeGaitController::smoothstep(float edge0, float edge1, float x) {
    if (!(edge1 > edge0)) return x >= edge1 ? 1.0f : 0.0f;
    const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float WildlifeGaitController::wrapPhaseFraction(float phaseRad) {
    if (!std::isfinite(phaseRad)) return 0.0f;
    const float f = phaseRad / kTwoPi;
    return f - std::floor(f);
}

WildlifeGaitSelection WildlifeGaitController::select(
    const WildlifePoseInput& input, const WildlifeSpeciesAnatomy& anatomy) {
    WildlifeGaitSelection sel;
    const WildlifeGaitProfile& profile = anatomy.gait;
    sel.phaseRad = std::isfinite(input.locomotionPhase)
        ? input.locomotionPhase : 0.0f;
    sel.cycleFraction = wrapPhaseFraction(sel.phaseRad);
    sel.speedNorm = std::clamp(input.speedNorm, 0.0f, 1.0f);
    sel.gaitStrength = std::clamp(input.gaitStrength, 0.0f, 1.0f);
    sel.moving = input.moving;
    sel.flightWeight = std::clamp(input.flightWeight, 0.0f, 1.0f);

    // Locate the explicit Flight mode if the species author provided one.
    for (std::uint8_t i = 0; i < profile.modeCount &&
                            i < kWildlifeMaxGaitModes; ++i) {
        if (profile.modes[i].family == WildlifeGaitFamily::Flight) {
            sel.flightModeIndex = i;
            break;
        }
    }

    Candidate candidates[10];
    int candidateCount = 0;

    const float groundShare =
        sel.moving ? (1.0f - sel.flightWeight) * sel.gaitStrength : 0.0f;
    if (groundShare > 1.0e-6f && profile.modeCount > 0u) {
        float raw[kWildlifeMaxGaitModes]{};
        float rawSum = 0.0f;
        for (std::uint8_t i = 0; i < profile.modeCount &&
                                i < kWildlifeMaxGaitModes; ++i) {
            const WildlifeGaitMode& mode = profile.modes[i];
            if (mode.family == WildlifeGaitFamily::Flight ||
                mode.family == WildlifeGaitFamily::Idle)
                continue;
            raw[i] = modeMembership(mode, sel.speedNorm,
                                    profile.transitionWidthNorm);
            rawSum += raw[i];
        }
        if (rawSum <= 1.0e-6f) {
            // Speed inside a narrow gap: select the nearest explicit mode
            // deterministically so movement never freezes.
            std::uint8_t nearest = 255u;
            float nearestDist = 1.0e9f;
            for (std::uint8_t i = 0; i < profile.modeCount &&
                                    i < kWildlifeMaxGaitModes; ++i) {
                const WildlifeGaitMode& mode = profile.modes[i];
                if (mode.family == WildlifeGaitFamily::Flight ||
                    mode.family == WildlifeGaitFamily::Idle)
                    continue;
                const float mid = 0.5f * (mode.speedStartNorm +
                                          mode.speedEndNorm);
                const float dist = std::fabs(sel.speedNorm - mid);
                if (dist < nearestDist) {
                    nearestDist = dist;
                    nearest = i;
                }
            }
            if (nearest != 255u) raw[nearest] = 1.0f;
            rawSum = 1.0f;
        }
        if (rawSum > 1.0e-6f) {
            for (std::uint8_t i = 0; i < profile.modeCount &&
                                    i < kWildlifeMaxGaitModes; ++i) {
                if (raw[i] <= 1.0e-6f) continue;
                Candidate c;
                c.family = profile.modes[i].family;
                c.modeIndex = i;
                c.weight = (raw[i] / rawSum) * groundShare;
                if (candidateCount < 10) candidates[candidateCount++] = c;
            }
        }
    } else if (groundShare > 1.0e-6f && profile.modeCount == 0u) {
        Candidate c;
        c.family = WildlifeGaitFamily::QuadrupedWalk;
        c.modeIndex = 255u;
        c.weight = groundShare;
        candidates[candidateCount++] = c;
    }

    if (sel.flightWeight > 1.0e-6f) {
        Candidate f;
        f.family = WildlifeGaitFamily::Flight;
        f.modeIndex = sel.flightModeIndex;
        f.weight = sel.flightWeight;
        candidates[candidateCount++] = f;
        sel.flightActive = true;
    }

    // Deterministic descending weight, then mode index (bounded insertion
    // sort; candidateCount <= kWildlifeMaxGaitModes + 1).
    for (int i = 1; i < candidateCount; ++i) {
        Candidate key = candidates[i];
        int j = i - 1;
        while (j >= 0 &&
               (candidates[j].weight < key.weight ||
                (candidates[j].weight == key.weight &&
                 candidates[j].modeIndex > key.modeIndex))) {
            candidates[j + 1] = candidates[j];
            --j;
        }
        candidates[j + 1] = key;
    }
    float totalWeight = 0.0f;
    std::uint8_t kept = 0u;
    for (int i = 0; i < candidateCount &&
                    kept < kWildlifePoseMaxActiveModes; ++i) {
        if (candidates[i].weight <= 1.0e-6f) continue;
        sel.families[kept] = candidates[i].family;
        sel.modeIndices[kept] = candidates[i].modeIndex;
        sel.weights[kept] = candidates[i].weight;
        totalWeight += candidates[i].weight;
        ++kept;
    }
    sel.activeModeCount = kept;
    sel.idleWeight = std::clamp(1.0f - totalWeight, 0.0f, 1.0f);
    if (kept == 0u) {
        sel.idleWeight = 1.0f;
        sel.flightActive = false;
    }
    return sel;
}
