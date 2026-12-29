#include <cstdio>
#include "src/ui/widgets/weather/WeatherWidget.hpp"

#include "src/ui/widgets/weather/Context.hpp"
#include "src/ui/widgets/weather/components/LightWidget.hpp"
#include "src/ui/widgets/weather/components/SkyWidget.hpp"
#include "src/ui/widgets/weather/components/NightWidget.hpp"
#include "src/ui/widgets/weather/components/StarWidget.hpp"
#include "src/ui/widgets/weather/components/MoonWidget.hpp"
#include "src/ui/widgets/weather/components/AuroraWidget.hpp"
#include "src/ui/widgets/weather/components/CloudWidget.hpp"
#include "src/ui/widgets/weather/components/AtmosphereWidget.hpp"
#include "src/ui/widgets/weather/components/AtmosphericSdfWidget.hpp"
#include "src/ui/widgets/weather/components/WaterWidget.hpp"
#include "src/ui/widgets/weather/components/WindWidget.hpp"
#include "src/ui/widgets/weather/components/WindParticlesWidget.hpp"
#include "src/ui/widgets/components/ColumnLayout.hpp"
#include "src/core/settings/document/SettingsDocument.hpp"
#include "src/core/settings/document/SettingsDocumentKind.hpp"
#include "src/ui/widgets/components/InputHelpers.hpp"
#include "src/world/weather/document/WeatherDocumentLibrary.hpp"

const char* WeatherWidget::pageName(WeatherPage page) {
    switch (page) {
        case WeatherPage::Overview:       return "Overview";
        case WeatherPage::Climate:        return "Climate & Simulation";
        case WeatherPage::Season:         return "Season & Climate";
        case WeatherPage::Snow:           return "Snow";
        case WeatherPage::Lights:         return "Scene Lights";
        case WeatherPage::Sky:            return "Sky & Atmosphere";
        case WeatherPage::Night:          return "Night";
        case WeatherPage::Stars:          return "Stars & Milky Way";
        case WeatherPage::Moon:           return "Moon & Moonlight";
        case WeatherPage::Aurora:         return "Aurora";
        case WeatherPage::Clouds:         return "Clouds";
        case WeatherPage::Atmosphere:     return "Atmosphere & Fog";
        case WeatherPage::AtmosphericSdf: return "Atmospheric SDF";
        case WeatherPage::Dust:           return "Dust";
        case WeatherPage::Precipitation:  return "Precipitation & Thunderstorm";
        case WeatherPage::Water:          return "Water";
        case WeatherPage::Wind:           return "Wind";
        case WeatherPage::WindTrails:     return "Wind Trails";
        case WeatherPage::Lab:            return "Weather & Climate Lab";
        default:                          return "Unknown";
    }
}

WeatherWidget::WeatherWidget(weather::WeatherSystem* weatherSystem,
                             lighting::LightCollection* lights,
                             SkySettings& sky,
                             CloudSettings& clouds,
                             AtmosphereSettings& atmosphere,
                             WaterRenderer* waterRenderer,
                             std::vector<WaterSettings>* waterParams,
                             VegetationRenderer* vegetationRenderer,
                             Settings* settings)
    : Widget("Weather & Environment", WidgetCategory::World, u8"\uf185"), weather(weatherSystem) {
    lightWidget = std::make_unique<LightWidget>(lights);
    skyWidget = std::make_unique<SkyWidget>(sky);
    nightWidget = std::make_unique<NightWidget>(sky.night);
    starWidget = std::make_unique<StarWidget>(sky.stars);
    moonWidget = std::make_unique<MoonWidget>(sky.moon, lights, &atmosphere);
    auroraWidget = std::make_unique<AuroraWidget>(sky.aurora);
    cloudWidget = std::make_unique<CloudWidget>(clouds, weatherSystem);
    atmosphereWidget = std::make_unique<AtmosphereWidget>(atmosphere);
    atmosphericSdfWidget =
        std::make_unique<AtmosphericSdfWidget>(atmosphere.atmosphericSdf);
    waterWidget = std::make_unique<WaterWidget>(waterRenderer, waterParams);
    windWidget = std::make_unique<WindWidget>(vegetationRenderer, settings);
    windParticlesWidget =
        std::make_unique<WindParticlesWidget>(settings, vegetationRenderer);
    const SettingsDocument appSettings = SettingsDocument::loadActive();
    const std::string defaultWeatherDir =
        appSettings.directory(SettingsDocumentKind::Weather);
    const std::string importDefault = appSettings.documentPath(
        SettingsDocumentKind::Weather, "custom.vkweather");
    const std::string exportDefault = appSettings.documentPath(
        SettingsDocumentKind::Weather, "custom-climate.vkweather");
    (void)defaultWeatherDir;
    std::snprintf(importPath, sizeof(importPath), "%s", importDefault.c_str());
    std::snprintf(exportPath, sizeof(exportPath), "%s", exportDefault.c_str());
}

WeatherWidget::~WeatherWidget() = default;

void WeatherWidget::setActiveScene(weather::WeatherSystem* weatherSystem,
                                   lighting::LightCollection* lights) {
    weather = weatherSystem;
    if (lightWidget) lightWidget->setCollection(lights);
    if (moonWidget) moonWidget->setLightCollection(lights);
    if (cloudWidget) cloudWidget->setWeatherSystem(weatherSystem);
}

void WeatherWidget::render() {
    if (!weather) return;
    auto wg = ImGuiComponents::BeginColumnWindow(displayTitle().c_str(), &open_,
                                                 ImVec2(1360.0f, 760.0f));
    if (!wg.visible()) return;

    weather_ui::Context ctx{*weather,              *lightWidget,      *skyWidget,
                            *nightWidget,          *starWidget,       *moonWidget,
                            *auroraWidget,         *cloudWidget,      *atmosphereWidget,
                            *atmosphericSdfWidget, *waterWidget,      *windWidget,
                            *windParticlesWidget,  livePreview,
                            weatherLibrary,        importPath,        sizeof(importPath),
                            exportId,              sizeof(exportId),
                            exportName,            sizeof(exportName),
                            exportPath,            sizeof(exportPath),
                            &climateStatus,        &climateStatusError};

    const char* pageNames[static_cast<int>(WeatherPage::Count)];
    for (int i = 0; i < static_cast<int>(WeatherPage::Count); ++i)
        pageNames[i] = pageName(static_cast<WeatherPage>(i));
    int pageIndex = static_cast<int>(page_);
    if (ImGuiComponents::SelectionMenuField("Section", &pageIndex,
                                            pageNames,
                                            static_cast<int>(WeatherPage::Count),
                                            "Choose the weather panel section. Sections live in categorized submenus instead of tab bars.",
                                            320.0f)) {
        page_ = static_cast<WeatherPage>(pageIndex);
    }
    ImGuiComponents::ColSeparator(360.0f);
    switch (page_) {
        case WeatherPage::Overview:       weather_ui::drawWeatherTab(ctx); break;
        case WeatherPage::Climate:        weather_ui::drawClimateTab(ctx); break;
        case WeatherPage::Season:         weather_ui::drawSeasonTab(ctx); break;
        case WeatherPage::Snow:           weather_ui::drawSnowTab(ctx); break;
        case WeatherPage::Lights:         weather_ui::drawLightTab(ctx); break;
        case WeatherPage::Sky:            weather_ui::drawSkyTab(ctx); break;
        case WeatherPage::Night:          weather_ui::drawNightTab(ctx); break;
        case WeatherPage::Stars:          weather_ui::drawStarTab(ctx); break;
        case WeatherPage::Moon:           weather_ui::drawMoonTab(ctx); break;
        case WeatherPage::Aurora:         weather_ui::drawAuroraTab(ctx); break;
        case WeatherPage::Clouds:         weather_ui::drawCloudsTab(ctx); break;
        case WeatherPage::Atmosphere:     weather_ui::drawAtmosphereTab(ctx); break;
        case WeatherPage::AtmosphericSdf: weather_ui::drawAtmosphericSdfTab(ctx); break;
        case WeatherPage::Dust:           weather_ui::drawDustTab(ctx); break;
        case WeatherPage::Precipitation:  weather_ui::drawPrecipitationTab(ctx); break;
        case WeatherPage::Water:          weather_ui::drawWaterTab(ctx); break;
        case WeatherPage::Wind:           weather_ui::drawWindTab(ctx); break;
        case WeatherPage::WindTrails:     weather_ui::drawWindParticlesTab(ctx); break;
        case WeatherPage::Lab:            weather_ui::drawWeatherLabTab(ctx); break;
        default: break;
    }
}
