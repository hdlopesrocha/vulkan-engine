#include "src/ui/widgets/weather/components/MoonWidget.hpp"
#include "src/ui/widgets/components/ImGuiHelpers.hpp"
#include "src/ui/widgets/components/WindowGuard.hpp"

#include "src/world/weather/MoonPreset.hpp"
#include "src/world/weather/MoonRuntime.hpp"
#include "src/world/weather/AtmosphereSettings.hpp"
#include "src/world/lighting/LightCollection.hpp"
#include "src/world/lighting/DirectionalLight.hpp"

#include <algorithm>
#include <cmath>

MoonWidget::MoonWidget(MoonSettings& settingsRef,
                       lighting::LightCollection* lights,
                       const AtmosphereSettings* atmosphere)
    : Widget("Moon & Moonlight", WidgetCategory::World, u8"\uf186"), moon(settingsRef), lights_(lights),
      atmosphere_(atmosphere) {}

void MoonWidget::render() {
    WindowGuard wg(displayTitle().c_str(), &open_);
    if (!wg.visible()) return;
    renderContent();
}

void MoonWidget::renderContent() {
    ImGui::TextWrapped(
        "Physically lit lunar sphere with configurable Moon Illusion, "
        "atmospheric refraction/halo and independent directional Moonlight. "
        "Phase and Moonlight come from the live Sun-Moon geometry; Moon "
        "Illusion never changes lighting intensity or distorts other celestial "
        "objects.");

    // Compute the same derived state the renderer uses this frame.
    glm::vec3 sunDirTo(0.0f, -1.0f, 0.0f);
    if (lights_) {
        lights_->withFirstDirectional([&](const lighting::DirectionalLight& light) {
            const glm::vec3 d = light.getDirection();
            if (glm::dot(d, d) > 1.0e-12f) sunDirTo = -glm::normalize(d);
        });
    }
    AtmosphereSettings fallbackAtmosphere;
    const weather::MoonRuntime rt = weather::computeMoonRuntime(
        moon, sunDirTo, atmosphere_ ? *atmosphere_ : fallbackAtmosphere);

    // ── Presets ─────────────────────────────────────────────────────────
    ImGui::Separator();
    ImGui::TextUnformatted("Presets (Moon settings only)");
    if (ImGui::Button("Realistic")) weather::applyMoonPreset(moon, weather::MoonPreset::Realistic);
    ImGuiHelpers::SetTooltipIfHovered(
        "Physical Moon size, atmospheric refraction, subtle halo and physically\n"
        "motivated Moonlight with natural shadow softness.");
    ImGui::SameLine();
    if (ImGui::Button("Cinematic")) weather::applyMoonPreset(moon, weather::MoonPreset::Cinematic);
    ImGuiHelpers::SetTooltipIfHovered(
        "Moon Illusion up to ~1.35x, subtle compression/halo, clearly\n"
        "perceptible Moonlight and soft Moon shadows.");
    ImGui::SameLine();
    if (ImGui::Button("Exaggerated")) weather::applyMoonPreset(moon, weather::MoonPreset::Exaggerated);
    ImGuiHelpers::SetTooltipIfHovered(
        "Moon Illusion up to 1.6x, stronger horizon influence/halo and more\n"
        "visible Moonlight/shadows. Does not touch other weather settings.");

    // ── Physical Moon ───────────────────────────────────────────────────
    ImGui::Separator();
    ImGui::TextUnformatted("Physical Moon");
    ImGui::Checkbox("Moon Enabled", &moon.enabled);

    ImGui::SliderFloat("Moon Azimuth", &moon.azimuthDeg, 0.0f, 360.0f, "%.1f deg");
    ImGuiHelpers::SetTooltipIfHovered(
        "Base horizontal position. The live orbit phase is added on top.");

    ImGui::SliderFloat("Moon Elevation", &moon.elevationDeg, -10.0f, 90.0f, "%.1f deg");
    ImGuiHelpers::SetTooltipIfHovered(
        "Base height above the horizon; the orbit inclination wobbles it.");

    ImGui::SliderFloat("Moon Distance", &moon.distanceKm, 350000.0f, 450000.0f,
                       "%.0f km");
    ImGuiHelpers::SetTooltipIfHovered(
        "Mean Earth-Moon distance. 384400 km gives the real ~0.52 degree\n"
        "physical diameter (2*asin(R_moon/d)); never changed by Moon Illusion.");

    ImGui::SliderFloat("Distance Variation", &moon.distanceVariationKm, 0.0f,
                       30000.0f, "%.0f km");
    ImGuiHelpers::SetTooltipIfHovered(
        "Orbital eccentricity. The physical Moon grows at perigee and shrinks\n"
        "at apogee (the real span is ~42000 km).");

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

    ImGui::SliderFloat("Moon Brightness", &moon.brightness, 0.0f, 4.0f, "%.2f");
    ImGui::SliderFloat("Moon Earthshine", &moon.earthshine, 0.0f, 0.2f, "%.3f");
    ImGuiHelpers::SetTooltipIfHovered(
        "Faint blue earth-shine on the dark side (disc only; never a ground\n"
        "illumination source).");

    float tint[3] = {moon.tint.r, moon.tint.g, moon.tint.b};
    if (ImGui::ColorEdit3("Moon Tint", tint)) {
        moon.tint = glm::vec3(tint[0], tint[1], tint[2]);
    }
    ImGuiHelpers::SetTooltipIfHovered(
        "Surface albedo tint of the lit lunar disc.");

    // ── Moon Illusion ───────────────────────────────────────────────────
    ImGui::Separator();
    ImGui::TextUnformatted("Moon Illusion (artistic, Moon only)");
    ImGui::Checkbox("Enable Moon Illusion", &moon.illusionEnabled);
    ImGui::SliderFloat("Maximum Apparent Magnification",
                       &moon.illusionMaxMagnification, 1.0f, 1.6f, "%.2fx");
    ImGuiHelpers::SetTooltipIfHovered(
        "Artistic apparent-size multiplier at the horizon. 1.0 = physical\n"
        "angular size. Never enters Moonlight intensity or shadows.");
    ImGui::SliderFloat("Horizon Influence", &moon.illusionHorizonInfluence,
                       0.0f, 1.0f, "%.2f");
    ImGuiHelpers::SetTooltipIfHovered(
        "Controls how high above the horizon the smooth illusion curve extends.\n"
        "0 = compact horizon band, 1 = wide low-altitude band.");
    ImGui::SliderFloat("Magnification Curve", &moon.illusionCurve,
                       0.5f, 6.0f, "%.2f");
    ImGuiHelpers::SetTooltipIfHovered(
        "Exponent of the smooth horizon falloff. Higher = faster drop toward\n"
        "the physical size above the horizon.");
    ImGui::SliderFloat("Vertical Atmospheric Compression",
                       &moon.atmosphericCompression, 0.0f, 1.0f, "%.2f");
    ImGuiHelpers::SetTooltipIfHovered(
        "Slight vertical flattening of the disc near the horizon from\n"
        "differential atmospheric refraction (independent of magnification).");

    // ── Atmospheric halo/extinction ─────────────────────────────────────
    ImGui::Separator();
    ImGui::TextUnformatted("Atmospheric Appearance");
    ImGui::Checkbox("Atmospheric Refraction", &moon.atmosphericRefraction);
    ImGuiHelpers::SetTooltipIfHovered(
        "Smoothly lifts the apparent Moon near the horizon using the existing\n"
        "atmosphere airmass/haze fields. Lighting uses the physical direction.");
    ImGui::Checkbox("Atmospheric Halo", &moon.haloEnabled);
    ImGui::SliderFloat("Halo Intensity", &moon.haloIntensity, 0.0f, 2.0f, "%.2f");
    ImGui::SliderFloat("Halo Radius", &moon.haloRadiusDeg, 0.5f, 15.0f, "%.1f deg");
    ImGuiHelpers::SetTooltipIfHovered(
        "Subtle analytic scattering halo around the Moon; haze increases its\n"
        "prominence. Never affects the artistic size curve.");

    // ── Moonlight ───────────────────────────────────────────────────────
    ImGui::Separator();
    ImGui::TextUnformatted("Moonlight (physical directional light)");
    ImGui::Checkbox("Enable Moonlight", &moon.moonlightEnabled);
    ImGui::SliderFloat("Intensity Multiplier", &moon.moonlightIntensity,
                       0.0f, 4.0f, "%.2f");
    ImGuiHelpers::SetTooltipIfHovered(
        "Multiplier on the derived lunar radiance (phase, distance, atmospheric\n"
        "transmittance and Moon brightness already included).");
    float moonColor[3] = {moon.moonlightColor.r, moon.moonlightColor.g,
                          moon.moonlightColor.b};
    if (ImGui::ColorEdit3("Light Color", moonColor)) {
        moon.moonlightColor = glm::vec3(moonColor[0], moonColor[1], moonColor[2]);
    }
    ImGuiHelpers::SetTooltipIfHovered(
        "Default is a subtle cool white (reflected sunlight with night\n"
        "adaptation), not a saturated blue.");
    ImGui::Checkbox("Phase-Based Intensity", &moon.moonlightPhaseIntensity);
    ImGuiHelpers::SetTooltipIfHovered(
        "On = Lambert-sphere radiometric phase curve (Full 1.0, quarter ~0.32,\n"
        "new 0). Off = linear illuminated-fraction curve (still zero at new).");
    ImGui::Checkbox("Atmospheric Attenuation", &moon.moonlightAtmosphericAttenuation);
    ImGuiHelpers::SetTooltipIfHovered(
        "Attenuates Moonlight by the existing Rayleigh/Mie/haze transmittance\n"
        "along the Moon direction (reddens/dims low Moonlight).");
    ImGui::Checkbox("Moonlight Shadows", &moon.moonlightShadows);
    ImGui::SliderFloat("Shadow Softness", &moon.moonlightShadowSoftness,
                       0.0f, 64.0f, "%.1f");
    ImGuiHelpers::SetTooltipIfHovered(
        "Penumbra scale for the reused SDF moon-shadow march (0 = hard).\n"
        "Moon shadows are softer and dimmer than Sun shadows.");

    // ── Calculated readouts ─────────────────────────────────────────────
    ImGui::Separator();
    ImGui::TextUnformatted("Calculated");
    ImGui::TextDisabled("Physical angular diameter: %.3f deg",
                        rt.physicalAngularDiameterDeg);
    ImGui::TextDisabled("Apparent magnification: %.2fx  (apparent %.3f deg)",
                        rt.apparentMagnification,
                        rt.apparentAngularDiameterDeg);
    ImGui::TextDisabled("Moon elevation: %.1f deg (apparent %.1f deg)",
                        rt.elevationDeg, rt.apparentElevationDeg);
    ImGui::TextDisabled("Refraction lift: %.1f arcmin, compression %.2f",
                        glm::degrees(rt.refractionOffsetRad) * 60.0f,
                        rt.verticalCompression);
    ImGui::TextDisabled("Atmospheric transmittance: %.2f (haze %.2f)",
                        rt.atmosphericTransmittanceLuma, rt.haze01);
    ImGui::TextDisabled("Phase: %s  illuminated %.0f%%",
                        weather::moonPhaseName(rt), rt.illuminatedFraction * 100.0f);
    ImGui::TextDisabled("Moonlight intensity: %.4f  phase factor %.2f%s",
                        rt.moonlightIntensity, rt.phaseFactor,
                        rt.moonlightEnabled ? "" : " (inactive)");
    ImGui::TextDisabled("Current distance: %.0f km", rt.currentDistanceKm);
}
