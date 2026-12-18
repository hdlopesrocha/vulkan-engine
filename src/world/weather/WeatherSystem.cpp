#include "src/world/weather/WeatherSystem.hpp"

#include "src/world/lighting/LightCollection.hpp"
#include "src/world/weather/detail/WeatherSerialize.hpp"

#include <algorithm>
#include <istream>
#include <ostream>
#include <cctype>
#include <cmath>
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

} // namespace

WeatherSystem::WeatherSystem(Targets targets) { configure(std::move(targets)); }

void WeatherSystem::configure(Targets targets) {
    targets_ = std::move(targets);
    initializePalettes();
    configured_ = true;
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
}

void WeatherSystem::rebindTargets(Targets targets) {
    targets_ = std::move(targets);
    if (!configured_) {
        initializePalettes();
        configured_ = true;
    }
    // Scene switch/reload: never leak the outgoing scene's blend into the
    // incoming environment.
    transitioning_ = false;
    transitionT_ = 1.0f;
    from_ = State{};
    to_ = State{};
}

State WeatherSystem::builtInSeason(Season value) { return builtInSeasonState(value); }

State WeatherSystem::computeTarget() const {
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
    if (targets_.lights) {
        targets_.lights->withFirstDirectional([&](lighting::DirectionalLight& light) {
            light.setColor(state.sunColor);
            light.setIntensity(state.sunIntensity);
            // Weather authors elevation above the horizon; DirectionalLight
            // stores the direction from the light toward the scene (inverted Y).
            light.setFromSpherical(state.sunAzimuthDeg, -state.sunElevationDeg);
        });
    }
    if (targets_.sky) {
        SkySettings& sky = *targets_.sky;
        sky.horizonColor = state.skyHorizon;
        sky.zenithColor = state.skyZenith;
        sky.warmth = state.skyWarmth;
        sky.exponent = state.skyExponent;
        sky.sunFlare = state.sunFlare;
        // Celestial blocks are copied whole. `moon.orbitPhaseDeg` is live
        // state advanced by update(), not a palette value, so read it before
        // the assignment and restore it: a weather write (including every
        // transition tick) must never snap the orbit back to the palette.
        const MoonSettings liveMoon = sky.moon;
        sky.night = state.night;
        sky.stars = state.stars;
        sky.moon = sanitizeMoon(state.moon);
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
        AuroraSettings aurora = state.aurora;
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
    if (targets_.wind) {
        targets_.wind->fbmAmplitude = state.windAmplitude;
        targets_.wind->speed = state.windSpeed;
    }
    foliageTint_ = state.foliageTint;
    foliageTintStrength_ = std::clamp(state.foliageTintStrength, 0.0f, 1.0f);
    snow_ = state.snow;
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
    dust_ = sanitizeDust(state.dust);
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

void WeatherSystem::applyEnvOverrides() {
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
                selectionChanged = true;
                break;
            }
        }
    }
    if (const char* v = std::getenv("VULKAN_TIME")) {
        for (int i = 0; i < kTimeOfDayCount; ++i) {
            if (equals(v, kTimeOfDayNames[i])) {
                timeOfDay_ = static_cast<TimeOfDay>(i);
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

    // Dust overrides target the live block (like snow/aurora): enabling with a
    // zero extinction would render nothing, so lift it to the authored baseline.
    if (const char* v = std::getenv("VULKAN_DUST")) {
        dust_.enabled = v[0] != '0';
        if (dust_.enabled && dust_.density <= 0.0f) dust_.density = 0.35f;
    }
    if (const char* v = std::getenv("VULKAN_DUST_DENSITY"))
        dust_.density = std::max(0.0f, static_cast<float>(std::atof(v)));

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
              << std::endl;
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
    if (!enabled_) return;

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

void WeatherSystem::save(std::ostream& out) const {
    using detail::writeBlock;
    using detail::writeValue;
    // Version 2 added the aurora block to the season palettes (`State` grew an
    // `AuroraSettings` member); version 3 added the dust block (`State` grew a
    // `DustSettings` member and the live `dust_` block is written); version 4
    // added `AuroraSettings::type`; version 5 extends `MoonSettings` with the
    // Moon Illusion, refraction/compression, halo and Moonlight controls inside
    // `State::moon`. Older documents are rejected by load() instead of being
    // misread with the wrong block size.
    constexpr uint32_t kSaveVersion = 5;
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

    if (!readValue(in, version) || version != 5) return false;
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
    return true;
}

} // namespace weather
