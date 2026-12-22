#include "src/ui/widgets/weather/VolumetricLightingWidget.hpp"

#include "src/ui/widgets/components/ColumnLayout.hpp"
#include "src/ui/widgets/components/ColumnSection.hpp"
#include "src/ui/widgets/components/ImGuiHelpers.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace {

constexpr float kSettingsColWidth = ImGuiComponents::kColumnWidth;

VolumetricSunlightPreset matchPreset(const VolumetricSunlightSettings& s) {
    VolumetricSunlightSettings normalized = s;
    normalized.debugView = VolumetricDebugView::Off;
    const uint64_t sig = volumetricSunlightSettingsSignature(normalized);
    for (int i = 0; i < kVolumetricSunlightPresetCount; ++i) {
        const auto preset = static_cast<VolumetricSunlightPreset>(i);
        VolumetricSunlightSettings candidate;
        applyVolumetricSunlightPreset(candidate, preset);
        if (volumetricSunlightSettingsSignature(candidate) == sig)
            return preset;
    }
    return VolumetricSunlightPreset::Count;
}

} // namespace

VolumetricLightingWidget::VolumetricLightingWidget(
        VolumetricSunlightSettings& settingsRef)
    : Widget("Volumetric Lighting", WidgetCategory::World, u8"\uf185"),
      settings(settingsRef) {}

void VolumetricLightingWidget::render() {
    auto wg = ImGuiComponents::BeginColumnWindow(displayTitle().c_str(), &open_);
    if (!wg.visible()) return;
    renderContent();
}

void VolumetricLightingWidget::renderContent() {
    ImGui::TextWrapped(
        "Shadow-aware volumetric sunlight and crepuscular rays. Integrates "
        "Beer-Lambert extinction, Rayleigh/Mie phase and exponential height/"
        "homogeneous/local fog against the scene SDF and cloud shadows, with "
        "temporal accumulation and optional debug views.");
    ImGui::Separator();

    auto floatField = [&](const char* label, float* value, float min, float max,
                          const char* format, const char* tip = nullptr) {
        return ImGuiComponents::SliderFloatField(
            label, value, min, max, format, tip,
            ImGuiSliderFlags_AlwaysClamp);
    };
    auto logField = [&](const char* label, float* value, float min, float max,
                        const char* format, const char* tip = nullptr) {
        const float lo = std::log10(min);
        const float hi = std::log10(max);
        float exponent = std::log10(std::max(*value, min));
        const bool changed = ImGuiComponents::SliderFloatField(
            label, &exponent, lo, hi, format, tip,
            ImGuiSliderFlags_AlwaysClamp);
        if (changed) *value = std::pow(10.0f, exponent);
        return changed;
    };
    auto intField = [&](const char* label, int* value, int min, int max,
                        const char* tip = nullptr) {
        return ImGuiComponents::SliderIntField(
            label, value, min, max, "%d", tip,
            ImGuiSliderFlags_AlwaysClamp);
    };
    auto checkField = [&](const char* label, bool* value,
                          const char* tip = nullptr) {
        return ImGuiComponents::CheckboxField(label, value, tip);
    };

    std::vector<ColumnSection> sections;
    sections.reserve(6);

    // 0: Presets, master gates and debug view.
    sections.emplace_back([&]() {
        ImGui::Text("Volumetric Lighting");
        ImGuiComponents::ColSeparator();

        const char* presetItems[kVolumetricSunlightPresetCount + 1]{};
        presetItems[0] = "Custom";
        for (int i = 0; i < kVolumetricSunlightPresetCount; ++i) {
            presetItems[i + 1] = volumetricSunlightPresetDisplayName(
                static_cast<VolumetricSunlightPreset>(i));
        }
        const VolumetricSunlightPreset matched = matchPreset(settings);
        int selection = matched == VolumetricSunlightPreset::Count
            ? 0 : static_cast<int>(matched) + 1;
        ImGuiComponents::FieldLabel(
            "Preset",
            "Built-in starting point. Presets set every volumetric field; "
            "manual edits continue from the resulting values.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        if (ImGui::Combo("##VolumetricPreset", &selection, presetItems,
                         kVolumetricSunlightPresetCount + 1) &&
            selection > 0) {
            applyVolumetricSunlightPreset(
                settings,
                static_cast<VolumetricSunlightPreset>(selection - 1));
        }
        ImGuiComponents::TooltipOnHover(
            "Disabled, Subtle Clear Atmosphere, Bright Sunlight, Forest "
            "Sunbeams, Indoor Window Rays, Misty Morning, Dense Fog, "
            "Cinematic God Rays.");

        checkField("Volumetric Lighting Enabled", &settings.enabled,
                   "Master gate. Off skips the volumetric pass and leaves the "
                   "existing atmosphere composite unchanged.");
        checkField("Crepuscular Shafts", &settings.crepuscular,
                   "Adds the separately tunable high-anisotropy forward-scatter "
                   "shaft lobe with shadow-visibility contrast.");

        const char* debugItems[kVolumetricDebugViewCount]{};
        for (int i = 0; i < kVolumetricDebugViewCount; ++i) {
            debugItems[i] = volumetricDebugViewDisplayName(
                static_cast<VolumetricDebugView>(i));
        }
        int debugIndex = static_cast<int>(settings.debugView);
        if (ImGuiComponents::ComboField(
                "Debug View", &debugIndex, debugItems,
                kVolumetricDebugViewCount,
                "Visualise the volume instead of the normal composite. "
                "Debug views bypass temporal accumulation.")) {
            settings.debugView = static_cast<VolumetricDebugView>(
                std::clamp(debugIndex, 0, kVolumetricDebugViewCount - 1));
        }
    });

    // 1: General illumination / medium / temporal.
    sections.emplace_back([&]() {
        ImGui::Text("Illumination & Integration");
        ImGuiComponents::ColSeparator();
        floatField("Intensity", &settings.intensity, 0.0f, 5.0f, "%.2f",
                   "General volumetric illumination multiplier.");
        floatField("Scattering", &settings.scattering, 0.0f, 4.0f, "%.2f",
                   "Global scattering strength multiplier for the medium.");
        floatField("Distance", &settings.maxDistance, 10.0f, 30000.0f, "%.0f m",
                   "Maximum camera-ray integration distance (clamped by opaque "
                   "scene depth).");
        logField("Density", &settings.density, 1.0e-6f, 0.2f, "%.2e /m",
                 "Exponential height-fog extinction at Reference Altitude.");
        floatField("Resolution", &settings.resolutionScale, 0.25f, 1.0f, "%.2f x",
                   "Volumetric target resolution relative to the solid target "
                   "(0.25..1.0).");
        intField("Samples", &settings.samples, 8, 128,
                 "View-ray sample budget. Larger values reduce noise/banding; "
                 "temporal accumulation can smooth lower counts.");
        floatField("Early-Out Transmittance", &settings.earlyOutTransmittance,
                   0.0f, 0.2f, "%.3f",
                   "Stop integration when remaining luminance transmittance "
                   "falls below this value.");

        ImGuiComponents::ColSeparator();
        checkField("Temporal Accumulation", &settings.temporalEnabled,
                   "Reproject and blend the previous frame's volumetric result "
                   "with depth-disocclusion rejection and sun-motion decay.");
        floatField("History Blend", &settings.temporalHistory, 0.0f, 0.97f,
                   "%.2f",
                   "History weight (0 = instant current sample, higher = "
                   "smoother shafts).");
        floatField("Disocclusion Tolerance", &settings.depthRejection,
                   0.0f, 0.5f, "%.3f",
                   "Relative previous-depth tolerance for rejecting stale "
                   "history at disocclusions.");
    });

    // 2: Sun / shadow / shaft controls.
    sections.emplace_back([&]() {
        ImGui::Text("Sun, Shadows & Shafts");
        ImGuiComponents::ColSeparator();
        floatField("Sun Scattering", &settings.sunScattering, 0.0f, 8.0f, "%.2f",
                   "Sun single-scatter brightness multiplier (uses the scene "
                   "directional light colour/intensity and atmosphere "
                   "transmittance).");
        checkField("Sun Shadows (SDF)", &settings.sunShadows,
                   "Evaluate scene SDF shadow visibility at each volume sample "
                   "using the shared octree shadow march and dynamic SDF "
                   "occluders. Off leaves only atmosphere/cloud attenuation.");
        floatField("Shadow Distance", &settings.shadowMaxDistance, 0.0f, 2000.0f,
                   "%.0f m",
                   "Maximum SDF shadow-ray distance from a volume sample.");
        floatField("Shadow Softness", &settings.shadowSoftness, 0.0f, 100.0f,
                   "%.1f",
                   "Penumbra factor k in min(v, k*d/t). 0 = hard shadows.");
        intField("Shadow Steps", &settings.shadowSteps, 1, 256,
                 "Per-volume-sample SDF shadow march step cap.");
        floatField("Shadow Cell Size", &settings.shadowCellSize, 0.0f, 20.0f,
                   "%.2f m",
                   "Fixed SDF shadow LOD cell in metres; 0 = automatic "
                   "distance-scaled cell.");

        ImGuiComponents::ColSeparator();
        floatField("Shaft Intensity", &settings.shaftIntensity, 0.0f, 8.0f,
                   "%.2f",
                   "Extra crepuscular forward-lobe intensity (independent of "
                   "the general illumination term).");
        floatField("Shaft Contrast", &settings.shaftContrast, 0.1f, 8.0f, "%.2f",
                   "Exponent on shadow/cloud visibility for the shaft lobe; "
                   "higher values deepen shadowed regions and sharpen beams.");
        floatField("Shaft Anisotropy", &settings.shaftAnisotropy, -0.95f, 0.95f,
                   "%.2f",
                   "Henyey-Greenstein g of the crepuscular shaft lobe.");
    });

    // 3: Rayleigh / Mie / colour.
    sections.emplace_back([&]() {
        ImGui::Text("Scattering & Phase");
        ImGuiComponents::ColSeparator();
        floatField("Rayleigh", &settings.rayleigh, 0.0f, 4.0f, "%.2f",
                   "Multiplier on the shared atmosphere Rayleigh coefficient.");
        floatField("Mie", &settings.mie, 0.0f, 4.0f, "%.2f",
                   "Multiplier on the shared atmosphere Mie coefficient.");
        floatField("Mie Anisotropy", &settings.mieAnisotropy, -0.95f, 0.95f,
                   "%.2f",
                   "Henyey-Greenstein anisotropy g for the general Mie lobe.");
        floatField("Forward Scattering", &settings.forwardScattering, 0.0f, 4.0f,
                   "%.2f", "Forward HG lobe weight in the dual-lobe Mie phase.");
        floatField("Backward Scattering", &settings.backwardScattering, 0.0f,
                   4.0f, "%.2f",
                   "Backward HG (-g) weight in the dual-lobe Mie phase.");
        ImGuiComponents::ColorEdit3Field(
            "Scattering Colour", &settings.color.x,
            "Tint applied to the particulate/fog scattering contribution.");
    });

    // 4: Height / fog / scale height / local density.
    sections.emplace_back([&]() {
        ImGui::Text("Height, Fog & Local Density");
        ImGuiComponents::ColSeparator();
        floatField("Scale Height", &settings.scaleHeight, 1.0f, 5000.0f,
                   "%.0f m",
                   "e-folding height of the exponential density profile.");
        floatField("Reference Altitude", &settings.referenceAltitude,
                   -1000.0f, 6000.0f, "%.0f m",
                   "Altitude at which Density applies.");
        logField("Homogeneous Fog", &settings.homogeneousFog, 1.0e-7f, 0.05f,
                 "%.2e /m",
                 "Altitude-independent extinction (1/m).");
        logField("Local Density", &settings.localDensity, 1.0e-7f, 0.02f,
                 "%.2e /m",
                 "Additional near-camera local medium pocket extinction (1/m).");
        floatField("Local Range", &settings.localRange, 1.0f, 1000.0f, "%.0f m",
                   "e-folding distance along the view ray of the local pocket.");
    });

    // 5: Cloud shadows.
    sections.emplace_back([&]() {
        ImGui::Text("Cloud Shadows");
        ImGuiComponents::ColSeparator();
        checkField("Cloud Shadows", &settings.cloudShadows,
                   "Modulate volume sunlight with the existing shared cloud "
                   "sun transmittance field.");
        floatField("Cloud Strength", &settings.cloudShadowStrength, 0.0f, 2.0f,
                   "%.2f",
                   "Scale on the cloud occlusion contribution (0 = ignore "
                   "clouds, 1 = shared cloud transmittance, >1 deepens gaps).");
    });

    static std::vector<float> cachedH;
    static const std::vector<float> estimates = {430.0f, 600.0f, 620.0f,
                                                  420.0f, 420.0f, 220.0f};
    ImGuiComponents::LayoutSections(sections, cachedH, estimates);

    sanitizeVolumetricSunlightSettings(settings);
}
