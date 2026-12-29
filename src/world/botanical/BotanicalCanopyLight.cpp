#include "src/world/botanical/BotanicalCanopyLight.hpp"

#include <algorithm>
#include <cmath>

float BotanicalCanopyLight::leafTransmissionFactor(float leafThickness,
                                                   float translucency,
                                                   float wetness) {
    const float thick = std::clamp(leafThickness, 0.0f, 1.0f);
    const float trans = std::clamp(translucency, 0.0f, 1.0f);
    const float wet = std::clamp(wetness, 0.0f, 1.0f);
    return std::clamp(trans * std::exp(-thick * 2.2f) * (1.0f - wet * 0.22f),
                      0.0f, 1.0f);
}

BotanicalCanopyLightResult BotanicalCanopyLight::evaluate(
    float canopyCoverage, float canopyDensity, float leafThickness,
    float shadeTolerance, float sunElevationDeg, float cloudCover,
    float seasonalDensity, float windTime, float windStrength) {
    BotanicalCanopyLightResult out;
    const float cover = std::clamp(canopyCoverage, 0.0f, 1.0f);
    const float density = std::clamp(canopyDensity, 0.0f, 1.0f);
    const float season = std::clamp(seasonalDensity, 0.0f, 1.2f);
    const float sunRad = glm::radians(std::clamp(sunElevationDeg, 0.0f, 90.0f));
    const float sunHeight = std::max(0.0f, std::sin(sunRad));
    const float cloud = std::clamp(cloudCover, 0.0f, 1.0f);
    const float opticalDepth = cover * density * season *
                               (0.9f + 0.7f * std::clamp(leafThickness, 0.0f, 1.0f));
    // Beer-Lambert-like interception with bounded optical depth.
    const float directTransmission = std::exp(-opticalDepth * 2.5f);
    const float diffuseTransmission = std::exp(-opticalDepth * 1.35f);
    const float clear = 1.0f - cloud * 0.80f;
    const float directBeam = sunHeight * clear;
    const float diffuseAmbient = (0.30f + 0.45f * sunHeight) * (1.0f - cloud * 0.35f);

    // Canopy gaps: deterministic spatially/time-varying openings; wind
    // shifts the light pattern coherently under the canopy.
    const float wind = std::clamp(windStrength, 0.0f, 1.0f);
    const float gapOsc = std::sin(windTime * 2.3f + cover * 5.1f) * 0.5f +
                         std::sin(windTime * 4.1f + density * 3.7f) * 0.25f;
    const float gaps = std::clamp(0.10f + (1.0f - cover) * 0.55f +
                                      gapOsc * 0.10f * (0.4f + wind),
                                  0.02f, 0.95f);
    const float directToGround = directTransmission * 0.65f + gaps * 0.35f;
    out.interception = std::clamp(1.0f - directTransmission * 0.7f -
                                      diffuseTransmission * 0.3f,
                                  0.0f, 1.0f);
    out.shadowFactor = std::clamp(out.interception *
                                      (0.65f + 0.35f * (1.0f - cloud)),
                                  0.0f, 1.0f);
    out.gapVariation = std::clamp(
        std::fabs(gapOsc) * (0.35f + 0.45f * cover) * (0.4f + 0.6f * wind),
        0.0f, 1.0f);
    out.directFraction = std::clamp(
        directBeam * directToGround /
            std::max(0.05f, directBeam * directToGround + diffuseAmbient *
                                                    diffuseTransmission),
        0.0f, 1.0f);
    out.diffuseFraction = 1.0f - out.directFraction;
    out.understoryLight = std::clamp(
        directBeam * directTransmission * 0.55f +
            diffuseAmbient * diffuseTransmission +
            0.10f * gaps + 0.20f * std::clamp(shadeTolerance, 0.0f, 1.0f) *
                                  (1.0f - directTransmission),
        0.0f, 1.5f);
    // Ground receives less than understory: extra herb/shrub layer loss.
    out.groundLight = std::clamp(
        out.understoryLight * (0.55f + 0.30f * gaps) +
            0.08f * (1.0f - cover),
        0.0f, 1.5f);
    out.ambientTint = glm::vec3(0.45f, 0.52f, 0.60f) *
                          (0.55f + 0.45f * diffuseAmbient) +
                      glm::vec3(0.08f, 0.07f, 0.04f) * directBeam * clear;
    out.transmittedTint = glm::vec3(0.26f, 0.40f, 0.14f) *
                          (0.55f + 0.45f * season) +
                          glm::vec3(0.18f, 0.13f, 0.04f) * (1.0f - season);
    return out;
}
