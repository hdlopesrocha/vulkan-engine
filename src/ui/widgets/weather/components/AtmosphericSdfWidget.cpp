#include "src/ui/widgets/weather/components/AtmosphericSdfWidget.hpp"
#include "src/ui/widgets/components/ColumnLayout.hpp"
#include "src/ui/widgets/components/ColumnSection.hpp"
#include "src/ui/widgets/components/ImGuiHelpers.hpp"

#include <glm/glm.hpp>
#include <algorithm>
#include <vector>

namespace {

constexpr float kSettingsColWidth = ImGuiComponents::kColumnWidth;

const char* kSdfTypeNames[] = {
    "Sphere", "Box", "Capsule", "Octahedron", "Pyramid", "Torus", "Cone",
    "Cylinder", "Tapered Cylinder", "Tapered Capsule", "SVG Extrusion",
    "Tetrahedron", "Prism"
};
constexpr int kSdfTypeCount =
    static_cast<int>(sizeof(kSdfTypeNames) / sizeof(kSdfTypeNames[0]));

const char* kPositionModeNames[] = {
    "Fibonacci", "Blue Noise", "Perlin FBM"
};
constexpr int kPositionModeCount =
    static_cast<int>(sizeof(kPositionModeNames) / sizeof(kPositionModeNames[0]));

const char* kSurfaceModeNames[] = {
    "Solid", "Water"
};
constexpr int kSurfaceModeCount =
    static_cast<int>(sizeof(kSurfaceModeNames) / sizeof(kSurfaceModeNames[0]));

const char* kMaskModeNames[] = {
    "Disabled", "Perlin FBM", "Ridged Perlin"
};
constexpr int kMaskModeCount =
    static_cast<int>(sizeof(kMaskModeNames) / sizeof(kMaskModeNames[0]));

} // namespace

AtmosphericSdfWidget::AtmosphericSdfWidget(AtmosphericSdfSettings& settingsRef)
    : Widget("Atmospheric SDF Settings", WidgetCategory::World, u8"\uf1b2"), settings(settingsRef) {}

void AtmosphericSdfWidget::render() {
    auto wg = ImGuiComponents::BeginColumnWindow(displayTitle().c_str(), &open_);
    if (!wg.visible()) return;
    renderContent();
}

void AtmosphericSdfWidget::renderContent() {
    ImGui::TextWrapped(
        "Atmospheric SDF repeats brush-style signed distance fields along the "
        "view ray and composites them before the atmosphere so fog applies. "
        "It is an independent live toggle: WeatherSystem transitions and "
        "season palettes never overwrite these values.");
    ImGui::Separator();

    auto floatField = [&](const char* label, float* value, float min, float max,
                          const char* format, const char* tip = nullptr) {
        return ImGuiComponents::SliderFloatField(label, value, min, max, format,
                                                 tip, ImGuiSliderFlags_AlwaysClamp);
    };
    auto dragFloatField = [&](const char* label, float* value, float speed,
                              float min, float max, const char* format,
                              const char* tip = nullptr) {
        ImGuiComponents::FieldLabel(label, tip);
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::PushID(label);
        const bool changed = ImGui::DragFloat("##v", value, speed, min, max, format);
        ImGui::PopID();
        ImGuiComponents::TooltipOnHover(tip);
        return changed;
    };
    auto dragFloat3Field = [&](const char* label, float* value, float speed,
                               float min, float max, const char* format,
                               const char* tip = nullptr) {
        ImGuiComponents::FieldLabel(label, tip);
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::PushID(label);
        const bool changed =
            ImGui::DragFloat3("##v", value, speed, min, max, format);
        ImGui::PopID();
        ImGuiComponents::TooltipOnHover(tip);
        return changed;
    };
    auto dragIntField = [&](const char* label, int* value, float speed,
                            int min, int max, const char* format,
                            const char* tip = nullptr) {
        ImGuiComponents::FieldLabel(label, tip);
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::PushID(label);
        const bool changed = ImGui::DragInt("##v", value, speed, min, max, format);
        ImGui::PopID();
        ImGuiComponents::TooltipOnHover(tip);
        return changed;
    };
    auto colorField = [&](const char* label, float* color, const char* tip = nullptr) {
        return ImGuiComponents::ColorEdit3Field(label, color, tip);
    };

    std::vector<ColumnSection> sections;
    sections.reserve(3);

    // 0: Mode / repetition / march.
    sections.emplace_back([&]() {
        ImGuiHelpers::SectionTitle("Mode");
        ImGuiComponents::ColSeparator();

        ImGuiComponents::CheckboxField(
            "Enabled", &settings.enabled,
            "Master toggle for the atmospheric SDF post-process pass.\n"
            "Off = exact baseline render path.");
        ImGuiComponents::CheckboxField(
            "Infinite Repetition", &settings.infiniteRepetition,
            "On = infinite field of repetitions up to Max Distance.\n"
            "Off = repetition density fades from Fade Start to Fade End\n"
            "using deterministic per-cell selection.");

        int positionMode = std::clamp(settings.positionMode, 0,
                                      kPositionModeCount - 1);
        ImGuiComponents::FieldLabel(
            "Positioning",
            "Repetition positioning system: Fibonacci golden-ratio sequence,\n"
            "procedural blue-noise offsets (IGN), or Perlin FBM 3D cell offsets.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::PushID("Positioning");
        if (ImGui::Combo("##v", &positionMode, kPositionModeNames,
                         kPositionModeCount)) {
            settings.positionMode = positionMode;
        }
        ImGui::PopID();
        ImGuiComponents::TooltipOnHover(
            "0 = Fibonacci golden-ratio offsets; 1 = blue-noise (IGN)\n"
            "offsets; 2 = Perlin FBM offsets driven by Frequency/Octaves.");

        dragIntField("Seed", &settings.seed, 1.0f, -1000000, 1000000, "%d",
                     "Sequence / noise offset; reshuffles the repetition\n"
                     "positions, per-cell density priority and mask blobs.");
        floatField("Spacing", &settings.spacing, 1.0f, 500.0f, "%.1f m",
                   "Cell spacing between repeated shapes (m).");
        floatField("Jitter", &settings.jitter, 0.0f, 0.25f, "%.3f",
                   "Repetition position offset amplitude in cell units\n"
                   "(0..0.25 for all positioning modes).");
        ImGuiComponents::CheckboxField(
            "Wind-Driven Positions", &settings.windDrivenPositions,
            "On = repetition centers drift with the shared wind field\n"
            "(windSVF: ambient vector fBm + tornadoes). Off by default.\n"
            "Blends each cell offset toward the local wind direction while\n"
            "staying inside the jitter cell envelope.");

        if (positionMode == 1) {
            ImGui::TextDisabled(
                "Blue Noise: procedural interleaved-gradient noise offsets\n"
                "(no texture lookup).");
        } else if (positionMode == 2) {
            ImGui::TextDisabled("Perlin FBM Positioning Parameters");
            ImGuiComponents::FieldLabel(
                "FBM Frequency",
                "Perlin FBM frequency in cell units (0.01..8).\n"
                "Lower = coherent sweeping offsets, higher = finer noise.");
            ImGui::SetNextItemWidth(kSettingsColWidth);
            ImGui::PushID("FBM Frequency");
            ImGui::DragFloat("##v", &settings.fbmFrequency, 0.01f, 0.01f, 8.0f,
                             "%.3f");
            ImGui::PopID();
            ImGuiComponents::TooltipOnHover(
                "Perlin FBM frequency in cell units (0.01..8).");
            ImGuiComponents::SliderIntField(
                "FBM Octaves", &settings.fbmOctaves, 1, 8, "%d",
                "Perlin FBM octaves (1..8).\n"
                "More octaves = richer position detail at higher cost.");
        }

        ImGuiHelpers::SectionTitle("Mask");
        ImGuiComponents::ColSeparator();
        int maskMode = std::clamp(static_cast<int>(settings.maskMode), 0,
                                  kMaskModeCount - 1);
        ImGuiComponents::FieldLabel(
            "Mask Mode",
            "Noise mask that gates and scales each repetition cell to create\n"
            "blobs of SDF repetitions. Disabled leaves the full field intact.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::PushID("Mask Mode");
        if (ImGui::Combo("##v", &maskMode, kMaskModeNames, kMaskModeCount)) {
            settings.maskMode = static_cast<AtmosphericSdfMaskMode>(maskMode);
        }
        ImGui::PopID();
        ImGuiComponents::TooltipOnHover(
            "Disabled = all repetitions at full scale.\n"
            "Perlin FBM = smooth noise blobs.\n"
            "Ridged Perlin = sharp ridge-defined blobs.");
        if (maskMode != 0) {
            ImGui::TextDisabled("Mask uses Seed as its noise offset.");
            dragFloatField("Mask Frequency", &settings.maskFrequency, 0.002f,
                           0.001f, 4.0f, "%.4f",
                           "Mask noise frequency in cell units (0.001..4).\n"
                           "Lower = larger blobs containing more repetitions.");
            ImGuiComponents::SliderIntField(
                "Mask Octaves", &settings.maskOctaves, 1, 8, "%d",
                "Mask fBm octaves (1..8).\n"
                "More octaves = more boundary detail at higher cost.");
            floatField("Mask Threshold", &settings.maskThreshold, 0.0f, 1.0f,
                       "%.2f",
                       "Cells with mask coverage below this value are gated\n"
                       "out. Higher = smaller/fewer blobs.");
            floatField("Mask Min Scale", &settings.maskMinScale, 0.05f, 1.0f,
                       "%.2f",
                       "Shape scale multiplier at the blob edge; scales\n"
                       "smoothly up to 1.0 inside the blob (0.05..1).");
        }
        floatField("Max Distance", &settings.maxDistance, 10.0f, 5000.0f,
                   "%.0f m", "Ray march reach (m).");
        ImGuiComponents::SliderIntField(
            "Steps", &settings.steps, 16, 128, "%d",
            "Ray march steps (clamped 16..128).\n"
            "More = finer shape detail at higher GPU cost.");
        floatField("Fade Start", &settings.fadeStart, 0.0f, 5000.0f, "%.0f m",
                   "Distance where repetition density starts to fade\n"
                   "(when Infinite Repetition is off).");
        floatField("Fade End", &settings.fadeEnd, 0.0f, 5000.0f, "%.0f m",
                   "Distance where repetition density reaches zero\n"
                   "(when Infinite Repetition is off). Kept > Fade Start.");
        ImGui::TextDisabled("Bound radius: %.2f m", settings.boundRadius());
    });

    // 1: Shape type + transform + type-specific primitive parameters.
    sections.emplace_back([&]() {
        ImGuiHelpers::SectionTitle("SDF Shape");
        ImGuiComponents::ColSeparator();

        int sdfType = std::clamp(settings.sdfType, 0, kSdfTypeCount - 1);
        ImGuiComponents::FieldLabel("SDF Type", "Primitive evaluated in each repeated cell.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::PushID("SDF Type");
        if (ImGui::Combo("##v", &sdfType, kSdfTypeNames, kSdfTypeCount)) {
            settings.sdfType = sdfType;
        }
        ImGui::PopID();
        ImGuiComponents::TooltipOnHover(
            "Brush primitive id 0..12, matching the brush editor's SDF list.");
        const int type = sdfType;

        dragFloat3Field("Shape Scale", &settings.shapeScale.x, 0.1f, 0.05f,
                        1000.0f, "%.2f",
                        "Per-axis primitive scale (sphere radii, box half\n"
                        "extents, etc.), 0.05..1000 per axis.");
        dragFloat3Field("Rotation (Yaw/Pitch/Roll)", &settings.rotation.x, 1.0f,
                        -360.0f, 360.0f, "%.1f°",
                        "Yaw / Pitch / Roll in degrees (-360..360).");
        floatField("Rotation Speed", &settings.rotationSpeed, -5.0f, 5.0f,
                   "%.2f rad/s",
                   "Spin around world Y in radians per second.\n"
                   "When Organic Rotation is on, scales each cell's tumble\n"
                   "rate instead (0 uses an intrinsic 0.5 rad/s rate).");
        ImGuiComponents::CheckboxField(
            "Organic Rotation", &settings.organicRotation,
            "On = per-repetition noise-driven 3D tumbling rotation replaces\n"
            "the uniform world-Y spin. Off by default.");

        if (type == 2) { // Capsule
            ImGui::TextDisabled("Capsule Parameters");
            dragFloat3Field("Point A", &settings.capsuleA.x, 1.0f, 0.0f, 0.0f,
                            "%.2f", "Capsule endpoint A in shape-local space (m).");
            dragFloat3Field("Point B", &settings.capsuleB.x, 1.0f, 0.0f, 0.0f,
                            "%.2f", "Capsule endpoint B in shape-local space (m).");
            dragFloatField("Radius", &settings.capsuleRadius, 0.1f, 0.01f,
                           10000.0f, "%.2f", "Capsule radius (m).");
        } else if (type == 9 || type == 10) { // Tapered Capsule / SVG fallback
            ImGui::TextDisabled(type == 9 ? "Tapered Capsule Parameters"
                                          : "SVG Extrusion Parameters");
            dragFloat3Field("Point A", &settings.capsuleA.x, 1.0f, 0.0f, 0.0f,
                            "%.2f", "Capsule endpoint A in shape-local space (m).");
            dragFloat3Field("Point B", &settings.capsuleB.x, 1.0f, 0.0f, 0.0f,
                            "%.2f", "Capsule endpoint B in shape-local space (m).");
            dragFloatField("Radius A", &settings.taperedCapsuleRadii.x, 0.01f,
                           0.01f, 10.0f, "%.3f",
                           "Tapered-capsule radius at Point A (m).");
            dragFloatField("Radius B", &settings.taperedCapsuleRadii.y, 0.01f,
                           0.01f, 10.0f, "%.3f",
                           "Tapered-capsule radius at Point B (m).");
            if (type == 10) {
                ImGui::TextDisabled(
                    "SVG contour streams are CPU-only; the GPU atmospheric "
                    "mode uses the tapered-capsule fallback with the same "
                    "points/radii.");
            }
        } else if (type == 5) { // Torus
            ImGui::TextDisabled("Torus Parameters");
            dragFloatField("Major Radius", &settings.torusRadii.x, 0.01f, 0.01f,
                           1.0f, "%.3f", "Torus major radius (0.01..1).");
            dragFloatField("Minor Radius", &settings.torusRadii.y, 0.01f, 0.01f,
                           1.0f, "%.3f", "Torus minor (tube) radius (0.01..1).");
        } else if (type == 8) { // Tapered Cylinder
            ImGui::TextDisabled("Tapered Cylinder Parameters");
            dragFloatField("Bottom Radius", &settings.taperedCylinderRadii.x,
                           0.01f, 0.01f, 10.0f, "%.3f",
                           "Radius at the bottom cap (0.01..10).");
            dragFloatField("Top Radius", &settings.taperedCylinderRadii.y,
                           0.01f, 0.01f, 10.0f, "%.3f",
                           "Radius at the top cap (0.01..10).");
        } else if (type == 12) { // Prism
            ImGui::TextDisabled("Prism Parameters");
            dragIntField("Sides (N >= 3)", &settings.prismSides, 1.0f, 3, 256,
                         "%d",
                         "Number of polygon sides N (N >= 3, clamped 3..256).\n"
                         "Vertices lie on a circle of Radius.");
            if (settings.prismSides < 3) settings.prismSides = 3;
            dragFloatField("Radius", &settings.prismRadius, 0.01f, 0.01f, 10.0f,
                           "%.3f",
                           "Normalized circumradius of the polygon, scaled by Shape Scale.");
            dragFloatField("Half Depth", &settings.prismHalfDepth, 0.01f, 0.01f,
                           10.0f, "%.3f",
                           "Normalized half extrusion along local Z, scaled by Shape Scale.");
        }
    });

    // 2: Appearance.
    sections.emplace_back([&]() {
        ImGuiHelpers::SectionTitle("Appearance");
        ImGuiComponents::ColSeparator();

        int surfaceMode = std::clamp(
            static_cast<int>(settings.surfaceMode), 0, kSurfaceModeCount - 1);
        ImGuiComponents::FieldLabel(
            "Surface",
            "Solid = shade the selected brush material with its scene\n"
            "texture arrays and scene lights. Water = Fresnel sky reflection\n"
            "plus water-palette tint/absorption and wind ripple normal.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::PushID("Surface");
        if (ImGui::Combo("##v", &surfaceMode, kSurfaceModeNames,
                         kSurfaceModeCount)) {
            settings.surfaceMode =
                static_cast<AtmosphericSdfSurfaceMode>(surfaceMode);
        }
        ImGui::PopID();
        ImGuiComponents::TooltipOnHover(
            "Solid samples materials[brushIndex] + brushMap[brushIndex].\n"
            "Water selects waterParams[brushIndex] when that layer exists,\n"
            "otherwise the default water layer 0.");

        dragIntField("Brush Index", &settings.brushIndex, 1.0f, 0, 255, "%d",
                     "Scene brush / material index (0..255).\n"
                     "Solid: material and brush-map entry for the texture and\n"
                     "lighting response. Water: water palette layer index when\n"
                     "present (falls back to layer 0 when out of range).");

        colorField("Color", &settings.color.x,
                   "Albedo/emission tint (solid). Water mode takes its colour\n"
                   "from the selected water palette layer and uses this as\n"
                   "an emission tint.");
        floatField("Opacity", &settings.opacity, 0.0f, 1.0f, "%.2f",
                   "Alpha of the composited SDF shapes (0..1).");
        floatField("Emission", &settings.emission, 0.0f, 3.0f, "%.2f",
                   "Self-illumination/glow multiplier.");
        floatField("Roughness", &settings.roughness, 0.0f, 1.0f, "%.2f",
                   "Specular roughness (0 = mirror, 1 = fully diffuse).");
    });

    static std::vector<float> cachedH;
    static const std::vector<float> estimates = {520.0f, 620.0f, 260.0f};
    ImGuiComponents::LayoutSections(sections, cachedH, estimates);

    // Defensive clamp of values that may arrive from scenes or text input.
    settings.sdfType = std::clamp(settings.sdfType, 0, kSdfTypeCount - 1);
    settings.shapeScale = glm::clamp(settings.shapeScale, glm::vec3(0.05f),
                                     glm::vec3(1000.0f));
    settings.rotation = glm::clamp(settings.rotation, glm::vec3(-360.0f),
                                   glm::vec3(360.0f));
    settings.rotationSpeed = std::clamp(settings.rotationSpeed, -5.0f, 5.0f);
    settings.capsuleRadius = std::max(settings.capsuleRadius, 0.01f);
    settings.torusRadii = glm::clamp(settings.torusRadii, glm::vec2(0.01f),
                                     glm::vec2(1.0f));
    settings.taperedCylinderRadii =
        glm::clamp(settings.taperedCylinderRadii, glm::vec2(0.01f),
                   glm::vec2(10.0f));
    settings.taperedCapsuleRadii =
        glm::clamp(settings.taperedCapsuleRadii, glm::vec2(0.01f),
                   glm::vec2(10.0f));
    settings.prismSides = std::clamp(settings.prismSides, 3, 256);
    settings.prismRadius = std::clamp(settings.prismRadius, 0.01f, 10.0f);
    settings.prismHalfDepth = std::clamp(settings.prismHalfDepth, 0.01f, 10.0f);
    settings.spacing = std::max(settings.spacing, 1.0f);
    settings.jitter = std::clamp(settings.jitter, 0.0f, 0.25f);
    settings.positionMode = std::clamp(settings.positionMode, 0,
                                      kPositionModeCount - 1);
    settings.fbmFrequency = std::clamp(settings.fbmFrequency, 0.01f, 8.0f);
    settings.fbmOctaves = std::clamp(settings.fbmOctaves, 1, 8);
    settings.maskMode = static_cast<AtmosphericSdfMaskMode>(
        std::clamp(static_cast<int>(settings.maskMode), 0,
                   kMaskModeCount - 1));
    settings.maskFrequency = std::clamp(settings.maskFrequency, 0.001f, 4.0f);
    settings.maskOctaves = std::clamp(settings.maskOctaves, 1, 8);
    settings.maskThreshold = std::clamp(settings.maskThreshold, 0.0f, 1.0f);
    settings.maskMinScale = std::clamp(settings.maskMinScale, 0.05f, 1.0f);
    settings.maxDistance = std::max(settings.maxDistance, 1.0f);
    settings.fadeStart = std::clamp(settings.fadeStart, 0.0f, 5000.0f);
    settings.fadeEnd = std::clamp(settings.fadeEnd, 0.0f, 5000.0f);
    if (settings.fadeEnd <= settings.fadeStart) {
        settings.fadeEnd = std::min(settings.fadeStart + 1.0f, 5000.0f);
        if (settings.fadeEnd <= settings.fadeStart) {
            settings.fadeStart = std::max(0.0f, settings.fadeEnd - 1.0f);
        }
    }
    settings.steps = std::clamp(settings.steps, 16, 128);
    settings.surfaceMode = static_cast<AtmosphericSdfSurfaceMode>(
        std::clamp(static_cast<int>(settings.surfaceMode), 0,
                   kSurfaceModeCount - 1));
    settings.brushIndex = std::clamp(settings.brushIndex, 0, 255);
    settings.opacity = std::clamp(settings.opacity, 0.0f, 1.0f);
    settings.emission = std::max(settings.emission, 0.0f);
    settings.roughness = std::clamp(settings.roughness, 0.0f, 1.0f);
}
