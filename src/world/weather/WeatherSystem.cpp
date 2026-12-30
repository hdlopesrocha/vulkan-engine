#include "src/world/weather/WeatherSystem.hpp"

#include "src/world/lighting/LightCollection.hpp"
#include "src/world/weather/WaterProfiles.hpp"
#include "src/world/weather/detail/WeatherSerialize.hpp"

#include <algorithm>
#include <istream>
#include <ostream>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>
#include <utility>

#include <glm/glm.hpp>

namespace weather {
namespace {

// Ratio used by the water tint capture/write round trip. A zero base has no
// meaningful ratio; 1 keeps the authored value (0 * 1 == 0).
float safeRatio(float value, float base) {
    return base > 1.0e-6f ? value / base : 1.0f;
}

// Dust: the authored master toggle is preserved, while every continuous
// parameter is clamped and the integer counts are bounded so a hand-edited
// palette, a partially blended transition or a loaded scene bundle can never
// feed the shader invalid ranges.
DustSettings sanitizeDust(DustSettings dust) {
    dust.density = std::max(dust.density, 0.0f);
    dust.coverage = std::clamp(dust.coverage, 0.0f, 1.0f);
    dust.height = std::max(dust.height, 0.1f);
    dust.noiseScale = std::max(dust.noiseScale, 1.0e-5f);
    dust.octaves = std::clamp(dust.octaves, 1, 6);
    dust.turbulence = std::clamp(dust.turbulence, 0.0f, 1.0f);
    dust.domainWarp = std::clamp(dust.domainWarp, 0.0f, 4.0f);
    dust.windResponse = std::clamp(dust.windResponse, 0.0f, 4.0f);
    dust.speed = std::clamp(dust.speed, 0.0f, 5.0f);
    dust.steps = std::clamp(dust.steps, 8, 64);
    dust.maxDistance = std::max(dust.maxDistance, 1.0f);
    dust.brightness = std::max(dust.brightness, 0.0f);
    dust.color = glm::max(dust.color, glm::vec3(0.0f));
    return dust;
}

void writeString(std::ostream& out, const std::string& text) {
    const uint32_t size = static_cast<uint32_t>(
        std::min<size_t>(text.size(), 8u * 1024u * 1024u));
    weather::detail::writeValue(out, size);
    if (size > 0) out.write(text.data(), static_cast<std::streamsize>(size));
}

bool readString(std::istream& in, std::string& text) {
    uint32_t size = 0;
    if (!weather::detail::readValue(in, size)) return false;
    if (size > 8u * 1024u * 1024u) return false;
    text.assign(size, '\0');
    if (size > 0) in.read(text.data(), static_cast<std::streamsize>(size));
    return static_cast<bool>(in);
}

void copyWeatherLook(const State& from, State& to) {
    to.cloudTint = from.cloudTint;
    to.cloudExposure = from.cloudExposure;
    to.cloudDensityScale = from.cloudDensityScale;
    to.lowCoverage = from.lowCoverage;
    to.midCoverage = from.midCoverage;
    to.highCoverage = from.highCoverage;
    to.lowDensity = from.lowDensity;
    to.midDensity = from.midDensity;
    to.highDensity = from.highDensity;
    to.cloudShadowStrength = from.cloudShadowStrength;
    to.cloudSilverLining = from.cloudSilverLining;
    to.cloudAmbientBoost = from.cloudAmbientBoost;
    to.cloudSunForwardG = from.cloudSunForwardG;
    to.fogColor = from.fogColor;
    to.fogDensity = from.fogDensity;
    to.fogDistanceDensity = from.fogDistanceDensity;
    to.scatteringScale = from.scatteringScale;
    to.sunScattering = from.sunScattering;
    to.ambientTinting = from.ambientTinting;
    to.waterTint = from.waterTint;
    to.causticTint = from.causticTint;
    to.waterReflectionScale = from.waterReflectionScale;
    to.windAmplitude = from.windAmplitude;
    to.windSpeed = from.windSpeed;
    to.foliageTint = from.foliageTint;
    to.foliageTintStrength = from.foliageTintStrength;
    to.snow = from.snow;
    to.dust = from.dust;
}

void copyAstronomyLook(const State& from, State& to) {
    to.sunColor = from.sunColor;
    to.sunIntensity = from.sunIntensity;
    to.sunAzimuthDeg = from.sunAzimuthDeg;
    to.sunElevationDeg = from.sunElevationDeg;
    to.skyHorizon = from.skyHorizon;
    to.skyZenith = from.skyZenith;
    to.skyWarmth = from.skyWarmth;
    to.skyExponent = from.skyExponent;
    to.sunFlare = from.sunFlare;
    to.night = from.night;
    to.stars = from.stars;
    to.moon = from.moon;
    to.aurora = from.aurora;
}


PrecipitationKind presetPrecipitationKind(Preset preset) {
    switch (preset) {
        case Preset::Rain: return PrecipitationKind::ModerateRain;
        case Preset::Storm: return PrecipitationKind::Thunderstorm;
        case Preset::Snow: return PrecipitationKind::NoRain;
        case Preset::Clear:
        case Preset::PartlyCloudy:
        case Preset::Overcast:
        case Preset::Fog:
        default: return PrecipitationKind::NoRain;
    }
}

// Copies the condition-driven control fields (everything except the smoothed
// rain intensity) from a target into the live precipitation block.
void copyPrecipitationControls(const PrecipitationSettings& src,
                               PrecipitationSettings& dst) {
    dst.enabled = src.enabled;
    dst.kind = src.kind;
    dst.automatic = src.automatic;
    dst.particleDensity = src.particleDensity;
    dst.rainVelocity = src.rainVelocity;
    dst.dropSize = src.dropSize;
    dst.windDirectionDeg = src.windDirectionDeg;
    dst.windStrength = src.windStrength;
    dst.windTurbulence = src.windTurbulence;
    dst.cloudCoverage = src.cloudCoverage;
    dst.cloudDarkness = src.cloudDarkness;
    dst.lightningFrequency = src.lightningFrequency;
    dst.lightningIntensity = src.lightningIntensity;
    dst.lightningDuration = src.lightningDuration;
    dst.boltWidth = src.boltWidth;
    dst.thunderVolume = src.thunderVolume;
    dst.visibilityScale = src.visibilityScale;
    dst.manualIntensity = src.manualIntensity;
}

// User-tunable fields preserved when a condition/preset changes the baseline.
void preservePrecipitationTunables(const PrecipitationSettings& current,
                                   PrecipitationSettings& target) {
    target.enabled = current.enabled;
    target.dropSize = current.dropSize;
    target.windDirectionDeg = current.windDirectionDeg;
    target.thunderVolume = current.thunderVolume;
    target.lightningDuration = current.lightningDuration;
    target.boltWidth = current.boltWidth;
    target.manualIntensity = current.manualIntensity;
    if (current.manualIntensity >= 0.0f) {
        target.rainIntensity = std::clamp(current.manualIntensity, 0.0f, 4.0f);
    }
}

uint64_t nextSplitMix64(uint64_t& state) {
    uint64_t z = (state += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30u)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27u)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31u);
}

float unitFromBits(uint64_t v) {
    return static_cast<float>((v >> 40u) & 0x00ffffffull) / 16777216.0f;
}

} // namespace

WeatherSystem::WeatherSystem(Targets targets) { configure(std::move(targets)); }

void WeatherSystem::configure(Targets targets) {
    targets_ = std::move(targets);
    initializePalettes();
    configured_ = true;
    syncWeatherEvolutionDynamics();
}

void WeatherSystem::initializePalettes() {
    for (int i = 0; i < kSeasonCount; ++i) {
        seasons_[static_cast<size_t>(i)] = builtInSeason(static_cast<Season>(i));
    }
    seasonScroll_ = static_cast<float>(std::clamp(
        static_cast<int>(season_), 0, kSeasonCount - 1));
    snow_ = seasons_[static_cast<size_t>(std::clamp(static_cast<int>(season_), 0,
                                                    kSeasonCount - 1))]
                .snow;
    dust_ = seasons_[static_cast<size_t>(std::clamp(static_cast<int>(season_), 0,
                                                    kSeasonCount - 1))]
                .dust;
    foliageTint_ = seasons_[static_cast<size_t>(std::clamp(
        static_cast<int>(season_), 0, kSeasonCount - 1))].foliageTint;
    foliageTintStrength_ = seasons_[static_cast<size_t>(std::clamp(
        static_cast<int>(season_), 0, kSeasonCount - 1))].foliageTintStrength;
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
    // New thunderstorm/surface-water live blocks start in their safe dry
    // defaults on a fresh scene; existing scenes behave exactly as before.
    precipitation_ = defaultPrecipitationSettings(PrecipitationKind::NoRain);
    precipitation_.automatic = true;
    precipitationTarget_ = precipitation_;
    surfaceWater_ = SurfaceWaterSettings{};
    clampSurfaceWaterSettings(surfaceWater_);
    lightning_ = LightningRuntime{};
    effectClock_ = 0.0f;
    lightningTimer_ = 0.0f;
}

void WeatherSystem::rebindTargets(Targets targets) {
    targets_ = std::move(targets);
    if (!configured_) {
        initializePalettes();
        configured_ = true;
    }
    if (weatherProfileLoaded_) {
        // The scene document owns the profile copy; rebinding refreshes any
        // moved/copied WeatherSystem's simulation cache pointer.
        simulation_.setProfile(weatherDocument_);
    }
    // Scene switch/reload: never leak the outgoing scene's blend into the
    // incoming environment.
    transitioning_ = false;
    transitionT_ = 1.0f;
    from_ = State{};
    to_ = State{};
    syncWeatherEvolutionDynamics();
}

State WeatherSystem::builtInSeason(Season value) { return builtInSeasonState(value); }

State WeatherSystem::computeTarget() const {
    if (weatherProfileLoaded_ && enabled_)
        return climateSnapshot().state;
    // Blend the authored season palettes at the continuous scroll position.
    // Integer positions are exact peaks; 3.x interpolates Winter into the
    // next Spring, so the wheel is seamless in both directions.
    float scroll = seasonScroll_;
    scroll = std::fmod(scroll, static_cast<float>(kSeasonCount));
    if (scroll < 0.0f) scroll += static_cast<float>(kSeasonCount);
    const int first = std::min(static_cast<int>(std::floor(scroll)),
                               kSeasonCount - 1);
    const int second = (first + 1) % kSeasonCount;
    const float blend = scroll - static_cast<float>(first);
    State s = blend > 1.0e-4f
                  ? lerpState(seasons_[static_cast<size_t>(first)],
                              seasons_[static_cast<size_t>(second)], blend)
                  : seasons_[static_cast<size_t>(first)];

    // Time of day positions/tints the sun; the preset then modulates the
    // remaining cloud/fog/water/wind response. Both keep the season colour
    // identity, and the time-of-day temperature offset reaches the snow block
    // through the preset.
    const float airTemperatureDeltaC = applyTimeOfDay(timeOfDay_, s);
    applyPreset(preset_, s, airTemperatureDeltaC);
    return s;
}

void WeatherSystem::capture(State& out) const {
    out = State{};
    if (targets_.lights) {
        targets_.lights->withFirstDirectional([&](const lighting::DirectionalLight& light) {
            out.sunColor = light.getColor();
            out.sunIntensity = light.getIntensity();
            float azimuth = 0.0f, elevation = 0.0f;
            light.getSpherical(azimuth, elevation);
            out.sunAzimuthDeg = azimuth;
            // DirectionalLight stores the direction FROM the light toward the
            // scene, so the stored elevation is negative for a sun above the
            // horizon.
            out.sunElevationDeg = -elevation;
        });
    }
    if (targets_.sky) {
        const SkySettings& sky = *targets_.sky;
        out.skyHorizon = sky.horizonColor;
        out.skyZenith = sky.zenithColor;
        out.skyWarmth = sky.warmth;
        out.skyExponent = sky.exponent;
        out.sunFlare = sky.sunFlare;
        out.night = sky.night;
        out.stars = sky.stars;
        // Includes the live orbit phase so a captured State is complete for
        // transition bookkeeping; the phase is never authored by weather.
        out.moon = sky.moon;
        out.aurora = sky.aurora;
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
    if (targets_.wind) {
        out.windAmplitude = targets_.wind->fbmAmplitude;
        out.windSpeed = targets_.wind->speed;
    }
    out.snow = snow_;
    out.dust = dust_;
    out.foliageTint = foliageTint_;
    out.foliageTintStrength = foliageTintStrength_;
}

void WeatherSystem::write(const State& state) {
    State effective = state;
    if (climateOverrides_.enabled) {
        const float coverage = std::clamp(climateOverrides_.cloudCoverage,
                                         0.0f, 1.0f);
        effective.lowCoverage = std::clamp(1.15f * coverage, 0.0f, 1.0f);
        effective.midCoverage = std::clamp(0.85f * coverage, 0.0f, 1.0f);
        effective.highCoverage = std::clamp(0.55f * coverage, 0.0f, 1.0f);
        effective.windAmplitude = std::max(
            0.0f, effective.windAmplitude * climateOverrides_.windScale);
        effective.snow.temperatureC += climateOverrides_.temperatureOffsetC;
    }
    if (targets_.lights) {
        targets_.lights->withFirstDirectional([&](lighting::DirectionalLight& light) {
            light.setColor(effective.sunColor);
            light.setIntensity(effective.sunIntensity);
            // Weather authors elevation above the horizon; DirectionalLight
            // stores the direction from the light toward the scene (inverted Y).
            light.setFromSpherical(effective.sunAzimuthDeg, -effective.sunElevationDeg);
        });
    }
    if (targets_.sky) {
        SkySettings& sky = *targets_.sky;
        sky.horizonColor = effective.skyHorizon;
        sky.zenithColor = effective.skyZenith;
        sky.warmth = effective.skyWarmth;
        sky.exponent = effective.skyExponent;
        sky.sunFlare = effective.sunFlare;
        // Celestial blocks are copied whole. `moon.orbitPhaseDeg` is live
        // state advanced by update(), not a palette value, so read it before
        // the assignment and restore it: a weather write (including every
        // transition tick) must never snap the orbit back to the palette.
        const MoonSettings liveMoon = sky.moon;
        sky.night = effective.night;
        sky.stars = effective.stars;
        sky.moon = sanitizeMoon(effective.moon);
        // Live/user-owned lunar state: weather transitions never reset the
        // running orbit or the Moon Illusion / refraction / halo / Moonlight
        // styling set in the Moon tab or its presets. Season palettes still
        // own the existing position/distance/brightness/tint fields.
        sky.moon.orbitPhaseDeg = liveMoon.orbitPhaseDeg;
        sky.moon.illusionEnabled = liveMoon.illusionEnabled;
        sky.moon.illusionMaxMagnification = liveMoon.illusionMaxMagnification;
        sky.moon.illusionHorizonInfluence = liveMoon.illusionHorizonInfluence;
        sky.moon.illusionCurve = liveMoon.illusionCurve;
        sky.moon.atmosphericRefraction = liveMoon.atmosphericRefraction;
        sky.moon.atmosphericCompression = liveMoon.atmosphericCompression;
        sky.moon.haloEnabled = liveMoon.haloEnabled;
        sky.moon.haloIntensity = liveMoon.haloIntensity;
        sky.moon.haloRadiusDeg = liveMoon.haloRadiusDeg;
        sky.moon.moonlightEnabled = liveMoon.moonlightEnabled;
        sky.moon.moonlightIntensity = liveMoon.moonlightIntensity;
        sky.moon.moonlightColor = liveMoon.moonlightColor;
        sky.moon.moonlightPhaseIntensity = liveMoon.moonlightPhaseIntensity;
        sky.moon.moonlightAtmosphericAttenuation =
            liveMoon.moonlightAtmosphericAttenuation;
        sky.moon.moonlightShadows = liveMoon.moonlightShadows;
        sky.moon.moonlightShadowSoftness = liveMoon.moonlightShadowSoftness;
        // Aurora: the authored pattern type is clamped to a valid AuroraType
        // and every scalar is sanitised so a hand-edited palette (or a
        // partially blended transition) can never feed the shader a negative
        // radiance, an inverted coverage threshold or an out-of-range
        // iteration count.
        AuroraSettings aurora = effective.aurora;
        aurora.type = static_cast<AuroraType>(std::clamp(
            static_cast<int>(aurora.type), 0, kAuroraTypeCount - 1));
        aurora.intensity = std::max(aurora.intensity, 0.0f);
        aurora.speed = std::max(aurora.speed, 0.0f);
        aurora.coverage = std::clamp(aurora.coverage, 0.0f, 1.0f);
        aurora.height = std::clamp(aurora.height, 0.05f, 1.0f);
        aurora.twist = std::clamp(aurora.twist, 0.0f, 4.0f);
        aurora.iterations = std::clamp(aurora.iterations, 8, 48);
        aurora.glow = std::clamp(aurora.glow, 0.0f, 1.0f);
        aurora.colorLow = glm::max(aurora.colorLow, glm::vec3(0.0f));
        aurora.colorHigh = glm::max(aurora.colorHigh, glm::vec3(0.0f));
        sky.aurora = aurora;
    }
    if (targets_.clouds) {
        CloudSettings& clouds = *targets_.clouds;
        clouds.cloudTint = effective.cloudTint;
        clouds.exposure = effective.cloudExposure;
        clouds.densityScale = effective.cloudDensityScale;
        if (cloudCoverageOverride_ >= 0.0f) {
            clouds.lowCoverage = cloudCoverageOverride_;
            clouds.midCoverage = cloudCoverageOverride_ * 0.80f;
            clouds.highCoverage = cloudCoverageOverride_ * 0.70f;
        } else {
            clouds.lowCoverage = effective.lowCoverage;
            clouds.midCoverage = effective.midCoverage;
            clouds.highCoverage = effective.highCoverage;
        }
        clouds.lowDensity = effective.lowDensity;
        clouds.midDensity = effective.midDensity;
        clouds.highDensity = effective.highDensity;
        clouds.shadowStrength = effective.cloudShadowStrength;
        clouds.silverLining = effective.cloudSilverLining;
        clouds.ambientBoost = effective.cloudAmbientBoost;
        clouds.sunForwardG = effective.cloudSunForwardG;
    }
    if (targets_.atmosphere) {
        AtmosphereSettings& atmosphere = *targets_.atmosphere;
        atmosphere.color = effective.fogColor;
        atmosphere.density = effective.fogDensity;
        atmosphere.distanceDensity = effective.fogDistanceDensity;
        atmosphere.scatteringScale = effective.scatteringScale;
        atmosphere.sunScattering = effective.sunScattering;
        atmosphere.ambientTinting = effective.ambientTinting;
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
            water.waterColor = glm::clamp(base.color * effective.waterTint,
                                          glm::vec3(0.0f), glm::vec3(1.0f));
            water.causticColor = glm::max(base.caustic * effective.causticTint,
                                          glm::vec3(0.0f));
            water.reflectionStrength =
                glm::clamp(base.reflection * effective.waterReflectionScale, 0.0f, 1.0f);
        }
        if (targets_.onWaterChanged) targets_.onWaterChanged();
    }
    if (targets_.wind) {
        targets_.wind->fbmAmplitude = effective.windAmplitude;
        targets_.wind->speed = effective.windSpeed;
    }
    foliageTint_ = effective.foliageTint;
    foliageTintStrength_ = std::clamp(effective.foliageTintStrength, 0.0f, 1.0f);
    snow_ = effective.snow;
    // Keep the temperature ramp well-formed even if the UI edits the two
    // thresholds past each other.
    if (snow_.meltTempC <= snow_.freezeTempC + 0.01f) {
        snow_.meltTempC = snow_.freezeTempC + 0.01f;
    }
    if (snow_.slopeStart >= snow_.slopeFull) {
        if (snow_.slopeStart < 1.0f) {
            snow_.slopeFull = snow_.slopeStart + 0.01f;
        } else {
            snow_.slopeStart = 0.99f;
            snow_.slopeFull = 1.0f;
        }
    }
    dust_ = sanitizeDust(effective.dust);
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
    if (value == Season::Count) return;
    const bool samePeak = season_ == value &&
                          std::abs(seasonScroll_ - static_cast<float>(value)) < 1.0e-4f;
    if (samePeak) return;
    season_ = value;
    seasonScroll_ = static_cast<float>(value);
    if (enabled_) apply();
}

void WeatherSystem::setSeasonScroll(float value) {
    if (!std::isfinite(value)) return;
    const float count = static_cast<float>(kSeasonCount);
    float wrapped = std::fmod(value, count);
    if (wrapped < 0.0f) wrapped += count;
    if (std::abs(wrapped - seasonScroll_) < 1.0e-4f) return;
    seasonScroll_ = wrapped;
    // Keep the discrete label on the nearest peak while the palette blends.
    season_ = static_cast<Season>(
        static_cast<int>(std::lround(wrapped)) % kSeasonCount);
    // A drag generates a value every frame; an immediate write follows the
    // pointer instead of restarting a transition on every mouse move.
    if (enabled_) applyImmediately();
}

void WeatherSystem::setPreset(Preset value) {
    if (value == Preset::Count || preset_ == value) return;
    preset_ = value;
    syncPresetPrecipitationTarget();
    if (weatherProfileLoaded_) {
        simulation_.setManualPreset(value);
        climateSnapshotValid_ = false;
        if (enabled_) applyClimateToTargets(true);
        return;
    }
    if (enabled_) apply();
}

void WeatherSystem::setTimeOfDay(TimeOfDay value) {
    if (value == TimeOfDay::Count || timeOfDay_ == value) return;
    timeOfDay_ = value;
    if (weatherProfileLoaded_) {
        static const double hours[] = {6.0, 9.0, 12.0, 15.0, 18.0, 0.0};
        simulation_.setTime(hours[std::clamp(static_cast<int>(value), 0,
                                             kTimeOfDayCount - 1)]);
        climateSnapshotValid_ = false;
        if (enabled_) applyClimateToTargets(true);
        return;
    }
    if (enabled_) apply();
}

void WeatherSystem::setTransitionSeconds(float seconds) {
    transitionSeconds_ = std::clamp(seconds, 0.0f, 30.0f);
}

void WeatherSystem::applyEnvOverrides() {
    if (const char* v = std::getenv("VULKAN_CLOUD_COVERAGE")) {
        cloudCoverageOverride_ = std::clamp(
            static_cast<float>(std::atof(v)), 0.0f, 1.0f);
    }
    auto equals = [](const char* a, const char* b) {
        if (!a || !b) return false;
        while (*a && *b) {
            const char ca = static_cast<char>(std::tolower(static_cast<unsigned char>(*a)));
            const char cb = static_cast<char>(std::tolower(static_cast<unsigned char>(*b)));
            if (ca != cb) return false;
            ++a;
            ++b;
        }
        return *a == '\0' && *b == '\0';
    };
    auto contains = [](const char* text, const char* part) {
        if (!text || !part) return false;
        const std::string t(text);
        const std::string p(part);
        return t.find(p) != std::string::npos;
    };

    if (weatherProfileLoaded_) {
        if (const char* v = std::getenv("VULKAN_DAY_DURATION_MINUTES"))
            setDayDurationMinutes(static_cast<float>(std::atof(v)));
        if (const char* v = std::getenv("VULKAN_SIM_SPEED"))
            setSimulationSpeed(static_cast<float>(std::atof(v)));
        if (const char* v = std::getenv("VULKAN_SIM_DATE")) {
            int y = 0, m = 0, d = 0;
            if (std::sscanf(v, "%d-%d-%d", &y, &m, &d) == 3) {
                simulation_.setDate(y, m, d);
                climateSnapshotValid_ = false;
            }
        }
        if (const char* v = std::getenv("VULKAN_SIM_TIME")) {
            int h = 0, mi = 0;
            if (std::sscanf(v, "%d:%d", &h, &mi) >= 1) {
                simulation_.setTime(static_cast<double>(h),
                                    static_cast<double>(mi), 0.0);
                climateSnapshotValid_ = false;
            }
        }
        if (const char* v = std::getenv("VULKAN_SIM_PAUSED"))
            simulation_.setPaused(v[0] != '0');
    }

    bool selectionChanged = false;
    // Continuous season scrubber for headless captures. Values are the same
    // 0..4 wheel position the Weather widget edits; an explicit VULKAN_SEASON
    // wins when both are set.
    if (const char* v = std::getenv("VULKAN_SEASON_SCROLL")) {
        const float count = static_cast<float>(kSeasonCount);
        float scroll = static_cast<float>(std::atof(v));
        scroll = std::fmod(scroll, count);
        if (scroll < 0.0f) scroll += count;
        seasonScroll_ = scroll;
        season_ = static_cast<Season>(
            static_cast<int>(std::lround(scroll)) % kSeasonCount);
        selectionChanged = true;
    }
    if (const char* v = std::getenv("VULKAN_SEASON")) {
        for (int i = 0; i < kSeasonCount; ++i) {
            if (equals(v, kSeasonNames[i])) {
                season_ = static_cast<Season>(i);
                seasonScroll_ = static_cast<float>(i);
                selectionChanged = true;
                break;
            }
        }
    }
    if (const char* v = std::getenv("VULKAN_WEATHER")) {
        for (int i = 0; i < kPresetCount; ++i) {
            if (equals(v, kPresetNames[i]) ||
                contains(kPresetNames[i], v) ||
                (i == static_cast<int>(Preset::PartlyCloudy) && equals(v, "partly"))) {
                preset_ = static_cast<Preset>(i);
                if (weatherProfileLoaded_) {
                    simulation_.setManualPreset(preset_);
                    climateSnapshotValid_ = false;
                }
                selectionChanged = true;
                break;
            }
        }
    }
    if (const char* v = std::getenv("VULKAN_TIME")) {
        for (int i = 0; i < kTimeOfDayCount; ++i) {
            if (equals(v, kTimeOfDayNames[i])) {
                timeOfDay_ = static_cast<TimeOfDay>(i);
                if (weatherProfileLoaded_) {
                    // Profile-mode captures derive the sun/moon/sky state from
                    // the simulation clock; map the named time of day onto it
                    // (matching setTimeOfDay) so VULKAN_TIME actually changes
                    // the rendered look after a scene's initialEnvironment.
                    static const double hours[] = {6.0, 9.0, 12.0, 15.0, 18.0, 0.0};
                    simulation_.setTime(hours[i]);
                    climateSnapshotValid_ = false;
                }
                selectionChanged = true;
                break;
            }
        }
    }
    if (selectionChanged) applyImmediately();

    if (const char* v = std::getenv("VULKAN_SNOW")) {
        snow_.enabled = v[0] != '0';
        if (snow_.enabled && snow_.amount <= 0.0f) snow_.amount = 1.0f;
    }
    if (const char* v = std::getenv("VULKAN_SNOW_AMOUNT"))
        snow_.amount = std::max(0.0f, static_cast<float>(std::atof(v)));
    if (const char* v = std::getenv("VULKAN_SNOW_TEMP"))
        snow_.temperatureC = static_cast<float>(std::atof(v));
    if (const char* v = std::getenv("VULKAN_SNOW_HEIGHT"))
        snow_.maxHeight = std::max(0.0f, static_cast<float>(std::atof(v)));

    // Aurora overrides target the live sky block: the per-season enable is an
    // authored palette choice, while a capture needs one deterministic look.
    if (const char* v = std::getenv("VULKAN_AURORA")) {
        if (targets_.sky) {
            targets_.sky->aurora.enabled = v[0] != '0';
            // Enabling with no radiance would render an invisible curtain;
            // lift it to the authored baseline.
            if (targets_.sky->aurora.enabled &&
                targets_.sky->aurora.intensity <= 0.0f) {
                targets_.sky->aurora.intensity = 1.0f;
            }
        }
    }
    if (const char* v = std::getenv("VULKAN_AURORA_INTENSITY")) {
        if (targets_.sky) {
            targets_.sky->aurora.intensity =
                std::max(0.0f, static_cast<float>(std::atof(v)));
        }
    }
    // Switch the procedural aurora pattern by name or numeric id:
    // ifs|fractal, ridged|noise, plasma|curtain, vortex|swirl, vertical|volumetric.
    if (const char* v = std::getenv("VULKAN_AURORA_TYPE")) {
        if (targets_.sky) {
            int type = -1;
            if (equals(v, "ifs") || equals(v, "fractal") ||
                equals(v, "ifs-fractal") || equals(v, "ifs fractal")) {
                type = static_cast<int>(AuroraType::Ifs);
            } else if (equals(v, "ridged") || equals(v, "noise") ||
                       equals(v, "ridged-noise") ||
                       equals(v, "ridged noise")) {
                type = static_cast<int>(AuroraType::RidgedNoise);
            } else if (equals(v, "plasma") || equals(v, "curtain") ||
                       equals(v, "plasma-curtain") ||
                       equals(v, "plasma curtain")) {
                type = static_cast<int>(AuroraType::Plasma);
            } else if (equals(v, "vortex") || equals(v, "swirl") ||
                       equals(v, "plasma-vortex") ||
                       equals(v, "plasma vortex")) {
                type = static_cast<int>(AuroraType::PlasmaVortex);
            } else if (equals(v, "vertical") || equals(v, "volumetric") ||
                       equals(v, "vertical-volumetric") ||
                       equals(v, "vertical volumetric")) {
                type = static_cast<int>(AuroraType::VerticalVolumetric);
            } else {
                type = std::atoi(v);
            }
            type = std::clamp(type, 0, kAuroraTypeCount - 1);
            targets_.sky->aurora.type = static_cast<AuroraType>(type);
        }
    }

    // Phase 3 dynamic weather/cloud evolution overrides. A scenario selects
    // initial conditions (evolving, not frozen); mode/parameters override after.
    {
        bool evChanged = false;
        WeatherEvolutionSettings ev = evolution_.settings();
        if (const char* v = std::getenv("VULKAN_WEATHER_SCENARIO")) {
            WeatherScenario scenario;
            if (weatherScenarioFromString(v, scenario)) {
                applyWeatherScenario(scenario, ev);
                evChanged = true;
            }
        }
        auto readFloatEnv = [&](const char* name, float& field) {
            if (const char* v = std::getenv(name)) {
                field = static_cast<float>(std::atof(v));
                evChanged = true;
            }
        };
        readFloatEnv("VULKAN_WEATHER_HUMIDITY", ev.humidity);
        readFloatEnv("VULKAN_WEATHER_TEMPERATURE", ev.temperatureOffsetC);
        readFloatEnv("VULKAN_WEATHER_PRESSURE", ev.pressureOffsetHpa);
        readFloatEnv("VULKAN_WEATHER_STABILITY", ev.stability);
        readFloatEnv("VULKAN_WEATHER_UPDRAFT", ev.verticalMotion);
        readFloatEnv("VULKAN_WEATHER_CONVECTION", ev.convectiveActivity);
        readFloatEnv("VULKAN_WEATHER_FORMATION", ev.cloudFormationRate);
        readFloatEnv("VULKAN_WEATHER_GROWTH", ev.cloudGrowthRate);
        readFloatEnv("VULKAN_WEATHER_DISSIPATION", ev.cloudDissipationRate);
        readFloatEnv("VULKAN_WEATHER_PRECIP_POTENTIAL", ev.precipitationPotential);
        readFloatEnv("VULKAN_WEATHER_STORM", ev.stormDevelopment);
        readFloatEnv("VULKAN_WEATHER_SHEAR", ev.windShear);
        readFloatEnv("VULKAN_WEATHER_EVOLUTION_SPEED", ev.timeScale);
        if (const char* v = std::getenv("VULKAN_WEATHER_EVOLUTION")) {
            WeatherEvolutionMode mode;
            if (weatherEvolutionModeFromString(v, mode)) {
                ev.mode = mode;
            } else {
                ev.mode = std::atoi(v) != 0 ? WeatherEvolutionMode::Natural
                                            : WeatherEvolutionMode::Disabled;
            }
            evChanged = true;
        }
        if (const char* v = std::getenv("VULKAN_WEATHER_SEED")) {
            ev.seed = static_cast<uint64_t>(std::strtoull(v, nullptr, 10));
            evChanged = true;
        }
        const char* labPreset = std::getenv("VULKAN_WEATHER_LAB");
        const char* labLoad = std::getenv("VULKAN_WEATHER_LAB_LOAD");
        const char* labSave = std::getenv("VULKAN_WEATHER_LAB_SAVE");
        if ((labPreset || labLoad) && ev.mode == WeatherEvolutionMode::Disabled) {
            ev.mode = WeatherEvolutionMode::Natural;
            evChanged = true;
        }
        if (evChanged) {
            if (ev.mode == WeatherEvolutionMode::Disabled &&
                (std::getenv("VULKAN_WEATHER_SCENARIO") != nullptr)) {
                ev.mode = WeatherEvolutionMode::Natural;
            }
            applyWeatherEvolutionSettings(ev, true);
        }
        bool labChanged = false;
        if (labLoad) {
            std::string err;
            if (lab_.loadScenario(labLoad, evolution_, &err)) {
                labChanged = true;
                std::cout << "[WeatherLab] loaded " << labLoad << " ("
                          << lab_.regions().size() << " regions, "
                          << lab_.name() << ")" << std::endl;
            } else {
                std::cerr << "[WeatherLab] failed to load " << labLoad
                          << ": " << err << std::endl;
            }
        }
        if (!labChanged && labPreset) {
            lab_.resetAll();
            auto addLabRegion = [&](WeatherRegionType type, float xKm,
                                    float zKm, float strength) {
                const int idx = lab_.addRegion(type, xKm, zKm);
                if (idx < 0) return;
                lab_.regions()[static_cast<size_t>(idx)].strength = strength;
                lab_.regions()[static_cast<size_t>(idx)].sanitize();
            };
            if (equals(labPreset, "cold-front") || equals(labPreset, "front") ||
                equals(labPreset, "front-line")) {
                const int idx = lab_.addRegion(WeatherRegionType::ColdFront,
                                               60.0f, 0.0f);
                if (idx >= 0) {
                    WeatherRegion& front = lab_.regions()[static_cast<size_t>(idx)];
                    front.strength = 0.9f;
                    front.speedKmh = 28.0f;
                    front.points[0] = glm::vec2(60.0f, -90.0f);
                    front.points[1] = glm::vec2(60.0f, 0.0f);
                    front.points[2] = glm::vec2(60.0f, 90.0f);
                    front.pointCount = 3;
                    front.sanitize();
                }
            } else if (equals(labPreset, "storm") ||
                       equals(labPreset, "storm-cell")) {
                addLabRegion(WeatherRegionType::StormCell, 0.0f, 0.0f, 1.0f);
                addLabRegion(WeatherRegionType::ConvectiveCell, 70.0f, 20.0f,
                             0.8f);
            } else if (equals(labPreset, "low") ||
                       equals(labPreset, "low-pressure")) {
                addLabRegion(WeatherRegionType::LowPressure, 0.0f, 0.0f, 1.0f);
            } else if (equals(labPreset, "high") ||
                       equals(labPreset, "high-pressure")) {
                addLabRegion(WeatherRegionType::HighPressure, 0.0f, 0.0f, 1.0f);
            } else if (equals(labPreset, "convective") ||
                       equals(labPreset, "convective-cell")) {
                addLabRegion(WeatherRegionType::ConvectiveCell, 0.0f, 0.0f,
                             1.0f);
            } else if (equals(labPreset, "precip") ||
                       equals(labPreset, "precipitation")) {
                addLabRegion(WeatherRegionType::PrecipitationRegion, 0.0f, 0.0f,
                             1.0f);
            } else if (equals(labPreset, "wind") ||
                       equals(labPreset, "wind-zone")) {
                const int idx = lab_.addRegion(WeatherRegionType::WindZone,
                                               0.0f, 0.0f);
                if (idx >= 0) {
                    WeatherRegion& wind = lab_.regions()[static_cast<size_t>(idx)];
                    wind.strength = 1.0f;
                    wind.windX = 14.0f;
                    wind.windZ = 4.0f;
                    wind.sanitize();
                }
            } else if (equals(labPreset, "combined") ||
                       equals(labPreset, "mixed")) {
                addLabRegion(WeatherRegionType::LowPressure, -40.0f, 0.0f, 1.0f);
                addLabRegion(WeatherRegionType::ConvectiveCell, 40.0f, 0.0f,
                             0.9f);
                addLabRegion(WeatherRegionType::StormCell, 0.0f, 20.0f, 1.0f);
                addLabRegion(WeatherRegionType::ColdFront, 80.0f, 0.0f, 0.9f);
            }
            labChanged = true;
            std::cout << "[WeatherLab] preset=" << labPreset
                      << " regions=" << lab_.regions().size()
                      << " mode=" << weatherEvolutionModeName(
                             evolution_.settings().mode)
                      << std::endl;
        }
        if (labSave) {
            std::string err;
            if (lab_.saveScenario(labSave, evolution_, &err)) {
                std::cout << "[WeatherLab] saved " << labSave << std::endl;
            } else {
                std::cerr << "[WeatherLab] failed to save " << labSave << ": "
                          << err << std::endl;
            }
        }
        if (evChanged || labChanged) {
            // Advance a small deterministic warm-up so captures show the
            // evolving initial conditions rather than t=0 (optional). Lab
            // forcing is applied each chunk so fronts/storms advect and the
            // fixed-step evolution matches live frames.
            if (const char* warm = std::getenv("VULKAN_WEATHER_EVOLUTION_WARMUP")) {
                const float seconds = std::max(0.0f,
                    static_cast<float>(std::atof(warm)));
                float remaining = seconds;
                while (remaining > 0.0f) {
                    const float chunk = std::min(0.25f, remaining);
                    if (evolution_.settings().mode !=
                        WeatherEvolutionMode::Disabled) {
                        lab_.applyForcing(evolution_, chunk);
                    }
                    evolution_.update(chunk, 15.0f,
                                      evolution_.settings().humidity, 3.0f,
                                      0.0f, 1.0f, false);
                    remaining -= chunk;
                }
            }
            syncWeatherEvolutionDynamics();
        }
    }

    // Dust overrides target the live block (like snow/aurora): enabling with a
    // zero extinction would render nothing, so lift it to the authored baseline.
    if (const char* v = std::getenv("VULKAN_DUST")) {
        dust_.enabled = v[0] != '0';
        if (dust_.enabled && dust_.density <= 0.0f) dust_.density = 0.35f;
    }
    if (const char* v = std::getenv("VULKAN_DUST_DENSITY"))
        dust_.density = std::max(0.0f, static_cast<float>(std::atof(v)));

    // ── Thunderstorm / GPU rain / surface water headless overrides ───────
    if (const char* v = std::getenv("VULKAN_PRECIP")) {
        const int kind = precipitationKindFromString(v);
        if (kind >= 0)
            setPrecipitationKind(static_cast<PrecipitationKind>(kind), true);
    }
    if (const char* v = std::getenv("VULKAN_RAIN"))
        setPrecipitationIntensityOverride(static_cast<float>(std::atof(v)));
    if (const char* v = std::getenv("VULKAN_RAIN_DENSITY"))
        precipitation_.particleDensity = std::clamp(
            static_cast<float>(std::atof(v)), 0.0f, 1.5f);
    if (const char* v = std::getenv("VULKAN_RAIN_VELOCITY"))
        precipitation_.rainVelocity = std::clamp(
            static_cast<float>(std::atof(v)), 0.5f, 30.0f);
    if (const char* v = std::getenv("VULKAN_LIGHTNING_FREQ")) {
        precipitation_.lightningFrequency = std::clamp(
            static_cast<float>(std::atof(v)), 0.0f, 5.0f);
        precipitationTarget_.lightningFrequency = precipitation_.lightningFrequency;
        lightningTimer_ = 0.0f;
    }
    if (const char* v = std::getenv("VULKAN_LIGHTNING_INTENSITY")) {
        precipitation_.lightningIntensity = std::clamp(
            static_cast<float>(std::atof(v)), 0.0f, 4.0f);
        precipitationTarget_.lightningIntensity = precipitation_.lightningIntensity;
    }
    if (const char* v = std::getenv("VULKAN_LIGHTNING_DURATION")) {
        precipitation_.lightningDuration = std::clamp(
            static_cast<float>(std::atof(v)), 0.03f, 2.0f);
        precipitationTarget_.lightningDuration = precipitation_.lightningDuration;
    }
    if (const char* v = std::getenv("VULKAN_LIGHTNING_AZIMUTH"))
        lightningAzimuthOverrideDeg_ = static_cast<float>(std::atof(v));
    if (const char* v = std::getenv("VULKAN_LIGHTNING_ELEVATION"))
        lightningElevationOverrideDeg_ = static_cast<float>(std::atof(v));
    if (const char* v = std::getenv("VULKAN_BOLT_WIDTH")) {
        precipitation_.boltWidth = std::clamp(
            static_cast<float>(std::atof(v)), 0.2f, 4.0f);
        precipitationTarget_.boltWidth = precipitation_.boltWidth;
    }
    if (const char* v = std::getenv("VULKAN_THUNDER_VOLUME")) {
        precipitation_.thunderVolume = std::clamp(
            static_cast<float>(std::atof(v)), 0.0f, 1.0f);
        precipitationTarget_.thunderVolume = precipitation_.thunderVolume;
    }
    if (const char* v = std::getenv("VULKAN_PRECIP_WIND_DIR"))
        precipitation_.windDirectionDeg = static_cast<float>(std::atof(v));
    if (const char* v = std::getenv("VULKAN_PRECIP_WIND_TURB"))
        precipitation_.windTurbulence = std::clamp(
            static_cast<float>(std::atof(v)), 0.0f, 1.5f);
    if (const char* v = std::getenv("VULKAN_SURFACE_WATER"))
        surfaceWater_.enabled = v[0] != '0';
    if (const char* v = std::getenv("VULKAN_WATER_ACCUM"))
        surfaceWater_.accumulationRate = static_cast<float>(std::atof(v));
    if (const char* v = std::getenv("VULKAN_WATER_EVAP"))
        surfaceWater_.evaporationRate = static_cast<float>(std::atof(v));
    if (const char* v = std::getenv("VULKAN_WATER_RETENTION"))
        surfaceWater_.retention = static_cast<float>(std::atof(v));
    if (const char* v = std::getenv("VULKAN_WATER_RUNOFF"))
        surfaceWater_.runoff = static_cast<float>(std::atof(v));
    if (const char* v = std::getenv("VULKAN_WATER_DRAINAGE"))
        surfaceWater_.drainageRate = static_cast<float>(std::atof(v));
    if (const char* v = std::getenv("VULKAN_WATER_PUDDLE"))
        surfaceWater_.puddleThreshold = static_cast<float>(std::atof(v));
    if (const char* v = std::getenv("VULKAN_WATER_RIPPLE"))
        surfaceWater_.rippleIntensity = static_cast<float>(std::atof(v));
    if (const char* v = std::getenv("VULKAN_WATER_WETNESS"))
        surfaceWater_.wetnessResponse = static_cast<float>(std::atof(v));
    if (const char* v = std::getenv("VULKAN_WATER_CELL"))
        surfaceWater_.cellSize = static_cast<float>(std::atof(v));
    clampSurfaceWaterSettings(surfaceWater_);

    // ── Water environment profile headless overrides ─────────────────────
    // VULKAN_WATER_PROFILE=<profile name> loads a complete coherent preset on
    // every water layer; VULKAN_WATER_SUBPROFILE modulates it. Optional
    // per-field overrides let validation A/B a single control.
    if (targets_.water && !targets_.water->empty()) {
        const char* profileEnv = std::getenv("VULKAN_WATER_PROFILE");
        const char* subEnv = std::getenv("VULKAN_WATER_SUBPROFILE");
        bool waterChanged = false;
        if ((profileEnv && *profileEnv) || (subEnv && *subEnv)) {
            const WaterEnvironmentProfile requestedProfile = profileEnv
                ? waterEnvironmentProfileFromName(profileEnv)
                : WaterEnvironmentProfile::Custom;
            const WaterSubProfile requestedSub = subEnv
                ? waterSubProfileFromName(subEnv) : WaterSubProfile::Default;
            for (WaterSettings& water : *targets_.water) {
                WaterEnvironmentProfile useProfile = (profileEnv && *profileEnv)
                    ? requestedProfile : water.environmentProfile;
                WaterProfiles::apply(water, useProfile, requestedSub);
            }
            waterChanged = true;
        }
        if (const char* v = std::getenv("VULKAN_WATER_SPECTRUM")) {
            for (WaterSettings& water : *targets_.water)
                water.waveSpectrumModel = waterWaveSpectrumModelFromName(v);
            waterChanged = true;
        }
        if (const char* v = std::getenv("VULKAN_WATER_COMPONENTS")) {
            for (WaterSettings& water : *targets_.water) {
                water.waveComponentCount = std::clamp(
                    static_cast<int>(std::atoi(v)), 1, 4);
                if (water.waveSpectrumModel == WaterWaveSpectrumModel::Legacy &&
                    water.waveComponentCount > 1)
                    water.waveSpectrumModel = WaterWaveSpectrumModel::Jonswap;
            }
            waterChanged = true;
        }
        if (const char* v = std::getenv("VULKAN_WATER_WAVE_HEIGHT")) {
            for (WaterSettings& water : *targets_.water)
                water.waveAmplitude = static_cast<float>(std::atof(v));
            waterChanged = true;
        }
        if (const char* v = std::getenv("VULKAN_WATER_FLOW_SPEED")) {
            for (WaterSettings& water : *targets_.water)
                water.flowSpeed = static_cast<float>(std::atof(v));
            waterChanged = true;
        }
        if (waterChanged) {
            for (WaterSettings& water : *targets_.water)
                WaterProfiles::clamp(water);
            // Keep the weather tint/caustic/reflection base relative to the
            // loaded profile colours.
            waterBase_.clear();
            waterBase_.reserve(targets_.water->size());
            for (const WaterSettings& water : *targets_.water) {
                waterBase_.push_back({water.waterColor, water.causticColor,
                                      water.reflectionStrength});
            }
            if (targets_.onWaterChanged) targets_.onWaterChanged();
        }
    }
    clampPrecipitationSettings(precipitation_);
    clampPrecipitationSettings(precipitationTarget_);

    const AuroraSettings* aurora = targets_.sky ? &targets_.sky->aurora : nullptr;
    std::cout << "[Weather] season=" << kSeasonNames[static_cast<int>(season_)]
              << " scroll=" << seasonScroll_
              << " weather=" << kPresetNames[static_cast<int>(preset_)]
              << " time=" << kTimeOfDayNames[static_cast<int>(timeOfDay_)]
              << " snow=" << (snow_.enabled ? 1 : 0)
              << " amount=" << snow_.amount
              << " tempC=" << snow_.temperatureC
              << " height=" << snow_.maxHeight
              << " aurora=" << ((aurora && aurora->enabled) ? 1 : 0)
              << " auroraIntensity=" << (aurora ? aurora->intensity : 0.0f)
              << " auroraType="
              << (aurora
                      ? kAuroraTypeNames[std::clamp(
                            static_cast<int>(aurora->type), 0,
                            kAuroraTypeCount - 1)]
                      : kAuroraTypeNames[0])
              << " dust=" << (dust_.enabled ? 1 : 0)
              << " dustDensity=" << dust_.density
              << " precip=" << kPrecipitationKindNames[
                     std::clamp(static_cast<int>(precipitation_.kind), 0,
                                kPrecipitationKindCount - 1)]
              << " rain=" << precipitation_.rainIntensity
              << " lightning=" << precipitation_.lightningFrequency
              << " surfaceWater=" << (surfaceWater_.enabled ? 1 : 0)
              << std::endl;
}

void WeatherSystem::refreshClimateSnapshot() const {
    if (!weatherProfileLoaded_) return;
    climateSnapshot_ = simulation_.evaluate(weatherDocument_);
    climateSnapshotValid_ = true;
}

const WeatherClimateSnapshot& WeatherSystem::climateSnapshot() const {
    if (!climateSnapshotValid_) refreshClimateSnapshot();
    return climateSnapshot_;
}

bool WeatherSystem::applyClimateToTargets(bool explicitApply) {
    if (!weatherProfileLoaded_) return false;
    if (!enabled_) return false;
    const bool autoWeather = simulation_.autoWeather();
    const bool autoAstronomy = simulation_.autoAstronomy();
    if (!explicitApply && !autoWeather && !autoAstronomy) return false;
    climateSnapshotValid_ = false;
    refreshClimateSnapshot();
    State target = climateSnapshot_.state;
    if (climateSnapshot_.lightningFlash > 0.001f) {
        const float flash = climateSnapshot_.lightningFlash;
        target.sunIntensity += 1.8f * flash;
        target.sunColor = glm::mix(target.sunColor, glm::vec3(0.82f, 0.88f, 1.0f),
                                  std::min(1.0f, flash * 0.7f));
        target.skyHorizon += glm::vec3(0.22f, 0.26f, 0.34f) * flash;
        target.skyZenith += glm::vec3(0.10f, 0.13f, 0.20f) * flash;
        target.cloudExposure += 0.45f * flash;
    }
    State captured{};
    capture(captured);
    if (!autoAstronomy || simulation_.manualAuroraOverride()) {
        copyAstronomyLook(captured, target);
        if (simulation_.manualAuroraOverride()) target.aurora = captured.aurora;
    }
    if (!autoWeather) copyWeatherLook(captured, target);
    write(target);
    from_ = target;
    to_ = target;
    transitioning_ = false;
    transitionT_ = 1.0f;
    climateSnapshot_ = simulation_.evaluate(weatherDocument_);
    climateSnapshotValid_ = true;
    syncClimatePrecipitationTarget();
    return true;
}

bool WeatherSystem::applyWeatherProfile(const WeatherDocument& document,
                                        const WeatherProfileReference& reference,
                                        const WeatherSimulationConfig& config,
                                        bool resetClock, std::string* error,
                                        bool applyLook) {
    std::string validationError;
    if (!document.validate(&validationError)) {
        if (error) *error = "weather profile invalid: " + validationError;
        return false;
    }
    if (!reference.validate(&validationError)) {
        if (error) *error = validationError;
        return false;
    }
    if (!reference.profileId.empty() &&
        document.metadata.id != reference.profileId) {
        if (error) *error = "weather profile id mismatch: expected '" +
                            reference.profileId + "', got '" +
                            document.metadata.id + "'";
        return false;
    }
    if (!config.validate(&validationError)) {
        if (error) *error = validationError;
        return false;
    }
    weatherDocument_ = document;
    weatherProfileReference_ = reference;
    weatherProfilePath_ = reference.path;
    weatherProfileLoaded_ = reference.enabled;
    climateSnapshotValid_ = false;
    if (resetClock) {
        simulation_.applyConfig(config);
        simulation_.reset(document);
        simulation_.setAutoAdvance(reference.autoAdvance);
    } else {
        // Climate selection keeps the scene's day duration, speed, civil time,
        // seed, pause state and event progress.
        simulation_.setProfile(document);
    }
    if (applyLook && weatherProfileLoaded_ && enabled_)
        applyClimateToTargets(true);
    return true;
}

void WeatherSystem::clearWeatherProfile() {
    weatherProfileLoaded_ = false;
    weatherProfileReference_ = WeatherProfileReference::mediterraneanDefault();
    weatherProfilePath_.clear();
    weatherDocument_ = WeatherDocument{};
    simulation_.invalidateProfile();
    climateSnapshotValid_ = false;
    syncPresetPrecipitationTarget();
}

void WeatherSystem::setDayDurationMinutes(float minutes) {
    simulation_.setDayDurationMinutes(minutes);
    climateSnapshotValid_ = false;
}

void WeatherSystem::setSimulationSpeed(float speed) {
    simulation_.setSimulationSpeed(speed);
    climateSnapshotValid_ = false;
}

void WeatherSystem::setSimulationSeed(uint64_t seed) {
    simulation_.setSeed(seed);
    climateSnapshotValid_ = false;
    if (weatherProfileLoaded_ && enabled_)
        applyClimateToTargets(true);
}

void WeatherSystem::setSimulationPaused(bool paused) {
    simulation_.setPaused(paused);
    if (!paused && weatherProfileLoaded_ && enabled_)
        applyClimateToTargets(true);
}

void WeatherSystem::syncWeatherEvolutionDynamics() {
    if (!targets_.clouds) return;
    evolution_.writeCloudDynamics(targets_.clouds->dynamics);
}

void WeatherSystem::applyWeatherEvolutionSettings(
    const WeatherEvolutionSettings& settings, bool resetState) {
    if (resetState) {
        evolution_.configure(settings);
    } else {
        evolution_.settings() = settings;
        evolution_.settings().sanitize();
    }
    syncWeatherEvolutionDynamics();
}

void WeatherSystem::resetWeatherEvolution() {
    evolution_.reset();
    syncWeatherEvolutionDynamics();
}

void WeatherSystem::applyWeatherEvolutionForcingAndEffects(float deltaTime) {
    // Gather forcing from the existing climate snapshot / wind / sun. When no
    // climate profile is loaded, use neutral ambient conditions plus the
    // authored wind amplitude so evolution still works in local scenes.
    float ambientTempC = 15.0f;
    float ambientHumidity = 0.5f;
    float windX = 3.0f;
    float windZ = 0.0f;
    if (weatherProfileLoaded_) {
        const WeatherClimateSnapshot& snap = climateSnapshot();
        ambientTempC = snap.temperatureC;
        ambientHumidity = snap.relativeHumidity;
        const float dirRad = snap.windDirectionDeg * 0.017453292519943295f;
        windX = snap.windSpeedMps * std::cos(dirRad);
        windZ = snap.windSpeedMps * std::sin(dirRad);
    } else {
        if (targets_.wind) windX = std::max(targets_.wind->fbmAmplitude, 0.0f);
        static constexpr float kSeasonTempC[kSeasonCount] = {12.0f, 24.0f,
                                                            14.0f, 2.0f};
        ambientTempC = kSeasonTempC[std::clamp(static_cast<int>(season_), 0,
                                               kSeasonCount - 1)];
        ambientHumidity = 0.5f;
    }
    float dayFactor = 1.0f;
    if (targets_.lights) {
        targets_.lights->withFirstDirectional([&](const lighting::DirectionalLight& light) {
            const glm::vec3 dirToSun = -light.getDirection();
            const float y = dirToSun.y;
            dayFactor = std::clamp((y + 0.05f) / 0.23f, 0.0f, 1.0f);
            dayFactor = dayFactor * dayFactor * (3.0f - 2.0f * dayFactor);
        });
    }
    const float safeDt = std::max(deltaTime, 0.0f);
    // Weather Lab regions apply external forcing to the shared evolution
    // state before the fixed-step update; direct storm/front systems map into
    // the evolution settings/state that the shader field consumes.
    lab_.applyForcing(evolution_, simulation_.paused() ? 0.0f : safeDt);
    evolution_.update(safeDt, ambientTempC, ambientHumidity, windX, windZ,
                      dayFactor, simulation_.paused());
    syncWeatherEvolutionDynamics();
    if (targets_.clouds) {
        targets_.clouds->dynamics.visibilityKm = evolution_.state().visibilityKm;
    }
    const WeatherEvolutionSettings& ev = evolution_.settings();
    if (ev.mode == WeatherEvolutionMode::Disabled || !ev.autoPrecipitation ||
        !precipitation_.automatic) {
        return;
    }
    const WeatherEvolutionState& st = evolution_.state();
    precipitation_.enabled = true;
    precipitationTarget_.enabled = true;
    precipitationTarget_.rainIntensity =
        std::clamp(st.precipitationRate, 0.0f, 4.0f);
    const float storm = std::clamp(st.stormIntensity, 0.0f, 1.0f);
    const float lightningFreq = storm > 0.35f
        ? (0.08f + 0.75f * storm) * std::clamp(st.precipitationPotential, 0.0f, 1.0f)
        : 0.0f;
    precipitationTarget_.lightningFrequency = lightningFreq;
    precipitation_.lightningFrequency = lightningFreq;
    precipitationTarget_.lightningIntensity = 0.45f + storm;
    precipitation_.lightningIntensity = precipitationTarget_.lightningIntensity;
}

void WeatherSystem::resetSimulation() {
    if (weatherProfileLoaded_)
        simulation_.reset(weatherDocument_);
    else
        simulation_.resetClock();
    evolution_.reset();
    syncWeatherEvolutionDynamics();
    climateSnapshotValid_ = false;
    if (weatherProfileLoaded_ && enabled_)
        applyClimateToTargets(true);
}

void WeatherSystem::setAutoAdvance(bool value) {
    simulation_.setAutoAdvance(value);
}

void WeatherSystem::setAutoWeather(bool value) {
    simulation_.setAutoWeather(value);
    climateSnapshotValid_ = false;
    if (weatherProfileLoaded_ && enabled_)
        applyClimateToTargets(true);
}

void WeatherSystem::setAutoAstronomy(bool value) {
    simulation_.setAutoAstronomy(value);
    climateSnapshotValid_ = false;
    if (weatherProfileLoaded_ && enabled_)
        applyClimateToTargets(true);
}

void WeatherSystem::setManualWeatherOverride(bool value) {
    simulation_.setManualWeatherOverride(value);
    climateSnapshotValid_ = false;
    if (weatherProfileLoaded_ && enabled_)
        applyClimateToTargets(true);
}

void WeatherSystem::returnToAutomaticWeather() {
    simulation_.returnToAutomaticWeather();
    climateSnapshotValid_ = false;
    if (weatherProfileLoaded_ && enabled_)
        applyClimateToTargets(true);
}

void WeatherSystem::setManualAuroraOverride(bool value) {
    simulation_.setManualAuroraOverride(value);
    if (!value && weatherProfileLoaded_ && enabled_) {
        climateSnapshotValid_ = false;
        applyClimateToTargets(true);
    }
}

void WeatherSystem::setSimulatedDate(int year, int month, int day) {
    simulation_.setDate(year, month, day);
    climateSnapshotValid_ = false;
    if (weatherProfileLoaded_ && enabled_ && !simulation_.paused())
        applyClimateToTargets(true);
}

void WeatherSystem::setSimulatedTime(double hour, double minute, double second) {
    simulation_.setTime(hour, minute, second);
    climateSnapshotValid_ = false;
    if (weatherProfileLoaded_ && enabled_)
        applyClimateToTargets(true);
}

bool WeatherSystem::exportCurrentAsWeatherDocument(const std::string& id,
                                                   const std::string& name,
                                                   WeatherDocument& out) const {
    WeatherDocument document = weatherProfileLoaded_ ? weatherDocument_
                                                     : WeatherDocument{};
    if (!id.empty()) document.metadata.id = id;
    if (!name.empty()) document.metadata.name = name;
    if (document.metadata.id.empty()) document.metadata.id = "custom-climate";
    if (document.metadata.name.empty()) document.metadata.name = document.metadata.id;
    if (document.metadata.description.empty())
        document.metadata.description = "Exported from Animation Studio Weather editor";
    if (document.metadata.classificationSystem.empty())
        document.metadata.classificationSystem = "Koppen-Geiger";
    if (document.metadata.classificationCodes.empty())
        document.metadata.classificationCodes = {"Csa"};
    if (document.metadata.regions.empty())
        document.metadata.regions = {"Custom"};
    if (document.metadata.humidityCharacteristics.empty())
        document.metadata.humidityCharacteristics = "Scene-authored weather look";
    if (document.metadata.characteristics.empty())
        document.metadata.characteristics = "Scene-authored weather look";
    State live{};
    capture(live);
    if (!document.seasonalPhases.empty()) {
        size_t phaseIndex = 0;
        if (weatherProfileLoaded_) {
            const WeatherClimateSnapshot& snap = climateSnapshot();
            for (size_t i = 0; i < document.seasonalPhases.size(); ++i) {
                if (document.seasonalPhases[i].containsDate(snap.month, snap.day)) {
                    phaseIndex = i; break;
                }
            }
        }
        const std::string& paletteName = document.seasonalPhases[phaseIndex].paletteName;
        if (!paletteName.empty()) document.seasonalPalettes[paletteName] = live;
    }
    std::string validationError;
    if (!document.validate(&validationError)) return false;
    out = std::move(document);
    return true;
}

void WeatherSystem::apply() {
    if (!enabled_) return;
    if (weatherProfileLoaded_) {
        applyClimateToTargets(true);
        return;
    }
    syncPresetPrecipitationTarget();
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
    if (weatherProfileLoaded_) {
        if (enabled_) applyClimateToTargets(true);
        return;
    }
    syncPresetPrecipitationTarget();
    to_ = computeTarget();
    from_ = to_;
    transitioning_ = false;
    transitionT_ = 1.0f;
    if (enabled_) write(to_);
}

void WeatherSystem::update(float deltaTime) {
    if (enabled_) {
        // Climate forces the evolution layer first so automatic weather for
        // this frame sees the latest simulated time/temperature/humidity.
        if (weatherProfileLoaded_ && !simulation_.paused()) {
            simulation_.advance(deltaTime, weatherDocument_);
            climateSnapshotValid_ = false;
            if (simulation_.autoWeather() || simulation_.autoAstronomy()) {
                applyClimateToTargets(false);
            }
        }
        applyWeatherEvolutionForcingAndEffects(deltaTime);
    }
    updateWeatherEffects(deltaTime);
    if (!enabled_) return;
    if (weatherProfileLoaded_) {
        // Simulation was advanced above; nothing further here.
    }

    // Continuous moon orbit. The phase is live state on SkySettings (not a
    // palette value), so transitions never reset it; the period is the real
    // 27.3217-day sidereal month scaled by moon.orbitSpeed.
    if (targets_.sky && targets_.sky->moon.autoOrbit) {
        constexpr float kSiderealMonthSeconds = 27.321661f * 86400.0f;
        const float speed = std::max(targets_.sky->moon.orbitSpeed, 0.0f);
        const float degPerSecond = 360.0f / kSiderealMonthSeconds * speed;
        targets_.sky->moon.orbitPhaseDeg =
            std::fmod(targets_.sky->moon.orbitPhaseDeg +
                          std::max(deltaTime, 0.0f) * degPerSecond,
                      360.0f);
    }

    if (!transitioning_) return;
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

void WeatherSystem::setPrecipitationKind(PrecipitationKind kind, bool manual) {
    if (static_cast<int>(kind) < 0 ||
        static_cast<int>(kind) >= kPrecipitationKindCount) {
        kind = PrecipitationKind::NoRain;
    }
    PrecipitationSettings target = defaultPrecipitationSettings(kind);
    preservePrecipitationTunables(precipitation_, target);
    target.enabled = precipitation_.enabled;
    target.automatic = !manual;
    precipitationTarget_ = target;
    precipitation_.kind = kind;
    precipitation_.automatic = target.automatic;
    copyPrecipitationControls(precipitationTarget_, precipitation_);
    // Preserve the current smoothed intensity; updateWeatherEffects() moves
    // it toward the new condition's target.
    precipitation_.rainIntensity = std::clamp(precipitation_.rainIntensity,
                                              0.0f, 4.0f);
    if (precipitation_.manualIntensity >= 0.0f)
        precipitationTarget_.rainIntensity = std::clamp(precipitation_.manualIntensity,
                                                        0.0f, 4.0f);
    if (precipitation_.lightningFrequency > 0.0f) lightningTimer_ = 0.0f;
}

void WeatherSystem::setAutomaticPrecipitation(bool automatic) {
    precipitation_.automatic = automatic;
    precipitationTarget_.automatic = automatic;
    if (!automatic) {
        precipitationTarget_ = precipitation_;
        return;
    }
    if (weatherProfileLoaded_) {
        climateSnapshotValid_ = false;
        refreshClimateSnapshot();
        syncClimatePrecipitationTarget();
    } else {
        syncPresetPrecipitationTarget();
    }
}

void WeatherSystem::setPrecipitationIntensityOverride(float intensity) {
    if (!std::isfinite(intensity)) return;
    const float clamped = std::clamp(intensity, 0.0f, 4.0f);
    if (clamped <= 0.0f && intensity < 0.0f) {
        precipitation_.manualIntensity = -1.0f;
        precipitationTarget_.manualIntensity = -1.0f;
        const PrecipitationSettings def =
            defaultPrecipitationSettings(precipitationTarget_.kind);
        precipitationTarget_.rainIntensity = def.rainIntensity;
        return;
    }
    precipitation_.manualIntensity = clamped;
    precipitationTarget_.manualIntensity = clamped;
    precipitationTarget_.rainIntensity = clamped;
}

bool WeatherSystem::popThunderEvent(ThunderEvent& out) {
    for (int i = 0; i < lightning_.thunderCount; ++i) {
        if (!lightning_.thunder[i].ready) continue;
        out = lightning_.thunder[i];
        for (int j = i + 1; j < lightning_.thunderCount; ++j)
            lightning_.thunder[j - 1] = lightning_.thunder[j];
        --lightning_.thunderCount;
        return true;
    }
    return false;
}

void WeatherSystem::applyAutomaticPrecipitationTarget(PrecipitationKind kind,
                                                       float targetIntensity) {
    if (!precipitation_.automatic) return;
    targetIntensity = std::clamp(targetIntensity, 0.0f, 4.0f);
    if (precipitation_.manualIntensity >= 0.0f)
        targetIntensity = std::clamp(precipitation_.manualIntensity, 0.0f, 4.0f);
    const bool kindChanged = precipitationTarget_.kind != kind;
    PrecipitationSettings target = kindChanged
        ? defaultPrecipitationSettings(kind)
        : precipitationTarget_;
    target.automatic = true;
    preservePrecipitationTunables(precipitation_, target);
    target.rainIntensity = targetIntensity;
    precipitationTarget_ = target;
    if (kindChanged) {
        precipitation_.kind = kind;
        precipitation_.automatic = true;
        copyPrecipitationControls(precipitationTarget_, precipitation_);
        if (precipitation_.lightningFrequency > 0.0f) lightningTimer_ = 0.0f;
    }
}

void WeatherSystem::syncPresetPrecipitationTarget() {
    if (!precipitation_.automatic) return;
    const PrecipitationKind kind = presetPrecipitationKind(preset_);
    const PrecipitationSettings def = defaultPrecipitationSettings(kind);
    applyAutomaticPrecipitationTarget(kind, def.rainIntensity);
}

void WeatherSystem::syncClimatePrecipitationTarget() {
    if (!precipitation_.automatic) return;
    const WeatherClimateSnapshot& snap = climateSnapshot_;
    const std::string& event = snap.activeWeatherEvent;
    const bool eventThunder = event.find("Thunderstorm") != std::string::npos ||
                              event.find("Lightning") != std::string::npos;
    const bool thunder = snap.lightningActive || snap.preset == Preset::Storm ||
                         eventThunder;
    PrecipitationKind kind = PrecipitationKind::NoRain;
    float intensity = 0.0f;
    const float rain = std::max(0.0f, snap.rainIntensity);
    if (thunder || rain > 0.01f || snap.preset == Preset::Rain) {
        float ri = rain;
        if (snap.preset == Preset::Rain) ri = std::max(ri, 1.0f);
        if (snap.preset == Preset::Storm) ri = std::max(ri, 1.35f);
        if (eventThunder) ri = std::max(ri, 1.8f);
        ri = std::clamp(ri, 0.05f, 4.0f);
        if (thunder) {
            kind = ri > 2.6f ? PrecipitationKind::SevereThunderstorm
                             : PrecipitationKind::Thunderstorm;
        } else if (ri < 0.30f) kind = PrecipitationKind::Drizzle;
        else if (ri < 0.65f) kind = PrecipitationKind::LightRain;
        else if (ri < 1.40f) kind = PrecipitationKind::ModerateRain;
        else if (ri < 2.30f) kind = PrecipitationKind::HeavyRain;
        else kind = PrecipitationKind::TorrentialRain;
        intensity = ri;
    }
    applyAutomaticPrecipitationTarget(kind, intensity);
}

void WeatherSystem::spawnLightningStrike(float scale) {
    LightningRuntime& rt = lightning_;
    const float azRand = unitFromBits(nextSplitMix64(rt.rngState));
    const float elevRand = unitFromBits(nextSplitMix64(rt.rngState));
    const float elevDeg = lightningElevationOverrideDeg_ >= 0.0f
        ? std::clamp(lightningElevationOverrideDeg_, 5.0f, 85.0f)
        : 16.0f + elevRand * 54.0f;
    const float az = lightningAzimuthOverrideDeg_ >= 0.0f
        ? glm::radians(lightningAzimuthOverrideDeg_)
        : azRand * 6.28318530718f;
    const float elev = glm::radians(elevDeg);
    glm::vec3 dir(std::cos(elev) * std::sin(az), std::sin(elev),
                  std::cos(elev) * std::cos(az));
    dir = glm::normalize(dir);
    const float distance = 600.0f +
        unitFromBits(nextSplitMix64(rt.rngState)) * 1200.0f;
    const float intensity = std::max(0.05f,
        precipitation_.lightningIntensity * scale *
        (0.7f + 0.5f * unitFromBits(nextSplitMix64(rt.rngState))));
    LightningStrike strike;
    strike.active = true;
    strike.id = rt.nextStrikeId++;
    strike.seed = static_cast<uint32_t>(nextSplitMix64(rt.rngState) >> 32u);
    strike.age = 0.0f;
    strike.duration = std::max(0.04f,
        precipitation_.lightningDuration *
        (0.72f + 0.56f * unitFromBits(nextSplitMix64(rt.rngState))));
    strike.intensity = intensity;
    strike.distance = distance;
    strike.color = glm::vec3(0.72f, 0.82f, 1.0f);
    strike.direction = dir;
    strike.flash = intensity;
    rt.strike = strike;
    ++rt.totalStrikes;
    if (rt.thunderCount < LightningRuntime::kMaxThunderEvents) {
        ThunderEvent ev;
        ev.id = strike.id;
        ev.seed = strike.seed;
        ev.delaySeconds = distance / 343.0f;
        ev.remainingSeconds = ev.delaySeconds;
        ev.volume = std::clamp(precipitation_.thunderVolume *
                                   std::min(intensity, 1.5f), 0.0f, 1.0f);
        ev.intensity = intensity;
        ev.ready = false;
        rt.thunder[rt.thunderCount++] = ev;
        ++rt.totalThunderEvents;
    }
}

void WeatherSystem::updateLightning(float dt) {
    LightningRuntime& rt = lightning_;
    if (rt.strike.active) {
        rt.strike.age += dt;
        const float p = rt.strike.age / std::max(rt.strike.duration, 1.0e-4f);
        if (p >= 1.0f) {
            rt.strike.active = false;
            rt.strike.flash = 0.0f;
        } else {
            const float seedPhase =
                static_cast<float>((rt.strike.seed >> 8u) & 255u) * (1.0f / 255.0f);
            const float main = std::exp(-p * 5.5f);
            const float p2 = (p - (0.22f + 0.08f * seedPhase)) / 0.055f;
            const float p3 = (p - (0.48f + 0.10f * seedPhase)) / 0.045f;
            const float env = main * 0.70f + 0.45f * std::exp(-p2 * p2) +
                              0.28f * std::exp(-p3 * p3);
            rt.strike.flash = std::clamp(
                rt.strike.intensity * env * (0.75f + 0.35f * seedPhase),
                0.0f, 4.0f);
        }
    }
    for (int i = 0; i < rt.thunderCount; ++i) {
        ThunderEvent& ev = rt.thunder[i];
        if (ev.ready) continue;
        ev.remainingSeconds -= dt;
        if (ev.remainingSeconds <= 0.0f) {
            ev.remainingSeconds = 0.0f;
            ev.ready = true;
        }
    }
    const float rate = (enabled_ && precipitation_.enabled)
        ? precipitation_.lightningFrequency : 0.0f;
    if (rate <= 0.0001f) {
        lightningTimer_ = std::min(lightningTimer_, 0.25f);
        if (!precipitation_.enabled || !enabled_) {
            rt.strike.active = false;
            rt.strike.flash = 0.0f;
        }
        return;
    }
    lightningTimer_ -= dt;
    if (!rt.strike.active && lightningTimer_ <= 0.0f) {
        spawnLightningStrike(1.0f);
        const float jitter = 0.6f + 0.8f * unitFromBits(nextSplitMix64(rt.rngState));
        lightningTimer_ = jitter / std::max(rate, 0.01f);
    }
}

void WeatherSystem::updateWeatherEffects(float deltaTime) {
    const float dt = std::clamp(deltaTime, 0.0f, 0.1f);
    effectClock_ += dt;
    if (!precipitation_.automatic && !precipitation_.enabled) {
        precipitationTarget_.rainIntensity = 0.0f;
    }
    if (transitionSeconds_ <= 0.001f) {
        precipitation_.rainIntensity = precipitationTarget_.rainIntensity;
    } else {
        const float tau = std::max(transitionSeconds_ * 0.75f, 0.05f);
        const float alpha = 1.0f - std::exp(-dt / tau);
        precipitation_.rainIntensity +=
            (precipitationTarget_.rainIntensity - precipitation_.rainIntensity) *
            std::clamp(alpha, 0.0f, 1.0f);
    }
    clampPrecipitationSettings(precipitation_);
    clampSurfaceWaterSettings(surfaceWater_);
    updateLightning(dt);
}

void WeatherSystem::save(std::ostream& out) const {
    using detail::writeBlock;
    using detail::writeValue;
    // Version 2 added the aurora block to the season palettes (`State` grew an
    // `AuroraSettings` member); version 3 added the dust block (`State` grew a
    // `DustSettings` member and the live `dust_` block is written); version 4
    // added `AuroraSettings::type`; version 5 extends `MoonSettings` with the
    // Moon Illusion, refraction/compression, halo and Moonlight controls inside
    // `State::moon`; version 6 appends the climate profile/reference,
    // simulation configuration and deterministic clock/event state; version 7
    // appends precipitation/thunderstorm, surface-water and lightning state. Version 5
    // streams remain readable with Mediterranean/24-minute defaults; other
    // older documents are rejected instead of being misread with the wrong
    // block size.
    constexpr uint32_t kSaveVersion = 10;
    writeValue(out, kSaveVersion);
    writeValue(out, static_cast<uint8_t>(enabled_ ? 1u : 0u));
    writeValue(out, static_cast<int32_t>(season_));
    writeValue(out, static_cast<int32_t>(preset_));
    writeValue(out, static_cast<int32_t>(timeOfDay_));
    writeValue(out, seasonScroll_);
    writeValue(out, transitionSeconds_);
    writeBlock(out, seasons_);
    writeBlock(out, snow_);
    writeBlock(out, dust_);
    writeValue(out, foliageTint_);
    writeValue(out, foliageTintStrength_);

    // Version 6: scene-level climate profile reference, configurable day
    // duration/speed/seed and deterministic simulation clock/event state.
    writeString(out, weatherProfilePath_);
    writeString(out, weatherProfileReference_.path);
    writeString(out, weatherProfileReference_.profileId);
    writeValue(out, static_cast<uint8_t>(weatherProfileReference_.enabled ? 1u : 0u));
    writeValue(out, static_cast<uint8_t>(weatherProfileReference_.autoAdvance ? 1u : 0u));
    writeValue(out, static_cast<uint8_t>(weatherProfileLoaded_ ? 1u : 0u));
    const WeatherSimulationConfig& cfg = simulation_.config();
    writeValue(out, cfg.dayDurationMinutes);
    writeValue(out, cfg.simulationSpeed);
    writeValue(out, cfg.seed);
    writeValue(out, static_cast<int32_t>(cfg.startYear));
    writeValue(out, static_cast<int32_t>(cfg.startMonth));
    writeValue(out, static_cast<int32_t>(cfg.startDay));
    writeValue(out, cfg.startHour);
    writeValue(out, static_cast<int32_t>(simulation_.year()));
    writeValue(out, static_cast<int32_t>(simulation_.month()));
    writeValue(out, static_cast<int32_t>(simulation_.day()));
    writeValue(out, simulation_.hour());
    writeValue(out, simulation_.simulatedSeconds());
    writeValue(out, static_cast<uint8_t>(simulation_.paused() ? 1u : 0u));
    writeValue(out, static_cast<uint8_t>(simulation_.autoAdvance() ? 1u : 0u));
    writeValue(out, static_cast<uint8_t>(simulation_.autoWeather() ? 1u : 0u));
    writeValue(out, static_cast<uint8_t>(simulation_.autoAstronomy() ? 1u : 0u));
    writeValue(out, static_cast<uint8_t>(simulation_.manualWeatherOverride() ? 1u : 0u));
    writeValue(out, static_cast<int32_t>(simulation_.manualPreset()));
    writeValue(out, static_cast<uint8_t>(simulation_.manualAuroraOverride() ? 1u : 0u));
    writeString(out, weatherProfileLoaded_ ? weatherDocument_.serialize() : std::string());
    // Version 7: precipitation/thunderstorm/surface-water live blocks and the
    // deterministic lightning runtime + effect clocks.
    writeBlock(out, precipitation_);
    writeBlock(out, precipitationTarget_);
    writeBlock(out, surfaceWater_);
    writeBlock(out, lightning_);
    writeValue(out, effectClock_);
    writeValue(out, lightningTimer_);
    // Version 8: Phase 3 dynamic weather/cloud evolution settings + state.
    // Version 9 appends the Phase 6 surface wetness/evaporation fields to the
    // evolution state (older v8 state blocks read with prefix compat).
    writeBlock(out, evolution_.settings());
    writeBlock(out, evolution_.state());
    // Version 10: Weather Lab regions/checkpoints/experiments JSON.
    writeString(out, lab_.serialize(evolution_));
}

bool WeatherSystem::load(std::istream& in) {
    using detail::readBlock;
    using detail::readValue;
    static_assert(std::is_trivially_copyable_v<State>,
                  "weather::State must be a POD for scene serialization");
    uint32_t version = 0;
    uint8_t enabled = 1;
    int32_t season = 0;
    int32_t preset = 0;
    int32_t timeOfDay = 0;
    float seasonScroll = 0.0f;
    float transitionSeconds = 0.0f;
    std::array<State, kSeasonCount> seasons{};
    SnowSettings snow{};
    DustSettings dust{};
    glm::vec3 foliageTint(0.25f, 0.48f, 0.14f);
    float foliageTintStrength = 0.0f;

    if (!readValue(in, version) ||
        (version != 5 && version != 6 && version != 7 && version != 8 &&
         version != 9 && version != 10)) {
        return false;
    }
    if (!readValue(in, enabled) || !readValue(in, season) ||
        !readValue(in, preset) || !readValue(in, timeOfDay) ||
        !readValue(in, seasonScroll) || !readValue(in, transitionSeconds)) {
        return false;
    }
    if (season < 0 || season >= kSeasonCount || preset < 0 ||
        preset >= kPresetCount || timeOfDay < 0 ||
        timeOfDay >= kTimeOfDayCount) {
        return false;
    }
    if (!readBlock(in, seasons) || !readBlock(in, snow) ||
        !readBlock(in, dust) || !readValue(in, foliageTint) ||
        !readValue(in, foliageTintStrength)) {
        return false;
    }

    enabled_ = enabled != 0;
    season_ = static_cast<Season>(season);
    preset_ = static_cast<Preset>(preset);
    timeOfDay_ = static_cast<TimeOfDay>(timeOfDay);
    seasonScroll_ = std::clamp(seasonScroll, 0.0f,
                               static_cast<float>(kSeasonCount));
    transitionSeconds_ = std::clamp(transitionSeconds, 0.0f, 30.0f);
    // A live blend is transient: settle it on load rather than resuming a
    // partial palette across save/load (also keeps resaves bit-identical).
    transitioning_ = false;
    transitionT_ = 1.0f;
    from_ = State{};
    to_ = State{};
    for (State& state : seasons) {
        state.aurora.type = static_cast<AuroraType>(std::clamp(
            static_cast<int>(state.aurora.type), 0, kAuroraTypeCount - 1));
    }
    seasons_ = seasons;
    snow_ = snow;
    dust_ = sanitizeDust(dust);
    foliageTint_ = foliageTint;
    foliageTintStrength_ = std::clamp(foliageTintStrength, 0.0f, 1.0f);
    configured_ = true;
    // Derived from the live water targets on the next write; the authored
    // per-layer look is captured again when the scene is rebound.
    waterBase_.clear();

    // Keep the snow ramp well-formed even if the file was hand-edited.
    if (snow_.meltTempC <= snow_.freezeTempC + 0.01f) {
        snow_.meltTempC = snow_.freezeTempC + 0.01f;
    }
    if (snow_.slopeStart >= snow_.slopeFull) {
        if (snow_.slopeStart < 1.0f) {
            snow_.slopeFull = snow_.slopeStart + 0.01f;
        } else {
            snow_.slopeStart = 0.99f;
            snow_.slopeFull = 1.0f;
        }
    }

    weatherProfileLoaded_ = false;
    weatherProfilePath_.clear();
    weatherProfileReference_ = WeatherProfileReference::mediterraneanDefault();
    simulation_ = WeatherSimulation{};
    climateSnapshotValid_ = false;

    if (version >= 6) {
        std::string path, refPath, refId;
        uint8_t refEnabled = 1, refAutoAdvance = 1, profileLoaded = 0;
        WeatherSimulationConfig cfg;
        int32_t startYear = 2026, startMonth = 6, startDay = 21;
        double startHour = 12.0;
        int32_t simYear = 2026, simMonth = 6, simDay = 21;
        double simHour = 12.0, simElapsed = 0.0;
        uint8_t paused = 0, autoAdvance = 1, autoWeather = 1, autoAstronomy = 1;
        uint8_t manualWeather = 0, manualAurora = 0;
        int32_t manualPreset = static_cast<int32_t>(Preset::PartlyCloudy);
        if (!readString(in, path) || !readString(in, refPath) ||
            !readString(in, refId) ||
            !readValue(in, refEnabled) || !readValue(in, refAutoAdvance) ||
            !readValue(in, profileLoaded) ||
            !readValue(in, cfg.dayDurationMinutes) ||
            !readValue(in, cfg.simulationSpeed) || !readValue(in, cfg.seed) ||
            !readValue(in, startYear) || !readValue(in, startMonth) ||
            !readValue(in, startDay) || !readValue(in, startHour) ||
            !readValue(in, simYear) || !readValue(in, simMonth) ||
            !readValue(in, simDay) || !readValue(in, simHour) ||
            !readValue(in, simElapsed) || !readValue(in, paused) ||
            !readValue(in, autoAdvance) || !readValue(in, autoWeather) ||
            !readValue(in, autoAstronomy) || !readValue(in, manualWeather) ||
            !readValue(in, manualPreset) || !readValue(in, manualAurora)) {
            return false;
        }
        std::string profileJson;
        if (!readString(in, profileJson)) return false;
        cfg.startYear = startYear;
        cfg.startMonth = startMonth;
        cfg.startDay = startDay;
        cfg.startHour = startHour;
        cfg.clamp();
        weatherProfilePath_ = std::move(path);
        weatherProfileReference_.path = refPath.empty()
            ? weatherProfileReference_.path : refPath;
        weatherProfileReference_.profileId = refId.empty()
            ? weatherProfileReference_.profileId : refId;
        weatherProfileReference_.enabled = refEnabled != 0;
        weatherProfileReference_.autoAdvance = refAutoAdvance != 0;
        simulation_.applyConfig(cfg);
        if (!profileJson.empty()) {
            WeatherDocument document;
            std::string docError;
            if (!document.deserialize(profileJson, &docError)) return false;
            weatherDocument_ = std::move(document);
            weatherProfileLoaded_ = profileLoaded != 0 && refEnabled != 0;
            simulation_.setProfile(weatherDocument_);
        }
        simulation_.restoreClockState(simYear, simMonth, simDay, simHour,
                                      simElapsed);
        simulation_.setPaused(paused != 0);
        simulation_.setAutoAdvance(autoAdvance != 0);
        simulation_.setAutoWeather(autoWeather != 0);
        simulation_.setAutoAstronomy(autoAstronomy != 0);
        simulation_.setManualPreset(static_cast<Preset>(
            std::clamp(manualPreset, 0, kPresetCount - 1)));
        simulation_.setManualWeatherOverride(manualWeather != 0);
        simulation_.setManualAuroraOverride(manualAurora != 0);
    }
    precipitation_ = defaultPrecipitationSettings(PrecipitationKind::NoRain);
    precipitation_.automatic = true;
    precipitationTarget_ = precipitation_;
    surfaceWater_ = SurfaceWaterSettings{};
    clampSurfaceWaterSettings(surfaceWater_);
    lightning_ = LightningRuntime{};
    effectClock_ = 0.0f;
    lightningTimer_ = 0.0f;
    if (version >= 7) {
        if (!readBlock(in, precipitation_) ||
            !readBlock(in, precipitationTarget_) ||
            !readBlock(in, surfaceWater_) ||
            !readBlock(in, lightning_) ||
            !readValue(in, effectClock_) ||
            !readValue(in, lightningTimer_)) {
            return false;
        }
        clampPrecipitationSettings(precipitation_);
        clampPrecipitationSettings(precipitationTarget_);
        clampSurfaceWaterSettings(surfaceWater_);
    } else {
        syncPresetPrecipitationTarget();
    }
    evolution_.configure(WeatherEvolutionSettings{});
    if (version >= 8) {
        WeatherEvolutionSettings evSettings;
        if (!readBlock(in, evSettings)) return false;
        WeatherEvolutionState evState;
        if (version >= 10) {
            if (!readBlock(in, evState)) return false;
        } else {
            // Older evolution states lack later appended fields (Phase 6
            // wetness / Phase 7 external forcing): read the stored prefix onto
            // the default-initialised state.
            uint32_t size = 0;
            if (!readValue(in, size) || size > 16u * 1024u * 1024u) return false;
            const size_t copy = std::min<size_t>(size, sizeof(evState));
            if (copy > 0) in.read(reinterpret_cast<char*>(&evState),
                                  static_cast<std::streamsize>(copy));
            if (!in) return false;
            if (size > copy)
                in.seekg(static_cast<std::streamoff>(size - copy), std::ios::cur);
            if (!in) return false;
        }
        evSettings.sanitize();
        evolution_.configure(evSettings);
        evolution_.state() = evState;
        evolution_.updateStage();
    }
    lab_.resetAll();
    if (version >= 10) {
        std::string labJson;
        if (!readString(in, labJson)) return false;
        if (!labJson.empty()) {
            std::string labError;
            if (!lab_.deserialize(labJson, evolution_, &labError)) return false;
        }
    }
    syncWeatherEvolutionDynamics();
    return true;
}

} // namespace weather
