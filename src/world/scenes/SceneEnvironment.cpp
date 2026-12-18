#include "src/world/scenes/SceneEnvironment.hpp"

#include "src/world/weather/detail/WeatherSerialize.hpp"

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
// AuroraSettings::type to the aurora blocks. Older documents are rejected
// instead of being misread with the wrong block sizes. (The nested
// WeatherSystem state keeps its own format version 4.)
constexpr uint32_t kSceneEnvironmentSaveVersion = 8;
constexpr uint32_t kMaxSerializedWaterLayers = 64;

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
    if (!readValue(in, version) || version != kSceneEnvironmentSaveVersion) {
        return false;
    }
    if (!readValue(in, initializedFlag)) return false;

    SceneEnvironment loaded;
    loaded.initialized = initializedFlag != 0;
    if (!readBlock(in, loaded.sky) || !readBlock(in, loaded.clouds) ||
        !readBlock(in, loaded.atmosphere)) {
        return false;
    }
    uint32_t waterCount = 0;
    if (!readValue(in, waterCount) || waterCount > kMaxSerializedWaterLayers) {
        return false;
    }
    loaded.water.resize(waterCount);
    for (WaterSettings& layer : loaded.water) {
        if (!readBlock(in, layer)) return false;
    }
    if (!readBlock(in, loaded.wind)) return false;
    if (!loaded.weather.load(in)) return false;

    *this = std::move(loaded);
    return true;
}

