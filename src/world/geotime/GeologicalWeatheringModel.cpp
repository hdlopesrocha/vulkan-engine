#include "src/world/geotime/GeologicalWeatheringModel.hpp"

#include <algorithm>
#include <cmath>

namespace {
float clamp01(float value) {
    return std::isfinite(value) ? std::clamp(value, 0.0f, 1.0f) : 0.0f;
}
} // namespace

float GeologicalWeatheringModel::weatheringPotential(
    const GeologicalRockProperties& rock, float fractureIntensity,
    float precipitation, float temperatureVariation, float wetDryCycles,
    float slope, float exposure) {
    const float fracture = clamp01(0.5f * rock.fractureDensity +
                                   0.5f * fractureIntensity);
    const float water = clamp01(precipitation);
    const float thermal = clamp01(temperatureVariation);
    const float cycles = clamp01(wetDryCycles);
    const float steep = clamp01(slope);
    const float exposed = clamp01(exposure);
    const float strengthFactor = 1.0f - 0.65f * clamp01(rock.rockStrength);
    const float susceptibility = clamp01(rock.weatheringSusceptibility);
    const float climate = 0.35f * water + 0.20f * thermal + 0.25f * cycles +
                          0.20f * steep;
    const float potential = susceptibility * strengthFactor *
                            (0.35f + 0.65f * fracture) *
                            (0.30f + 0.70f * climate) *
                            (0.55f + 0.45f * exposed);
    return clamp01(potential);
}

float GeologicalWeatheringModel::sedimentReleaseFraction(
    const GeologicalRockProperties& rock, float weathering) {
    const float w = clamp01(weathering);
    const float loose = clamp01(rock.sedimentCharacter);
    const float coarseOrFractured = clamp01(0.5f * rock.fractureDensity +
                                            0.5f * loose);
    return clamp01(w * (0.25f + 0.75f * coarseOrFractured));
}

float GeologicalWeatheringModel::soilFormationFraction(
    const GeologicalRockProperties& rock, float weathering,
    float waterRetention) {
    const float w = clamp01(weathering);
    const float retention = clamp01(waterRetention);
    const float porosity = clamp01(rock.porosity);
    return clamp01(w * (0.35f + 0.40f * retention + 0.25f * porosity));
}
