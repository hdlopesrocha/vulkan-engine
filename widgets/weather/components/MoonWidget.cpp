#include "MoonWidget.hpp"
#include "../../components/ImGuiHelpers.hpp"
#include "../../components/WindowGuard.hpp"

#include <algorithm>
#include <cmath>

MoonWidget::MoonWidget(MoonSettings& settingsRef)
    : Widget("Moon", u8"\uf186"), moon(settingsRef) {}

void MoonWidget::render() {
    ImGuiHelpers::WindowGuard wg(displayTitle().c_str(), &isOpen);
    if (!wg.visible()) return;
    renderContent();
}

void MoonWidget::renderContent() {
    ImGui::TextWrapped(
        "Lit lunar sphere at the real apparent size. Its phase follows the sun "
        "direction (Lights tab), so moving the light waxes/wanes the disc.");
    ImGui::Separator();

    ImGui::Checkbox("Moon Enabled", &moon.enabled);

    ImGui::SliderFloat("Moon Azimuth", &moon.azimuthDeg, 0.0f, 360.0f, "%.1f deg");
    ImGuiHelpers::SetTooltipIfHovered(
        "Base horizontal position. The live orbit phase is added on top.");

    ImGui::SliderFloat("Moon Elevation", &moon.elevationDeg, -10.0f, 90.0f, "%.1f deg");
    ImGuiHelpers::SetTooltipIfHovered(
        "Base height above the horizon; the orbit inclination wobbles it.");

    ImGui::Separator();
    ImGui::SliderFloat("Moon Distance", &moon.distanceKm, 350000.0f, 450000.0f,
                       "%.0f km");
    ImGuiHelpers::SetTooltipIfHovered(
        "Mean Earth-Moon distance. 384400 km gives the real ~0.52 degree\n"
        "apparent diameter (size = 2*asin(R_moon/d)).");

    ImGui::SliderFloat("Distance Variation", &moon.distanceVariationKm, 0.0f,
                       30000.0f, "%.0f km");
    ImGuiHelpers::SetTooltipIfHovered(
        "Orbital eccentricity. The moon grows at perigee and shrinks at\n"
        "apogee; the real span is ~42000 km.");

    ImGui::Separator();
    ImGui::Checkbox("Auto Orbit", &moon.autoOrbit);
    ImGuiHelpers::SetTooltipIfHovered(
        "Advance the live orbital phase with the real 27.32-day sidereal\n"
        "month, scaled by Orbit Speed.");

    ImGui::SliderFloat("Orbit Phase", &moon.orbitPhaseDeg, 0.0f, 360.0f, "%.2f deg");
    ImGuiHelpers::SetTooltipIfHovered(
        "Live orbital position around the base azimuth.\n"
        "Auto Orbit advances this every frame.");

    ImGui::SliderFloat("Orbit Speed", &moon.orbitSpeed, 0.0f, 1000.0f, "%.2fx");
    ImGuiHelpers::SetTooltipIfHovered(
        "Time multiplier on the sidereal month. 1 = real time;\n"
        "raise it to watch the moon move.");

    ImGui::SliderFloat("Orbit Inclination", &moon.orbitInclinationDeg, 0.0f, 20.0f,
                       "%.2f deg");
    ImGuiHelpers::SetTooltipIfHovered(
        "Vertical wobble of the orbit (real lunar inclination 5.145°).");

    {
        const float phase = glm::radians(moon.orbitPhaseDeg);
        const float minDistance = kMoonRadiusKm * 1.01f;
        const float mean = std::max(moon.distanceKm, minDistance);
        const float variation = std::max(moon.distanceVariationKm, 0.0f);
        const float distance = std::max(mean - variation * std::cos(phase), minDistance);
        const float diameter = glm::degrees(2.0f * std::asin(kMoonRadiusKm / distance));
        ImGui::TextDisabled("Current distance: %.0f km", distance);
        ImGui::TextDisabled("Apparent diameter: %.3f deg", diameter);
    }

    ImGui::Separator();
    ImGui::SliderFloat("Moon Brightness", &moon.brightness, 0.0f, 4.0f, "%.2f");
    ImGui::SliderFloat("Moon Earthshine", &moon.earthshine, 0.0f, 0.2f, "%.3f");
    ImGuiHelpers::SetTooltipIfHovered("Faint blue earth-shine on the dark side.");

    float tint[3] = { moon.tint.r, moon.tint.g, moon.tint.b };
    if (ImGui::ColorEdit3("Moon Tint", tint)) {
        moon.tint = glm::vec3(tint[0], tint[1], tint[2]);
    }
    ImGuiHelpers::SetTooltipIfHovered(
        "Surface albedo tint of the lit lunar disc.\n"
        "Weather/season can cool it in winter or warm it in autumn.");

    ImGui::Spacing();
    ImGui::TextDisabled("Phase follows the Light direction;");
    ImGui::TextDisabled("colour follows the atmosphere (red near the horizon).");
    ImGui::TextDisabled(
        "Low airmass/fog also magnifies the disc, so a hazy horizon moon\n"
        "looks larger/closer (up to roughly 1.35x).");
}
