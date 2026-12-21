#pragma once

#include "src/ui/widgets/Widget.hpp"
#include "src/world/weather/WeatherSystem.hpp"
#include "src/ui/widgets/weather/WeatherTabs.hpp"
#include "src/ui/widgets/weather/WeatherPage.hpp"
#include "src/ui/widgets/weather/components/AtmosphericSdfWidget.hpp"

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
class WeatherDocumentLibrary;
namespace lighting { class LightCollection; }

// Single weather editor: one window with a submenu-selectable section for the look presets/season,
// the light, the day sky, the night dome, stars, moon, aurora, clouds,
// atmosphere, atmospheric SDF, dust, water, wind, wind trails and snow. Tab content
// lives in WeatherTabs.cpp; the shared Light/Sky/Night/Stars/Moon/Aurora/
// Clouds/Atmosphere/AtmosphericSdf/Water/Wind/WindParticles components
// (src/world/weather/components/) are composed here so their standalone windows never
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
    // Installs the installed `.vkweather` library used by the climate selector
    // and import/export UI (owned by MyApp; borrowed here).
    void setWeatherLibrary(const WeatherDocumentLibrary* library) {
        weatherLibrary = library;
    }

    // Section shown inside the panel (also reachable from the Environment menu).
    WeatherPage page() const { return page_; }
    void setPage(WeatherPage page) { page_ = page; }
    static const char* pageName(WeatherPage page);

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
    WeatherPage page_ = WeatherPage::Overview;
    const WeatherDocumentLibrary* weatherLibrary = nullptr;
    char importPath[512] = "assets/weather/custom.vkweather";
    char exportId[128] = "custom-climate";
    char exportName[256] = "Custom Climate";
    char exportPath[512] = "assets/weather/custom-climate.vkweather";
    std::string climateStatus;
    bool climateStatusError = false;
};
