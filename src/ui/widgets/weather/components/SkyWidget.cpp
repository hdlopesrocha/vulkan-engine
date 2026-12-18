#include "src/ui/widgets/weather/components/SkyWidget.hpp"
#include "src/ui/widgets/components/ImGuiHelpers.hpp"
#include "src/ui/widgets/components/WindowGuard.hpp"

SkyWidget::SkyWidget(SkySettings &settingsRef) : Widget("Sky & Atmosphere", WidgetCategory::World, u8"\uf0c2"), settings(settingsRef) {}

void SkyWidget::render() {
    WindowGuard wg(displayTitle().c_str(), &open_);
    if (!wg.visible()) return;

    renderContent();
}

void SkyWidget::renderContent() {
    ImGui::TextWrapped(
        "Day sky gradient: horizon band, zenith colour and how a low sun warms "
        "and flares. Night, stars and the moon have their own tabs.");
    ImGui::Separator();

    // Sky mode selection
    const char* skyModeItems[] = { "Gradient", "Grid" };
    int currentMode = static_cast<int>(settings.mode);
    if (ImGui::Combo("Sky Mode", &currentMode, skyModeItems, IM_ARRAYSIZE(skyModeItems))) {
        settings.mode = static_cast<SkySettings::Mode>(currentMode);
    }
    ImGui::Separator();

    float hc[3] = { settings.horizonColor.r, settings.horizonColor.g, settings.horizonColor.b };
    if (ImGui::ColorEdit3("Horizon Color", hc)) {
        settings.horizonColor = glm::vec3(hc[0], hc[1], hc[2]);
    }
    ImGuiHelpers::SetTooltipIfHovered("Day sky at the horizon.\nSeasons/weather re-color this through the Weather widget.");

    float zc[3] = { settings.zenithColor.r, settings.zenithColor.g, settings.zenithColor.b };
    if (ImGui::ColorEdit3("Zenith Color", zc)) {
        settings.zenithColor = glm::vec3(zc[0], zc[1], zc[2]);
    }
    ImGuiHelpers::SetTooltipIfHovered("Day sky straight up (the blue part).");

    ImGui::Separator();
    ImGui::Text("Day controls:");
    ImGui::SliderFloat("Warmth", &settings.warmth, 0.0f, 1.0f, "%.2f");
    ImGuiHelpers::SetTooltipIfHovered("How strongly a low sun reddens the horizon.");
    ImGui::SliderFloat("Exponent", &settings.exponent, 0.1f, 5.0f, "%.2f");
    ImGuiHelpers::SetTooltipIfHovered("Gradient falloff between horizon and zenith.");
    ImGui::SliderFloat("Sun Flare", &settings.sunFlare, 0.0f, 2.0f, "%.2f");
    ImGuiHelpers::SetTooltipIfHovered("Sun disc / glow intensity. The disc colour follows the Light colour.");

    ImGui::Spacing();
    ImGui::TextDisabled("Sun direction is on the Lights tab;");
    ImGui::TextDisabled("season/weather drive all of these values.");
}
