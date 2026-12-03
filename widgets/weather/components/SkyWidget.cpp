#include "SkyWidget.hpp"
#include "../../components/ImGuiHelpers.hpp"

#include <algorithm>
#include <cmath>

SkyWidget::SkyWidget(SkySettings &settingsRef) : Widget("Sky", u8"\uf0c2"), settings(settingsRef) {}

void SkyWidget::render() {
    ImGuiHelpers::WindowGuard wg(displayTitle().c_str(), &isOpen);
    if (!wg.visible()) return;

    renderContent();
    ImGui::Separator();
    renderStarsContent();
}

void SkyWidget::renderContent() {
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

    ImGui::Separator();
    ImGui::Text("Night settings:");
    float nh[3] = { settings.nightHorizon.r, settings.nightHorizon.g, settings.nightHorizon.b };
    if (ImGui::ColorEdit3("Night Horizon", nh)) settings.nightHorizon = glm::vec3(nh[0], nh[1], nh[2]);
    float nz[3] = { settings.nightZenith.r, settings.nightZenith.g, settings.nightZenith.b };
    if (ImGui::ColorEdit3("Night Zenith", nz)) settings.nightZenith = glm::vec3(nz[0], nz[1], nz[2]);
    ImGui::SliderFloat("Night Intensity", &settings.nightIntensity, 0.0f, 1.0f);
    ImGui::SliderFloat("Star Intensity", &settings.starIntensity, 0.0f, 2.0f);
    ImGui::TextDisabled("Sun direction is on the Light tab;");
    ImGui::TextDisabled("season/weather drive all of these values.");
}

void SkyWidget::renderStarsContent() {
    ImGui::Text("Celestial sphere:");
    ImGui::Checkbox("Real star map (Milky Way)", &settings.starMapEnabled);
    ImGuiHelpers::SetTooltipIfHovered("Uses the equirectangular all-sky photo\n(textures/sky/milkyway.jpg) instead of the procedural lattice.");
    ImGui::SliderFloat("Star Map Intensity", &settings.starMapIntensity, 0.0f, 4.0f, "%.2f");
    ImGui::SliderFloat("Galactic Tilt", &settings.starMapTiltDeg, -90.0f, 90.0f, "%.1f deg");
    ImGui::SliderFloat("Star Map Yaw", &settings.starMapYawDeg, 0.0f, 360.0f, "%.1f deg");

    ImGui::Spacing();
    ImGui::Text("Moon:");
    ImGui::Checkbox("Moon Enabled", &settings.moonEnabled);
    ImGui::SliderFloat("Moon Azimuth", &settings.moonAzimuthDeg, 0.0f, 360.0f, "%.1f deg");
    ImGui::SliderFloat("Moon Elevation", &settings.moonElevationDeg, -10.0f, 90.0f, "%.1f deg");
    ImGui::SliderFloat("Moon Distance", &settings.moonDistanceKm, 350000.0f, 450000.0f, "%.0f km");
    ImGuiHelpers::SetTooltipIfHovered("Mean Earth-Moon distance. 384400 km gives the real\n~0.52 degree apparent diameter (size = 2*asin(R_moon/d)).");
    ImGui::SliderFloat("Distance Variation", &settings.moonDistanceVariationKm, 0.0f, 30000.0f, "%.0f km");
    ImGuiHelpers::SetTooltipIfHovered("Orbital eccentricity. The moon grows at perigee and\nshrinks at apogee; the real span is ~42000 km.");
    ImGui::Checkbox("Auto Orbit", &settings.moonAutoOrbit);
    ImGuiHelpers::SetTooltipIfHovered("Advance the live orbital phase with the real 27.32-day\nsidereal month, scaled by Orbit Speed.");
    ImGui::SliderFloat("Orbit Phase", &settings.moonOrbitPhaseDeg, 0.0f, 360.0f, "%.2f deg");
    ImGuiHelpers::SetTooltipIfHovered("Live orbital position around the base azimuth.\nAuto Orbit advances this every frame.");
    ImGui::SliderFloat("Orbit Speed", &settings.moonOrbitSpeed, 0.0f, 1000.0f, "%.2fx");
    ImGuiHelpers::SetTooltipIfHovered("Time multiplier on the sidereal month. 1 = real time;\nraise it to watch the moon move.");
    ImGui::SliderFloat("Orbit Inclination", &settings.moonOrbitInclinationDeg, 0.0f, 20.0f, "%.2f deg");
    ImGuiHelpers::SetTooltipIfHovered("Vertical wobble of the orbit (real lunar inclination 5.145°).");
    {
        const float phase = glm::radians(settings.moonOrbitPhaseDeg);
        const float minDistance = kMoonRadiusKm * 1.01f;
        const float mean = std::max(settings.moonDistanceKm, minDistance);
        const float variation = std::max(settings.moonDistanceVariationKm, 0.0f);
        const float distance = std::max(mean - variation * std::cos(phase), minDistance);
        const float diameter = glm::degrees(2.0f * std::asin(kMoonRadiusKm / distance));
        ImGui::TextDisabled("Apparent diameter: %.3f deg", diameter);
    }
    ImGui::SliderFloat("Moon Brightness", &settings.moonBrightness, 0.0f, 4.0f, "%.2f");
    ImGui::SliderFloat("Moon Earthshine", &settings.moonEarthshine, 0.0f, 0.2f, "%.3f");
    float mt[3] = { settings.moonTint.r, settings.moonTint.g, settings.moonTint.b };
    if (ImGui::ColorEdit3("Moon Tint", mt)) {
        settings.moonTint = glm::vec3(mt[0], mt[1], mt[2]);
    }
    ImGuiHelpers::SetTooltipIfHovered("Surface albedo tint of the lit lunar disc.\nWeather/season can cool it in winter or warm it in autumn.");
    ImGui::TextDisabled("Phase follows the Light direction;");
    ImGui::TextDisabled("colour follows the atmosphere (red near horizon).");
}
