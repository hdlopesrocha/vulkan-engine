#include "src/ui/widgets/weather/components/NightWidget.hpp"
#include "src/ui/widgets/components/ImGuiHelpers.hpp"
#include "src/ui/widgets/components/WindowGuard.hpp"

NightWidget::NightWidget(NightSettings& settingsRef)
    : Widget("Night Settings", WidgetCategory::World, u8"\uf6c3"), settings(settingsRef) {}

void NightWidget::render() {
    WindowGuard wg(displayTitle().c_str(), &open_);
    if (!wg.visible()) return;
    renderContent();
}

void NightWidget::renderContent() {
    ImGui::TextWrapped(
        "Night dome tint. Seasons, time of day and weather blend these values; "
        "the sun direction itself is on the Lights tab.");
    ImGui::Separator();

    float horizon[3] = { settings.horizon.r, settings.horizon.g, settings.horizon.b };
    if (ImGui::ColorEdit3("Night Horizon", horizon)) {
        settings.horizon = glm::vec3(horizon[0], horizon[1], horizon[2]);
    }
    ImGuiHelpers::SetTooltipIfHovered(
        "Night sky at the horizon.\n"
        "Season/time-of-day palettes recolor this through the Weather widget.");

    float zenith[3] = { settings.zenith.r, settings.zenith.g, settings.zenith.b };
    if (ImGui::ColorEdit3("Night Zenith", zenith)) {
        settings.zenith = glm::vec3(zenith[0], zenith[1], zenith[2]);
    }
    ImGuiHelpers::SetTooltipIfHovered("Night sky straight up (the deep blue part).");

    ImGui::Separator();
    ImGui::SliderFloat("Night Intensity", &settings.intensity, 0.0f, 1.0f, "%.2f");
    ImGuiHelpers::SetTooltipIfHovered(
        "How dark/strong the night colors are. Fades in as the sun sets.");

    ImGui::Spacing();
    ImGui::TextDisabled("Sun direction is on the Lights tab;");
    ImGui::TextDisabled("season/time of day/weather drive these values.");
}
