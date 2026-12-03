#include "SkyWidget.hpp"
#include "components/ImGuiHelpers.hpp"

SkyWidget::SkyWidget(SkySettings &settingsRef) : Widget("Sky", u8"\uf0c2"), settings(settingsRef) {}

void SkyWidget::render() {
    ImGuiHelpers::WindowGuard wg(displayTitle().c_str(), &isOpen);
    if (!wg.visible()) return;
    {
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
        float zc[3] = { settings.zenithColor.r, settings.zenithColor.g, settings.zenithColor.b };
        if (ImGui::ColorEdit3("Zenith Color", zc)) {
            settings.zenithColor = glm::vec3(zc[0], zc[1], zc[2]);
        }
        ImGui::Separator();
        ImGui::Text("Night settings:");
        float nh[3] = { settings.nightHorizon.r, settings.nightHorizon.g, settings.nightHorizon.b };
        if (ImGui::ColorEdit3("Night Horizon", nh)) settings.nightHorizon = glm::vec3(nh[0], nh[1], nh[2]);
        float nz[3] = { settings.nightZenith.r, settings.nightZenith.g, settings.nightZenith.b };
        if (ImGui::ColorEdit3("Night Zenith", nz)) settings.nightZenith = glm::vec3(nz[0], nz[1], nz[2]);
        ImGui::SliderFloat("Night Intensity", &settings.nightIntensity, 0.0f, 1.0f);
        ImGui::SliderFloat("Star Intensity", &settings.starIntensity, 0.0f, 2.0f);
        ImGui::Separator();
        ImGui::Text("Celestial sphere:");
        ImGui::Checkbox("Real star map (Milky Way)", &settings.starMapEnabled);
        ImGui::SliderFloat("Star Map Intensity", &settings.starMapIntensity, 0.0f, 4.0f, "%.2f");
        ImGui::SliderFloat("Galactic Tilt", &settings.starMapTiltDeg, -90.0f, 90.0f, "%.1f deg");
        ImGui::SliderFloat("Star Map Yaw", &settings.starMapYawDeg, 0.0f, 360.0f, "%.1f deg");
        ImGui::Spacing();
        ImGui::Text("Moon:");
        ImGui::Checkbox("Moon Enabled", &settings.moonEnabled);
        ImGui::SliderFloat("Moon Azimuth", &settings.moonAzimuthDeg, 0.0f, 360.0f, "%.1f deg");
        ImGui::SliderFloat("Moon Elevation", &settings.moonElevationDeg, -10.0f, 90.0f, "%.1f deg");
        ImGui::SliderFloat("Moon Diameter", &settings.moonAngularDiameterDeg, 0.1f, 2.0f, "%.2f deg");
        ImGui::SliderFloat("Moon Brightness", &settings.moonBrightness, 0.0f, 4.0f, "%.2f");
        ImGui::SliderFloat("Moon Earthshine", &settings.moonEarthshine, 0.0f, 0.2f, "%.3f");
        ImGui::TextDisabled("Phase follows the Light direction;");
        ImGui::TextDisabled("colour follows the atmosphere (red near horizon).");
        ImGui::Separator();
        ImGui::SliderFloat("Warmth", &settings.warmth, 0.0f, 1.0f, "%.2f");
        ImGui::SliderFloat("Exponent", &settings.exponent, 0.1f, 5.0f, "%.2f");
        ImGui::SliderFloat("Sun Flare", &settings.sunFlare, 0.0f, 2.0f, "%.2f");
        ImGui::Text("Note: Light direction is controlled by Light widget");
    }
}

// Accessors are now inlined in the header (forward to settings)
