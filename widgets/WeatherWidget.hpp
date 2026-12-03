#pragma once

#include "Widget.hpp"
#include "../weather/WeatherSystem.hpp"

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
// the light, sky, stars (Milky Way + moon), clouds, atmosphere, water and the
// shared wind field. The sub-panels still edit the same live settings blocks;
// their own windows are no longer registered, they are composed here.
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
    void renderWeatherTab();
    void renderSeasonTab();

    weather::WeatherSystem& weather;

    std::unique_ptr<LightWidget> lightWidget;
    std::unique_ptr<SkyWidget> skyWidget;
    std::unique_ptr<CloudWidget> cloudWidget;
    std::unique_ptr<AtmosphereWidget> atmosphereWidget;
    std::unique_ptr<WaterWidget> waterWidget;
    std::unique_ptr<WindWidget> windWidget;

    // Season palette edits preview on the live scene unless disabled.
    bool livePreview = true;
};
