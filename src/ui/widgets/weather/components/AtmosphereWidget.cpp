#include "src/ui/widgets/weather/components/AtmosphereWidget.hpp"
#include "src/ui/widgets/components/ColumnLayout.hpp"
#include "src/ui/widgets/components/ColumnSection.hpp"
#include <vector>

AtmosphereWidget::AtmosphereWidget(AtmosphereSettings& settingsRef)
    : Widget("Atmosphere & Fog", WidgetCategory::World, u8"\uf72e"), settings(settingsRef) {}

namespace {
constexpr float kSettingsColWidth = ImGuiComponents::kColumnWidth;

const char* kQualityNames[] = {"Low", "Medium", "High"};
} // namespace

void AtmosphereWidget::render() {
    auto wg = ImGuiComponents::BeginColumnWindow(displayTitle().c_str(), &open_);
    if (!wg.visible()) return;
    renderContent();
}

void AtmosphereWidget::renderContent() {
    std::vector<ColumnSection> sections;
    sections.reserve(4);

    // 0: Master + fog density / altitude / falloff.
    sections.emplace_back([this]() {
        ImGui::Text("Depth Fog");
        ImGuiComponents::ColSeparator();
        ImGui::Checkbox("Atmosphere Enabled", &settings.enabled);
        ImGuiComponents::TooltipOnHover(
            "Master gate for depth fog, exponential height fog, aerial\n"
            "perspective and atmospheric scattering. Off = the exact\n"
            "pre-atmosphere render path (bit-identical baseline).");

        ImGui::Checkbox("Atmospheric Rays", &settings.raysEnabled);
        ImGuiComponents::TooltipOnHover(
            "Cloud-shadowed light shafts along the fog ray (N-tap\n"
            "transmittance quadrature). The Minimal graphics preset turns\n"
            "these off; Maximum enables them, and this checkbox is the\n"
            "manual override while either preset is active.");

        ImGuiComponents::FieldLabel("Density", "Extinction at the reference altitude (1/m).\n4e-5 gives ~20% haze at 5 km; 0 = no fog at all.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        // Log scale: the useful range spans three decades.
        float logDensity = std::log10(std::max(settings.density, 1.0e-7f));
        if (ImGui::SliderFloat("##Density", &logDensity, -7.0f, -1.0f, "1e%.1f/m")) {
            settings.density = std::pow(10.0f, logDensity);
        }
        ImGuiComponents::TooltipOnHover("Extinction at the reference altitude (1/m).\n4e-5 gives ~20% haze at 5 km; 0 = no fog at all.");

        ImGuiComponents::FieldLabel("Distance Density", "Altitude-independent haze (1/m).\nThe thin aerosol that survives above the boundary layer.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        float logDist = std::log10(std::max(settings.distanceDensity, 1.0e-8f));
        if (ImGui::SliderFloat("##Distance Density", &logDist, -8.0f, -3.0f, "1e%.1f/m")) {
            settings.distanceDensity = std::pow(10.0f, logDist);
        }
        ImGuiComponents::TooltipOnHover("Altitude-independent haze (1/m).\nThe thin aerosol that survives above the boundary layer.");

        ImGuiComponents::FieldLabel("Reference Altitude", "Altitude (m) the density applies at.\nThe fog thins exponentially above and thickens below it.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Reference Altitude", &settings.referenceAltitude, -1000.0f, 6000.0f, "%.0f m");
        ImGuiComponents::TooltipOnHover("Altitude (m) the density applies at.\nThe fog thins exponentially above and thickens below it.");

        ImGuiComponents::FieldLabel("Height Falloff", "e-folding height of the density profile (m).\n0 = homogeneous (no height dependence).");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        float eFold = settings.heightFalloff > 1.0e-9f ? 1.0f / settings.heightFalloff : 0.0f;
        if (ImGui::SliderFloat("##Height Falloff", &eFold, 0.0f, 5000.0f, "%.0f m")) {
            settings.heightFalloff = eFold > 0.5f ? 1.0f / eFold : 0.0f;
        }
        ImGuiComponents::TooltipOnHover("e-folding height of the density profile (m).\n0 = homogeneous (no height dependence).");

        ImGui::ColorEdit3("Fog Colour", &settings.color.x, ImGuiColorEditFlags_Float);
        ImGuiComponents::TooltipOnHover("Ambient fog tint. Keep it close to the sky horizon\ncolour so distant terrain fades into the horizon.");

        ImGuiComponents::FieldLabel("Noise", "Optional procedural patchiness of the fog density.\n0 = smooth and homogeneous.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Noise", &settings.noiseStrength, 0.0f, 0.8f, "%.2f");
        ImGuiComponents::TooltipOnHover("Optional procedural patchiness of the fog density.\n0 = smooth and homogeneous.");
    });

    // 1: Rayleigh / Mie scattering.
    sections.emplace_back([this]() {
        ImGui::Text("Scattering");
        ImGuiComponents::ColSeparator();

        ImGuiComponents::FieldLabel("Strength", "Blend between the sky radiance and the physically\ntinted in-scatter. 0 = fog invisible against the sky.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Strength", &settings.scatteringStrength, 0.0f, 1.0f, "%.2f");
        ImGuiComponents::TooltipOnHover("Blend between the sky radiance and the physically\ntinted in-scatter. 0 = fog invisible against the sky.");

        ImGuiComponents::FieldLabel("Rayleigh", "Global Rayleigh/Mie coefficient multiplier.\nBlue scatters most: the sky blue and the red sunset.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Rayleigh", &settings.scatteringScale, 0.0f, 8.0f, "%.2f x");
        ImGuiComponents::TooltipOnHover("Per-channel Rayleigh coefficient multiplier.\nBlue scatters most: the sky blue and the red sunset.");

        ImGuiComponents::FieldLabel("Mie", "Aerosol (Mie) coefficient in 1e-6/m.\nBroad near-white scattering around the sun.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        float mieScalar = settings.mie.x * 1.0e6f;
        if (ImGui::SliderFloat("##Mie", &mieScalar, 0.0f, 40.0f, "%.1f e-6/m")) {
            settings.mie = glm::vec3(std::max(mieScalar, 0.0f) * 1.0e-6f);
        }
        ImGuiComponents::TooltipOnHover("Aerosol (Mie) coefficient in 1e-6/m.\nBroad near-white scattering around the sun.");

        ImGuiComponents::FieldLabel("Mie Anisotropy", "Henyey-Greenstein g (-0.95..0.95).\nHigh = tight forward-scattering halo around the sun.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Mie Anisotropy", &settings.mieAnisotropy, -0.95f, 0.95f, "%.2f");
        ImGuiComponents::TooltipOnHover("Henyey-Greenstein g (-0.95..0.95).\nHigh = tight forward-scattering halo around the sun.");

        ImGuiComponents::FieldLabel("Sun Scattering", "Sun-lobe brightness added on top of the ambient\nin-scatter (already modulated by cloud shadows).");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Sun Scattering", &settings.sunScattering, 0.0f, 6.0f, "%.2f");
        ImGuiComponents::TooltipOnHover("Sun-lobe brightness added on top of the ambient\nin-scatter (already modulated by cloud shadows).");

        ImGuiComponents::FieldLabel("Ambient Tint", "How much the fog colour replaces the pure sky radiance\nin the ambient term.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Ambient Tint", &settings.ambientTinting, 0.0f, 1.0f, "%.2f");
        ImGuiComponents::TooltipOnHover("How much the fog colour replaces the pure sky radiance\nin the ambient term.");

        ImGuiComponents::FieldLabel("Scale Height", "Scale height of the scattering layer (m).\nReal atmosphere ~8000 m.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Scale Height", &settings.atmosphereHeight, 500.0f, 20000.0f, "%.0f m");
        ImGuiComponents::TooltipOnHover("Scale height of the scattering layer (m).\nReal atmosphere ~8000 m.");

        ImGuiComponents::FieldLabel("Max Distance", "Longest integrated ray (m); also bounds sky-ray fog.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Max Distance", &settings.maxDistance, 2000.0f, 100000.0f, "%.0f m");
        ImGuiComponents::TooltipOnHover("Longest integrated ray (m); also bounds sky-ray fog.");
    });

    // 2: Cloud shadows + quality.
    sections.emplace_back([this]() {
        ImGui::Text("Cloud Shadows");
        ImGuiComponents::ColSeparator();
        ImGuiComponents::FieldLabel("Softness", "Penumbra width (m). Widens the cloud coverage remap so\nmoving shadows never have hard edges.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Cloud Softness", &settings.cloudShadowSoftness, 0.0f, 1500.0f, "%.0f m");
        ImGuiComponents::TooltipOnHover("Penumbra width (m). Widens the cloud coverage remap so\nmoving shadows never have hard edges.");

        int quality = static_cast<int>(settings.quality);
        ImGuiComponents::FieldLabel("Quality", "Low: analytic fog, one cloud-shadow sample.\nMedium: 2-tap volumetric quadrature.\nHigh: 4-tap quadrature.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        if (ImGui::Combo("##Quality", &quality, kQualityNames, 3)) {
            settings.quality = static_cast<AtmosphereQuality>(quality);
        }
        ImGuiComponents::TooltipOnHover("Low: analytic fog, one cloud-shadow sample.\nMedium: 2-tap volumetric quadrature.\nHigh: 4-tap quadrature.");

        if (settings.quality != AtmosphereQuality::Low) {
            ImGuiComponents::FieldLabel("Volumetric Steps", "Cloud-shadow taps along the fog ray.\nMore = smoother light shafts, higher cost.");
            ImGui::SetNextItemWidth(kSettingsColWidth);
            ImGui::SliderInt("##Volumetric Steps", &settings.volumetricSteps, 1, 4);
            ImGuiComponents::TooltipOnHover("Cloud-shadow taps along the fog ray.\nMore = smoother light shafts, higher cost.");
        }
    });

    // ---- Packing: best-fit over the last frame's measured section heights.
    static std::vector<float> cachedH;
    static const std::vector<float> estimates = {560.0f, 560.0f, 300.0f};
    ImGuiComponents::LayoutSections(sections, cachedH, estimates);
}
