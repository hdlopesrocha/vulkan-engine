#include "src/world/scenes/SceneEnvironment.hpp"

#include "src/world/weather/detail/WeatherSerialize.hpp"

#include <algorithm>
#include <cstdint>
#include <istream>
#include <ostream>
#include <utility>

namespace {

// Version 2 added the nested `SkySettings::aurora` block (and the weather
// `State` aurora member); version 3 added the nested
// `AtmosphereSettings::atmosphericSdf` block; version 4 added its configurable
// repetition positioning fields (positionMode, fbmFrequency, fbmOctaves);
// version 5 adds the wind-driven positions and organic rotation toggles;
// version 6 added the atmospheric SDF surface mode (solid/water) and brush
// index; version 7 adds its repetition mask settings (maskMode, maskFrequency,
// maskOctaves, maskThreshold, maskMinScale); version 8 adds
// AuroraSettings::type to the aurora blocks; version 9 appends the climate
// profile reference, scene simulation clock/day duration and deterministic
// climate/aurora state through the nested WeatherSystem block (its own format
// version 6). Older documents decode with prefix-compatible block reads;
// missing climate fields default to Mediterranean climate and a 24-minute day.
// version 10 appends the water environment profile fields to WaterSettings.
// version 11 appends the per-tier CloudSettings morphology blocks
// (lowMorphology/midMorphology/highMorphology); version 12 appends the cloud
// lighting/light-transport controls (directLightIntensity, multipleScattering,
// internalLightAttenuation, densityLightingResponse, ambientSkyContribution,
// moonlightContribution, lightningIllumination); version 13 appends the
// CloudSettings dynamics snapshot (CloudDynamicsSettings from Phase 3 dynamic
// weather evolution); version 14 appends the Phase 4 planetary atmosphere
// fields (scaleMode, planetRadiusKm, atmosphereThicknessKm, aerosolDensity,
// visibilityKm, cloudAtmosphereAttenuation) to AtmosphereSettings; version 15
// appends the Phase 5 multi-scale LOD controls (lodFeaturePixels,
// lodTransitionWidth, lodCloseDetail, lodMediumDetail, lodDistantQuality,
// shadowDetail) to CloudSettings; version 16 appends the Phase 6 cloud shadow
// controls (cloudShadowOpticalDepth, cloudShadowOverlapFloor) and the
// CloudDynamicsSettings wetness/evaporation fields. Pre-v16 documents use the
// prefix-compatible block reader for every block; it overlays the stored
// prefix onto the default-initialised value so newly appended fields keep
// their sensible defaults instead of zeroing. Current bundles require an exact
// size match so a mismatched build is rejected rather than misread.
constexpr uint32_t kSceneEnvironmentSaveVersion = 16;
constexpr uint32_t kMaxSerializedWaterLayers = 64;

template <typename T>
bool readCompatBlock(std::istream& in, T& value) {
    using weather::detail::readValue;
    static_assert(std::is_trivially_copyable_v<T>,
                  "compatibility block requires a trivially copyable POD");
    uint32_t size = 0;
    if (!readValue(in, size)) return false;
    if (size > 16u * 1024u * 1024u) return false;
    T loaded = value;
    const size_t copy = std::min<size_t>(size, sizeof(T));
    if (copy > 0)
        in.read(reinterpret_cast<char*>(&loaded),
                static_cast<std::streamsize>(copy));
    if (!in) return false;
    if (size > copy)
        in.seekg(static_cast<std::streamoff>(size - copy), std::ios::cur);
    if (!in) return false;
    value = loaded;
    return true;
}

} // namespace

void copyLiveToSceneEnvironment(SceneEnvironment& environment,
                                const SkySettings& sky,
                                const CloudSettings& clouds,
                                const AtmosphereSettings& atmosphere,
                                const std::vector<WaterSettings>& water,
                                const weather::WindSettings& wind) {
    environment.sky = sky;
    environment.clouds = clouds;
    environment.atmosphere = atmosphere;
    environment.water = water;
    environment.wind = wind;
    environment.initialized = true;
}

void copySceneEnvironmentToLive(const SceneEnvironment& environment,
                                SkySettings& sky,
                                CloudSettings& clouds,
                                AtmosphereSettings& atmosphere,
                                std::vector<WaterSettings>& water,
                                weather::WindSettings& wind) {
    if (!environment.initialized) return;
    sky = environment.sky;
    clouds = environment.clouds;
    atmosphere = environment.atmosphere;
    water = environment.water;
    wind = environment.wind;
}

void SceneEnvironment::save(std::ostream& out) const {
    using weather::detail::writeBlock;
    using weather::detail::writeValue;
    writeValue(out, kSceneEnvironmentSaveVersion);
    writeValue(out, static_cast<uint8_t>(initialized ? 1u : 0u));
    writeBlock(out, sky);
    writeBlock(out, clouds);
    writeBlock(out, atmosphere);
    const uint32_t waterCount = static_cast<uint32_t>(water.size());
    writeValue(out, waterCount);
    for (const WaterSettings& layer : water) {
        writeBlock(out, layer);
    }
    writeBlock(out, wind);
    weather.save(out);
}

bool SceneEnvironment::load(std::istream& in) {
    using weather::detail::readBlock;
    using weather::detail::readValue;
    uint32_t version = 0;
    uint8_t initializedFlag = 0;
    if (!readValue(in, version) || version < 1 ||
        version > kSceneEnvironmentSaveVersion) {
        return false;
    }
    if (!readValue(in, initializedFlag)) return false;

    SceneEnvironment loaded;
    loaded.initialized = initializedFlag != 0;
    auto readAnyBlock = [&](auto& value) -> bool {
        if (version >= kSceneEnvironmentSaveVersion) return readBlock(in, value);
        return readCompatBlock(in, value);
    };
    if (!readAnyBlock(loaded.sky) || !readAnyBlock(loaded.clouds) ||
        !readAnyBlock(loaded.atmosphere)) {
        return false;
    }
    uint32_t waterCount = 0;
    if (!readValue(in, waterCount) || waterCount > kMaxSerializedWaterLayers) {
        return false;
    }
    loaded.water.resize(waterCount);
    for (WaterSettings& layer : loaded.water) {
        if (!readAnyBlock(layer)) return false;
    }
    if (!readAnyBlock(loaded.wind)) return false;
    if (!loaded.weather.load(in)) return false;

    *this = std::move(loaded);
    return true;
}
