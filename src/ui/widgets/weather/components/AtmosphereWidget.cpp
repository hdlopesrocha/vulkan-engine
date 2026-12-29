#include "src/ui/widgets/weather/components/AtmosphereWidget.hpp"
#include "src/ui/widgets/components/ColumnLayout.hpp"
#include "src/ui/widgets/components/ColumnSection.hpp"
#include <vector>

AtmosphereWidget::AtmosphereWidget(AtmosphereSettings& settingsRef)
    : Widget("Atmosphere & Fog", WidgetCategory::World, u8"\uf72e"), settings(settingsRef) {}

namespace {
constexpr float kSettingsColWidth = ImGuiComponents::kColumnWidth;

const char* kQualityNames[] = {"Low", "Medium", "High", "Ultra"};
const char* kModelNames[] = {"Artistic Gradient", "Physical Scattering"};
const char* kScaleNames[] = {"Local World", "Planet Scale"};
} // namespace

void AtmosphereWidget::render() {
    auto wg = ImGuiComponents::BeginColumnWindow(displayTitle().c_str(), &open_);
    if (!wg.visible()) return;
    renderContent();
}

void AtmosphereWidget::renderContent() {
    std::vector<ColumnSection> sections;
    sections.reserve(5);

    // 0: Master + fog density / altitude / falloff.
    sections.emplace_back([this]() {
        ImGui::Text("Depth Fog");
        ImGuiComponents::ColSeparator();
        ImGui::Checkbox("Atmosphere Enabled", &settings.enabled);
        ImGuiComponents::TooltipOnHover(
            "Master gate for depth fog, exponential height fog, aerial\n"
            "perspective and atmospheric scattering. Off = the exact\n"
            "pre-atmosphere render path (bit-identical baseline).");

        int model = settings.model == AtmosphereModel::PhysicalScattering ? 1 : 0;
        if (ImGui::Combo("Atmospheric Model", &model, kModelNames, 2)) {
            settings.model = model == 1 ? AtmosphereModel::PhysicalScattering
                                        : AtmosphereModel::ArtisticGradient;
        }
        ImGuiComponents::TooltipOnHover(
            "Physical: precomputed Rayleigh/Mie/ozone scattering LUTs with\n"
            "sun/moon extinction, ambient sky lighting and physical sun disc.\n"
            "Artistic: legacy authored horizon/zenith gradient.");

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

        ImGuiComponents::FieldLabel("Absorption", "Ozone/Chappuis absorption multiplier (0 disables).");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Absorption", &settings.absorption, 0.0f, 4.0f, "%.2f");
        ImGuiComponents::TooltipOnHover("Ozone/Chappuis absorption multiplier (0 disables).");

        ImGuiComponents::FieldLabel("Multi Scattering", "Isotropic multiple-scattering approximation added to the sky LUT.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Multi Scattering", &settings.multiScattering, 0.0f, 2.0f, "%.2f");
        ImGuiComponents::TooltipOnHover("Isotropic multiple-scattering approximation added to the sky LUT.");

        ImGuiComponents::FieldLabel("Sky Exposure", "Exposure applied to the physical sky LUT radiance.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Sky Exposure", &settings.skyExposure, 0.1f, 3.0f, "%.2f");
        ImGuiComponents::TooltipOnHover("Exposure applied to the physical sky LUT radiance.");

        ImGuiComponents::FieldLabel("Sun Attenuation", "Strength of LUT-derived direct-sun transmittance on lighting.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Sun Attenuation", &settings.sunAttenuation, 0.0f, 1.0f, "%.2f");
        ImGuiComponents::TooltipOnHover("Strength of LUT-derived direct-sun transmittance on lighting.");

        ImGuiComponents::FieldLabel("Ambient Sky Light", "Strength of the physical sky ambient tint.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Ambient Sky Light", &settings.ambientSkyLight, 0.0f, 1.0f, "%.2f");
        ImGuiComponents::TooltipOnHover("Strength of the physical sky ambient tint.");

        ImGuiComponents::FieldLabel("Max Distance", "Longest integrated ray (m); also bounds sky-ray fog.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Max Distance", &settings.maxDistance, 2000.0f, 100000.0f, "%.0f m");
        ImGuiComponents::TooltipOnHover("Longest integrated ray (m); also bounds sky-ray fog.");

        ImGui::Text("Terrain-Aware Fog");
        ImGuiComponents::ColSeparator();
        ImGuiComponents::FieldLabel("Local Density", "Terrain/valley fog density at the ground (1/m). Requires an Open World climate fog map.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Local Density", &settings.localFogDensity, 0.0f, 0.0015f, "%.6f");
        ImGuiComponents::TooltipOnHover("Terrain/valley fog density at the ground (1/m).\nRequires an Open World climate fog map.");

        ImGuiComponents::FieldLabel("Local Height", "e-folding height of terrain fog above the local surface (m).");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Local Height", &settings.localFogHeight, 5.0f, 500.0f, "%.0f m");
        ImGuiComponents::TooltipOnHover("e-folding height of terrain fog above the local surface (m).");

        ImGuiComponents::FieldLabel("Local Range", "Longest terrain-fog integration distance (m).");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Local Range", &settings.localFogRange, 100.0f, 12000.0f, "%.0f m");
        ImGuiComponents::TooltipOnHover("Longest terrain-fog integration distance (m).");

        ImGuiComponents::FieldLabel("Local Wind", "Shared-wind drift response of terrain fog.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Local Wind", &settings.localFogWindResponse, 0.0f, 4.0f, "%.2f");
        ImGuiComponents::TooltipOnHover("Shared-wind drift response of terrain fog.");
    });

    // 2: Cloud shadows + quality.
    sections.emplace_back([this]() {
        ImGui::Text("Cloud Shadows");
        ImGuiComponents::ColSeparator();
        ImGuiComponents::FieldLabel("Softness", "Penumbra width (m). Widens the cloud coverage remap so\nmoving shadows never have hard edges.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Cloud Softness", &settings.cloudShadowSoftness, 0.0f, 1500.0f, "%.0f m");
        ImGuiComponents::TooltipOnHover("Penumbra width (m). Widens the cloud coverage remap so\nmoving shadows never have hard edges.");

        int quality = std::clamp(static_cast<int>(settings.quality), 0, 3);
        ImGuiComponents::FieldLabel("Quality", "Low: compact LUT/fog budgets, 1 cloud-shadow tap.\nMedium: 2 taps.\nHigh: 4 taps.\nUltra: 6 taps, full LUT/cloud/precipitation budgets.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        if (ImGui::Combo("##Quality", &quality, kQualityNames, 4)) {
            settings.quality = static_cast<AtmosphereQuality>(quality);
        }
        ImGuiComponents::TooltipOnHover("Low: compact LUT/fog budgets, 1 cloud-shadow tap.\nMedium: 2 taps.\nHigh: 4 taps.\nUltra: 6 taps, full LUT/cloud/precipitation budgets.");

        ImGuiComponents::FieldLabel("Volumetric Steps Override", "0 = use the quality tier budget (Low 1, Medium 2, High 4, Ultra 6).");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderInt("##Volumetric Steps", &settings.volumetricSteps, 0, 8);
        ImGuiComponents::TooltipOnHover("0 = use the quality tier budget (Low 1, Medium 2, High 4, Ultra 6).\nPositive values clamp up to the tier minimum.");
    });

    // 3: Phase 4 planetary atmosphere and cloud-atmosphere integration.
    sections.emplace_back([this]() {
        ImGui::Text("Planetary Atmosphere");
        ImGuiComponents::ColSeparator();
        int scaleMode = settings.scaleMode == AtmosphereScaleMode::PlanetScale ? 1 : 0;
        ImGuiComponents::FieldLabel(
            "Scale Mode",
            "Local World keeps the existing flat local-world atmosphere and\n"
            "sky path. Planet Scale adds curvature-aware sky/horizon/space\n"
            "geometry with configurable shell radius and thickness.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        if (ImGui::Combo("##Atmosphere Scale Mode", &scaleMode, kScaleNames, 2)) {
            settings.scaleMode = scaleMode == 1 ? AtmosphereScaleMode::PlanetScale
                                                : AtmosphereScaleMode::LocalWorld;
        }
        ImGuiComponents::TooltipOnHover(
            "Local World preserves existing scenes. Planet Scale enables\n"
            "spherical shell intersections, planet limb/disc, space\n"
            "transition, horizon dip and LUT shell parameters.");

        ImGuiComponents::SliderFloatField(
            "Planet Radius", &settings.planetRadiusKm, 1000.0f, 20000.0f,
            "%.0f km",
            "Planet radius used by the physical sky LUT and planet geometry.");
        ImGuiComponents::SliderFloatField(
            "Atmosphere Thick", &settings.atmosphereThicknessKm, 10.0f, 300.0f,
            "%.0f km",
            "Atmosphere shell thickness / LUT top altitude.");
        ImGuiComponents::SliderFloatField(
            "Aerosol Density", &settings.aerosolDensity, 0.0f, 3.0f, "%.2f x",
            "Scales the Mie aerosol extinction in the LUT and haze.");
        ImGuiComponents::SliderFloatField(
            "Visibility", &settings.visibilityKm, 1.0f, 100.0f, "%.0f km",
            "Planet-scale meteorological visibility scale for horizon/aerial\n"
            "haze (1 km thick haze .. 100 km clear). Lower = hazier.");
        ImGuiComponents::SliderFloatField(
            "Cloud Attenuation", &settings.cloudAtmosphereAttenuation,
            0.0f, 1.0f, "%.2f",
            "How strongly atmospheric sun/ambient transmittance attenuates\n"
            "volumetric cloud lighting (1 = full atmospheric transport).");
        ImGui::TextWrapped(
            "Planet geometry debug views: 185 boundary, 186 transmittance, "
            "187 horizon, 188 space blend.");
        ImGui::TextWrapped(
            "Camera altitude, atmospheric path/transmittance and horizon\n"
            "come from the local spherical shell around the camera; terrain\n"
            "keeps the existing world coordinates.");
    });

    // ---- Packing: best-fit over the last frame's measured section heights.
    static std::vector<float> cachedH;
    static const std::vector<float> estimates = {560.0f, 560.0f, 300.0f,
                                                 420.0f};
    ImGuiComponents::LayoutSections(sections, cachedH, estimates);
}
