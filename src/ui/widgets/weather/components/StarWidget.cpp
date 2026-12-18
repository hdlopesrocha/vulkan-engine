#include "src/ui/widgets/weather/components/StarWidget.hpp"
#include "src/ui/widgets/components/ImGuiHelpers.hpp"
#include "src/ui/widgets/components/WindowGuard.hpp"

StarWidget::StarWidget(StarSettings& settingsRef)
    : Widget("Star Field", WidgetCategory::World, u8"\uf005"), settings(settingsRef) {}

void StarWidget::render() {
    WindowGuard wg(displayTitle().c_str(), &open_);
    if (!wg.visible()) return;
    renderContent();
}

void StarWidget::renderContent() {
    ImGui::TextWrapped(
        "Procedural star field, or the real equirectangular Milky-Way photo "
        "aligned over the night dome. Night colours are on the Night tab.");
    ImGui::Separator();

    ImGui::SliderFloat("Star Intensity", &settings.intensity, 0.0f, 2.0f, "%.2f");
    ImGuiHelpers::SetTooltipIfHovered(
        "Procedural star field brightness, also gated by the day factor.");

    ImGui::Separator();
    ImGui::Text("Celestial sphere:");
    ImGui::Checkbox("Real Star Map (Milky Way)", &settings.mapEnabled);
    ImGuiHelpers::SetTooltipIfHovered(
        "Uses the equirectangular all-sky photo\n"
        "(assets/textures/sky/milkyway.jpg) instead of the procedural lattice.");

    ImGui::SliderFloat("Star Map Intensity", &settings.mapIntensity, 0.0f, 4.0f, "%.2f");
    ImGuiHelpers::SetTooltipIfHovered("Radiance multiplier on the all-sky photo.");

    ImGui::SliderFloat("Galactic Tilt", &settings.mapTiltDeg, -90.0f, 90.0f, "%.1f deg");
    ImGuiHelpers::SetTooltipIfHovered(
        "Inclination of the galactic plane (real mid-latitude: 62.6°).");

    ImGui::SliderFloat("Star Map Yaw", &settings.mapYawDeg, 0.0f, 360.0f, "%.1f deg");
    ImGuiHelpers::SetTooltipIfHovered("Spin of the celestial sphere around the zenith.");

    ImGui::Spacing();
    ImGui::TextDisabled("The real map requires assets/textures/sky/milkyway.jpg;");
    ImGui::TextDisabled("without it the procedural star field is drawn.");
    ImGui::TextDisabled(
        "Low-altitude airmass/haze magnifies the Milky Way and stars near the\n"
        "horizon; the effect follows the atmosphere settings.");
}
