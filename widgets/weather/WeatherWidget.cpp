#include "WeatherWidget.hpp"

#include "Context.hpp"
#include "components/LightWidget.hpp"
#include "components/SkyWidget.hpp"
#include "components/NightWidget.hpp"
#include "components/StarWidget.hpp"
#include "components/MoonWidget.hpp"
#include "components/AuroraWidget.hpp"
#include "components/CloudWidget.hpp"
#include "components/AtmosphereWidget.hpp"
#include "components/AtmosphericSdfWidget.hpp"
#include "components/WaterWidget.hpp"
#include "components/WindWidget.hpp"
#include "components/WindParticlesWidget.hpp"
#include "../components/ColumnLayout.hpp"

WeatherWidget::WeatherWidget(weather::WeatherSystem* weatherSystem,
                             lighting::LightCollection* lights,
                             SkySettings& sky,
                             CloudSettings& clouds,
                             AtmosphereSettings& atmosphere,
                             WaterRenderer* waterRenderer,
                             std::vector<WaterSettings>* waterParams,
                             VegetationRenderer* vegetationRenderer,
                             Settings* settings)
    : Widget("Weather", u8"\uf185"), weather(weatherSystem) {
    lightWidget = std::make_unique<LightWidget>(lights);
    skyWidget = std::make_unique<SkyWidget>(sky);
    nightWidget = std::make_unique<NightWidget>(sky.night);
    starWidget = std::make_unique<StarWidget>(sky.stars);
    moonWidget = std::make_unique<MoonWidget>(sky.moon, lights, &atmosphere);
    auroraWidget = std::make_unique<AuroraWidget>(sky.aurora);
    cloudWidget = std::make_unique<CloudWidget>(clouds);
    atmosphereWidget = std::make_unique<AtmosphereWidget>(atmosphere);
    atmosphericSdfWidget =
        std::make_unique<AtmosphericSdfWidget>(atmosphere.atmosphericSdf);
    waterWidget = std::make_unique<WaterWidget>(waterRenderer, waterParams);
    windWidget = std::make_unique<WindWidget>(vegetationRenderer, settings);
    windParticlesWidget =
        std::make_unique<WindParticlesWidget>(settings, vegetationRenderer);
}

WeatherWidget::~WeatherWidget() = default;

void WeatherWidget::setActiveScene(weather::WeatherSystem* weatherSystem,
                                   lighting::LightCollection* lights) {
    weather = weatherSystem;
    if (lightWidget) lightWidget->setCollection(lights);
    if (moonWidget) moonWidget->setLightCollection(lights);
}

void WeatherWidget::setLightCollection(lighting::LightCollection* lights) {
    if (lightWidget) lightWidget->setCollection(lights);
    if (moonWidget) moonWidget->setLightCollection(lights);
}

void WeatherWidget::render() {
    if (!weather) return;
    auto wg = ImGuiComponents::BeginColumnWindow(displayTitle().c_str(), &isOpen,
                                                 ImVec2(1360.0f, 760.0f));
    if (!wg.visible()) return;

    weather_ui::Context ctx{*weather,              *lightWidget,      *skyWidget,
                            *nightWidget,          *starWidget,       *moonWidget,
                            *auroraWidget,         *cloudWidget,      *atmosphereWidget,
                            *atmosphericSdfWidget, *waterWidget,      *windWidget,
                            *windParticlesWidget,  livePreview};

    if (ImGui::BeginTabBar("##WeatherTabs", ImGuiTabBarFlags_Reorderable)) {
        if (ImGui::BeginTabItem("Weather")) {
            weather_ui::drawWeatherTab(ctx);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Season")) {
            weather_ui::drawSeasonTab(ctx);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Snow")) {
            weather_ui::drawSnowTab(ctx);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Lights")) {
            weather_ui::drawLightTab(ctx);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Sky")) {
            weather_ui::drawSkyTab(ctx);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Night")) {
            weather_ui::drawNightTab(ctx);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Stars")) {
            weather_ui::drawStarTab(ctx);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Moon")) {
            weather_ui::drawMoonTab(ctx);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Aurora")) {
            weather_ui::drawAuroraTab(ctx);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Clouds")) {
            weather_ui::drawCloudsTab(ctx);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Atmosphere")) {
            weather_ui::drawAtmosphereTab(ctx);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Atmospheric SDF")) {
            weather_ui::drawAtmosphericSdfTab(ctx);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Dust")) {
            weather_ui::drawDustTab(ctx);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Water")) {
            weather_ui::drawWaterTab(ctx);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Wind")) {
            weather_ui::drawWindTab(ctx);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Wind Trails")) {
            weather_ui::drawWindParticlesTab(ctx);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
}
