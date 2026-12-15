#pragma once

#include "../Widget.hpp"
#include "../../weather/WeatherSystem.hpp"
#include "WeatherTabs.hpp"
#include "components/AtmosphericSdfWidget.hpp"

#include <memory>
#include <vector>

class LightWidget;
class SkyWidget;
class NightWidget;
class StarWidget;
class MoonWidget;
class AuroraWidget;
class CloudWidget;
class AtmosphereWidget;
class AtmosphericSdfWidget;
class WaterWidget;
class WindWidget;
class WindParticlesWidget;
class WaterRenderer;
class VegetationRenderer;
class Settings;
namespace lighting { class LightCollection; }

// Single weather editor: one window with tabs for the look presets/season,
// the light, the day sky, the night dome, stars, moon, aurora, clouds,
// atmosphere, atmospheric SDF, dust, water, wind, wind trails and snow. Tab content
// lives in WeatherTabs.cpp; the shared Light/Sky/Night/Stars/Moon/Aurora/
// Clouds/Atmosphere/AtmosphericSdf/Water/Wind/WindParticles components
// (weather/components/) are composed here so their standalone windows never
// need to be registered.
class WeatherWidget : public Widget {
public:
    WeatherWidget(weather::WeatherSystem* weather,
                  lighting::LightCollection* lights,
                  SkySettings& sky,
                  CloudSettings& clouds,
                  AtmosphereSettings& atmosphere,
                  WaterRenderer* waterRenderer,
                  std::vector<WaterSettings>* waterParams,
                  VegetationRenderer* vegetationRenderer,
                  Settings* settings);
    ~WeatherWidget() override;

    void render() override;

    // Rebinds the whole weather editor to the active scene: the scene-owned
    // WeatherSystem plus its light collection. Called on every scene switch.
    void setActiveScene(weather::WeatherSystem* weather,
                        lighting::LightCollection* lights);
    void setLightCollection(lighting::LightCollection* lights);

private:
    weather::WeatherSystem* weather = nullptr;

    std::unique_ptr<LightWidget> lightWidget;
    std::unique_ptr<SkyWidget> skyWidget;
    std::unique_ptr<NightWidget> nightWidget;
    std::unique_ptr<StarWidget> starWidget;
    std::unique_ptr<MoonWidget> moonWidget;
    std::unique_ptr<AuroraWidget> auroraWidget;
    std::unique_ptr<CloudWidget> cloudWidget;
    std::unique_ptr<AtmosphereWidget> atmosphereWidget;
    std::unique_ptr<AtmosphericSdfWidget> atmosphericSdfWidget;
    std::unique_ptr<WaterWidget> waterWidget;
    std::unique_ptr<WindWidget> windWidget;
    std::unique_ptr<WindParticlesWidget> windParticlesWidget;

    // Season/Snow/Dust palette edits preview on the live scene unless disabled.
    bool livePreview = true;
};
