#pragma once

#include "src/core/io/GeoJsonValue.hpp"

struct SkySettings;
struct CloudSettings;
struct AtmosphereSettings;
struct WaterSettings;
struct VolumetricSunlightSettings;
namespace lighting { class LightCollection; }
namespace weather { class WeatherSystem; struct WindSettings; struct DustSettings; }

// Applies a `.vkscene` / `.vkanim` `initialEnvironment` document block to the
// live scene targets. The block is authored JSON (weather selection plus
// optional sky/clouds/atmosphere/wind/sun/lights overrides). The weather
// selection is applied first (so the season palette establishes the base
// look), then explicit blocks override it, matching the animation host order.
// All values are optional; absent keys leave the existing look untouched.
class SceneInitialEnvironmentApplicator {
public:
    static void apply(const geojson::Value& block,
                      SkySettings& sky,
                      CloudSettings& clouds,
                      AtmosphereSettings& atmosphere,
                      weather::WindSettings& wind,
                      lighting::LightCollection& lights,
                      weather::WeatherSystem& weatherSystem,
                      VolumetricSunlightSettings* volumetricSunlight = nullptr);
    static void applyDust(const geojson::Value& block,
                          weather::DustSettings& dust);
    static void applyVolumetricSunlight(const geojson::Value& block,
                                        VolumetricSunlightSettings& settings);
};
