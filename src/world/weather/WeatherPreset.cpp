#include "src/world/weather/WeatherPreset.hpp"

#include <algorithm>

#include <glm/glm.hpp>

#include "src/world/weather/WeatherState.hpp"

namespace weather {
namespace {

// Weather modifiers are applied on top of the season palette. They only touch
// the sky/cloud/fog/water/wind response, so the season keeps ownership of the
// colour identity (sun tint, water tint, star brightness, ...).
struct PresetProfile {
    float cloudCoverage;  // multiplier on each tier
    float cloudDensity;   // multiplier on the global extinction
    float cloudExposure;  // cloud brightness
    float sunDim;         // multiplier on sun intensity
    float skyGrey;        // desaturate the day gradient toward its luminance
    float skyDarken;      // multiplier on the day gradient
    float fogScale;       // multiplier on both fog densities
    float windScale;      // multiplier on the fBm peak speed
    float starVisibility; // multiplier on star/Milky-Way radiance
    float waterDim;       // multiplier on the water tint + caustics
    glm::vec3 cloudTintMul;
    float snowAmountMul;        // multiplier on the season snow amount
    float snowTemperatureDelta; // air temperature offset (C)
    bool snowEnable;            // weather forces snow on even in a warm season
    float dustDensityMul;       // multiplier on the season dust density
    bool dustEnable;            // weather forces the ground dust layer on
};

constexpr PresetProfile kPresets[kPresetCount] = {
    // Clear - fewer clouds, brighter sun, drier air.
    {0.35f, 0.90f, 1.02f, 1.05f, 0.00f, 1.00f, 0.85f, 0.85f, 1.05f, 1.02f,
     {1.02f, 1.02f, 1.03f}, 1.00f, 1.0f, false, 0.50f, false},
    // Partly Cloudy - the authored baseline.
    {1.00f, 1.00f, 1.00f, 1.00f, 0.00f, 1.00f, 1.00f, 1.00f, 1.00f, 1.00f,
     {1.00f, 1.00f, 1.00f}, 1.00f, 0.0f, false, 1.00f, false},
    // Overcast - a closed grey deck, flat light, slightly breezy.
    {1.25f, 1.15f, 0.82f, 0.72f, 0.35f, 0.90f, 1.15f, 1.10f, 0.70f, 0.90f,
     {0.93f, 0.95f, 0.98f}, 1.00f, -1.0f, false, 0.90f, false},
    // Rain - thick low cloud, dark grey-blue, stronger wind and fog. Warm rain
    // melts most of the ground snow.
    {1.45f, 1.35f, 0.65f, 0.52f, 0.60f, 0.76f, 1.60f, 1.50f, 0.30f, 0.82f,
     {0.78f, 0.82f, 0.88f}, 0.30f, 8.0f, false, 0.70f, false},
    // Storm - the darkest deck, strongest wind and heavy haze. Dust is owned
    // by dry climates/events (Sahara/DustStorm); forcing a 45 m ground-dust
    // slab for every storm turned temperate lakes and forests into a sudden
    // opaque beige veil.
    {1.60f, 1.60f, 0.48f, 0.35f, 0.75f, 0.62f, 2.00f, 2.40f, 0.15f, 0.72f,
     {0.62f, 0.67f, 0.75f}, 0.60f, 2.0f, false, 1.10f, false},
    // Fog - clouds largely irrelevant, the height fog does the work.
    {1.10f, 1.00f, 0.92f, 0.82f, 0.55f, 0.94f, 6.00f, 0.40f, 0.50f, 0.95f,
     {0.92f, 0.94f, 0.97f}, 1.00f, 0.0f, false, 1.00f, false},
    // Snow - bright cold cloud, pale sky, crisp but hazy air. The large
    // negative temperature offset makes the preset snow even in a warm season.
    {1.35f, 1.10f, 1.05f, 0.62f, 0.45f, 0.97f, 1.80f, 1.30f, 0.60f, 0.90f,
     {1.04f, 1.06f, 1.09f}, 1.50f, -25.0f, true, 0.60f, false},
};

static_assert(sizeof(kPresets) / sizeof(kPresets[0]) == kPresetCount,
              "preset table must match Preset::Count");

glm::vec3 desaturate(const glm::vec3& color, float amount) {
    const float luma = glm::dot(color, glm::vec3(0.2126f, 0.7152f, 0.0722f));
    return glm::mix(color, glm::vec3(luma), std::clamp(amount, 0.0f, 1.0f));
}

} // namespace

void applyPreset(Preset value, State& s, float airTemperatureDeltaC) {
    const PresetProfile& p =
        kPresets[std::clamp(static_cast<int>(value), 0, kPresetCount - 1)];

    s.sunIntensity = std::max(s.sunIntensity * p.sunDim, 0.0f);
    s.skyHorizon = desaturate(s.skyHorizon, p.skyGrey) * p.skyDarken;
    s.skyZenith = desaturate(s.skyZenith, p.skyGrey) * p.skyDarken;
    s.night.horizon *= p.skyDarken;
    s.night.zenith *= p.skyDarken;
    s.stars.intensity = std::max(s.stars.intensity * p.starVisibility, 0.0f);
    s.stars.mapIntensity =
        std::max(s.stars.mapIntensity * p.starVisibility, 0.0f);
    // The aurora is a night-sky emitter like the stars: weather dims its
    // radiance with the same visibility but never toggles the authored enable.
    s.aurora.intensity = std::max(s.aurora.intensity * p.starVisibility, 0.0f);

    s.cloudTint = glm::max(s.cloudTint * p.cloudTintMul, glm::vec3(0.0f));
    s.cloudExposure = std::max(s.cloudExposure * p.cloudExposure, 0.0f);
    s.cloudDensityScale = std::max(s.cloudDensityScale * p.cloudDensity, 0.0f);
    s.lowCoverage = std::clamp(s.lowCoverage * p.cloudCoverage, 0.0f, 1.0f);
    s.midCoverage = std::clamp(s.midCoverage * p.cloudCoverage, 0.0f, 1.0f);
    s.highCoverage = std::clamp(s.highCoverage * p.cloudCoverage, 0.0f, 1.0f);

    s.fogColor = desaturate(s.fogColor, p.skyGrey);
    s.fogDensity = std::max(s.fogDensity * p.fogScale, 0.0f);
    s.fogDistanceDensity = std::max(s.fogDistanceDensity * p.fogScale, 0.0f);

    s.waterTint = glm::max(s.waterTint * p.waterDim, glm::vec3(0.0f));
    s.causticTint = glm::max(s.causticTint * p.sunDim, glm::vec3(0.0f));

    s.snow.enabled = s.snow.enabled || p.snowEnable;
    s.snow.amount = std::max(s.snow.amount * p.snowAmountMul, 0.0f);
    // The Snow preset must work even in a season whose base amount fades to
    // zero (Summer); give it a real accumulation.
    if (p.snowEnable) s.snow.amount = std::max(s.snow.amount, 1.0f);
    s.snow.temperatureC += p.snowTemperatureDelta + airTemperatureDeltaC;

    s.dust.enabled = s.dust.enabled || p.dustEnable;
    s.dust.density = std::max(s.dust.density * p.dustDensityMul, 0.0f);
    // Storm/Fog must produce visible dust even when the season base density
    // is zero; lift it to the authored baseline like the Snow preset.
    if (p.dustEnable && s.dust.density <= 0.0f) s.dust.density = 0.35f;

    s.windAmplitude = std::max(s.windAmplitude * p.windScale, 0.0f);
}

} // namespace weather
