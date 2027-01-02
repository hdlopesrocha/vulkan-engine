#include "src/world/wildlife/pose/WildlifePoseInput.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "src/world/wildlife/WildlifeBehavior.hpp"

namespace {

constexpr float kSdfNumericalEpsilon = 1.0e-4f;
constexpr float kMinRendererScale = 1.0e-3f;

float finiteOr(float value, float fallback) {
    return std::isfinite(value) ? value : fallback;
}

float safeDimension(float value) {
    return std::isfinite(value) && value > kSdfNumericalEpsilon
               ? value : kSdfNumericalEpsilon;
}

float safeScale(float scale) {
    if (!std::isfinite(scale)) return 1.0f;
    return std::max(kMinRendererScale, scale);
}

float smoothstep01(float edge0, float edge1, float x) {
    if (!(edge1 > edge0)) return x >= edge1 ? 1.0f : 0.0f;
    const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

} // namespace

WildlifePoseInput WildlifePoseInput::extract(
    const WildlifeRenderAnimal& animal, const WildlifeSpeciesProfile& profile,
    const WildlifeSpeciesAnatomy& anatomy, int lod) {
    WildlifePoseInput in;
    in.animalId = animal.id;
    in.speciesIndex = animal.speciesIndex;
    in.behavior = animal.behavior;
    in.activity = animal.activity;
    in.developmentalStage = animal.developmentalStage;
    in.lod = static_cast<std::uint8_t>(std::clamp(lod, 0, 2));

    in.scale = safeScale(animal.scale);
    in.bodyLengthMeters = safeDimension(profile.bodyLengthMeters) * in.scale;
    in.bodyHeightMeters = safeDimension(profile.bodyHeightMeters) * in.scale;
    in.position = animal.position;
    in.elevationMeters = finiteOr(animal.elevationMeters, 0.0f);
    glm::vec2 heading = animal.heading;
    if (!std::isfinite(heading.x) || !std::isfinite(heading.y) ||
        glm::length(heading) < 1.0e-5f)
        heading = glm::vec2(1.0f, 0.0f);
    in.heading = glm::normalize(heading);
    glm::vec3 up = animal.groundNormal;
    if (!std::isfinite(up.x) || !std::isfinite(up.y) || !std::isfinite(up.z) ||
        glm::length(up) < 1.0e-5f)
        up = glm::vec3(0.0f, 1.0f, 0.0f);
    in.groundNormal = glm::normalize(up);
    in.speedMps = std::max(0.0f, finiteOr(animal.speedMps, 0.0f));
    in.altitudeMeters = std::max(0.0f, finiteOr(animal.altitudeMeters, 0.0f));
    in.locomotionPhase = finiteOr(animal.locomotionPhase, 0.0f);
    in.walkSpeedMps = std::isfinite(profile.walkSpeedMps) &&
                              profile.walkSpeedMps > 0.01f
                          ? profile.walkSpeedMps : 0.8f;
    in.runSpeedMps = std::isfinite(profile.runSpeedMps) &&
                             profile.runSpeedMps > 0.01f
                         ? profile.runSpeedMps : 2.4f;
    in.maxSpeedMps = std::isfinite(profile.maxSpeedMps) &&
                             profile.maxSpeedMps > 0.01f
                         ? profile.maxSpeedMps : in.runSpeedMps;
    in.runSpeedMps = std::max(in.runSpeedMps, in.walkSpeedMps);
    in.maxSpeedMps = std::max(in.maxSpeedMps, in.runSpeedMps);

    in.canFly = profile.canFly;
    in.hasWings = profile.hasWings;
    in.hasTail = anatomy.tail.enabled;
    in.hasEars = anatomy.ears.enabled;

    const auto behavior = static_cast<WildlifeBehavior>(animal.behavior);
    in.resting = behavior == WildlifeBehavior::Resting ||
                 behavior == WildlifeBehavior::Sleeping;
    in.grazing = behavior == WildlifeBehavior::Grazing ||
                 behavior == WildlifeBehavior::Browsing ||
                 behavior == WildlifeBehavior::Drinking;
    in.alert = behavior == WildlifeBehavior::Escaping ||
               behavior == WildlifeBehavior::Hunting ||
               behavior == WildlifeBehavior::Stalking;
    in.escaping = behavior == WildlifeBehavior::Escaping;

    const bool flightEligible = profile.canFly && profile.hasWings;
    in.flying = flightEligible &&
                (in.altitudeMeters > 0.35f || in.escaping);
    if (flightEligible) {
        const float altitudeWeight =
            smoothstep01(0.05f, 0.35f, in.altitudeMeters);
        in.flightWeight = in.escaping ? 1.0f : altitudeWeight;
    } else {
        in.flightWeight = 0.0f;
    }

    in.speedNorm = std::clamp(in.speedMps / std::max(0.20f, in.runSpeedMps),
                              0.0f, 1.0f);
    in.moving = !in.resting && in.speedMps > 0.05f;
    in.gaitStrength = in.moving
        ? smoothstep01(0.02f, std::max(0.06f, in.walkSpeedMps), in.speedMps)
        : 0.0f;

    in.legacyResting = in.resting;
    in.legacyGrazing = in.grazing;
    in.legacyAlert = in.alert;
    in.legacyFlying = in.flying;
    in.legacyLocomotionPhase = in.locomotionPhase;
    const float stride = std::clamp(
        in.speedMps / std::max(0.2f, profile.runSpeedMps), 0.0f, 1.0f);
    in.legacyGaitAmplitude =
        (in.speedMps > 0.05f && !in.flying && !in.resting)
            ? (0.18f + 0.42f * stride) : 0.0f;

    in.deterministicSeed =
        animal.id ^ (animal.id >> 32u) ^
        (static_cast<std::uint64_t>(animal.speciesIndex) * 0x9E3779B97F4A7C15ull) ^
        0x57u;
    return in;
}
