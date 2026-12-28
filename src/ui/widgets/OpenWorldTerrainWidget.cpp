#include "src/ui/widgets/OpenWorldTerrainWidget.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include <imgui.h>

#include "src/ui/widgets/components/InputHelpers.hpp"
#include "src/ui/widgets/components/WindowGuard.hpp"
#include "src/world/environment/EnvironmentFieldSample.hpp"
#include "src/world/environment/GeologicalClass.hpp"
#include "src/world/environment/GeologicalFormationClass.hpp"
#include "src/world/environment/SoilClass.hpp"
#include "src/world/vegetation/VegetationProfileCatalog.hpp"

namespace {

float wavelengthToFrequency(float wavelength) {
    return 1.0f / std::max(wavelength, 1.0e-6f);
}

float frequencyToWavelength(float frequency) {
    return 1.0f / std::max(frequency, 1.0e-9f);
}

std::uint32_t packRgb(std::uint8_t r, std::uint8_t g, std::uint8_t b) {
    return (static_cast<std::uint32_t>(r) << 16u) |
           (static_cast<std::uint32_t>(g) << 8u) |
           static_cast<std::uint32_t>(b);
}

std::uint32_t heatColor(float value) {
    const float t = std::clamp(value, 0.0f, 1.0f);
    const auto r = static_cast<std::uint8_t>(
        std::clamp(1.6f * t - 0.25f, 0.0f, 1.0f) * 255.0f);
    const auto g = static_cast<std::uint8_t>(
        std::clamp(1.4f * (1.0f - std::fabs(2.0f * t - 1.0f)), 0.0f, 1.0f) *
        255.0f);
    const auto b = static_cast<std::uint8_t>(
        std::clamp(1.4f * (1.0f - t) - 0.25f, 0.0f, 1.0f) * 255.0f);
    return packRgb(r, g, b);
}

std::uint32_t formationColor(GeologicalFormationClass value) {
    switch (value) {
        case GeologicalFormationClass::Lowland: return packRgb(92, 132, 88);
        case GeologicalFormationClass::Basin: return packRgb(64, 120, 164);
        case GeologicalFormationClass::MountainRange: return packRgb(150, 108, 82);
        case GeologicalFormationClass::RidgeBelt: return packRgb(198, 160, 108);
        case GeologicalFormationClass::Escarpment: return packRgb(206, 92, 64);
        case GeologicalFormationClass::Valley: return packRgb(62, 148, 124);
        case GeologicalFormationClass::StrataBench: return packRgb(170, 132, 176);
        case GeologicalFormationClass::Count:
        case GeologicalFormationClass::Unknown:
        default: return packRgb(24, 24, 24);
    }
}

std::uint32_t layerColor(std::uint8_t layerId) {
    const float hue = static_cast<float>(layerId & 15u) / 16.0f;
    const float s = 0.65f;
    const float v = 0.85f;
    const float sector = hue * 6.0f;
    const int i = static_cast<int>(std::floor(sector));
    const float f = sector - static_cast<float>(i);
    const float p = v * (1.0f - s);
    const float q = v * (1.0f - f * s);
    const float t = v * (1.0f - (1.0f - f) * s);
    float r = v, g = v, b = v;
    switch (i % 6) {
        case 0: r = v; g = t; b = p; break;
        case 1: r = q; g = v; b = p; break;
        case 2: r = p; g = v; b = t; break;
        case 3: r = p; g = q; b = v; break;
        case 4: r = t; g = p; b = v; break;
        default: r = v; g = p; b = q; break;
    }
    return packRgb(static_cast<std::uint8_t>(r * 255.0f),
                   static_cast<std::uint8_t>(g * 255.0f),
                   static_cast<std::uint8_t>(b * 255.0f));
}

std::uint32_t refinementBandColor(std::uint8_t band) {
    switch (band) {
        case 1: return packRgb(56, 82, 170);
        case 2: return packRgb(62, 148, 174);
        case 3: return packRgb(126, 176, 92);
        case 4: return packRgb(224, 148, 58);
        default: return packRgb(24, 24, 24);
    }
}

std::uint32_t mixDemoHash(std::uint32_t value) {
    value ^= value >> 16u;
    value *= 0x7feb352du;
    value ^= value >> 15u;
    value *= 0x846ca68bu;
    value ^= value >> 16u;
    return value;
}

std::uint32_t chunkOwnershipColor(float x, float z) {
    constexpr float kChunkSize = 512.0f;
    const int bx = static_cast<int>(std::floor(x / kChunkSize));
    const int bz = static_cast<int>(std::floor(z / kChunkSize));
    const std::uint32_t h = mixDemoHash(
        static_cast<std::uint32_t>(bx) * 73856093u ^
        static_cast<std::uint32_t>(bz) * 19349663u ^ 0x51ed270bu);
    const auto r = static_cast<std::uint8_t>(48u + (h & 0x7fu));
    const auto g = static_cast<std::uint8_t>(48u + ((h >> 8u) & 0x7fu));
    const auto b = static_cast<std::uint8_t>(48u + ((h >> 16u) & 0x7fu));
    return packRgb(r, g, b);
}

} // namespace

OpenWorldTerrainWidget::OpenWorldTerrainWidget(ApplyCallback onApply)
    : Widget("Open World Terrain", WidgetCategory::World, u8"\uf6fc"),
      onApply_(std::move(onApply)) {
    open_ = false;
}

void OpenWorldTerrainWidget::loadApplied(
    const OpenWorldTerrainSettings& applied) {
    applied_ = applied;
    applied_.sanitize();
    draft_ = applied_;
    dirty_ = false;
}

void OpenWorldTerrainWidget::drawClassicFbmControls(bool& changed) {
    OpenWorldSurface::Parameters& p = draft_.classicFbm;
    if (ImGui::CollapsingHeader("Classic fBM Noise",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        changed |= ImGuiComponents::SliderFloatField(
            "Terrain Amplitude (m)", &p.amplitude, 16.0f, 2048.0f, "%.1f m",
            "Maximum radius/relief scale of the IQ fBM sphere lattice.");
        float wavelength = frequencyToWavelength(p.frequency);
        if (ImGuiComponents::SliderFloatField(
                "Base Wavelength (m)", &wavelength, 512.0f, 16384.0f,
                "%.0f m", "Inverse of the base lattice frequency.")) {
            p.frequency = wavelengthToFrequency(wavelength);
            changed = true;
        }
        changed |= ImGuiComponents::SliderFloatField(
            "Host Offset (m)", &p.offset, -512.0f, 512.0f, "%.1f m",
            "Height of the host plane; solid below, air above.");
        changed |= ImGuiComponents::SliderIntField(
            "Octaves", &p.octaves, 1, 24, "%d",
            "Number of IQ fBM lattice octaves.");
        changed |= ImGuiComponents::SliderFloatField(
            "Gain", &p.gain, 0.0f, 1.0f, "%.3f",
            "Per-octave amplitude/weight decay.");
        changed |= ImGuiComponents::SliderFloatField(
            "Inflation", &p.inflation, 0.0f, 0.5f, "%.3f",
            "IQ fBM layer clipping inflation proportional to octave scale.");
        changed |= ImGuiComponents::SliderFloatField(
            "Smoothness", &p.smoothness, 0.0f, 1.0f, "%.3f",
            "IQ fBM layer smooth-union width proportional to octave scale.");
        const char* shapeNames[] = {"Sphere (original IQ field)",
                                    "Capped Cylinder (watertight)"};
        // UI order matches OpenWorldSurface::BaseShape enum values.
        int shapeIndex = static_cast<int>(p.baseShape);
        if (shapeIndex < 0 || shapeIndex > 1) shapeIndex = 0;
        if (ImGuiComponents::ComboField(
                "Land Shape", &shapeIndex, shapeNames, 2,
                "CappedCylinder fills downward columns for the Open World "
                "water/forest pipeline; Sphere preserves the original IQ "
                "random-sphere field with possible overhangs.")) {
            p.baseShape = static_cast<OpenWorldSurface::BaseShape>(shapeIndex);
            changed = true;
        }
    }

    if (ImGui::CollapsingHeader("Open Fields & Ridged Mountains",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        changed |= ImGuiComponents::CheckboxField(
            "Flatten Open Fields", &p.flattenOpenFields,
            "Biome-gated flattening of land above the water plane to "
            "waterLevel + target offset; ocean stays untouched.");
        if (p.flattenOpenFields) {
            changed |= ImGuiComponents::SliderFloatField(
                "Flatten Target Offset (m)", &p.flattenTargetOffset, -4.0f,
                16.0f, "%.2f m",
                "Flat-field target above the water level; small positive lift "
                "keeps the zero set distinct from the water plane.");
            float featureSize = frequencyToWavelength(p.flattenBiomeScale);
            if (ImGuiComponents::SliderFloatField(
                    "Biome Feature Size (m)", &featureSize, 200.0f, 8000.0f,
                    "%.0f m", "Inverse scale of the three-octave biome mask.")) {
                p.flattenBiomeScale = wavelengthToFrequency(featureSize);
                changed = true;
            }
            changed |= ImGuiComponents::SliderFloatField(
                "Biome Threshold", &p.flattenBiomeThreshold, 0.0f, 1.0f,
                "%.3f", "Open-field biome mask threshold.");
            changed |= ImGuiComponents::SliderFloatField(
                "Biome Blend", &p.flattenBiomeBlend, 0.001f, 0.5f, "%.3f",
                "Half-width of the biome threshold transition.");
            changed |= ImGuiComponents::SliderFloatField(
                "Flatten Edge Softness (m)", &p.flattenEdgeSoftness, 0.1f,
                200.0f, "%.1f m",
                "Vertical softness of the blend toward the flat-field target.");
            changed |= ImGuiComponents::InputFloatField(
                "Biome Seed", &p.flattenBiomeSeed, 1.0f, 10.0f, "%.2f",
                "Deterministic seed of the shared biome mask.");
        }
        ImGui::Separator();
        changed |= ImGuiComponents::CheckboxField(
            "Ridged Mountains", &p.ridgedMountains,
            "Optional ridged erosion-mimic mountain detail on top of the base "
            "fBM surface.");
        if (p.ridgedMountains) {
            changed |= ImGuiComponents::SliderFloatField(
                "Ridge Amplitude (m)", &p.ridgeAmplitude, 0.0f, 1024.0f,
                "%.1f m", "Nominal ridged mountain height contribution.");
            float ridgeWavelength = frequencyToWavelength(p.ridgeFrequency);
            if (ImGuiComponents::SliderFloatField(
                    "Ridge Wavelength (m)", &ridgeWavelength, 100.0f, 8000.0f,
                    "%.0f m", "Inverse base frequency of the ridged detail.")) {
                p.ridgeFrequency = wavelengthToFrequency(ridgeWavelength);
                changed = true;
            }
            changed |= ImGuiComponents::SliderIntField(
                "Ridge Octaves", &p.ridgeOctaves, 1, 8, "%d");
            changed |= ImGuiComponents::SliderFloatField(
                "Ridge Erosion Strength", &p.ridgeErosionStrength, 0.0f, 1.5f,
                "%.2f", "Strength of the procedural drainage-gully carve.");
            changed |= ImGuiComponents::SliderFloatField(
                "Ridge Persistence", &p.ridgePersistence, 0.0f, 0.95f, "%.2f");
            changed |= ImGuiComponents::SliderFloatField(
                "Ridge Warp", &p.ridgeWarpAmplitude, 0.0f, 2.0f, "%.2f");
            changed |= ImGuiComponents::SliderFloatField(
                "Ridge Carve Threshold", &p.ridgeCarveThreshold, 0.0f, 0.95f,
                "%.2f");
            changed |= ImGuiComponents::SliderFloatField(
                "Ridge Biome Threshold", &p.ridgeBiomeThreshold, 0.0f, 1.0f,
                "%.2f");
            changed |= ImGuiComponents::SliderFloatField(
                "Ridge Biome Blend", &p.ridgeBiomeBlend, 0.001f, 0.5f,
                "%.3f");
            changed |= ImGuiComponents::InputFloatField(
                "Ridge Seed", &p.ridgeSeed, 1.0f, 10.0f, "%.2f");
        }
    }
}

void OpenWorldTerrainWidget::drawFibonacciControls(bool& changed) {
    FibonacciTerrainParameters& p = draft_.fibonacci;
    const float pi = std::numbers::pi_v<float>;

    if (ImGui::CollapsingHeader("General",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        int seedValue = static_cast<int>(p.seed & 0x7fffffffu);
        if (ImGuiComponents::InputIntField(
                "Seed", &seedValue, 1, 1000,
                "Deterministic seed for Golden Angle anchors, curve variation, "
                "branch phases and profile modulation.")) {
            p.seed = static_cast<std::uint32_t>(
                static_cast<std::uint32_t>(seedValue) & 0x7fffffffu);
            changed = true;
        }
        changed |= ImGuiComponents::SliderFloatField(
            "Terrain Amplitude", &p.amplitude, 0.1f, 2.5f, "%.2fx",
            "Global multiplier applied to all hierarchical ridge and valley "
            "amplitudes.");
        changed |= ImGuiComponents::SliderFloatField(
            "Base Elevation (m)", &p.baseElevation, -256.0f, 128.0f,
            "%.1f m", "Reference lowland elevation before ridge/valley "
                      "composition.");
        changed |= ImGuiComponents::SliderFloatField(
            "Maximum Height (m)", &p.maxHeight, 32.0f, 1024.0f, "%.1f m",
            "Upper bound of the generated terrain height.");
        changed |= ImGuiComponents::SliderFloatField(
            "Global Scale", &p.globalScale, 0.25f, 2.5f, "%.2fx",
            "Uniform scale applied to curve lengths and ridge widths.");
        changed |= ImGuiComponents::SliderFloatField(
            "Curve Density", &p.curveDensity, 0.25f, 3.0f, "%.2fx",
            "Multiplier on the overall generated curve count.");
        ImGui::TextDisabled("Map: %.0f x %.0f m (Open World scene bounds)",
                            p.mapWidth, p.mapDepth);
    }

    if (ImGui::CollapsingHeader("Curve Structure",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        changed |= ImGuiComponents::SliderFloatField(
            "Primary Curve Density", &p.primaryCurveDensity, 0.2f, 3.0f,
            "%.2fx", "Relative density of Golden Angle primary curves.");
        changed |= ImGuiComponents::SliderFloatField(
            "Curve Length (m)", &p.primaryLength, 256.0f, 6400.0f, "%.0f m",
            "Primary curve length before Fibonacci hierarchical scaling.");
        changed |= ImGuiComponents::SliderFloatField(
            "Ridge Width (m)", &p.primaryRidgeWidth, 32.0f, 1500.0f,
            "%.0f m", "Primary curve ridge width (Gaussian/effective sigma).");
        changed |= ImGuiComponents::SliderFloatField(
            "Ridge Amplitude (m)", &p.primaryRidgeAmplitude, 0.0f, 900.0f,
            "%.0f m", "Primary curve relief amplitude.");
        changed |= ImGuiComponents::SliderFloatField(
            "Curvature", &p.curvatureStrength, 0.0f, 0.5f, "%.3f",
            "Lateral curve curvature as a fraction of curve length.");
        changed |= ImGuiComponents::SliderFloatField(
            "Curvature Frequency", &p.curvatureFrequency, 0.0f, 5.0f,
            "%.2f", "Curvature cycles across the curve parameter.");
        float phaseDegrees = p.angularPhase * 180.0f / pi;
        if (ImGuiComponents::SliderFloatField(
                "Initial Angular Phase (deg)", &phaseDegrees, -180.0f, 180.0f,
                "%.1f deg", "Golden Angle distribution phase offset.")) {
            p.angularPhase = phaseDegrees * pi / 180.0f;
            changed = true;
        }
        changed |= ImGuiComponents::SliderFloatField(
            "Curve Variation", &p.curveVariation, 0.0f, 1.0f, "%.2f",
            "Deterministic variation of direction, length, width, amplitude "
            "and curvature.");
    }

    if (ImGui::CollapsingHeader("Fibonacci Hierarchy",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        changed |= ImGuiComponents::SliderIntField(
            "Hierarchy Depth", &p.hierarchyDepth, 1, 4, "%d",
            "Total hierarchy levels including primary curves (3 = primary, "
            "secondary and tertiary).");
        changed |= ImGuiComponents::SliderIntField(
            "Fibonacci Scale Range", &p.fibonacciLevels, 2, 8, "%d",
            "Number of Fibonacci sequence entries [1,2,3,5,8,13,21,34] used "
            "to normalize hierarchical scale ratios.");
        changed |= ImGuiComponents::SliderFloatField(
            "Scale Normalization", &p.scaleNormalization, 0.25f, 2.0f,
            "%.2f", "Exponent applied to normalized Fibonacci scale ratios.");
        changed |= ImGuiComponents::SliderFloatField(
            "Length Decay", &p.lengthScale, 0.25f, 1.5f, "%.2f",
            "Per-level multiplier on top of the Fibonacci length ratio.");
        changed |= ImGuiComponents::SliderFloatField(
            "Width Decay", &p.widthScale, 0.25f, 1.5f, "%.2f",
            "Per-level multiplier on top of the Fibonacci ridge-width ratio.");
        changed |= ImGuiComponents::SliderFloatField(
            "Amplitude Decay", &p.amplitudeScale, 0.25f, 1.5f, "%.2f",
            "Per-level multiplier on top of the Fibonacci amplitude ratio.");
        changed |= ImGuiComponents::SliderFloatField(
            "Hierarchical Density", &p.hierarchicalDensity, 0.1f, 2.0f,
            "%.2fx", "Child curve density multiplier across hierarchy levels.");
    }

    if (ImGui::CollapsingHeader("Branching",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        changed |= ImGuiComponents::SliderFloatField(
            "Branch Density", &p.branchDensity, 0.0f, 1.5f, "%.2f",
            "Number of child branches per parent curve.");
        float branchDegrees = p.branchAngle * 180.0f / pi;
        if (ImGuiComponents::SliderFloatField(
                "Branch Angle (deg)", &branchDegrees, 6.0f, 80.0f,
                "%.1f deg",
                "Maximum angular deviation from the parent curve tangent.")) {
            p.branchAngle = branchDegrees * pi / 180.0f;
            changed = true;
        }
        changed |= ImGuiComponents::SliderFloatField(
            "Golden Angle Influence", &p.goldenAngleInfluence, 0.0f, 1.0f,
            "%.2f", "Blend between seeded branch variation (0) and Golden "
                    "Angle phase distribution (1).");
        changed |= ImGuiComponents::SliderFloatField(
            "Branch Variation", &p.branchVariation, 0.0f, 1.0f, "%.2f",
            "Deterministic variation of branch position, length, width, "
            "amplitude and angle magnitude.");
        changed |= ImGuiComponents::SliderFloatField(
            "Branch Length", &p.childLengthScale, 0.2f, 1.5f, "%.2f",
            "Child length scale applied on top of the Fibonacci length decay.");
        changed |= ImGuiComponents::SliderFloatField(
            "Branch Width", &p.childWidthScale, 0.2f, 1.5f, "%.2f",
            "Child width scale applied on top of the Fibonacci width decay.");
        changed |= ImGuiComponents::SliderFloatField(
            "Branch Amplitude", &p.childAmplitudeScale, 0.2f, 1.5f, "%.2f",
            "Child amplitude scale applied on top of the Fibonacci amplitude "
            "decay.");
        changed |= ImGuiComponents::SliderFloatField(
            "Branch Curvature Variation", &p.branchCurvatureVariation, 0.0f,
            1.0f, "%.2f",
            "Seeded variation of child curvature strength and frequency.");
    }

    if (ImGui::CollapsingHeader("Ridge and Valley",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        const char* profileNames[] = {"Gaussian", "Sharp Crest",
                                      "Broad Shoulder"};
        int profileIndex = static_cast<int>(p.ridgeProfile);
        if (profileIndex < 0 || profileIndex > 2) profileIndex = 0;
        if (ImGuiComponents::ComboField(
                "Ridge Profile", &profileIndex, profileNames, 3,
                "Cross-section profile of each curve's ridge influence.")) {
            p.ridgeProfile =
                static_cast<FibonacciRidgeProfile>(profileIndex);
            changed = true;
        }
        changed |= ImGuiComponents::SliderFloatField(
            "Ridge Sharpness", &p.ridgeSharpness, 0.0f, 1.0f, "%.2f",
            "Narrows/sharpen the ridge crest exponent and scale.");
        changed |= ImGuiComponents::SliderFloatField(
            "Ridge Shoulder Width", &p.ridgeShoulderWidth, 0.0f, 1.0f,
            "%.2f", "Blends a broad shoulder skirt under narrow crests.");
        changed |= ImGuiComponents::SliderFloatField(
            "Valley Depth (m)", &p.valleyDepth, 0.0f, 300.0f, "%.0f m",
            "Depth of the broad curve-distance drainage/lowland carve.");
        changed |= ImGuiComponents::SliderFloatField(
            "Valley Width (m)", &p.valleyWidth, 64.0f, 1800.0f, "%.0f m",
            "Spatial width of the curve-distance valley transition.");
        changed |= ImGuiComponents::SliderFloatField(
            "Composition Smoothing", &p.compositionSmoothing, 0.0f, 300.0f,
            "%.0f m", "Bounded smooth-max blend width where curve ridges meet.");
        changed |= ImGuiComponents::SliderFloatField(
            "Max Height Contribution (m)", &p.maxHeightContribution, 50.0f,
            1000.0f, "%.0f m",
            "Upper bound on the composed ridge field above base elevation.");
    }

    if (ImGui::CollapsingHeader("Performance",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        changed |= ImGuiComponents::SliderFloatField(
            "Minimum Feature Width (m)", &p.minimumFeatureWidth, 16.0f,
            256.0f, "%.0f m",
            "Smallest ridge width allowed; branches below this are rejected "
            "as unresolvable at the terrain sampling resolution.");
        changed |= ImGuiComponents::SliderIntField(
            "Curve Detail Level", &p.curveDetailLevel, 8, 48, "%d",
            "Polyline segments per curve for coarse distance projection before "
            "analytic Newton refinement.");
        changed |= ImGuiComponents::SliderFloatField(
            "Sampling Resolution (m)", &p.columnSamplingResolution, 8.0f,
            64.0f, "%.0f m",
            "Column-grid bake spacing; 16 m matches the Open World tile size.");
    }

    if (ImGui::CollapsingHeader("Terrain Adaptation")) {
        changed |= ImGuiComponents::SliderFloatField(
            "Biome Influence", &p.biomeInfluence, 0.0f, 1.0f, "%.2f",
            "Strength of the shared Open World open-field flattening post-"
            "process (0 disables the biome mask).");
        if (p.biomeInfluence > 0.0f) {
            changed |= ImGuiComponents::SliderFloatField(
                "Flatten Target Offset (m)", &p.flattenTargetOffset, -4.0f,
                16.0f, "%.2f m");
            float featureSize = frequencyToWavelength(p.flattenBiomeScale);
            if (ImGuiComponents::SliderFloatField(
                    "Biome Feature Size (m)", &featureSize, 200.0f, 8000.0f,
                    "%.0f m")) {
                p.flattenBiomeScale = wavelengthToFrequency(featureSize);
                changed = true;
            }
            changed |= ImGuiComponents::SliderFloatField(
                "Biome Threshold", &p.flattenBiomeThreshold, 0.0f, 1.0f,
                "%.3f");
            changed |= ImGuiComponents::SliderFloatField(
                "Biome Blend", &p.flattenBiomeBlend, 0.001f, 0.5f, "%.3f");
            changed |= ImGuiComponents::SliderFloatField(
                "Flatten Edge Softness (m)", &p.flattenEdgeSoftness, 0.1f,
                200.0f, "%.1f m");
        }
    }
}

void OpenWorldTerrainWidget::refreshGeologicalDebugMap() {
    geologicalDebugMap_.clear();
    geologicalDebugField_ = environmentField_.get();
    geologicalDebugChannelLast_ = geologicalDebugChannel_;
    geologicalDebugMapDirty_ = false;
    if (!environmentField_ || !environmentField_->valid() ||
        !environmentField_->config().formation.enabled) {
        return;
    }
    const BoundingBox& bounds = environmentField_->bounds();
    const glm::vec3 mn = bounds.getMin();
    const glm::vec3 mx = bounds.getMax();
    if (!(mx.x > mn.x) || !(mx.z > mn.z)) return;
    const int resolution = std::clamp(geologicalDebugResolution_, 8, 96);
    EnvironmentProperty mask = EnvironmentProperty::FormationClass;
    if (geologicalDebugChannel_ >= 1 && geologicalDebugChannel_ <= 3)
        mask = EnvironmentProperty::FormationStructure;
    else if (geologicalDebugChannel_ == 4)
        mask = EnvironmentProperty::GeologicalLayer;
    else if (geologicalDebugChannel_ == 5)
        mask = EnvironmentProperty::FormationStructure;
    else if (geologicalDebugChannel_ == 6)
        mask = EnvironmentProperty::RefinementLevel;
    geologicalDebugMap_.resize(
        static_cast<std::size_t>(resolution) *
        static_cast<std::size_t>(resolution), packRgb(24, 24, 24));
    for (int row = 0; row < resolution; ++row) {
        const float z = mn.z + (mx.z - mn.z) *
            (static_cast<float>(row) + 0.5f) /
            static_cast<float>(resolution);
        for (int col = 0; col < resolution; ++col) {
            const float x = mn.x + (mx.x - mn.x) *
                (static_cast<float>(col) + 0.5f) /
                static_cast<float>(resolution);
            EnvironmentFieldSample sample;
            if (!environmentField_->sample(x, z, mask, sample)) continue;
            std::uint32_t rgb = packRgb(24, 24, 24);
            switch (geologicalDebugChannel_) {
                case 0:
                    rgb = formationColor(sample.geologicalFormation.formation);
                    break;
                case 1:
                    rgb = heatColor(sample.geologicalFormation.regionalInfluence);
                    break;
                case 2:
                    rgb = heatColor(sample.geologicalFormation.ridgeInfluence);
                    break;
                case 3:
                    rgb = heatColor(sample.geologicalFormation.valleyInfluence);
                    break;
                case 4:
                    rgb = layerColor(
                        sample.geologicalFormation.geologicalLayerId);
                    break;
                case 5:
                    rgb = heatColor(sample.geologicalFormation.erosionInfluence);
                    break;
                case 6:
                    rgb = refinementBandColor(
                        sample.geologicalFormation.refinementBand);
                    break;
                default: break;
            }
            geologicalDebugMap_[static_cast<std::size_t>(row) *
                                    static_cast<std::size_t>(resolution) +
                                static_cast<std::size_t>(col)] = rgb;
        }
    }
}

void OpenWorldTerrainWidget::drawGeologicalFormationControls(bool& changed) {
    GeologicalFormationConfig& geo = draft_.environment.formation;
    if (ImGui::CollapsingHeader("Geological Formation (Phase 2)",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::TextWrapped(
            "Optional deterministic geological formation over the selected "
            "Classic fBM or Fibonacci terrain. Adds coherent regional uplift/"
            "basins, mountain ridges/valleys, strata terraces/cliffs and "
            "bounded fine rock detail. Disabled keeps the original terrain "
            "exactly unchanged.");
        changed |= ImGuiComponents::CheckboxField(
            "Enable Geological Formation", &geo.enabled,
            "Build the multi-scale geological formation layer and final "
            "conservative heightfield before terrain stamping (default off).");
        if (geo.enabled) {
            changed |= ImGuiComponents::SliderFloatField(
                "Formation Intensity", &geo.intensity, 0.0f, 2.0f, "%.2f",
                "Overall multiplier on vertical geological formation offset.");
            changed |= ImGuiComponents::SliderFloatField(
                "Regional Structure Scale (m)",
                &geo.regionalStructureScaleMeters, 512.0f, 8192.0f,
                "%.0f m",
                "Wavelength of the broad uplift/basin/mountain-system field. "
                "Medium and fine bands are derived fractions of this scale.");
            changed |= ImGuiComponents::SliderFloatField(
                "Mountain Formation Strength",
                &geo.mountainFormationStrength, 0.0f, 2.0f, "%.2f",
                "Strength of broad mountain systems and major ridges.");
            changed |= ImGuiComponents::SliderFloatField(
                "Ridge Definition", &geo.ridgeDefinition, 0.0f, 1.0f,
                "%.2f",
                "Sharpness/definition of ridge crests and secondary ridges.");
            changed |= ImGuiComponents::SliderFloatField(
                "Valley Formation Strength",
                &geo.valleyFormationStrength, 0.0f, 2.0f, "%.2f",
                "Strength of broad basins, valleys and medium ravines.");
            changed |= ImGuiComponents::SliderFloatField(
                "Geological Layer Influence",
                &geo.geologicalLayerInfluence, 0.0f, 1.0f, "%.2f",
                "Influence of analytic layered strata terraces/cliffs and "
                "hardness-dependent differential shape.");
            changed |= ImGuiComponents::SliderFloatField(
                "Fine Detail Intensity", &geo.fineDetailIntensity, 0.0f,
                1.0f, "%.2f",
                "Amplitude of the fine rock fracture/channel surface band. "
                "Geometry detail only, separate from material bump.");
            changed |= ImGuiComponents::SliderIntField(
                "Refinement Level", &geo.refinementLevel, 1, 4, "%d",
                "Active frequency bands: 1 regional, 2 + major formations, "
                "3 + medium geological detail, 4 + fine surface structure.");
            changed |= ImGuiComponents::SliderIntField(
                "LOD Detail Limit", &geo.lodDetailLimit, 1, 4, "%d",
                "Maximum high-frequency band allowed; effective bands are "
                "min(refinement level, LOD limit).");
            changed |= ImGuiComponents::SliderFloatField(
                "Horizontal Displacement (m)",
                &geo.horizontalDisplacementMeters, 0.0f, 128.0f, "%.0f m",
                "Bake-time bi-Lipschitz horizontal warp of the base terrain "
                "sample coordinates; bounded by the regional scale safety "
                "limit and faded to zero at map edges.");
            const int effective = geo.effectiveRefinementLevel();
            ImGui::TextDisabled(
                "Effective active bands: %d/4   Horizontal warp effective "
                "amplitude is safety-limited by regional scale.",
                effective);
        }

        ImGui::Separator();
        ImGui::TextWrapped("Geological debug map (read-only, applied field)");
        static const char* kDebugChannelNames[] = {
            "Formation Classification", "Regional Structure",
            "Ridge Influence", "Valley Influence", "Geological Layer",
            "Erosion Influence", "Refinement Band"};
        int channel = geologicalDebugChannel_;
        if (ImGuiComponents::ComboField(
                "Debug Channel", &channel, kDebugChannelNames, 7,
                "Select the geological field channel shown in the CPU debug "
                "map preview.")) {
            geologicalDebugChannel_ = channel;
            geologicalDebugMapDirty_ = true;
        }
        if (ImGuiComponents::ButtonField(
                "Refresh Geological Debug Map", ImVec2(0.0f, 0.0f),
                "Resample the preview from the applied scene-local field.")) {
            geologicalDebugMapDirty_ = true;
        }
        if (!environmentField_ || !environmentField_->valid()) {
            ImGui::TextDisabled(
                "No applied environmental field. Enable geological formation "
                "or the environmental field and press Apply / Regenerate.");
        } else if (!environmentField_->config().formation.enabled) {
            ImGui::TextDisabled(
                "Geological formation is disabled in the applied scene.");
        } else {
            if (geologicalDebugMapDirty_ ||
                geologicalDebugField_ != environmentField_.get() ||
                geologicalDebugChannelLast_ != geologicalDebugChannel_) {
                refreshGeologicalDebugMap();
            }
            if (!geologicalDebugMap_.empty()) {
                const int resolution = std::clamp(
                    geologicalDebugResolution_, 8, 96);
                const float mapSize = 224.0f;
                const ImVec2 origin = ImGui::GetCursorScreenPos();
                ImGui::Dummy(ImVec2(mapSize, mapSize));
                ImDrawList* draw = ImGui::GetWindowDrawList();
                const float cell = mapSize / static_cast<float>(resolution);
                for (int row = 0; row < resolution; ++row) {
                    for (int col = 0; col < resolution; ++col) {
                        const std::uint32_t rgb =
                            geologicalDebugMap_[static_cast<std::size_t>(row) *
                                                    resolution +
                                                static_cast<std::size_t>(col)];
                        const ImU32 color = IM_COL32(
                            static_cast<int>((rgb >> 16u) & 0xffu),
                            static_cast<int>((rgb >> 8u) & 0xffu),
                            static_cast<int>(rgb & 0xffu), 255);
                        const ImVec2 a(origin.x + col * cell,
                                       origin.y + row * cell);
                        const ImVec2 b(a.x + cell + 0.5f,
                                       a.y + cell + 0.5f);
                        draw->AddRectFilled(a, b, color);
                    }
                }
                draw->AddRect(origin, ImVec2(origin.x + mapSize,
                                             origin.y + mapSize),
                              IM_COL32(160, 170, 184, 255));
                ImGui::TextDisabled(
                    "Map %dx%d: columns = X min->max, rows = Z min->max. "
                    "Formation colors: green lowland, blue basin, brown "
                    "mountain, tan ridge, red escarpment, teal valley, "
                    "violet strata; heat maps use blue->red; layer uses "
                    "palette; band 1..4 = blue/cyan/green/orange.",
                    resolution, resolution);
            }
        }
    }
}

void OpenWorldTerrainWidget::drawEnvironmentFieldControls(bool& changed) {
    EnvironmentFieldConfig& env = draft_.environment;
    if (ImGui::CollapsingHeader("Environmental Field (CPU foundation)",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::TextWrapped(
            "Deterministic CPU environmental sampling attached to the selected "
            "Classic fBM or Fibonacci terrain. Phase 1 samples existing terrain "
            "heights only; it does not modify terrain geometry, SDF, materials "
            "or rendering defaults.");
        changed |= ImGuiComponents::CheckboxField(
            "Enable Environmental Field", &env.enabled,
            "Build a read-only scene-local EnvironmentalField after terrain "
            "generation (default off; no visual/terrain regression).");
        int seedValue = static_cast<int>(env.seed & 0x7fffffffu);
        if (ImGuiComponents::InputIntField(
                "Field Seed", &seedValue, 1, 1000,
                "Deterministic seed for strata/lithology, hardness, soil and "
                "moisture variation.")) {
            env.seed = static_cast<std::uint32_t>(
                static_cast<std::uint32_t>(seedValue) & 0x7fffffffu);
            changed = true;
        }
        changed |= ImGuiComponents::SliderFloatField(
            "Sample Step (m)", &env.sampleStepMeters, 4.0f, 64.0f, "%.0f m",
            "Central finite-difference step for slope, normal and curvature. "
            "16 m matches the Open World terrain column grid.");
        changed |= ImGuiComponents::SliderFloatField(
            "Exposed Rock n.y", &env.exposedRockNormalY, 0.50f, 0.96f,
            "%.2f", "Upward normal Y below this is classified as exposed rock.");
        changed |= ImGuiComponents::SliderFloatField(
            "Soil n.y", &env.soilNormalY, 0.55f, 0.995f, "%.3f",
            "Slopes below this normal Y are sedimentary/rock; above can carry "
            "soil/sand/alluvium.");
        changed |= ImGuiComponents::SliderFloatField(
            "Max Soil Depth (m)", &env.maxSoilDepthMeters, 0.2f, 8.0f,
            "%.2f m", "Upper bound of the deterministic soil-depth heuristic.");
        changed |= ImGuiComponents::SliderFloatField(
            "Sand Band (m)", &env.sandBandMeters, 0.0f, 40.0f, "%.1f m",
            "Low flat terrain within this height above the water level is "
            "classified as sand unless a more specific lowland class applies.");
        changed |= ImGuiComponents::SliderFloatField(
            "Gravel Band (m)", &env.gravelBandMeters, 0.0f, 20.0f, "%.1f m",
            "Coarse low-band terrain threshold above the water level.");
        changed |= ImGuiComponents::SliderFloatField(
            "Alluvial Band (m)", &env.alluvialBandMeters, 0.0f, 60.0f,
            "%.1f m", "Low-lying concave/flat alluvial classification band.");
        changed |= ImGuiComponents::SliderFloatField(
            "Curvature Ref (1/m)", &env.curvatureReferencePerMeter, 0.0001f,
            0.02f, "%.4f",
            "Curvature normalization for ridge/valley scores.");
        changed |= ImGuiComponents::SliderFloatField(
            "Bedding Dip (deg)", &env.beddingDipDegrees, -80.0f, 80.0f,
            "%.1f deg", "Analytic bedding tilt for deterministic strata layers.");
        changed |= ImGuiComponents::SliderFloatField(
            "Bedding Azimuth (deg)", &env.beddingAzimuthDegrees, -180.0f,
            180.0f, "%.1f deg", "Dip direction azimuth from +X toward +Z.");
        changed |= ImGuiComponents::SliderFloatField(
            "Strata Thickness (m)", &env.strataThicknessMeters, 2.0f,
            128.0f, "%.1f m",
            "Nominal bedding thickness; lithology/hardness vary per layer.");
        int cacheEntries = static_cast<int>(
            std::min<std::uint32_t>(env.cacheCapacity, 4096u));
        if (ImGuiComponents::SliderIntField(
                "Exact-Point Cache Entries", &cacheEntries, 0, 4096, "%d",
                "Optional fixed-size exact-point sample cache (0 disables). "
                "Never changes results; invalidated per region.")) {
            env.cacheCapacity = static_cast<std::uint32_t>(cacheEntries);
            changed = true;
        }
        const float waterLevel = draft_.algorithm ==
                OpenWorldTerrainAlgorithm::FibonacciCurves
            ? draft_.fibonacci.waterLevel
            : draft_.classicFbm.waterLevel;
        ImGui::TextDisabled(
            "Water level follows the selected terrain generator (%.2f m).",
            waterLevel);

        ImGui::Separator();
        ImGui::TextWrapped("Diagnostic sample (read-only)");
        ImGuiComponents::DragFloat2Field(
            "Sample X/Z (m)", debugSampleXZ_, 16.0f, -4096.0f, 4096.0f,
            "%.1f m", "World X/Z position sampled from the applied field.");
        if (!environmentField_ || !environmentField_->valid()) {
            ImGui::TextDisabled(
                "No applied environmental field. Enable it and press Apply / "
                "Regenerate Terrain to build the CPU field.");
        } else {
            EnvironmentFieldSample sample;
            if (environmentField_->sample(
                    debugSampleXZ_[0], debugSampleXZ_[1], sample)) {
                ImGui::Text("Elevation: %.2f m   Slope: %.3f",
                            sample.elevationMeters, sample.slope);
                ImGui::Text("Curvature: %.5f 1/m   Ridge/Valley: %.2f / %.2f",
                            sample.curvaturePerMeter, sample.ridgeScore,
                            sample.valleyScore);
                ImGui::Text("Normal: (%.3f, %.3f, %.3f)  Aspect: %.1f deg",
                            sample.normal.x, sample.normal.y, sample.normal.z,
                            sample.aspectRadians * 180.0f /
                                std::numbers::pi_v<float>);
                ImGui::Text("Geology: %s (%s)   Exposure: %.2f",
                            geologicalClassName(sample.geologicalClass),
                            geologicalMaterialKey(sample.geologicalClass),
                            sample.rockExposure);
                ImGui::Text("Lithology: %u   Hardness: %.2f",
                            static_cast<unsigned>(sample.lithologyId),
                            sample.rockHardness);
                ImGui::Text("Soil: %s   Depth: %.2f m",
                            soilClassName(sample.soilClass),
                            sample.soilDepthMeters);
                ImGui::Text("Moisture (static baseline): %.2f",
                            sample.moisture);
                ImGui::Text("Formation: %s  Layer: %u  Band: %u",
                            geologicalFormationClassName(
                                sample.geologicalFormation.formation),
                            static_cast<unsigned>(
                                sample.geologicalFormation.geologicalLayerId),
                            static_cast<unsigned>(
                                sample.geologicalFormation.refinementBand));
                ImGui::Text("Formation influence: %.2f  Region: %.2f",
                            sample.geologicalFormation.formationInfluence,
                            sample.geologicalFormation.regionalInfluence);
                ImGui::Text("Ridge: %.2f  Valley: %.2f  Erosion: %.2f",
                            sample.geologicalFormation.ridgeInfluence,
                            sample.geologicalFormation.valleyInfluence,
                            sample.geologicalFormation.erosionInfluence);
                ImGui::Text("Geo orientation: (%.3f, %.3f, %.3f)",
                            sample.geologicalFormation.geologicalOrientation.x,
                            sample.geologicalFormation.geologicalOrientation.y,
                            sample.geologicalFormation.geologicalOrientation.z);
                ImGui::TextDisabled(
                    "Cache: %zu/%zu entries, %llu hits, %llu misses",
                    environmentField_->cacheEntryCount(),
                    environmentField_->cacheCapacity(),
                    static_cast<unsigned long long>(
                        environmentField_->cacheHits()),
                    static_cast<unsigned long long>(
                        environmentField_->cacheMisses()));
            } else {
                ImGui::TextDisabled(
                    "Sample position is invalid or terrain height is "
                    "unavailable.");
            }
        }
    }
}

void OpenWorldTerrainWidget::refreshVegetationDebugMap() {
    vegetationDebugMap_.clear();
    vegetationDebugField_ = vegetationDensityField_.get();
    vegetationDebugChannelLast_ = vegetationDebugChannel_;
    vegetationDebugProfileLast_ = vegetationDebugProfile_;
    vegetationDebugMapDirty_ = false;
    if (!vegetationDensityField_ || !vegetationDensityField_->valid() ||
        !vegetationDensityField_->environmentField() ||
        vegetationDensityField_->profileCount() == 0) {
        return;
    }
    const BoundingBox& bounds =
        vegetationDensityField_->environmentField()->bounds();
    const glm::vec3 mn = bounds.getMin();
    const glm::vec3 mx = bounds.getMax();
    if (!(mx.x > mn.x) || !(mx.z > mn.z)) return;
    const int resolution = std::clamp(vegetationDebugResolution_, 8, 96);
    const int profileCount =
        static_cast<int>(vegetationDensityField_->profileCount());
    const int profileIndex =
        std::clamp(vegetationDebugProfile_, 0, profileCount - 1);
    vegetationDebugMap_.resize(
        static_cast<std::size_t>(resolution) *
            static_cast<std::size_t>(resolution),
        packRgb(24, 24, 24));
    const std::uint32_t seed = vegetationDensityField_->config().seed;
    for (int row = 0; row < resolution; ++row) {
        const float z = mn.z + (mx.z - mn.z) *
            (static_cast<float>(row) + 0.5f) /
            static_cast<float>(resolution);
        for (int col = 0; col < resolution; ++col) {
            const float x = mn.x + (mx.x - mn.x) *
                (static_cast<float>(col) + 0.5f) /
                static_cast<float>(resolution);
            std::uint32_t rgb = packRgb(24, 24, 24);
            if (vegetationDebugChannel_ == 6) {
                rgb = chunkOwnershipColor(x, z);
            } else {
                VegetationDensitySample sample;
                if (vegetationDensityField_->sampleProfile(
                        x, z, static_cast<std::size_t>(profileIndex),
                        sample)) {
                    switch (vegetationDebugChannel_) {
                        case 0:
                            rgb = heatColor(sample.environmentalSuitability);
                            break;
                        case 1:
                            rgb = heatColor(sample.density);
                            break;
                        case 2:
                            rgb = heatColor(sample.geologicalSuitability);
                            break;
                        case 3:
                            rgb = heatColor(sample.moistureSuitability);
                            break;
                        case 4:
                            rgb = heatColor(sample.environmentalSuitability *
                                            sample.geologicalSuitability);
                            break;
                        case 5: {
                            // Deterministic preview lattice (full-map density
                            // sampler is used by the offline/benchmark fixture).
                            const std::uint32_t h = mixDemoHash(
                                static_cast<std::uint32_t>(col) * 73856093u ^
                                static_cast<std::uint32_t>(row) * 19349663u ^
                                seed ^ static_cast<std::uint32_t>(profileIndex) *
                                           0x9e3779b9u);
                            const float threshold =
                                static_cast<float>(h & 0x00ffffffu) /
                                16777216.0f;
                            const bool accepted =
                                sample.enabled &&
                                threshold < std::clamp(sample.density, 0.0f,
                                                       1.0f);
                            rgb = accepted ? packRgb(232, 242, 178)
                                           : packRgb(24, 32, 28);
                            break;
                        }
                        default:
                            break;
                    }
                }
            }
            vegetationDebugMap_[static_cast<std::size_t>(row) *
                                    static_cast<std::size_t>(resolution) +
                                static_cast<std::size_t>(col)] = rgb;
        }
    }
}

void OpenWorldTerrainWidget::drawVegetationDensityControls(bool& changed) {
    VegetationDensityConfig& veg = draft_.vegetationDensity;
    if (ImGui::CollapsingHeader("Environmental Vegetation Density (Phase 3)",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::TextWrapped(
            "Optional deterministic vegetation density fields driven by the "
            "existing EnvironmentalField and geological formation metadata. "
            "Profiles shape grass, ground cover, shrub, rock and tree layers "
            "with coherent patches, clearings and spacing. Disabled keeps the "
            "original material/heightmap vegetation behavior exactly.");
        changed |= ImGuiComponents::CheckboxField(
            "Enable Environmental Vegetation Distribution", &veg.enabled,
            "Build the scene-local density field and route existing tree/grass "
            "placement through it (default off; original behavior remains the "
            "fallback).");
        if (veg.enabled) {
            changed |= ImGuiComponents::SliderFloatField(
                "Global Vegetation Density", &veg.globalDensity, 0.0f, 2.0f,
                "%.2fx", "Overall multiplier across every vegetation profile.");
            changed |= ImGuiComponents::SliderFloatField(
                "Forest Density", &veg.forestDensity, 0.0f, 2.0f, "%.2fx",
                "Multiplier for tree, small-tree and shrub profiles.");
            changed |= ImGuiComponents::SliderFloatField(
                "Grass Density", &veg.grassDensity, 0.0f, 2.0f, "%.2fx",
                "Multiplier for grass and ground-cover profiles.");
            changed |= ImGuiComponents::SliderFloatField(
                "Vegetation Clustering", &veg.clustering, 0.0f, 1.0f, "%.2f",
                "Controls patch contrast and clearings in the coherent "
                "multi-scale spatial distribution.");
            changed |= ImGuiComponents::SliderFloatField(
                "Forest Patch Scale (m)", &veg.forestPatchScaleMeters, 32.0f,
                2048.0f, "%.0f m",
                "Broad wavelength scale of the coherent forest/vegetation "
                "patches and clearings.");
            changed |= ImGuiComponents::SliderFloatField(
                "Environmental Influence", &veg.environmentalInfluence, 0.0f,
                1.0f, "%.2f",
                "Strength of the combined elevation/slope/moisture/rock/soil/"
                "curvature suitability functions.");
            changed |= ImGuiComponents::SliderFloatField(
                "Geological Influence", &veg.geologicalInfluence, 0.0f, 1.0f,
                "%.2f",
                "Strength of geological class, formation class and rock "
                "hardness suitability.");
            changed |= ImGuiComponents::SliderFloatField(
                "Slope Influence", &veg.slopeInfluence, 0.0f, 1.0f, "%.2f",
                "Strength of the per-profile slope preference.");
            changed |= ImGuiComponents::SliderFloatField(
                "Moisture Influence", &veg.moistureInfluence, 0.0f, 1.0f,
                "%.2f",
                "Strength of static terrain moisture and derived water "
                "proximity suitability.");
            changed |= ImGuiComponents::SliderFloatField(
                "Elevation Influence", &veg.elevationInfluence, 0.0f, 1.0f,
                "%.2f", "Strength of the per-profile elevation range.");
            changed |= ImGuiComponents::SliderFloatField(
                "Minimum Spacing Override (m)", &veg.minimumSpacingMeters,
                0.0f, 64.0f, "%.1f m",
                "Optional global minimum spacing floor in metres (0 uses each "
                "profile's spacing).");
            changed |= ImGuiComponents::SliderFloatField(
                "Vegetation LOD Distance (m)", &veg.lodDistanceMeters, 0.0f,
                8192.0f, "%.0f m",
                "Scene-local near/far impostor hand-off distance used by the "
                "existing renderer while this Open World scene is active.");
            ImGui::Separator();
            ImGui::TextWrapped("Profile selection (species/ecological profiles)");
            const auto& profiles = defaultVegetationProfiles();
            for (std::size_t i = 0; i < profiles.size() && i < 32u; ++i) {
                const std::uint32_t bit = 1u << i;
                bool enabled =
                    (veg.enabledProfileMask & bit) != 0u;
                const std::string label = profiles[i].displayName + "##vegProfile" +
                                          std::to_string(i);
                const std::string tooltip =
                    "Enable this vegetation profile. Layer: " +
                    std::string(vegetationLayerName(profiles[i].layer)) +
                    ", base density " +
                    std::to_string(profiles[i].baseDensity);
                if (ImGuiComponents::CheckboxField(
                        label.c_str(), &enabled, tooltip.c_str())) {
                    if (enabled) veg.enabledProfileMask |= bit;
                    else veg.enabledProfileMask &= ~bit;
                    changed = true;
                }
            }
        }

        ImGui::Separator();
        ImGui::TextWrapped("Vegetation density debug map (applied scene field)");
        static const char* kDebugChannels[] = {
            "Environmental Suitability", "Vegetation Density",
            "Geological Influence", "Moisture Influence",
            "Profile Suitability", "Final Placement Distribution",
            "Chunk Ownership / Boundaries"};
        int channel = vegetationDebugChannel_;
        if (ImGuiComponents::ComboField(
                "Vegetation Debug Channel", &channel, kDebugChannels, 7,
                "Select the vegetation density diagnostic channel shown in "
                "the CPU preview.")) {
            vegetationDebugChannel_ = channel;
            vegetationDebugMapDirty_ = true;
        }
        const auto& previewProfiles =
            vegetationDensityField_ &&
                    vegetationDensityField_->profileCount() > 0
                ? vegetationDensityField_->profiles()
                : defaultVegetationProfiles();
        std::vector<const char*> profileNames;
        profileNames.reserve(previewProfiles.size());
        for (const VegetationProfile& profile : previewProfiles)
            profileNames.push_back(profile.displayName.c_str());
        int profileChoice = vegetationDebugProfile_;
        if (!profileNames.empty() &&
            ImGuiComponents::ComboField(
                "Debug Profile", &profileChoice, profileNames.data(),
                static_cast<int>(profileNames.size()),
                "Profile used by the suitability/density/placement diagnostic "
                "map preview.")) {
            vegetationDebugProfile_ = profileChoice;
            vegetationDebugMapDirty_ = true;
        }
        if (ImGuiComponents::ButtonField(
                "Refresh Vegetation Debug Map", ImVec2(0.0f, 0.0f),
                "Resample the preview from the applied scene-local density "
                "field.")) {
            vegetationDebugMapDirty_ = true;
        }
        if (!vegetationDensityField_ || !vegetationDensityField_->valid()) {
            ImGui::TextDisabled(
                "No applied vegetation density field. Enable environmental "
                "vegetation and press Apply / Regenerate Terrain.");
        } else {
            if (vegetationDebugMapDirty_ ||
                vegetationDebugField_ != vegetationDensityField_.get() ||
                vegetationDebugChannelLast_ != vegetationDebugChannel_ ||
                vegetationDebugProfileLast_ != vegetationDebugProfile_) {
                refreshVegetationDebugMap();
            }
            if (!vegetationDebugMap_.empty()) {
                const int resolution =
                    std::clamp(vegetationDebugResolution_, 8, 96);
                const float mapSize = 224.0f;
                const ImVec2 origin = ImGui::GetCursorScreenPos();
                ImGui::Dummy(ImVec2(mapSize, mapSize));
                ImDrawList* draw = ImGui::GetWindowDrawList();
                const float cell = mapSize / static_cast<float>(resolution);
                for (int row = 0; row < resolution; ++row) {
                    for (int col = 0; col < resolution; ++col) {
                        const std::uint32_t rgb =
                            vegetationDebugMap_[
                                static_cast<std::size_t>(row) * resolution +
                                static_cast<std::size_t>(col)];
                        const ImU32 color = IM_COL32(
                            static_cast<int>((rgb >> 16u) & 0xffu),
                            static_cast<int>((rgb >> 8u) & 0xffu),
                            static_cast<int>(rgb & 0xffu), 255);
                        const ImVec2 a(origin.x + col * cell,
                                       origin.y + row * cell);
                        const ImVec2 b(a.x + cell + 0.5f,
                                       a.y + cell + 0.5f);
                        draw->AddRectFilled(a, b, color);
                    }
                }
                draw->AddRect(origin, ImVec2(origin.x + mapSize,
                                             origin.y + mapSize),
                              IM_COL32(160, 170, 184, 255));
                ImGui::TextDisabled(
                    "Map %dx%d: columns = X min->max, rows = Z min->max. "
                    "Heat maps use blue->red; placement preview is a "
                    "deterministic density lattice; chunk ownership uses "
                    "512 m buckets.",
                    resolution, resolution);
            }
        }
    }
}

void OpenWorldTerrainWidget::render() {
    if (!sceneActive_) return;
    WindowGuard guard(displayTitle().c_str(), &open_);
    if (!guard.visible()) return;

    ImGui::TextWrapped(
        "Open World scene terrain generation. Classic fBM keeps the existing "
        "IQ fBM SDF terrain; Fibonacci Curves builds an independent Golden "
        "Angle hierarchical ridge network. Changing the algorithm or any "
        "parameter requires Apply / Regenerate Terrain; water, forest, "
        "octree and SDF are rebuilt from the same selected surface.");
    ImGui::Separator();

    bool changed = false;
    const char* algorithmNames[] = {"Classic fBM", "Fibonacci Curves"};
    int algorithmIndex = static_cast<int>(draft_.algorithm);
    if (algorithmIndex < 0 || algorithmIndex > 1) algorithmIndex = 0;
    if (ImGuiComponents::ComboField(
            "Terrain Generation Algorithm", &algorithmIndex, algorithmNames, 2,
            "Classic fBM is the default; Fibonacci Curves is an independent "
            "Golden Angle / Fibonacci hierarchy curve generator.")) {
        draft_.algorithm =
            static_cast<OpenWorldTerrainAlgorithm>(algorithmIndex);
        changed = true;
    }

    if (draft_.algorithm == OpenWorldTerrainAlgorithm::ClassicFbm) {
        ImGui::TextDisabled(
            "Existing Inigo Quilez fBM SDF terrain parameters (Open World "
            "defaults).");
        drawClassicFbmControls(changed);
    } else {
        ImGui::TextDisabled(
            "Fibonacci Curves: Golden Angle anchors, Fibonacci hierarchy and "
            "recursive curve branching. Independent of Classic fBM.");
        drawFibonacciControls(changed);
    }

    ImGui::Separator();
    drawEnvironmentFieldControls(changed);
    ImGui::Separator();
    drawGeologicalFormationControls(changed);
    ImGui::Separator();
    drawVegetationDensityControls(changed);

    if (changed) {
        draft_.sanitize();
        dirty_ = true;
        status_ = "Pending changes. Press Apply / Regenerate Terrain to rebuild "
                  "the Open World.";
    }

    ImGui::Separator();
    if (dirty_) {
        ImGui::TextColored(ImVec4(1.0f, 0.78f, 0.25f, 1.0f),
                           "Unapplied changes");
    } else {
        ImGui::TextDisabled("Settings applied");
    }
    ImGui::TextWrapped("%s", status_.c_str());
    if (busy_) {
        ImGui::TextDisabled(
            "A scene build or chunk-streaming pass is running; Apply is "
            "disabled until it finishes.");
    }

    ImGui::BeginDisabled(!dirty_ || busy_ || !onApply_);
    if (ImGuiComponents::ButtonField(
            "Apply / Regenerate Terrain", ImVec2(280.0f, 0.0f),
            "Snapshot these settings on the main thread and schedule the "
            "existing background Open World rebuild. Preserves the current "
            "camera and materials.")) {
        OpenWorldTerrainSettings snapshot = draft_;
        snapshot.sanitize();
        if (onApply_ && onApply_(snapshot)) {
            draft_ = snapshot;
            applied_ = snapshot;
            dirty_ = false;
            status_ = "Queued Open World terrain rebuild (algorithm + "
                      "parameters snapshot).";
        } else {
            status_ = "Could not queue the rebuild; the active scene must be "
                      "Open World and idle.";
        }
    }
    ImGui::EndDisabled();

    ImGui::SameLine();
    if (ImGuiComponents::ButtonField(
            "Reset to Defaults", ImVec2(180.0f, 0.0f),
            "Reset the local draft to the default Classic fBM Open World "
            "settings; press Apply / Regenerate Terrain to use them.")) {
        draft_ = OpenWorldTerrainSettings();
        dirty_ = true;
        status_ = "Defaults loaded into draft; press Apply / Regenerate "
                  "Terrain to rebuild.";
    }
}
