#include "WeatherWidget.hpp"

#include "components/LightWidget.hpp"
#include "components/SkyWidget.hpp"
#include "components/CloudWidget.hpp"
#include "components/AtmosphereWidget.hpp"
#include "components/WaterWidget.hpp"
#include "components/WindWidget.hpp"
#include "components/WindParticlesWidget.hpp"
#include "../components/ColumnLayout.hpp"
#include "../components/ImGuiHelpers.hpp"

WeatherWidget::WeatherWidget(weather::WeatherSystem& weatherSystem,
                             Light& light,
                             SkySettings& sky,
                             CloudSettings& clouds,
                             AtmosphereSettings& atmosphere,
                             WaterRenderer* waterRenderer,
                             std::vector<WaterSettings>* waterParams,
                             VegetationRenderer* vegetationRenderer,
                             Settings* settings)
    : Widget("Weather", u8"\uf185"), weather(weatherSystem) {
    lightWidget = std::make_unique<LightWidget>(&light);
    skyWidget = std::make_unique<SkyWidget>(sky);
    cloudWidget = std::make_unique<CloudWidget>(clouds);
    atmosphereWidget = std::make_unique<AtmosphereWidget>(atmosphere);
    waterWidget = std::make_unique<WaterWidget>(waterRenderer, waterParams);
    windWidget = std::make_unique<WindWidget>(vegetationRenderer, settings);
    windParticlesWidget =
        std::make_unique<WindParticlesWidget>(settings, vegetationRenderer);
}

WeatherWidget::~WeatherWidget() = default;

void WeatherWidget::render() {
    auto wg = ImGuiComponents::BeginColumnWindow(displayTitle().c_str(), &isOpen,
                                                 ImVec2(1360.0f, 760.0f));
    if (!wg.visible()) return;

    weather_ui::Context ctx{weather,      *lightWidget,         *skyWidget,
                            *cloudWidget, *atmosphereWidget,   *waterWidget,
                            *windWidget,  *windParticlesWidget, livePreview};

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
        if (ImGui::BeginTabItem("Light")) {
            weather_ui::drawLightTab(ctx);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Sky")) {
            weather_ui::drawSkyTab(ctx);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Stars")) {
            weather_ui::drawStarsTab(ctx);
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
