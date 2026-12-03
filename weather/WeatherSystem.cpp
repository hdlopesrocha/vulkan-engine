#include "WeatherSystem.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace weather {
namespace {

float mixf(float a, float b, float t) { return a + (b - a) * t; }
glm::vec3 mixv(const glm::vec3& a, const glm::vec3& b, float t) { return glm::mix(a, b, t); }
bool pick(bool a, bool b, float t) { return t < 0.5f ? a : b; }

// Ratio used by the water tint capture/write round trip. A zero base has no
// meaningful ratio; 1 keeps the authored value (0 * 1 == 0).
float safeRatio(float value, float base) {
    return base > 1.0e-6f ? value / base : 1.0f;
}

// Shortest-arc angle blend (degrees). Sun/moon azimuths may be authored in
// [-180,180] or [0,360]; interpolating the raw numbers could sweep the long
// way round, so unwrap the delta into (-180,180].
float lerpAngle(float from, float to, float t) {
    float delta = std::fmod(to - from, 360.0f);
    if (delta > 180.0f) delta -= 360.0f;
    if (delta < -180.0f) delta += 360.0f;
    return from + delta * t;
}

glm::vec3 desaturate(const glm::vec3& color, float amount) {
    const float luma = glm::dot(color, glm::vec3(0.2126f, 0.7152f, 0.0722f));
    return glm::mix(color, glm::vec3(luma), std::clamp(amount, 0.0f, 1.0f));
}

// Time-of-day profiles move the sun and tint its light. The base season
// palette supplies the colour identity; these are the diurnal multipliers on
// top of it.
struct TimeOfDayProfile {
    float azimuthDeg;
    float elevationDeg;  // above the horizon
    float warmth;        // additive sky warmth (sunset reddening)
    float sunScale;      // multiplier on the season sun intensity
    glm::vec3 sunTint;   // multiplier on the season sun colour
    float starVisibility;
};

constexpr TimeOfDayProfile kTimeOfDay[kTimeOfDayCount] = {
    // Dawn: low east sun, strong horizon warmth, stars still faintly visible.
    {90.0f, 3.0f, 0.55f, 0.85f, {1.00f, 0.72f, 0.48f}, 0.35f},
    // Morning: climbing east-southeast sun, almost neutral.
    {120.0f, 25.0f, 0.08f, 1.00f, {1.00f, 0.96f, 0.90f}, 0.0f},
    // Noon: high southern sun, maximum intensity.
    {180.0f, 72.0f, 0.00f, 1.05f, {1.00f, 1.00f, 1.00f}, 0.0f},
    // Afternoon: the engine's original default direction (225 deg, 35 deg).
    {225.0f, 35.0f, 0.00f, 1.00f, {1.00f, 1.00f, 1.00f}, 0.0f},
    // Sunset: low west sun, strongest warmth, twilight stars.
    {270.0f, 3.0f, 0.75f, 0.80f, {1.00f, 0.55f, 0.32f}, 0.40f},
    // Night: sun well below the horizon, cool moonlight, full star field.
    {300.0f, -35.0f, 0.00f, 0.08f, {0.55f, 0.68f, 1.00f}, 1.0f},
};

// Weather modifiers are applied on top of the season palette. They only
// touch the sky/cloud/fog/water/wind response, so the season keeps ownership
// of the colour identity (sun tint, water tint, star brightness, ...).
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
};

constexpr PresetProfile kPresets[kPresetCount] = {
    // Clear - fewer clouds, brighter sun, drier air.
    {0.35f, 0.90f, 1.02f, 1.05f, 0.00f, 1.00f, 0.85f, 0.85f, 1.05f, 1.02f,
     {1.02f, 1.02f, 1.03f}},
    // Partly Cloudy - the authored baseline.
    {1.00f, 1.00f, 1.00f, 1.00f, 0.00f, 1.00f, 1.00f, 1.00f, 1.00f, 1.00f,
     {1.00f, 1.00f, 1.00f}},
    // Overcast - a closed grey deck, flat light, slightly breezy.
    {1.25f, 1.15f, 0.82f, 0.72f, 0.35f, 0.90f, 1.15f, 1.10f, 0.70f, 0.90f,
     {0.93f, 0.95f, 0.98f}},
    // Rain - thick low cloud, dark grey-blue, stronger wind and fog.
    {1.45f, 1.35f, 0.65f, 0.52f, 0.60f, 0.76f, 1.60f, 1.50f, 0.30f, 0.82f,
     {0.78f, 0.82f, 0.88f}},
    // Storm - the darkest deck, strongest wind, heavy haze.
    {1.60f, 1.60f, 0.48f, 0.35f, 0.75f, 0.62f, 2.00f, 2.40f, 0.15f, 0.72f,
     {0.62f, 0.67f, 0.75f}},
    // Fog - clouds largely irrelevant, the height fog does the work.
    {1.10f, 1.00f, 0.92f, 0.82f, 0.55f, 0.94f, 6.00f, 0.40f, 0.50f, 0.95f,
     {0.92f, 0.94f, 0.97f}},
    // Snow - bright cold cloud, pale sky, crisp but hazy air.
    {1.35f, 1.10f, 1.05f, 0.62f, 0.45f, 0.97f, 1.80f, 1.30f, 0.60f, 0.90f,
     {1.04f, 1.06f, 1.09f}},
};

static_assert(sizeof(kTimeOfDay) / sizeof(kTimeOfDay[0]) == kTimeOfDayCount,
              "time-of-day table must match TimeOfDay::Count");
static_assert(sizeof(kPresets) / sizeof(kPresets[0]) == kPresetCount,
              "preset table must match Preset::Count");

} // namespace

State lerpState(const State& from, const State& to, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    State out;
    out.sunColor = mixv(from.sunColor, to.sunColor, t);
    out.sunIntensity = mixf(from.sunIntensity, to.sunIntensity, t);
    out.sunAzimuthDeg = lerpAngle(from.sunAzimuthDeg, to.sunAzimuthDeg, t);
    out.sunElevationDeg = mixf(from.sunElevationDeg, to.sunElevationDeg, t);

    out.skyHorizon = mixv(from.skyHorizon, to.skyHorizon, t);
    out.skyZenith = mixv(from.skyZenith, to.skyZenith, t);
    out.skyWarmth = mixf(from.skyWarmth, to.skyWarmth, t);
    out.skyExponent = mixf(from.skyExponent, to.skyExponent, t);
    out.sunFlare = mixf(from.sunFlare, to.sunFlare, t);

    out.nightHorizon = mixv(from.nightHorizon, to.nightHorizon, t);
    out.nightZenith = mixv(from.nightZenith, to.nightZenith, t);
    out.nightIntensity = mixf(from.nightIntensity, to.nightIntensity, t);
    out.starIntensity = mixf(from.starIntensity, to.starIntensity, t);
    out.starMapEnabled = pick(from.starMapEnabled, to.starMapEnabled, t);
    out.starMapIntensity = mixf(from.starMapIntensity, to.starMapIntensity, t);
    out.starMapTiltDeg = mixf(from.starMapTiltDeg, to.starMapTiltDeg, t);
    out.starMapYawDeg = mixf(from.starMapYawDeg, to.starMapYawDeg, t);

    out.moonEnabled = pick(from.moonEnabled, to.moonEnabled, t);
    out.moonAzimuthDeg = lerpAngle(from.moonAzimuthDeg, to.moonAzimuthDeg, t);
    out.moonElevationDeg = mixf(from.moonElevationDeg, to.moonElevationDeg, t);
    out.moonAngularDiameterDeg =
        mixf(from.moonAngularDiameterDeg, to.moonAngularDiameterDeg, t);
    out.moonBrightness = mixf(from.moonBrightness, to.moonBrightness, t);
    out.moonEarthshine = mixf(from.moonEarthshine, to.moonEarthshine, t);
    out.moonTint = mixv(from.moonTint, to.moonTint, t);

    out.cloudTint = mixv(from.cloudTint, to.cloudTint, t);
    out.cloudExposure = mixf(from.cloudExposure, to.cloudExposure, t);
    out.cloudDensityScale = mixf(from.cloudDensityScale, to.cloudDensityScale, t);
    out.lowCoverage = mixf(from.lowCoverage, to.lowCoverage, t);
    out.midCoverage = mixf(from.midCoverage, to.midCoverage, t);
    out.highCoverage = mixf(from.highCoverage, to.highCoverage, t);
    out.lowDensity = mixf(from.lowDensity, to.lowDensity, t);
    out.midDensity = mixf(from.midDensity, to.midDensity, t);
    out.highDensity = mixf(from.highDensity, to.highDensity, t);
    out.cloudShadowStrength =
        mixf(from.cloudShadowStrength, to.cloudShadowStrength, t);
    out.cloudSilverLining = mixf(from.cloudSilverLining, to.cloudSilverLining, t);
    out.cloudAmbientBoost = mixf(from.cloudAmbientBoost, to.cloudAmbientBoost, t);
    out.cloudSunForwardG = mixf(from.cloudSunForwardG, to.cloudSunForwardG, t);

    out.fogColor = mixv(from.fogColor, to.fogColor, t);
    out.fogDensity = mixf(from.fogDensity, to.fogDensity, t);
    out.fogDistanceDensity = mixf(from.fogDistanceDensity, to.fogDistanceDensity, t);
    out.scatteringScale = mixf(from.scatteringScale, to.scatteringScale, t);
    out.sunScattering = mixf(from.sunScattering, to.sunScattering, t);
    out.ambientTinting = mixf(from.ambientTinting, to.ambientTinting, t);

    out.waterTint = mixv(from.waterTint, to.waterTint, t);
    out.causticTint = mixv(from.causticTint, to.causticTint, t);
    out.waterReflectionScale =
        mixf(from.waterReflectionScale, to.waterReflectionScale, t);

    out.windAmplitude = mixf(from.windAmplitude, to.windAmplitude, t);
    out.windSpeed = mixf(from.windSpeed, to.windSpeed, t);
    return out;
}

WeatherSystem::WeatherSystem(Targets targets) { configure(std::move(targets)); }

void WeatherSystem::configure(Targets targets) {
    targets_ = std::move(targets);
    for (int i = 0; i < kSeasonCount; ++i) {
        seasons_[static_cast<size_t>(i)] = builtInSeason(static_cast<Season>(i));
    }
    // Remember each layer's authored water look. Weather drives a tint
    // relative to it, so extra demo/special water materials keep their
    // colour identity instead of being flattened to one global colour.
    waterBase_.clear();
    if (targets_.water) {
        waterBase_.reserve(targets_.water->size());
        for (const WaterSettings& water : *targets_.water) {
            waterBase_.push_back({water.waterColor, water.causticColor,
                                  water.reflectionStrength});
        }
    }
}

State WeatherSystem::builtInSeason(Season value) {
    State s;
    // Shared defaults come from State (they reproduce the engine's original
    // sky/cloud/water look). Only the season identity is overridden here, so
    // adjusting a season is a matter of editing the fields below.
    switch (value) {
    case Season::Spring:
        s.sunColor = glm::vec3(1.00f, 0.95f, 0.86f);
        s.sunIntensity = 1.00f;
        s.skyHorizon = glm::vec3(0.66f, 0.76f, 0.89f);
        s.skyZenith = glm::vec3(0.10f, 0.24f, 0.49f);
        s.skyWarmth = 0.15f;
        s.skyExponent = 1.05f;
        s.sunFlare = 1.00f;
        s.nightHorizon = glm::vec3(0.025f, 0.045f, 0.075f);
        s.nightZenith = glm::vec3(0.0f, 0.025f, 0.09f);
        s.starIntensity = 0.45f;
        s.cloudTint = glm::vec3(1.00f, 1.00f, 0.99f);
        s.fogColor = glm::vec3(0.66f, 0.74f, 0.84f);
        s.fogDensity = 5.0e-5f;
        s.fogDistanceDensity = 2.5e-6f;
        s.waterTint = glm::vec3(1.04f, 1.10f, 1.02f);
        s.causticTint = glm::vec3(0.95f, 1.00f, 0.98f);
        s.waterReflectionScale = 1.00f;
        s.windAmplitude = 14.0f;
        s.windSpeed = 0.80f;
        break;
    case Season::Summer:
        // The engine's original defaults, kept bit-identical so enabling the
        // weather system on a fresh scene changes nothing until a different
        // season/preset/time is selected.
        s.sunColor = glm::vec3(1.00f, 1.00f, 0.90f);
        s.sunIntensity = 1.00f;
        s.skyHorizon = glm::vec3(0.60f, 0.70f, 0.90f);
        s.skyZenith = glm::vec3(0.05f, 0.15f, 0.40f);
        s.skyWarmth = 0.00f;
        s.skyExponent = 1.00f;
        s.sunFlare = 1.00f;
        s.nightHorizon = glm::vec3(0.02f, 0.03f, 0.06f);
        s.nightZenith = glm::vec3(0.0f, 0.02f, 0.08f);
        s.starIntensity = 0.50f;
        s.cloudTint = glm::vec3(1.0f);
        s.fogColor = glm::vec3(0.62f, 0.70f, 0.82f);
        s.fogDensity = 4.0e-5f;
        s.fogDistanceDensity = 2.0e-6f;
        s.waterTint = glm::vec3(1.0f);
        s.causticTint = glm::vec3(1.0f);
        s.waterReflectionScale = 1.0f;
        s.windAmplitude = 16.0f;
        s.windSpeed = 0.75f;
        break;
    case Season::Autumn:
        s.sunColor = glm::vec3(1.00f, 0.82f, 0.58f);
        s.sunIntensity = 0.95f;
        s.skyHorizon = glm::vec3(0.78f, 0.63f, 0.46f);
        s.skyZenith = glm::vec3(0.14f, 0.26f, 0.45f);
        s.skyWarmth = 0.35f;
        s.skyExponent = 1.15f;
        s.sunFlare = 1.10f;
        s.nightHorizon = glm::vec3(0.045f, 0.035f, 0.030f);
        s.nightZenith = glm::vec3(0.005f, 0.020f, 0.050f);
        s.nightIntensity = 0.95f;
        s.starIntensity = 0.60f;
        s.starMapIntensity = 1.05f;
        s.moonTint = glm::vec3(1.00f, 0.96f, 0.90f);
        s.cloudTint = glm::vec3(1.00f, 0.94f, 0.84f);
        s.cloudExposure = 0.98f;
        s.fogColor = glm::vec3(0.72f, 0.62f, 0.52f);
        s.fogDensity = 7.0e-5f;
        s.fogDistanceDensity = 3.0e-6f;
        s.waterTint = glm::vec3(1.12f, 0.90f, 0.72f);
        s.causticTint = glm::vec3(1.00f, 0.86f, 0.62f);
        s.waterReflectionScale = 0.95f;
        s.windAmplitude = 18.0f;
        s.windSpeed = 0.90f;
        break;
    case Season::Winter:
        s.sunColor = glm::vec3(0.82f, 0.90f, 1.00f);
        s.sunIntensity = 0.72f;
        s.skyHorizon = glm::vec3(0.72f, 0.78f, 0.89f);
        s.skyZenith = glm::vec3(0.18f, 0.30f, 0.53f);
        s.skyWarmth = 0.05f;
        s.skyExponent = 1.20f;
        s.sunFlare = 0.85f;
        s.nightHorizon = glm::vec3(0.028f, 0.045f, 0.090f);
        s.nightZenith = glm::vec3(0.0f, 0.02f, 0.06f);
        s.nightIntensity = 1.00f;
        s.starIntensity = 0.80f;
        s.starMapIntensity = 1.15f;
        s.moonBrightness = 1.20f;
        s.moonTint = glm::vec3(0.90f, 0.95f, 1.00f);
        s.cloudTint = glm::vec3(0.88f, 0.93f, 1.00f);
        s.cloudExposure = 0.95f;
        s.fogColor = glm::vec3(0.78f, 0.82f, 0.89f);
        s.fogDensity = 9.0e-5f;
        s.fogDistanceDensity = 4.0e-6f;
        s.waterTint = glm::vec3(0.88f, 0.66f, 0.60f);
        s.causticTint = glm::vec3(0.80f, 0.90f, 1.00f);
        s.waterReflectionScale = 1.10f;
        s.windAmplitude = 20.0f;
        s.windSpeed = 1.00f;
        break;
    case Season::Count:
        break;
    }
    return s;
}

State WeatherSystem::computeTarget() const {
    const int seasonIndex = std::clamp(static_cast<int>(season_), 0, kSeasonCount - 1);
    State s = seasons_[static_cast<size_t>(seasonIndex)];

    // ── Time of day: position/tint the sun, add the sunset warmth. ──
    const TimeOfDayProfile& tod =
        kTimeOfDay[std::clamp(static_cast<int>(timeOfDay_), 0, kTimeOfDayCount - 1)];
    s.sunAzimuthDeg = tod.azimuthDeg;
    s.sunElevationDeg = tod.elevationDeg;
    s.sunColor = glm::max(s.sunColor * tod.sunTint, glm::vec3(0.0f));
    s.sunIntensity = std::max(s.sunIntensity * tod.sunScale, 0.0f);
    s.skyWarmth = std::clamp(s.skyWarmth + tod.warmth, 0.0f, 1.0f);
    s.starIntensity = std::max(s.starIntensity * tod.starVisibility, 0.0f);
    s.starMapIntensity = std::max(s.starMapIntensity * tod.starVisibility, 0.0f);

    // ── Weather: modulate cloud, fog, light and wind. ──
    const PresetProfile& p =
        kPresets[std::clamp(static_cast<int>(preset_), 0, kPresetCount - 1)];
    s.sunIntensity = std::max(s.sunIntensity * p.sunDim, 0.0f);
    s.skyHorizon = desaturate(s.skyHorizon, p.skyGrey) * p.skyDarken;
    s.skyZenith = desaturate(s.skyZenith, p.skyGrey) * p.skyDarken;
    s.nightHorizon *= p.skyDarken;
    s.nightZenith *= p.skyDarken;
    s.starIntensity = std::max(s.starIntensity * p.starVisibility, 0.0f);
    s.starMapIntensity = std::max(s.starMapIntensity * p.starVisibility, 0.0f);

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

    s.windAmplitude = std::max(s.windAmplitude * p.windScale, 0.0f);
    return s;
}

void WeatherSystem::capture(State& out) const {
    out = State{};
    if (targets_.light) {
        out.sunColor = targets_.light->getColor();
        out.sunIntensity = targets_.light->getIntensity();
        float azimuth = 0.0f, elevation = 0.0f;
        targets_.light->getSpherical(azimuth, elevation);
        out.sunAzimuthDeg = azimuth;
        // Light stores the direction FROM the light toward the scene, so the
        // stored elevation is negative for a sun above the horizon.
        out.sunElevationDeg = -elevation;
    }
    if (targets_.sky) {
        const SkySettings& sky = *targets_.sky;
        out.skyHorizon = sky.horizonColor;
        out.skyZenith = sky.zenithColor;
        out.skyWarmth = sky.warmth;
        out.skyExponent = sky.exponent;
        out.sunFlare = sky.sunFlare;
        out.nightHorizon = sky.nightHorizon;
        out.nightZenith = sky.nightZenith;
        out.nightIntensity = sky.nightIntensity;
        out.starIntensity = sky.starIntensity;
        out.starMapEnabled = sky.starMapEnabled;
        out.starMapIntensity = sky.starMapIntensity;
        out.starMapTiltDeg = sky.starMapTiltDeg;
        out.starMapYawDeg = sky.starMapYawDeg;
        out.moonEnabled = sky.moonEnabled;
        out.moonAzimuthDeg = sky.moonAzimuthDeg;
        out.moonElevationDeg = sky.moonElevationDeg;
        out.moonAngularDiameterDeg = sky.moonAngularDiameterDeg;
        out.moonBrightness = sky.moonBrightness;
        out.moonEarthshine = sky.moonEarthshine;
        out.moonTint = sky.moonTint;
    }
    if (targets_.clouds) {
        const CloudSettings& clouds = *targets_.clouds;
        out.cloudTint = clouds.cloudTint;
        out.cloudExposure = clouds.exposure;
        out.cloudDensityScale = clouds.densityScale;
        out.lowCoverage = clouds.lowCoverage;
        out.midCoverage = clouds.midCoverage;
        out.highCoverage = clouds.highCoverage;
        out.lowDensity = clouds.lowDensity;
        out.midDensity = clouds.midDensity;
        out.highDensity = clouds.highDensity;
        out.cloudShadowStrength = clouds.shadowStrength;
        out.cloudSilverLining = clouds.silverLining;
        out.cloudAmbientBoost = clouds.ambientBoost;
        out.cloudSunForwardG = clouds.sunForwardG;
    }
    if (targets_.atmosphere) {
        const AtmosphereSettings& atmosphere = *targets_.atmosphere;
        out.fogColor = atmosphere.color;
        out.fogDensity = atmosphere.density;
        out.fogDistanceDensity = atmosphere.distanceDensity;
        out.scatteringScale = atmosphere.scatteringScale;
        out.sunScattering = atmosphere.sunScattering;
        out.ambientTinting = atmosphere.ambientTinting;
    }
    if (targets_.water && !targets_.water->empty() && !waterBase_.empty()) {
        const WaterSettings& water = targets_.water->front();
        const WaterBase& base = waterBase_.front();
        out.waterTint = glm::vec3(safeRatio(water.waterColor.r, base.color.r),
                                  safeRatio(water.waterColor.g, base.color.g),
                                  safeRatio(water.waterColor.b, base.color.b));
        out.causticTint = glm::vec3(safeRatio(water.causticColor.r, base.caustic.r),
                                    safeRatio(water.causticColor.g, base.caustic.g),
                                    safeRatio(water.causticColor.b, base.caustic.b));
        out.waterReflectionScale =
            safeRatio(water.reflectionStrength, base.reflection);
    }
    if (targets_.windAmplitude) out.windAmplitude = *targets_.windAmplitude;
    if (targets_.windSpeed) out.windSpeed = *targets_.windSpeed;
}

void WeatherSystem::write(const State& state) {
    if (targets_.light) {
        targets_.light->setColor(state.sunColor);
        targets_.light->setIntensity(state.sunIntensity);
        // Weather authors elevation above the horizon; Light stores the
        // direction from the light toward the scene (inverted Y).
        targets_.light->setFromSpherical(state.sunAzimuthDeg, -state.sunElevationDeg);
    }
    if (targets_.sky) {
        SkySettings& sky = *targets_.sky;
        sky.horizonColor = state.skyHorizon;
        sky.zenithColor = state.skyZenith;
        sky.warmth = state.skyWarmth;
        sky.exponent = state.skyExponent;
        sky.sunFlare = state.sunFlare;
        sky.nightHorizon = state.nightHorizon;
        sky.nightZenith = state.nightZenith;
        sky.nightIntensity = state.nightIntensity;
        sky.starIntensity = state.starIntensity;
        sky.starMapEnabled = state.starMapEnabled;
        sky.starMapIntensity = state.starMapIntensity;
        sky.starMapTiltDeg = state.starMapTiltDeg;
        sky.starMapYawDeg = state.starMapYawDeg;
        sky.moonEnabled = state.moonEnabled;
        sky.moonAzimuthDeg = state.moonAzimuthDeg;
        sky.moonElevationDeg = state.moonElevationDeg;
        sky.moonAngularDiameterDeg = state.moonAngularDiameterDeg;
        sky.moonBrightness = state.moonBrightness;
        sky.moonEarthshine = state.moonEarthshine;
        sky.moonTint = state.moonTint;
    }
    if (targets_.clouds) {
        CloudSettings& clouds = *targets_.clouds;
        clouds.cloudTint = state.cloudTint;
        clouds.exposure = state.cloudExposure;
        clouds.densityScale = state.cloudDensityScale;
        clouds.lowCoverage = state.lowCoverage;
        clouds.midCoverage = state.midCoverage;
        clouds.highCoverage = state.highCoverage;
        clouds.lowDensity = state.lowDensity;
        clouds.midDensity = state.midDensity;
        clouds.highDensity = state.highDensity;
        clouds.shadowStrength = state.cloudShadowStrength;
        clouds.silverLining = state.cloudSilverLining;
        clouds.ambientBoost = state.cloudAmbientBoost;
        clouds.sunForwardG = state.cloudSunForwardG;
    }
    if (targets_.atmosphere) {
        AtmosphereSettings& atmosphere = *targets_.atmosphere;
        atmosphere.color = state.fogColor;
        atmosphere.density = state.fogDensity;
        atmosphere.distanceDensity = state.fogDistanceDensity;
        atmosphere.scatteringScale = state.scatteringScale;
        atmosphere.sunScattering = state.sunScattering;
        atmosphere.ambientTinting = state.ambientTinting;
    }
    if (targets_.water && !targets_.water->empty()) {
        // Keep the base in sync if layers were added/replaced after configure().
        if (waterBase_.size() != targets_.water->size()) {
            waterBase_.clear();
            for (const WaterSettings& water : *targets_.water) {
                waterBase_.push_back({water.waterColor, water.causticColor,
                                      water.reflectionStrength});
            }
        }
        for (size_t i = 0; i < targets_.water->size(); ++i) {
            WaterSettings& water = (*targets_.water)[i];
            const WaterBase& base = waterBase_[i];
            water.waterColor = glm::clamp(base.color * state.waterTint,
                                          glm::vec3(0.0f), glm::vec3(1.0f));
            water.causticColor = glm::max(base.caustic * state.causticTint,
                                          glm::vec3(0.0f));
            water.reflectionStrength =
                glm::clamp(base.reflection * state.waterReflectionScale, 0.0f, 1.0f);
        }
        if (targets_.onWaterChanged) targets_.onWaterChanged();
    }
    if (targets_.windAmplitude) *targets_.windAmplitude = state.windAmplitude;
    if (targets_.windSpeed) *targets_.windSpeed = state.windSpeed;
}

void WeatherSystem::setEnabled(bool value) {
    if (enabled_ == value) return;
    enabled_ = value;
    if (enabled_) {
        applyImmediately();
    } else {
        transitioning_ = false;
    }
}

void WeatherSystem::setSeason(Season value) {
    if (value == Season::Count || season_ == value) return;
    season_ = value;
    if (enabled_) apply();
}

void WeatherSystem::setPreset(Preset value) {
    if (value == Preset::Count || preset_ == value) return;
    preset_ = value;
    if (enabled_) apply();
}

void WeatherSystem::setTimeOfDay(TimeOfDay value) {
    if (value == TimeOfDay::Count || timeOfDay_ == value) return;
    timeOfDay_ = value;
    if (enabled_) apply();
}

void WeatherSystem::setTransitionSeconds(float seconds) {
    transitionSeconds_ = std::clamp(seconds, 0.0f, 30.0f);
}

void WeatherSystem::apply() {
    if (!enabled_) return;
    if (transitionSeconds_ <= 0.001f) {
        applyImmediately();
        return;
    }
    capture(from_);
    to_ = computeTarget();
    transitionT_ = 0.0f;
    transitioning_ = true;
}

void WeatherSystem::applyImmediately() {
    to_ = computeTarget();
    from_ = to_;
    transitioning_ = false;
    transitionT_ = 1.0f;
    if (enabled_) write(to_);
}

void WeatherSystem::update(float deltaTime) {
    if (!enabled_ || !transitioning_) return;
    transitionT_ += std::max(deltaTime, 0.0f) / transitionSeconds_;
    transitionT_ = std::clamp(transitionT_, 0.0f, 1.0f);
    // Smoothstep: no visible velocity discontinuity at either end.
    const float t = transitionT_ * transitionT_ * (3.0f - 2.0f * transitionT_);
    write(lerpState(from_, to_, t));
    if (transitionT_ >= 1.0f) transitioning_ = false;
}

State& WeatherSystem::seasonState(Season value) {
    const int index = std::clamp(static_cast<int>(value), 0, kSeasonCount - 1);
    return seasons_[static_cast<size_t>(index)];
}

const State& WeatherSystem::seasonState(Season value) const {
    const int index = std::clamp(static_cast<int>(value), 0, kSeasonCount - 1);
    return seasons_[static_cast<size_t>(index)];
}

void WeatherSystem::notifySeasonEdited() {
    if (!enabled_) return;
    applyImmediately();
}

void WeatherSystem::resetSeason(Season value) {
    seasonState(value) = builtInSeason(value);
    if (value == season_ && enabled_) applyImmediately();
}

} // namespace weather
