#include "src/world/botanical/BotanicalWindField.hpp"

#include <algorithm>
#include <cmath>

namespace {

float smooth2(float x, float z, float seed) {
    return (
        0.55f * std::sin(x * 0.31f + z * 0.17f + seed) +
        0.30f * std::sin(x * 0.83f - z * 0.61f + seed * 2.1f) +
        0.15f * std::cos(x * 1.71f + z * 1.13f - seed * 0.7f));
}

} // namespace

BotanicalWindSample BotanicalWindField::sample(
    float x, float z, float time, const BotanicalWindSettings& settings,
    float extraCanopyCoverage, float terrainShelter) {
    BotanicalWindSample out;
    const float speedBase = std::max(0.0f, settings.speed);
    glm::vec2 dir = settings.direction;
    const float dlen = glm::length(dir);
    dir = dlen > 1e-5f ? dir / dlen : glm::vec2(1.0f, 0.0f);

    // Gust front travels along wind direction with a long wavelength; local
    // turbulence is layered on top with smooth spatial coherence.
    const float frontPhase = time * settings.gustFrequency * 6.2831853f -
                             (x * dir.x + z * dir.y) /
                                 std::max(0.1f, settings.gustWavelength) *
                                 6.2831853f;
    const float front = 0.5f + 0.5f * std::sin(frontPhase +
        smooth2(x * 0.05f, z * 0.05f, 1.3f) * 0.65f);
    const float pulse = front * front;
    const float gust = 0.55f + settings.gustStrength * pulse +
                       settings.stormFactor * 0.35f * pulse;
    const float t1 = smooth2(x * settings.turbulenceScale * 0.8f,
                             z * settings.turbulenceScale * 0.8f,
                             time * settings.frequency * 1.7f + 2.1f);
    const float t2 = smooth2(x * settings.turbulenceScale * 1.9f + 12.0f,
                             z * settings.turbulenceScale * 1.9f - 7.0f,
                             time * settings.frequency * 2.9f + 5.7f);
    const float turbulence = (t1 * 0.65f + t2 * 0.35f) * settings.turbulence;

    // Shelter from settings, local canopy, dense forest and terrain; combine
    // multiplicatively with bounded range so full shelter still leaves slight
    // air movement.
    const float canopy = std::clamp(settings.canopyCoverage +
                                        extraCanopyCoverage * 0.5f,
                                    0.0f, 1.0f);
    const float shelter = std::clamp(settings.shelter * 0.55f +
                                         canopy * 0.38f +
                                         std::clamp(terrainShelter, 0.0f, 1.0f) * 0.45f,
                                     0.0f, 0.92f);
    const float exposure = 1.0f - shelter;
    // Light rain/wetness slightly damps gusts while storm increases them.
    const float weatherDamping = 1.0f - 0.12f * settings.wetness;
    const float speed = std::max(0.0f, speedBase * gust * weatherDamping) *
                        (1.0f - shelter * 0.72f);
    const float directionWobble = (t1 * 0.22f + t2 * 0.10f) *
                                  std::min(1.0f, settings.turbulence);
    const float ca = std::cos(directionWobble);
    const float sa = std::sin(directionWobble);
    const glm::vec2 wd(dir.x * ca - dir.y * sa, dir.x * sa + dir.y * ca);
    const glm::vec3 lateral(-wd.y, 0.0f, wd.x);
    out.direction = wd;
    out.speed = speed;
    out.gust = gust;
    out.turbulence = turbulence * (1.0f - shelter * 0.5f);
    out.shelter = shelter;
    out.exposure = exposure;
    out.gustPhase = frontPhase;
    out.velocity = glm::vec3(wd.x, 0.0f, wd.y) * speed +
                   lateral * (turbulence * speedBase * 0.45f * exposure) +
                   glm::vec3(0.0f, 1.0f, 0.0f) *
                       (t2 * speedBase * 0.06f * exposure);
    return out;
}

BotanicalWindSample BotanicalWindField::sampleAt(
    const glm::vec3& position, float time, const BotanicalWindSettings& settings,
    float extraCanopyCoverage) {
    return sample(position.x, position.z, time, settings, extraCanopyCoverage, 0.0f);
}
