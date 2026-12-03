#pragma once

#include "../Widget.hpp"
#include "../../weather/WeatherSystem.hpp"
#include "WeatherTabs.hpp"

#include <memory>
#include <vector>

class LightWidget;
class SkyWidget;
class CloudWidget;
class AtmosphereWidget;
class WaterWidget;
class WindWidget;
class WaterRenderer;
class VegetationRenderer;
class Settings;

// Single weather editor: one window with tabs for the look presets/season,
// the light, sky, stars (Milky Way + moon), clouds, atmosphere, water, wind
// and snow. Tab content lives in WeatherTabs.cpp; the shared Light/Sky/Clouds/
// Atmosphere/Water/Wind panels are composed here so their standalone windows
// never need to be registered.
class WeatherWidget : public Widget {
public:
    WeatherWidget(weather::WeatherSystem& weather,
                  Light& light,
                  SkySettings& sky,
                  CloudSettings& clouds,
                  AtmosphereSettings& atmosphere,
                  WaterRenderer* waterRenderer,
                  std::vector<WaterSettings>* waterParams,
                  VegetationRenderer* vegetationRenderer,
                  Settings* settings);
    ~WeatherWidget() override;

    void render() override;

private:
    weather::WeatherSystem& weather;

    std::unique_ptr<LightWidget> lightWidget;
    std::unique_ptr<SkyWidget> skyWidget;
    std::unique_ptr<CloudWidget> cloudWidget;
    std::unique_ptr<AtmosphereWidget> atmosphereWidget;
    std::unique_ptr<WaterWidget> waterWidget;
    std::unique_ptr<WindWidget> windWidget;

    // Season/Snow palette edits preview on the live scene unless disabled.
    bool livePreview = true;
};
