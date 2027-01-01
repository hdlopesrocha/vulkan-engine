#include "src/ui/widgets/OpenWorldTerrainWidget.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <numbers>

#include <imgui.h>

#include "src/ui/widgets/components/InputHelpers.hpp"
#include "src/ui/widgets/components/WindowGuard.hpp"
#include "src/world/environment/EnvironmentFieldSample.hpp"
#include "src/world/environment/GeologicalClass.hpp"
#include "src/world/environment/GeologicalFormationClass.hpp"
#include "src/world/environment/SoilClass.hpp"
#include "src/world/environment/SurfaceFormationSample.hpp"
#include "src/world/environment/SurfaceSubstrate.hpp"
#include "src/world/ecosystem/EcosystemBiome.hpp"
#include "src/world/ecosystem/EcosystemDebugChannel.hpp"
#include "src/world/ecosystem/EcosystemPreset.hpp"
#include "src/world/ecosystem/EcosystemSpeciesCatalog.hpp"
#include "src/world/wildlife/WildlifeBehavior.hpp"
#include "src/world/wildlife/WildlifeDevelopmentalStage.hpp"
#include "src/world/wildlife/WildlifeSex.hpp"
#include "src/world/wildlife/WildlifeRepresentation.hpp"
#include "src/world/wildlife/WildlifeInspection.hpp"
#include "src/world/wildlife/WildlifeSample.hpp"
#include "src/world/wildlife/WildlifeSpeciesCatalog.hpp"
#include "src/world/insects/InsectInspection.hpp"
#include "src/world/insects/InsectSample.hpp"
#include "src/world/insects/InvertebrateBehavior.hpp"
#include "src/world/insects/InvertebrateCategory.hpp"
#include "src/world/insects/InvertebrateRepresentation.hpp"
#include "src/world/insects/InvertebrateSpeciesCatalog.hpp"
#include "src/world/insects/InvertebrateSpeciesProfile.hpp"
#include "src/world/linear/LinearFeatureMaterialResolver.hpp"
#include "src/world/linear/LinearRoutePlanner.hpp"
#include "src/world/vegetation/VegetationProfileCatalog.hpp"
#include "src/world/worldgen/WorldGenerationChunkGrid.hpp"
#include "src/world/worldgen/WorldGenerationCoordinator.hpp"
#include "src/world/worldgen/WorldGenerationDebugChannel.hpp"
#include "src/world/geotime/GeologicalPreset.hpp"
#include "src/world/geotime/GeologicalDebugChannel.hpp"
#include "src/world/geotime/GeologicalCrossSection.hpp"
#include "src/world/geotime/GeologicalStateComparison.hpp"
#include "src/render/gpu/includes/debug/DebugMode.hpp"
#include "src/world/lighting/DirectionalLight.hpp"
#include "src/world/lighting/LightCollection.hpp"
#include "src/world/weather/AtmosphereQualityProfile.hpp"
#include "src/world/weather/AtmosphereSettings.hpp"
#include "src/world/weather/CloudSettings.hpp"
#include "src/world/weather/SkySettings.hpp"
#include "src/world/weather/WeatherSystem.hpp"
#include "src/world/weather/WindSettings.hpp"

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
    worldGenesisRegenSelection_ = applied_.worldGenesis.enabledStages;
    worldGenesisDebugMapDirty_ = true;
    geologicalPreviewIndex_ = 0;
    geologicalTimelinePlaying_ = false;
    geologicalValidationApplied_ = false;
    geologicalPreviewAgeMa_ = draft_.geologicalTime.startAgeMa;
    geotimeDebugMapDirty_ = true;
    geologicalCrossSectionDirty_ = true;
    hydroEvoDebugMapDirty_ = true;
    ecologicalDebugMapDirty_ = true;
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

void OpenWorldTerrainWidget::refreshLinearDebugMap() {
    linearDebugMap_.clear();
    linearDebugNetwork_ = linearFeatureNetwork_.get();
    linearDebugField_ = environmentField_.get();
    linearDebugChannelLast_ = linearDebugChannel_;
    linearDebugMapDirty_ = false;
    if (!environmentField_ || !environmentField_->valid()) return;
    const BoundingBox& bounds = environmentField_->bounds();
    const glm::vec3 mn = bounds.getMin();
    const glm::vec3 mx = bounds.getMax();
    if (!(mx.x > mn.x) || !(mx.z > mn.z)) return;
    const int resolution = std::clamp(linearDebugResolution_, 8, 96);
    linearDebugMap_.assign(
        static_cast<std::size_t>(resolution) *
            static_cast<std::size_t>(resolution),
        packRgb(24, 24, 24));
    LinearRouteRequest routeRequest;
    const LinearFeature* selectedFeature =
        linearFeatureNetwork_ && linearFeatureNetwork_->valid() &&
                linearSelectedFeature_ >= 0 &&
                static_cast<std::size_t>(linearSelectedFeature_) <
                    linearFeatureNetwork_->featureCount()
            ? linearFeatureNetwork_->featureAt(
                  static_cast<std::size_t>(linearSelectedFeature_))
            : nullptr;
    if (selectedFeature != nullptr)
        routeRequest.type = selectedFeature->type;
    routeRequest.start = glm::vec2(routeStartXZ_[0], routeStartXZ_[1]);
    routeRequest.end = glm::vec2(routeEndXZ_[0], routeEndXZ_[1]);
    routeRequest.corridorWeight = 0.0f;
    routeRequest.seed = draft_.linearFeatures.seed;
    std::vector<glm::vec2> featureMin;
    std::vector<glm::vec2> featureMax;
    if (linearFeatureNetwork_ && linearFeatureNetwork_->valid()) {
        for (std::size_t i = 0; i < linearFeatureNetwork_->featureCount();
             ++i) {
            glm::vec2 fmin, fmax;
            if (linearFeatureNetwork_->featureInfluenceBounds(i, fmin, fmax)) {
                featureMin.push_back(fmin);
                featureMax.push_back(fmax);
            } else {
                featureMin.emplace_back(0.0f);
                featureMax.emplace_back(0.0f);
            }
        }
    }
    for (int row = 0; row < resolution; ++row) {
        const float z = mn.z + (mx.z - mn.z) *
            (static_cast<float>(row) + 0.5f) /
            static_cast<float>(resolution);
        for (int col = 0; col < resolution; ++col) {
            const float x = mn.x + (mx.x - mn.x) *
                (static_cast<float>(col) + 0.5f) /
                static_cast<float>(resolution);
            std::uint32_t rgb = packRgb(24, 24, 24);
            switch (linearDebugChannel_) {
                case 0: {
                    // Road layout: dark backdrop; centerlines, widths, frames
                    // and control points are drawn as overlay primitives below.
                    rgb = packRgb(26, 32, 38);
                    break;
                }
                case 1: {
                    LinearRouteCellSample sample;
                    if (LinearRoutePlanner::evaluateCell(
                            *environmentField_, x, z, routeRequest, sample) &&
                        sample.valid) {
                        rgb = heatColor(sample.hardBlocked
                                            ? 0.02f
                                            : std::min(sample.cost / 3.5f,
                                                       1.0f));
                    }
                    break;
                }
                case 2: {
                    LinearRouteCellSample sample;
                    if (LinearRoutePlanner::evaluateCell(
                            *environmentField_, x, z, routeRequest, sample) &&
                        sample.valid) {
                        if (sample.waterBlocked) rgb = packRgb(30, 80, 190);
                        else if (sample.slopeBlocked)
                            rgb = packRgb(200, 50, 45);
                        else if (sample.hardBlocked)
                            rgb = packRgb(210, 130, 40);
                        else rgb = packRgb(48, 116, 78);
                    } else {
                        rgb = packRgb(30, 30, 30);
                    }
                    break;
                }
                case 3: {
                    EnvironmentFieldSample sample;
                    if (environmentField_->sample(
                            x, z,
                            EnvironmentProperty::Slope |
                                EnvironmentProperty::Elevation,
                            sample)) {
                        rgb = heatColor(std::clamp(sample.slope / 0.8f,
                                                   0.0f, 1.0f));
                    }
                    break;
                }
                case 4: {
                    if (linearFeatureNetwork_ && linearFeatureNetwork_->valid()) {
                        const float delta =
                            linearFeatureNetwork_->modifiedHeightAt(x, z) -
                            linearFeatureNetwork_->terrainHeightAt(x, z);
                        const float amount =
                            std::clamp(std::fabs(delta) / 4.0f, 0.0f, 1.0f);
                        if (std::fabs(delta) < 0.02f) {
                            rgb = packRgb(28, 32, 34);
                        } else if (delta > 0.0f) {
                            const auto fill = heatColor(amount);
                            rgb = packRgb(
                                static_cast<std::uint8_t>(
                                    std::clamp((fill >> 16u) * 0.8f + 40.0f,
                                               0.0f, 255.0f)),
                                static_cast<std::uint8_t>((fill >> 8u) & 0xffu),
                                static_cast<std::uint8_t>(fill & 0xffu));
                        } else {
                            const float t = amount;
                            rgb = packRgb(
                                static_cast<std::uint8_t>(
                                    (0.25f + 0.15f * t) * 255.0f),
                                static_cast<std::uint8_t>(
                                    (0.45f + 0.30f * t) * 255.0f),
                                static_cast<std::uint8_t>(
                                    (0.65f + 0.35f * t) * 255.0f));
                        }
                    }
                    break;
                }
                case 5: {
                    const float factor =
                        linearFeatureNetwork_ && linearFeatureNetwork_->valid()
                            ? linearFeatureNetwork_->vegetationClearanceAt(x, z)
                            : 1.0f;
                    rgb = heatColor(factor);
                    break;
                }
                case 6: {
                    constexpr float kChunk = 512.0f;
                    const int bx =
                        static_cast<int>(std::floor(x / kChunk));
                    const int bz =
                        static_cast<int>(std::floor(z / kChunk));
                    bool affected = false;
                    const float chunkMinX = bx * kChunk;
                    const float chunkMaxX = chunkMinX + kChunk;
                    const float chunkMinZ = bz * kChunk;
                    const float chunkMaxZ = chunkMinZ + kChunk;
                    for (std::size_t i = 0; i < featureMin.size(); ++i) {
                        if (featureMax[i].x < chunkMinX ||
                            featureMin[i].x > chunkMaxX ||
                            featureMax[i].y < chunkMinZ ||
                            featureMin[i].y > chunkMaxZ) {
                            continue;
                        }
                        affected = true;
                        break;
                    }
                    const std::uint32_t h = mixDemoHash(
                        static_cast<std::uint32_t>(bx) * 73856093u ^
                        static_cast<std::uint32_t>(bz) * 19349663u ^
                        0x51ed270bu);
                    if (affected) {
                        rgb = packRgb(
                            static_cast<std::uint8_t>(100 + (h & 0x7fu)),
                            static_cast<std::uint8_t>(140 + ((h >> 8u) & 0x7fu)),
                            static_cast<std::uint8_t>(80 + ((h >> 16u) & 0x3fu)));
                    } else {
                        rgb = packRgb(
                            static_cast<std::uint8_t>(32 + (h & 0x1fu)),
                            static_cast<std::uint8_t>(32 + ((h >> 8u) & 0x1fu)),
                            static_cast<std::uint8_t>(36 + ((h >> 16u) & 0x1fu)));
                    }
                    break;
                }
                default:
                    break;
            }
            linearDebugMap_[static_cast<std::size_t>(row) *
                                static_cast<std::size_t>(resolution) +
                            static_cast<std::size_t>(col)] = rgb;
        }
    }
}

void OpenWorldTerrainWidget::drawLinearFeatureControls(bool& changed) {
    LinearFeatureConfig& config = draft_.linearFeatures;
    if (ImGui::CollapsingHeader("Terrain-Aware Roads and Paths (Phase 4)",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::TextWrapped(
            "Optional deterministic road/path linear features. Curves use "
            "variable-width Catmull-Rom/Hermite interpolation with stable "
            "local frames; routes are evaluated against the shared "
            "EnvironmentalField, adapted with grade/cut-fill vertical "
            "profiles, stamped into a conservative terrain grid and painted "
            "with existing scene materials. Disabled keeps the original "
            "terrain/SDF/vegetation behavior.");
        changed |= ImGuiComponents::CheckboxField(
            "Enable Terrain-Aware Linear Features", &config.enabled,
            "Enable authored/procedural roads and paths for this Open World "
            "scene (default off).");
        if (config.enabled) {
            changed |= ImGuiComponents::CheckboxField(
                "Enable Terrain Modification", &config.terrainModificationEnabled,
                "Apply road cut/fill and road surface profile to the final "
                "conservative terrain grid. Disable to paint roads on original "
                "terrain.");
            changed |= ImGuiComponents::CheckboxField(
                "Enable Vegetation Clearance", &config.vegetationClearanceEnabled,
                "Suppress trees/grass via the existing density/placement fields "
                "along curved road shoulders and clearance zones.");
            changed |= ImGuiComponents::SliderFloatField(
                "Terrain Grid Step (m)", &config.terrainGridStepMeters, 4.0f,
                16.0f, "%.0f m",
                "Final modified terrain grid spacing (min with terrain step).");
            changed |= ImGuiComponents::SliderFloatField(
                "Road Paint Tile (m)", &config.paintTileMeters, 2.0f, 16.0f,
                "%.0f m", "Octree material paint tile size along roads.");
            auto& features = config.features;
            if (features.empty()) {
                if (ImGuiComponents::ButtonField(
                        "Add Road", ImVec2(90.0f, 0.0f),
                        "Create an editable Secondary Road feature.")) {
                    LinearFeature feature;
                    feature.id = 1;
                    for (const LinearFeature& f : features)
                        feature.id = std::max(feature.id, f.id + 1);
                    feature.name = "Road 1";
                    feature.type = LinearFeatureType::SecondaryRoad;
                    feature.style = defaultLinearFeatureStyle(feature.type);
                    LinearFeatureControlPoint a, b, c;
                    a.position = glm::vec3(-512.0f, 0.0f, -384.0f);
                    b.position = glm::vec3(0.0f, 0.0f, 0.0f);
                    c.position = glm::vec3(512.0f, 0.0f, 384.0f);
                    feature.controlPoints = {a, b, c};
                    feature.sanitize();
                    features.push_back(feature);
                    linearSelectedFeature_ = 0;
                    linearSelectedPoint_ = 0;
                    changed = true;
                }
                ImGui::SameLine();
                if (ImGuiComponents::ButtonField(
                        "Add Path", ImVec2(90.0f, 0.0f),
                        "Create an editable Walking Path feature.")) {
                    LinearFeature feature;
                    feature.id = 1;
                    for (const LinearFeature& f : features)
                        feature.id = std::max(feature.id, f.id + 1);
                    feature.name = "Path 1";
                    feature.type = LinearFeatureType::WalkingPath;
                    feature.style = defaultLinearFeatureStyle(feature.type);
                    LinearFeatureControlPoint a, b, c;
                    a.position = glm::vec3(-256.0f, 0.0f, 256.0f);
                    b.position = glm::vec3(0.0f, 0.0f, -128.0f);
                    c.position = glm::vec3(320.0f, 0.0f, 128.0f);
                    feature.controlPoints = {a, b, c};
                    feature.sanitize();
                    features.push_back(feature);
                    linearSelectedFeature_ = 0;
                    linearSelectedPoint_ = 0;
                    changed = true;
                }
            } else {
                linearSelectedFeature_ = std::clamp(
                    linearSelectedFeature_, 0,
                    static_cast<int>(features.size()) - 1);
                std::vector<std::string> labels;
                std::vector<const char*> labelPtrs;
                for (std::size_t i = 0; i < features.size(); ++i) {
                    labels.push_back(features[i].name + "##feature" +
                                     std::to_string(i));
                    labelPtrs.push_back(labels.back().c_str());
                }
                int selected = linearSelectedFeature_;
                if (ImGuiComponents::ComboField(
                        "Feature", &selected, labelPtrs.data(),
                        static_cast<int>(labelPtrs.size()),
                        "Select an authored or generated road/path feature.")) {
                    linearSelectedFeature_ = selected;
                    linearSelectedPoint_ = 0;
                    linearDebugMapDirty_ = true;
                }
                if (ImGuiComponents::ButtonField(
                        "Add Road", ImVec2(85.0f, 0.0f),
                        "Append an editable Secondary Road.")) {
                    LinearFeature feature;
                    feature.id = 1;
                    for (const LinearFeature& f : features)
                        feature.id = std::max(feature.id, f.id + 1);
                    feature.name = "Road " + std::to_string(features.size() + 1);
                    feature.type = LinearFeatureType::SecondaryRoad;
                    feature.style = defaultLinearFeatureStyle(feature.type);
                    LinearFeatureControlPoint a, b;
                    a.position = glm::vec3(-384.0f, 0.0f, 384.0f);
                    b.position = glm::vec3(384.0f, 0.0f, -384.0f);
                    feature.controlPoints = {a, b};
                    feature.sanitize();
                    features.push_back(feature);
                    linearSelectedFeature_ =
                        static_cast<int>(features.size()) - 1;
                    linearSelectedPoint_ = 0;
                    changed = true;
                }
                ImGui::SameLine();
                if (ImGuiComponents::ButtonField(
                        "Add Path", ImVec2(85.0f, 0.0f),
                        "Append an editable Walking Path.")) {
                    LinearFeature feature;
                    feature.id = 1;
                    for (const LinearFeature& f : features)
                        feature.id = std::max(feature.id, f.id + 1);
                    feature.name = "Path " + std::to_string(features.size() + 1);
                    feature.type = LinearFeatureType::WalkingPath;
                    feature.style = defaultLinearFeatureStyle(feature.type);
                    LinearFeatureControlPoint a, b;
                    a.position = glm::vec3(-256.0f, 0.0f, -256.0f);
                    b.position = glm::vec3(256.0f, 0.0f, 256.0f);
                    feature.controlPoints = {a, b};
                    feature.sanitize();
                    features.push_back(feature);
                    linearSelectedFeature_ =
                        static_cast<int>(features.size()) - 1;
                    linearSelectedPoint_ = 0;
                    changed = true;
                }
                ImGui::SameLine();
                if (ImGuiComponents::ButtonField(
                        "Delete Feature", ImVec2(100.0f, 0.0f),
                        "Remove the selected feature from the scene draft.")) {
                    features.erase(features.begin() + linearSelectedFeature_);
                    linearSelectedFeature_ = std::max(
                        0, std::min(linearSelectedFeature_,
                                    static_cast<int>(features.size()) - 1));
                    linearSelectedPoint_ = 0;
                    linearDebugMapDirty_ = true;
                    changed = true;
                }
            }
            if (!features.empty()) {
                LinearFeature& feature =
                    features[static_cast<std::size_t>(linearSelectedFeature_)];
                const char* typeNames[] = {
                    "Main Road", "Secondary Road", "Narrow Rural Road",
                    "Walking Path", "Hiking Trail", "Narrow Dirt Track"};
                int typeIndex = static_cast<int>(feature.type);
                if (typeIndex < 0 || typeIndex > 5) typeIndex = 1;
                if (ImGuiComponents::ComboField(
                        "Feature Type", &typeIndex, typeNames, 6,
                        "Data-driven feature type; changing it loads its "
                        "default style.")) {
                    feature.type = static_cast<LinearFeatureType>(typeIndex);
                    feature.style = defaultLinearFeatureStyle(feature.type);
                    changed = true;
                }
                const char* surfaceNames[] = {
                    "Asphalt", "Gravel", "Compacted Earth", "Dirt", "Stone",
                    "Natural Trail"};
                int surfaceIndex = static_cast<int>(feature.style.surface);
                if (surfaceIndex < 0 || surfaceIndex > 5) surfaceIndex = 0;
                if (ImGuiComponents::ComboField(
                        "Surface Type", &surfaceIndex, surfaceNames, 6,
                        "Existing material category resolved with local geology/"
                        "rock exposure to SceneMaterialTable indices.")) {
                    feature.style.surface =
                        static_cast<LinearFeatureSurface>(surfaceIndex);
                    changed = true;
                }
                changed |= ImGuiComponents::SliderFloatField(
                    "Width (m)", &feature.style.width, 0.8f, 24.0f, "%.1f m",
                    "Road/path core width in metres.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Shoulder Width (m)", &feature.style.shoulderWidth, 0.0f,
                    8.0f, "%.1f m", "Road/path shoulder width in metres.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Max Grade", &feature.style.maxGrade, 0.02f, 0.40f,
                    "%.3f", "Longitudinal maximum rise/run grade.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Max Cut Depth (m)", &feature.style.maxCutDepth, 0.0f,
                    12.0f, "%.1f m", "Maximum cutting depth below terrain.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Max Fill Height (m)", &feature.style.maxFillHeight, 0.0f,
                    12.0f, "%.1f m", "Maximum fill/embankment height.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Camber", &feature.style.camber, 0.0f, 0.12f, "%.3f",
                    "Cross-section crown/camber fraction.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Terrain Adaptation", &feature.style.terrainAdaptation,
                    0.0f, 1.0f, "%.2f",
                    "Strength of cut/fill/road surface geometry modification.");
                changed |= ImGuiComponents::CheckboxField(
                    "Modify Terrain", &feature.style.modifyTerrain,
                    "Per-feature geometry modification toggle.");
                changed |= ImGuiComponents::CheckboxField(
                    "Clear Vegetation", &feature.style.clearVegetation,
                    "Per-feature vegetation clearance toggle.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Vegetation Clearance (m)",
                    &feature.style.vegetationClearanceMeters, 0.0f, 20.0f,
                    "%.1f m", "Clearance beyond the shoulder.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Clearance Falloff (m)",
                    &feature.style.vegetationFalloffMeters, 0.2f, 20.0f,
                    "%.1f m", "Smooth natural forest-edge transition.");
                ImGui::Separator();
                ImGui::TextWrapped("Control points (ordered along the feature)");
                if (!feature.controlPoints.empty()) {
                    linearSelectedPoint_ = std::clamp(
                        linearSelectedPoint_, 0,
                        static_cast<int>(feature.controlPoints.size()) - 1);
                    std::vector<std::string> pointLabels;
                    std::vector<const char*> pointPtrs;
                    for (std::size_t i = 0;
                         i < feature.controlPoints.size(); ++i) {
                        pointLabels.push_back("Point " + std::to_string(i) +
                                              "##cpoint" +
                                              std::to_string(i));
                        pointPtrs.push_back(pointLabels.back().c_str());
                    }
                    int pointSelected = linearSelectedPoint_;
                    if (ImGuiComponents::ComboField(
                            "Control Point", &pointSelected, pointPtrs.data(),
                            static_cast<int>(pointPtrs.size()),
                            "Select a control point to edit.")) {
                        linearSelectedPoint_ = pointSelected;
                    }
                    LinearFeatureControlPoint& point =
                        feature.controlPoints[static_cast<std::size_t>(
                            linearSelectedPoint_)];
                    float pointXZ[2] = {point.position.x, point.position.z};
                    if (ImGuiComponents::DragFloat2Field(
                            "Point X/Z (m)", pointXZ, 16.0f, -4096.0f,
                            4096.0f, "%.1f m",
                            "World X/Z position of this control point.")) {
                        point.position.x = pointXZ[0];
                        point.position.z = pointXZ[1];
                        changed = true;
                    }
                    changed |= ImGuiComponents::SliderFloatField(
                        "Point Width Override", &point.width, 0.0f, 24.0f,
                        "%.1f m", "0 inherits the feature style width.");
                    changed |= ImGuiComponents::CheckboxField(
                        "Elevation Constraint", &point.hasElevationConstraint,
                        "Anchor the vertical profile at this control point.");
                    if (point.hasElevationConstraint) {
                        changed |= ImGuiComponents::SliderFloatField(
                            "Constrained Elevation (m)", &point.elevation,
                            -128.0f, 1024.0f, "%.1f m",
                            "Elevation target (subject to grade/cut/fill).");
                    }
                    if (ImGuiComponents::ButtonField(
                            "Append Point", ImVec2(100.0f, 0.0f),
                            "Append a new control point continuing the "
                            "feature.")) {
                        LinearFeatureControlPoint next = point;
                        if (feature.controlPoints.size() >= 2) {
                            const auto& prev = feature.controlPoints[
                                feature.controlPoints.size() - 2];
                            next.position = point.position +
                                (point.position - prev.position) * 0.75f;
                        } else {
                            next.position.x += 256.0f;
                        }
                        feature.controlPoints.push_back(next);
                        linearSelectedPoint_ =
                            static_cast<int>(feature.controlPoints.size()) - 1;
                        changed = true;
                    }
                    ImGui::SameLine();
                    if (ImGuiComponents::ButtonField(
                            "Insert After", ImVec2(100.0f, 0.0f),
                            "Insert a control point after the selected one.")) {
                        LinearFeatureControlPoint inserted = point;
                        if (static_cast<std::size_t>(linearSelectedPoint_) +
                                1 <
                            feature.controlPoints.size()) {
                            const auto& next = feature.controlPoints[
                                static_cast<std::size_t>(linearSelectedPoint_) +
                                1];
                            inserted.position =
                                0.5f * (point.position + next.position);
                        } else {
                            inserted.position.x += 128.0f;
                        }
                        feature.controlPoints.insert(
                            feature.controlPoints.begin() +
                                linearSelectedPoint_ + 1,
                            inserted);
                        ++linearSelectedPoint_;
                        changed = true;
                    }
                    ImGui::SameLine();
                    if (ImGuiComponents::ButtonField(
                            "Remove Point", ImVec2(100.0f, 0.0f),
                            "Remove the selected control point (minimum two).")) {
                        if (feature.controlPoints.size() > 2) {
                            feature.controlPoints.erase(
                                feature.controlPoints.begin() +
                                linearSelectedPoint_);
                            linearSelectedPoint_ = std::max(
                                0, std::min(linearSelectedPoint_,
                                            static_cast<int>(
                                                feature.controlPoints.size()) -
                                                1));
                            changed = true;
                        }
                    }
                }
                ImGui::Separator();
                ImGui::TextWrapped(
                    "Procedural candidate route (bounded A* over terrain/"
                    "environmental suitability)");
                ImGuiComponents::DragFloat2Field(
                    "Route Start X/Z (m)", routeStartXZ_, 32.0f, -4096.0f,
                    4096.0f, "%.1f m", "Start location for route generation.");
                ImGuiComponents::DragFloat2Field(
                    "Route End X/Z (m)", routeEndXZ_, 32.0f, -4096.0f,
                    4096.0f, "%.1f m", "End location for route generation.");
                ImGuiComponents::SliderFloatField(
                    "Route Grid Step (m)", &routeGridStep_, 16.0f, 160.0f,
                    "%.0f m", "Bounded A* terrain sampling cell size.");
                ImGuiComponents::SliderFloatField(
                    "Route Max Hard Slope", &routeHardMaxSlope_, 0.10f, 1.5f,
                    "%.2f", "Hard terrain slope constraint for route search.");
                if (ImGuiComponents::ButtonField(
                        "Generate Candidate Route", ImVec2(200.0f, 0.0f),
                        "Run deterministic bounded A* over the applied "
                        "environmental field and append an editable feature.")) {
                    if (!environmentField_ || !environmentField_->valid()) {
                        routeStatus_ = "No applied environmental field; apply "
                                       "the scene first.";
                    } else {
                        LinearRouteRequest request;
                        request.type = feature.type;
                        request.name = std::string("Generated ") +
                                       linearFeatureTypeName(feature.type);
                        request.start = glm::vec2(routeStartXZ_[0],
                                                  routeStartXZ_[1]);
                        request.end = glm::vec2(routeEndXZ_[0],
                                                routeEndXZ_[1]);
                        request.seed = config.seed;
                        request.gridStepMeters = routeGridStep_;
                        request.hardMaxSlope = routeHardMaxSlope_;
                        request.sanitize();
                        const LinearRouteResult result =
                            LinearRoutePlanner::plan(*environmentField_,
                                                     request);
                        if (result.success &&
                            result.controlPoints.size() >= 2) {
                            LinearFeature generated;
                            generated.id = 1;
                            for (const LinearFeature& f : features)
                                generated.id = std::max(generated.id, f.id + 1);
                            generated.name =
                                "Generated Route " +
                                std::to_string(features.size() + 1);
                            generated.type = request.type;
                            generated.style =
                                defaultLinearFeatureStyle(request.type);
                            generated.generated = true;
                            for (const glm::vec2& p : result.controlPoints) {
                                LinearFeatureControlPoint cp;
                                cp.position = glm::vec3(p.x, 0.0f, p.y);
                                generated.controlPoints.push_back(cp);
                            }
                            generated.sanitize();
                            features.push_back(std::move(generated));
                            linearSelectedFeature_ =
                                static_cast<int>(features.size()) - 1;
                            linearSelectedPoint_ = 0;
                            changed = true;
                            linearDebugMapDirty_ = true;
                            routeStatus_ =
                                "Generated route: " +
                                std::to_string(result.controlPoints.size()) +
                                " control points, cost " +
                                std::to_string(result.cost) + ", expanded " +
                                std::to_string(result.expandedNodes) + ".";
                        } else {
                            routeStatus_ =
                                result.hardConstraintViolation
                                    ? "No route found under hard terrain "
                                      "constraints."
                                    : "Route generation failed.";
                        }
                    }
                }
                if (!routeStatus_.empty())
                    ImGui::TextDisabled("%s", routeStatus_.c_str());
            }
            ImGui::Separator();
            ImGui::TextWrapped(
                "Linear feature debug map (applied scene network)");
            static const char* kLinearChannels[] = {
                "Road Layout: Centerlines, Frames, Widths & Shoulders",
                "Route Suitability Cost", "Hard Route Constraints",
                "Terrain Grade", "Cut & Fill Regions",
                "Vegetation Clearance", "Affected Chunks"};
            int debugChannel = linearDebugChannel_;
            if (ImGuiComponents::ComboField(
                    "Linear Feature Debug Channel", &debugChannel,
                    kLinearChannels, 7,
                    "Select the road/path diagnostic map.")) {
                linearDebugChannel_ = debugChannel;
                linearDebugMapDirty_ = true;
            }
            if (ImGuiComponents::ButtonField(
                    "Refresh Linear Feature Debug Map", ImVec2(0.0f, 0.0f),
                    "Resample the diagnostic map from the applied network.")) {
                linearDebugMapDirty_ = true;
            }
            if (!environmentField_ || !environmentField_->valid()) {
                ImGui::TextDisabled(
                    "No applied environmental field for diagnostics.");
            } else {
                if (linearDebugMapDirty_ ||
                    linearDebugNetwork_ != linearFeatureNetwork_.get() ||
                    linearDebugField_ != environmentField_.get() ||
                    linearDebugChannelLast_ != linearDebugChannel_) {
                    refreshLinearDebugMap();
                }
                if (!linearDebugMap_.empty()) {
                    const int resolution =
                        std::clamp(linearDebugResolution_, 8, 96);
                    const float mapSize = 224.0f;
                    const ImVec2 origin = ImGui::GetCursorScreenPos();
                    ImGui::Dummy(ImVec2(mapSize, mapSize));
                    ImDrawList* draw = ImGui::GetWindowDrawList();
                    const float cell = mapSize / static_cast<float>(resolution);
                    for (int row = 0; row < resolution; ++row) {
                        for (int col = 0; col < resolution; ++col) {
                            const std::uint32_t rgb =
                                linearDebugMap_[
                                    static_cast<std::size_t>(row) *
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
                    const BoundingBox& bounds =
                        environmentField_->bounds();
                    const glm::vec3 mn = bounds.getMin();
                    const glm::vec3 mx = bounds.getMax();
                    auto mapPoint = [&](const glm::vec2& p) {
                        return ImVec2(
                            origin.x + (p.x - mn.x) / (mx.x - mn.x) * mapSize,
                            origin.y + (p.y - mn.z) / (mx.z - mn.z) * mapSize);
                    };
                    if (linearDebugChannel_ == 0 && linearFeatureNetwork_ &&
                        linearFeatureNetwork_->valid()) {
                        for (std::size_t fi = 0;
                             fi < linearFeatureNetwork_->featureCount();
                             ++fi) {
                            const LinearFeature* feature =
                                linearFeatureNetwork_->featureAt(fi);
                            const LinearFeatureCurve* curve =
                                linearFeatureNetwork_->curveAt(fi);
                            if (!feature || !curve || !curve->valid()) continue;
                            const int segments = 48;
                            ImVec2 previousCenter, previousLeft, previousRight;
                            bool havePrevious = false;
                            for (int i = 0; i <= segments; ++i) {
                                const float t =
                                    static_cast<float>(i) /
                                    static_cast<float>(segments);
                                LinearFeatureSample sample;
                                if (!linearFeatureNetwork_->sampleFeatureNormalized(
                                        fi, t, sample)) {
                                    havePrevious = false;
                                    continue;
                                }
                                const glm::vec2 center(sample.position.x,
                                                       sample.position.z);
                                const glm::vec2 lateral(sample.lateral.x,
                                                        sample.lateral.z);
                                const float halfW = sample.width * 0.5f;
                                const float halfShoulder =
                                    halfW + sample.shoulderWidth;
                                const ImVec2 c = mapPoint(center);
                                const ImVec2 l =
                                    mapPoint(center - lateral * halfW);
                                const ImVec2 r =
                                    mapPoint(center + lateral * halfW);
                                const ImVec2 ls =
                                    mapPoint(center - lateral * halfShoulder);
                                const ImVec2 rs =
                                    mapPoint(center + lateral * halfShoulder);
                                if (havePrevious) {
                                    draw->AddLine(previousCenter, c,
                                                  IM_COL32(244, 216, 96, 255),
                                                  2.0f);
                                    draw->AddLine(previousLeft, l,
                                                  IM_COL32(120, 190, 255, 170),
                                                  1.0f);
                                    draw->AddLine(previousRight, r,
                                                  IM_COL32(120, 190, 255, 170),
                                                  1.0f);
                                    draw->AddLine(previousLeft, ls,
                                                  IM_COL32(120, 230, 140, 130),
                                                  1.0f);
                                    draw->AddLine(previousRight, rs,
                                                  IM_COL32(120, 230, 140, 130),
                                                  1.0f);
                                }
                                previousCenter = c;
                                previousLeft = l;
                                previousRight = r;
                                havePrevious = true;
                                if (i % 12 == 0 && i + 1 <= segments) {
                                    const ImVec2 tip = mapPoint(
                                        center + glm::vec2(
                                            sample.forward.x,
                                            sample.forward.z) * 16.0f);
                                    draw->AddLine(c, tip,
                                                  IM_COL32(255, 120, 90, 220),
                                                  1.5f);
                                }
                            }
                            for (const LinearFeatureControlPoint& cp :
                                 feature->controlPoints) {
                                const ImVec2 p =
                                    mapPoint(glm::vec2(cp.position.x,
                                                       cp.position.z));
                                draw->AddCircleFilled(p, 3.0f,
                                                      IM_COL32(255, 80, 60, 255));
                                draw->AddCircle(p, 4.5f,
                                                IM_COL32(255, 255, 255, 220));
                            }
                        }
                    }
                    draw->AddRect(origin,
                                  ImVec2(origin.x + mapSize,
                                         origin.y + mapSize),
                                  IM_COL32(160, 170, 184, 255));
                    ImGui::TextDisabled(
                        "Map %dx%d: columns = X min->max, rows = Z min->max. "
                        "Layout channel overlays applied centerlines (yellow), "
                        "road width (blue), shoulder width (green), local "
                        "frame arrows (red) and control points; other channels "
                        "show cost/constraints/grade/cut-fill/clearance/chunks.",
                        resolution, resolution);
                    const LinearFeature* profileFeature =
                        linearFeatureNetwork_ && linearFeatureNetwork_->valid()
                            ? linearFeatureNetwork_->featureAt(
                                  static_cast<std::size_t>(std::max(
                                      0, linearSelectedFeature_)))
                            : nullptr;
                    if (profileFeature != nullptr &&
                        linearFeatureNetwork_->profileAt(
                            static_cast<std::size_t>(std::max(
                                0, linearSelectedFeature_))) != nullptr) {
                        const LinearFeatureVerticalProfile* profile =
                            linearFeatureNetwork_->profileAt(
                                static_cast<std::size_t>(std::max(
                                    0, linearSelectedFeature_)));
                        if (profile && profile->valid() &&
                            !profile->points().empty()) {
                            ImGui::Separator();
                            ImGui::TextWrapped(
                                "Vertical profile comparison: original terrain vs "
                                "adapted road surface (desired dashed reference)");
                            const ImVec2 plotOrigin = ImGui::GetCursorScreenPos();
                            const float plotW = 360.0f;
                            const float plotH = 120.0f;
                            ImGui::Dummy(ImVec2(plotW, plotH));
                            draw->AddRectFilled(
                                plotOrigin,
                                ImVec2(plotOrigin.x + plotW,
                                       plotOrigin.y + plotH),
                                IM_COL32(22, 26, 30, 255));
                            draw->AddRect(
                                plotOrigin,
                                ImVec2(plotOrigin.x + plotW,
                                       plotOrigin.y + plotH),
                                IM_COL32(120, 130, 148, 255));
                            float minElev = std::numeric_limits<float>::max();
                            float maxElev = std::numeric_limits<float>::lowest();
                            for (const auto& pt : profile->points()) {
                                minElev = std::min(
                                    minElev,
                                    std::min({pt.terrainElevation,
                                              pt.desiredElevation,
                                              pt.adaptedElevation}));
                                maxElev = std::max(
                                    maxElev,
                                    std::max({pt.terrainElevation,
                                              pt.desiredElevation,
                                              pt.adaptedElevation}));
                            }
                            if (!(maxElev > minElev))
                                maxElev = minElev + 1.0f;
                            const float pad = (maxElev - minElev) * 0.08f;
                            minElev -= pad;
                            maxElev += pad;
                            auto plotPoint = [&](float distance,
                                                 float elevation) {
                                return ImVec2(
                                    plotOrigin.x +
                                        distance / profile->lengthMeters() *
                                            plotW,
                                    plotOrigin.y + plotH -
                                        (elevation - minElev) /
                                            (maxElev - minElev) * plotH);
                            };
                            ImVec2 prevTerrain, prevDesired, prevAdapted;
                            bool first = true;
                            for (const auto& pt : profile->points()) {
                                const ImVec2 ter =
                                    plotPoint(pt.distance, pt.terrainElevation);
                                const ImVec2 des =
                                    plotPoint(pt.distance, pt.desiredElevation);
                                const ImVec2 ada =
                                    plotPoint(pt.distance, pt.adaptedElevation);
                                if (!first) {
                                    draw->AddLine(
                                        prevTerrain, ter,
                                        IM_COL32(170, 150, 120, 255), 1.5f);
                                    draw->AddLine(
                                        prevDesired, des,
                                        IM_COL32(100, 190, 230, 150), 1.0f);
                                    draw->AddLine(
                                        prevAdapted, ada,
                                        IM_COL32(240, 216, 96, 255), 2.0f);
                                }
                                prevTerrain = ter;
                                prevDesired = des;
                                prevAdapted = ada;
                                first = false;
                            }
                            ImGui::TextDisabled(
                                "Terrain (tan) | Desired (blue) | Adapted road "
                                "(yellow) | grade max %.3f | cut/fill %.2f/%.2f "
                                "m | constraints %s",
                                profile->maxAbsGrade(), profile->minCutFill(),
                                profile->maxCutFill(),
                                profile->constraintsFeasible() ? "OK"
                                                               : "infeasible");
                        }
                    }
                }
            }
        }
    }
}

void OpenWorldTerrainWidget::refreshHydrologyDebugMap() {
    hydrologyDebugMap_.clear();
    hydrologyDebugField_ = hydrologyField_.get();
    hydrologyDebugChannelLast_ = hydrologyDebugChannel_;
    hydrologyDebugMapDirty_ = false;
    if (!hydrologyField_ || !hydrologyField_->valid()) return;
    const BoundingBox& bounds = hydrologyField_->bounds();
    const glm::vec3 mn = bounds.getMin();
    const glm::vec3 mx = bounds.getMax();
    if (!(mx.x > mn.x) || !(mx.z > mn.z)) return;
    const int resolution = std::clamp(hydrologyDebugResolution_, 8, 96);
    hydrologyDebugMap_.assign(
        static_cast<std::size_t>(resolution) *
            static_cast<std::size_t>(resolution),
        packRgb(24, 24, 24));
    const float mapHeight = std::max(mx.y - mn.y, 1.0f);
    const float step = hydrologyField_->cellStepMeters();
    static const std::uint32_t kFlowColors[9] = {
        packRgb(236, 196, 96),  packRgb(220, 156, 76),
        packRgb(200, 110, 72),  packRgb(176, 96, 132),
        packRgb(106, 126, 210), packRgb(80, 170, 190),
        packRgb(86, 196, 132),  packRgb(160, 210, 96),
        packRgb(32, 36, 48)};
    for (int row = 0; row < resolution; ++row) {
        const float z = mn.z + (mx.z - mn.z) *
            (static_cast<float>(row) + 0.5f) /
            static_cast<float>(resolution);
        for (int col = 0; col < resolution; ++col) {
            const float x = mn.x + (mx.x - mn.x) *
                (static_cast<float>(col) + 0.5f) /
                static_cast<float>(resolution);
            HydrologySample sample;
            std::uint32_t rgb = packRgb(24, 24, 24);
            if (hydrologyField_->sample(x, z, sample) && sample.valid) {
                switch (hydrologyDebugChannel_) {
                    case 0:
                        rgb = heatColor(
                            std::clamp((sample.elevationMeters - mn.y) /
                                           mapHeight,
                                       0.0f, 1.0f));
                        break;
                    case 1: {
                        const int dir = static_cast<int>(sample.flowDirection);
                        rgb = kFlowColors[std::clamp(dir, 0, 8)];
                        break;
                    }
                    case 2:
                        rgb = heatColor(sample.relativeFlowStrength);
                        break;
                    case 3: {
                        const std::uint32_t h = mixDemoHash(
                            sample.drainageBasinId ^
                            (sample.watershedId * 2654435761u));
                        rgb = sample.watershedId == 0u
                                  ? packRgb(24, 24, 24)
                                  : packRgb(
                                        static_cast<std::uint8_t>(
                                            48u + (h & 0xbfu)),
                                        static_cast<std::uint8_t>(
                                            48u + ((h >> 8u) & 0xbfu)),
                                        static_cast<std::uint8_t>(
                                            48u + ((h >> 16u) & 0xbfu)));
                        break;
                    }
                    case 4: {
                        HydrologySample east, south;
                        hydrologyField_->sample(x + step, z, east);
                        hydrologyField_->sample(x, z + step, south);
                        const bool boundary =
                            (east.valid &&
                             east.watershedId != sample.watershedId) ||
                            (south.valid &&
                             south.watershedId != sample.watershedId);
                        rgb = boundary ? packRgb(250, 226, 120)
                                       : packRgb(28, 32, 38);
                        break;
                    }
                    case 5:
                        rgb = heatColor(sample.channelInitiationPotential);
                        break;
                    case 6:
                        if (sample.lake)
                            rgb = packRgb(44, 132, 214);
                        else if (sample.channelMember)
                            rgb = packRgb(96, 220, 244);
                        else
                            rgb = heatColor(std::clamp(
                                (sample.elevationMeters - mn.y) / mapHeight *
                                    0.35f,
                                0.0f, 1.0f));
                        break;
                    case 7: {
                        const float maxW = std::max(
                            hydrologyField_->config().maxRiverWidthMeters,
                            1.0f);
                        rgb = sample.channelMember
                                  ? heatColor(std::clamp(
                                        sample.riverWidthMeters / maxW,
                                        0.0f, 1.0f))
                                  : packRgb(22, 26, 30);
                        break;
                    }
                    case 8:
                        if (sample.lake)
                            rgb = packRgb(40, 118, 204);
                        else if (sample.closedBasin)
                            rgb = packRgb(118, 64, 148);
                        else
                            rgb = packRgb(28, 34, 38);
                        break;
                    case 9:
                        rgb = heatColor(sample.wetlandSuitability);
                        break;
                    case 10:
                        rgb = heatColor(sample.hydrologyMoisture);
                        break;
                    case 11:
                        rgb = heatColor(sample.floodSusceptibility);
                        break;
                    case 12:
                        rgb = heatColor(sample.runoffPotential);
                        break;
                    default:
                        break;
                }
            }
            hydrologyDebugMap_[static_cast<std::size_t>(row) *
                                    static_cast<std::size_t>(resolution) +
                                static_cast<std::size_t>(col)] = rgb;
        }
    }
}

void OpenWorldTerrainWidget::drawHydrologyControls(bool& changed) {
    HydrologyConfig& hydro = draft_.hydrology;
    if (ImGui::CollapsingHeader("Terrain-Aware Hydrology (Phase 5)",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::TextWrapped(
            "Deterministic terrain-derived hydrology built on the shared "
            "EnvironmentalField and geological formation fields. Computes "
            "priority-flood drainage, D8/MFD flow, contributing area, "
            "watershed/basin ids, river networks, depression lakes and "
            "wetland/flood/moisture/erosion influence fields. Existing water "
            "rendering paints rivers and stamps lake prisms; no fluid "
            "simulation or terrain carving is performed.");
        changed |= ImGuiComponents::CheckboxField(
            "Enable Hydrology", &hydro.enabled,
            "Build the scene-local hydrology field after terrain/formation "
            "and before vegetation/water placement (default off).");
        if (!hydro.enabled) return;
        changed |= ImGuiComponents::SliderFloatField(
            "Hydrology Grid Step (m)", &hydro.resolutionMeters, 8.0f, 128.0f,
            "%.0f m",
            "Drainage sampling resolution; coarser is faster, finer refines "
            "channels and lake shorelines.");
        static const char* kFlowAlgorithms[] = {"D8", "MFD"};
        int flowAlgo = static_cast<int>(hydro.flowAlgorithm);
        if (flowAlgo < 0 || flowAlgo > 1) flowAlgo = 0;
        if (ImGuiComponents::ComboField(
                "Flow Direction Algorithm", &flowAlgo, kFlowAlgorithms, 2,
                "D8 routes full accumulation to the steepest neighbour; MFD "
                "splits accumulation over downhill neighbours by slope^p.")) {
            hydro.flowAlgorithm =
                static_cast<HydrologyFlowAlgorithm>(flowAlgo);
            changed = true;
        }
        if (hydro.flowAlgorithm == HydrologyFlowAlgorithm::Mfd) {
            changed |= ImGuiComponents::SliderFloatField(
                "MFD Flow Exponent", &hydro.flowExponent, 1.0f, 12.0f,
                "%.1f", "Partition exponent p in weight = slope^p.");
        }
        static const char* kDepressionModes[] = {
            "Preserve Basins (Lakes)", "Fill Only", "Raw Sinks"};
        int depressionMode = static_cast<int>(hydro.depressionMode);
        if (depressionMode < 0 || depressionMode > 2) depressionMode = 0;
        if (ImGuiComponents::ComboField(
                "Depression Handling", &depressionMode, kDepressionModes, 3,
                "Preserve Basins uses priority-flood routing and keeps natural "
                "depressions as explicit lakes/wetlands; Fill Only routes "
                "without lake bodies; Raw Sinks uses original terrain and "
                "reports terminal closed basins.")) {
            hydro.depressionMode =
                static_cast<HydrologyDepressionMode>(depressionMode);
            changed = true;
        }
        changed |= ImGuiComponents::SliderFloatField(
            "Min Channel Area (m2)",
            &hydro.minChannelContributingAreaMeters2, 1000.0f, 5000000.0f,
            "%.0f",
            "Minimum contributing area for main stream/channel initiation.");
        changed |= ImGuiComponents::SliderFloatField(
            "Headwater Threshold", &hydro.headwaterThreshold, 0.01f, 1.0f,
            "%.2f",
            "Fraction of min channel area where steep/concave headwaters may "
            "initiate.");
        changed |= ImGuiComponents::SliderFloatField(
            "River Width Scale", &hydro.riverWidthScale, 0.1f, 5.0f, "%.2f",
            "Overall multiplier on the drainage-area width law.");
        changed |= ImGuiComponents::SliderFloatField(
            "River Width Growth", &hydro.riverWidthGrowth, 0.05f, 1.5f,
            "%.2f", "Exponent of contributing-area width growth.");
        changed |= ImGuiComponents::SliderFloatField(
            "Headwater Width (m)", &hydro.headwaterWidthMeters, 0.5f, 32.0f,
            "%.1f m", "Width scale at the channel initiation area.");
        changed |= ImGuiComponents::SliderFloatField(
            "Min River Width (m)", &hydro.minRiverWidthMeters, 0.5f, 32.0f,
            "%.1f m", "Minimum width used by the width law.");
        changed |= ImGuiComponents::SliderFloatField(
            "Max River Width (m)", &hydro.maxRiverWidthMeters, 5.0f, 256.0f,
            "%.1f m", "Maximum width clamp.");
        changed |= ImGuiComponents::SliderFloatField(
            "Confluence Widening", &hydro.confluenceWidening, 0.0f, 1.5f,
            "%.2f", "Local multiplicative widening near confluences.");
        changed |= ImGuiComponents::SliderFloatField(
            "Lake Sensitivity", &hydro.lakeSensitivity, 0.0f, 1.0f, "%.2f",
            "Higher values lower minimum depression depth/area thresholds.");
        changed |= ImGuiComponents::SliderFloatField(
            "Wetland Sensitivity", &hydro.wetlandSensitivity, 0.0f, 1.0f,
            "%.2f", "Scales continuous wetland suitability.");
        changed |= ImGuiComponents::SliderFloatField(
            "Moisture Influence Distance (m)",
            &hydro.moistureInfluenceDistance, 20.0f, 1000.0f, "%.0f m",
            "Exponential falloff distance for water proximity/moisture.");
        changed |= ImGuiComponents::SliderFloatField(
            "Geological Influence", &hydro.geologicalInfluenceStrength, 0.0f,
            1.0f, "%.2f",
            "Strength of geology/soil/hardness modulation of runoff, channel "
            "initiation, erosion and wetland fields.");
        changed |= ImGuiComponents::SliderFloatField(
            "Erosion Influence Strength", &hydro.erosionInfluenceStrength,
            0.0f, 1.0f, "%.2f",
            "Strength of deterministic erosion/sediment influence fields "
            "(fields only; terrain is not modified).");
        changed |= ImGuiComponents::CheckboxField(
            "Paint Generated Rivers", &hydro.paintRivers,
            "Paint drainage-derived channels into opaque terrain using the "
            "existing RiverPaintBrush/RiverSurface marker path.");
        changed |= ImGuiComponents::CheckboxField(
            "Stamp Generated Lakes", &hydro.stampLakes,
            "Stamp explicit depression lakes into the existing transparent "
            "water layer as static prisms at mapped water surfaces.");
        if (hydro.stampLakes) {
            int maxLakes = static_cast<int>(hydro.maxRenderedLakes);
            if (ImGuiComponents::SliderIntField(
                    "Max Rendered Lakes", &maxLakes, 0, 64, "%d",
                    "Maximum largest lakes stamped into the water layer.")) {
                hydro.maxRenderedLakes =
                    static_cast<std::uint32_t>(std::max(0, maxLakes));
                changed = true;
            }
        }
        if (hydro.paintRivers) {
            int maxSegments = static_cast<int>(hydro.maxPaintedRiverSegments);
            if (ImGuiComponents::SliderIntField(
                    "Max Painted River Segments", &maxSegments, 0, 512, "%d",
                    "Maximum river segments painted as opaque overlays.")) {
                hydro.maxPaintedRiverSegments =
                    static_cast<std::uint32_t>(std::max(0, maxSegments));
                changed = true;
            }
        }
        ImGui::Separator();
        ImGui::TextWrapped("Hydrology diagnostics and debug preview");
        static const char* kChannels[] = {
            "Elevation", "Flow Direction", "Flow Accumulation",
            "Drainage Basin IDs", "Watershed Boundaries",
            "Channel Initiation Potential", "River Network", "River Width",
            "Lake Depressions & Shorelines", "Wetland Suitability",
            "Moisture Influence", "Flood Susceptibility",
            "Geological Influence on Drainage"};
        int channel = hydrologyDebugChannel_;
        if (ImGuiComponents::ComboField(
                "Hydrology Debug Channel", &channel, kChannels, 13,
                "Select the diagnostic hydrology map.")) {
            hydrologyDebugChannel_ = channel;
            hydrologyDebugMapDirty_ = true;
        }
        if (ImGuiComponents::SliderIntField(
                "Hydrology Debug Map Resolution", &hydrologyDebugResolution_,
                16, 96, "%d", "CPU debug-map pixels per side.")) {
            hydrologyDebugMapDirty_ = true;
        }
        if (ImGuiComponents::ButtonField(
                "Refresh Hydrology Debug Map", ImVec2(0.0f, 0.0f),
                "Resample the applied hydrology field.")) {
            hydrologyDebugMapDirty_ = true;
        }
        if (!hydrologyField_ || !hydrologyField_->valid()) {
            ImGui::TextDisabled(
                "No applied hydrology field. Enable hydrology and press "
                "Apply / Regenerate Terrain.");
        } else {
            if (hydrologyDebugMapDirty_ ||
                hydrologyDebugField_ != hydrologyField_.get() ||
                hydrologyDebugChannelLast_ != hydrologyDebugChannel_) {
                refreshHydrologyDebugMap();
            }
            if (!hydrologyDebugMap_.empty()) {
                const int resolution =
                    std::clamp(hydrologyDebugResolution_, 16, 96);
                const float mapSize = 224.0f;
                const ImVec2 origin = ImGui::GetCursorScreenPos();
                ImGui::Dummy(ImVec2(mapSize, mapSize));
                ImDrawList* draw = ImGui::GetWindowDrawList();
                const float cell = mapSize / static_cast<float>(resolution);
                for (int row = 0; row < resolution; ++row) {
                    for (int col = 0; col < resolution; ++col) {
                        const std::uint32_t rgb =
                            hydrologyDebugMap_[
                                static_cast<std::size_t>(row) *
                                    static_cast<std::size_t>(resolution) +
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
                const BoundingBox& bounds = hydrologyField_->bounds();
                const glm::vec3 mn = bounds.getMin();
                const glm::vec3 mx = bounds.getMax();
                auto mapPoint = [&](const glm::vec2& p) {
                    return ImVec2(
                        origin.x + (p.x - mn.x) / (mx.x - mn.x) * mapSize,
                        origin.y + (p.y - mn.z) / (mx.z - mn.z) * mapSize);
                };
                if (hydrologyDebugChannel_ == 6 ||
                    hydrologyDebugChannel_ == 7) {
                    for (const HydrologyRiverSegment& segment :
                         hydrologyField_->rivers()) {
                        if (segment.points.size() < 2) continue;
                        ImVec2 prev = mapPoint(segment.points.front().position);
                        for (std::size_t i = 1; i < segment.points.size();
                             ++i) {
                            const ImVec2 cur =
                                mapPoint(segment.points[i].position);
                            draw->AddLine(
                                prev, cur,
                                hydrologyDebugChannel_ == 7
                                    ? IM_COL32(255, 224, 120, 230)
                                    : IM_COL32(124, 232, 255, 235),
                                1.5f);
                            prev = cur;
                        }
                    }
                }
                if (hydrologyDebugChannel_ == 8) {
                    for (const HydrologyLake& lake :
                         hydrologyField_->lakes()) {
                        if (lake.shoreline.size() < 2) continue;
                        for (std::size_t i = 0; i < lake.shoreline.size();
                             ++i) {
                            const ImVec2 a = mapPoint(lake.shoreline[i]);
                            const ImVec2 b = mapPoint(
                                lake.shoreline[(i + 1) %
                                               lake.shoreline.size()]);
                            draw->AddLine(a, b,
                                          IM_COL32(180, 224, 255, 220), 1.5f);
                        }
                    }
                }
                draw->AddRect(origin,
                              ImVec2(origin.x + mapSize,
                                     origin.y + mapSize),
                              IM_COL32(160, 170, 184, 255));
                ImGui::TextDisabled(
                    "Map %dx%d: columns X min->max, rows Z min->max. Basin "
                    "colors hash stable ids; watershed boundaries draw where "
                    "neighbouring watershed ids differ; river/lake overlays "
                    "draw explicit network centerlines/shorelines.",
                    resolution, resolution);
            }
            HydrologySample sample;
            if (hydrologyField_->sample(debugSampleXZ_[0], debugSampleXZ_[1],
                                        sample) &&
                sample.valid) {
                ImGui::Separator();
                ImGui::Text(
                    "Flow: %s  Accumulation: %.0f m2  Slope: %.3f",
                    hydrologyFlowDirectionName(sample.flowDirection),
                    sample.flowAccumulation, sample.slope);
                ImGui::Text(
                    "Watershed: %u  Basin: %u  Receiving river: %u",
                    sample.watershedId, sample.drainageBasinId,
                    sample.receivingRiverId);
                ImGui::Text(
                    "Channel: %s  Order: %u  Segment: %u  Width: %.1f m",
                    hydrologyChannelClassName(sample.channelClass),
                    static_cast<unsigned>(sample.strahlerOrder),
                    sample.channelSegmentId, sample.riverWidthMeters);
                ImGui::Text(
                    "Lake: %u  Wetness: %s  Closed basin: %s",
                    sample.lakeId,
                    hydrologyWetnessClassName(sample.wetnessClass),
                    sample.closedBasin ? "yes" : "no");
                ImGui::Text(
                    "Water dist: %.1f m  Prox: %.2f  Moisture: %.2f",
                    sample.waterDistanceMeters, sample.waterProximity,
                    sample.hydrologyMoisture);
                ImGui::Text(
                    "Wetland: %.2f  Flood: %.2f  Runoff: %.2f",
                    sample.wetlandSuitability, sample.floodSusceptibility,
                    sample.runoffPotential);
                ImGui::Text(
                    "Erosion: %.2f  Sediment: %.2f  Drainage density: %.2f",
                    sample.erosionPotential, sample.sedimentPotential,
                    sample.drainageDensity);
                if (ImGuiComponents::ButtonField(
                        "Trace Drainage From Sample", ImVec2(0.0f, 0.0f),
                        "Trace downstream to an outlet/sink and count "
                        "dominant-graph upstream cells.")) {
                    std::vector<glm::vec2> downstream;
                    bool reachedBoundary = false;
                    hydrologyField_->traceDownstream(
                        debugSampleXZ_[0], debugSampleXZ_[1], 4096,
                        downstream, &reachedBoundary);
                    std::vector<glm::vec2> upstream;
                    hydrologyField_->traceUpstream(
                        debugSampleXZ_[0], debugSampleXZ_[1], 4096, upstream);
                    hydrologyTraceStatus_ =
                        "Downstream steps: " +
                        std::to_string(downstream.size()) +
                        (downstream.empty()
                             ? ""
                             : " end=(" +
                                   std::to_string(downstream.back().x) +
                                   "," +
                                   std::to_string(downstream.back().y) + ")") +
                        (reachedBoundary ? " [outlet/boundary]"
                                         : " [stopped]") +
                        "; upstream cells: " +
                        std::to_string(upstream.size());
                }
                if (!hydrologyTraceStatus_.empty())
                    ImGui::TextDisabled("%s", hydrologyTraceStatus_.c_str());
            }
        }
    }
}

namespace {

ClimateQueryState climateQueryFromConfig(const ClimateConfig& config) {
    ClimateQueryState query;
    query.seasonPosition = config.seasonPosition();
    query.weatherState = config.weatherState;
    query.temperatureOffsetC = 0.0f;
    query.precipitationIntensity = 1.0f;
    query.cloudCoverage = -1.0f;
    query.windDirectionDeg = -1.0f;
    query.windIntensity = -1.0f;
    query.snowAccumulation = 1.0f;
    query.snowMelt = 1.0f;
    return query;
}

} // namespace

void OpenWorldTerrainWidget::refreshClimateDebugMap() {
    climateDebugMap_.clear();
    climateDebugField_ = climateField_.get();
    climateDebugChannelLast_ = climateDebugChannel_;
    climateDebugMapDirty_ = false;
    if (!climateField_ || !climateField_->valid()) return;
    const BoundingBox& bounds = climateField_->bounds();
    const glm::vec3 mn = bounds.getMin();
    const glm::vec3 mx = bounds.getMax();
    if (!(mx.x > mn.x) || !(mx.z > mn.z)) return;
    const int resolution = std::clamp(climateDebugResolution_, 8, 96);
    climateDebugMap_.assign(
        static_cast<std::size_t>(resolution) *
            static_cast<std::size_t>(resolution),
        packRgb(24, 24, 24));
    const ClimateQueryState query = climateQueryFromConfig(draft_.climate);
    for (int row = 0; row < resolution; ++row) {
        const float z = mn.z + (mx.z - mn.z) *
            (static_cast<float>(row) + 0.5f) /
            static_cast<float>(resolution);
        for (int col = 0; col < resolution; ++col) {
            const float x = mn.x + (mx.x - mn.x) *
                (static_cast<float>(col) + 0.5f) /
                static_cast<float>(resolution);
            ClimateSample sample;
            std::uint32_t rgb = packRgb(24, 24, 24);
            if (climateField_->sample(x, z, query, sample) &&
                sample.valid) {
                switch (climateDebugChannel_) {
                    case 0:
                        rgb = heatColor(std::clamp(
                            (sample.temperatureC + 20.0f) / 60.0f, 0.0f,
                            1.0f));
                        break;
                    case 1:
                        rgb = heatColor(std::clamp(
                            sample.precipitationMmPerYear / 2000.0f, 0.0f,
                            1.0f));
                        break;
                    case 2: {
                        const float xcomp =
                            sample.windDirectionXZ.x * 0.5f + 0.5f;
                        const float zcomp =
                            sample.windDirectionXZ.y * 0.5f + 0.5f;
                        rgb = packRgb(
                            static_cast<std::uint8_t>(xcomp * 255.0f),
                            static_cast<std::uint8_t>(
                                std::clamp(sample.windExposure, 0.0f, 1.0f) *
                                255.0f * 0.55f),
                            static_cast<std::uint8_t>(zcomp * 255.0f));
                        break;
                    }
                    case 3:
                        rgb = heatColor(std::clamp(
                            sample.windSpeedMps / 25.0f, 0.0f, 1.0f));
                        break;
                    case 4:
                        rgb = heatColor(std::clamp(
                            sample.moistureAvailability, 0.0f, 1.0f));
                        break;
                    case 5:
                        rgb = heatColor(std::clamp(
                            sample.snowAccumulationMeters / 1.5f, 0.0f,
                            1.0f));
                        break;
                    case 6:
                        rgb = heatColor(std::clamp(
                            (sample.snowlineElevationMeters + 500.0f) /
                                4000.0f,
                            0.0f, 1.0f));
                        break;
                    case 7:
                        rgb = heatColor(std::clamp(sample.rainShadow, 0.0f,
                                                   1.0f));
                        break;
                    case 8:
                        rgb = heatColor(std::clamp(
                            sample.seasonalVegetationFactor, 0.0f, 1.0f));
                        break;
                    case 9:
                    default:
                        rgb = heatColor(std::clamp(
                            sample.solarExposure, 0.0f, 1.0f));
                        break;
                }
            }
            climateDebugMap_[static_cast<std::size_t>(row) *
                                 static_cast<std::size_t>(resolution) +
                             static_cast<std::size_t>(col)] = rgb;
        }
    }
}

void OpenWorldTerrainWidget::drawClimateControls(bool& changed) {
    ClimateConfig& climate = draft_.climate;
    if (ImGui::CollapsingHeader("Climate, Weather and Seasonal Landscape (Phase 8)")) {
        ImGui::TextWrapped(
            "Deterministic scene-local spatial climate overlay. Terrain-aware "
            "temperature, orographic precipitation/rain shadows, wind "
            "exposure, moisture, snow accumulation/melt and seasonal response "
            "are procedural approximations derived from the selected terrain "
            "and existing weather/environment systems, not a meteorological "
            "simulation. Disabled by default; Apply / Regenerate Terrain "
            "rebuilds the field.");
        changed |= ImGuiComponents::CheckboxField(
            "Enable Climate", &climate.enabled,
            "Build the Phase 8 spatial climate field, attach it to the shared "
            "environmental field, feed hydrology/vegetation and apply the "
            "season/weather state to the existing weather system.");

        const char* presetNames[] = {"Mediterranean", "Temperate",
                                     "Continental", "Alpine", "Arid",
                                     "Humid"};
        int presetIndex = static_cast<int>(climate.preset);
        if (presetIndex < 0 || presetIndex >= 6) presetIndex = 1;
        if (ImGuiComponents::ComboField(
                "Climate Preset", &presetIndex, presetNames, 6,
                "Procedural climate parameter preset (not a geographic "
                "forecast).")) {
            applyClimatePreset(
                static_cast<ClimatePreset>(presetIndex), climate);
            changed = true;
        }
        const char* seasonNames[] = {"Spring", "Summer", "Autumn", "Winter"};
        int seasonIndex = static_cast<int>(climate.season);
        if (seasonIndex < 0 || seasonIndex >= 4) seasonIndex = 1;
        if (ImGuiComponents::ComboField(
                "Season", &seasonIndex, seasonNames, 4,
                "Authored seasonal peak; the transition slider blends toward "
                "the next season.")) {
            climate.season = static_cast<ClimateSeason>(seasonIndex);
            changed = true;
        }
        changed |= ImGuiComponents::SliderFloatField(
            "Seasonal Transition Progress", &climate.seasonTransition, 0.0f,
            1.0f, "%.2f",
            "Continuous 0..1 blend from the selected season to the next.");
        const char* weatherNames[] = {
            "Clear", "Cloudy", "Overcast", "Rain", "Heavy Rain",
            "Fog", "Snow", "Windy", "Storm"};
        int weatherIndex = static_cast<int>(climate.weatherState);
        if (weatherIndex < 0 || weatherIndex >= 9) weatherIndex = 0;
        if (ImGuiComponents::ComboField(
                "Weather Preset", &weatherIndex, weatherNames, 9,
                "Mapped deterministically onto the existing weather system "
                "(clouds, fog, precipitation, wind, wetness, snow, lightning).")) {
            climate.weatherState =
                static_cast<ClimateWeatherState>(weatherIndex);
            changed = true;
        }
        changed |= ImGuiComponents::SliderFloatField(
            "Weather Transition (s)", &climate.weatherTransitionSeconds, 0.0f,
            10.0f, "%.2f s",
            "Controlled blend time for weather/season changes.");

        changed |= ImGuiComponents::SliderFloatField(
            "Temperature Offset (C)", &climate.temperatureOffsetC, -20.0f,
            20.0f, "%.1f C", "Adds to the spatial air temperature.");
        changed |= ImGuiComponents::SliderFloatField(
            "Precipitation Intensity", &climate.precipitationIntensity,
            0.0f, 3.0f, "%.2f",
            "Multiplier on regional precipitation and runoff input.");
        changed |= ImGuiComponents::SliderFloatField(
            "Prevailing Wind Direction (deg)",
            &climate.prevailingWindDirectionDeg, 0.0f, 360.0f, "%.0f deg",
            "Direction air travels toward in world XZ (0 = +Z, 90 = +X). "
            "Controls orographic windward/leeward rain shadows.");
        changed |= ImGuiComponents::SliderFloatField(
            "Wind Intensity (m/s)", &climate.windIntensity, 0.0f, 30.0f,
            "%.1f m/s", "Mean exposed-terrain wind speed.");
        changed |= ImGuiComponents::SliderFloatField(
            "Cloud Coverage", &climate.cloudCoverage, 0.0f, 1.0f, "%.2f",
            "Base cloud coverage before weather-state offsets.");
        changed |= ImGuiComponents::SliderFloatField(
            "Snow Accumulation", &climate.snowAccumulation, 0.0f, 3.0f,
            "%.2f", "Multiplier on cold snow accumulation.");
        changed |= ImGuiComponents::SliderFloatField(
            "Snow Melting", &climate.snowMelt, 0.0f, 3.0f, "%.2f",
            "Multiplier on snowmelt rate and snow retention loss.");
        int seedValue = static_cast<int>(climate.seed);
        if (ImGuiComponents::InputIntField(
                "Deterministic Weather Seed", &seedValue, 1, 64,
                "Seed for deterministic gust/spatial weather variation.")) {
            climate.seed = static_cast<std::uint32_t>(seedValue);
            changed = true;
        }

        ImGui::Separator();
        ImGui::TextWrapped("Climate model configuration");
        changed |= ImGuiComponents::SliderFloatField(
            "Climate Grid Step (m)", &climate.resolutionMeters, 16.0f, 256.0f,
            "%.0f m", "World-space climate grid resolution.");
        changed |= ImGuiComponents::SliderFloatField(
            "Latitude (deg)", &climate.latitudeDegrees, -90.0f, 90.0f,
            "%.1f deg", "Signed latitude; drives seasonal solar geometry and "
                        "hemisphere season phase.");
        changed |= ImGuiComponents::SliderFloatField(
            "Base Temperature (C)", &climate.baseTemperatureC, -30.0f, 35.0f,
            "%.1f C", "Annual sea-level reference temperature.");
        changed |= ImGuiComponents::SliderFloatField(
            "Seasonal Temperature Amplitude (C)",
            &climate.seasonalTemperatureAmplitudeC, 0.0f, 30.0f, "%.1f C",
            "Half-range of the seasonal temperature cycle.");
        changed |= ImGuiComponents::SliderFloatField(
            "Lapse Rate (C/km)", &climate.lapseRateCPerKm, 0.0f, 12.0f,
            "%.2f C/km", "Temperature decrease with elevation.");
        changed |= ImGuiComponents::SliderFloatField(
            "Annual Precipitation (mm)", &climate.precipitationMmPerYear, 0.0f,
            3000.0f, "%.0f mm", "Regional annual precipitation potential.");
        changed |= ImGuiComponents::SliderFloatField(
            "Orographic Strength", &climate.orographicStrength, 0.0f, 2.5f,
            "%.2f", "Windward precipitation enhancement strength.");
        changed |= ImGuiComponents::SliderFloatField(
            "Rain Shadow Strength", &climate.rainShadowStrength, 0.0f, 1.5f,
            "%.2f", "Leeward precipitation suppression strength.");
        changed |= ImGuiComponents::SliderFloatField(
            "Elevation Precip Gain (/km)",
            &climate.elevationPrecipitationGain, -0.5f, 1.5f, "%.2f",
            "Fractional precipitation gain per km above water.");
        changed |= ImGuiComponents::SliderFloatField(
            "Regional Moisture", &climate.regionalMoisture, 0.0f, 1.0f,
            "%.2f", "Regional moisture availability baseline.");
        changed |= ImGuiComponents::SliderFloatField(
            "Humidity Baseline", &climate.humidityBaseline, 0.0f, 1.0f,
            "%.2f", "Base relative humidity.");
        changed |= ImGuiComponents::SliderFloatField(
            "Wind Shelter Strength", &climate.windShelterStrength, 0.0f, 1.0f,
            "%.2f", "Terrain shelter reduction of local wind intensity.");
        changed |= ImGuiComponents::SliderFloatField(
            "Gust Strength", &climate.gustStrength, 0.0f, 1.5f, "%.2f",
            "Deterministic spatial gust variation.");
        changed |= ImGuiComponents::SliderFloatField(
            "Solar Exposure Strength", &climate.solarExposureStrength, 0.0f,
            1.5f, "%.2f",
            "Aspect/orientation effect on temperature and snowmelt.");
        changed |= ImGuiComponents::SliderFloatField(
            "Snowline Offset (m)", &climate.snowlineOffsetMeters, -1500.0f,
            1500.0f, "%.0f m", "Positive raises the snowline.");
        changed |= ImGuiComponents::SliderFloatField(
            "Hydrology Influence", &climate.hydrologyInfluence, 0.0f, 1.0f,
            "%.2f", "Strength of climate rain/snowmelt input into hydrology.");

        ImGui::Separator();
        ImGui::TextWrapped("Climate diagnostics and debug preview");
        const char* channelNames[] = {
            "Temperature", "Precipitation", "Wind Direction",
            "Wind Intensity", "Moisture", "Snow Accumulation",
            "Snowline", "Rain Shadow", "Seasonal Vegetation Response",
            "Solar Exposure"};
        const int channelCount = 10;
        int channel = climateDebugChannel_;
        if (ImGuiComponents::ComboField(
                "Climate Debug Channel", &channel, channelNames,
                channelCount, "Select the diagnostic climate map.")) {
            climateDebugChannel_ = channel;
            climateDebugMapDirty_ = true;
        }
        if (ImGuiComponents::SliderIntField(
                "Climate Debug Map Resolution", &climateDebugResolution_, 16,
                96, "%d", "Preview map resolution in cells.")) {
            climateDebugMapDirty_ = true;
        }
        if (ImGuiComponents::ButtonField(
                "Refresh Climate Debug Map", ImVec2(0.0f, 0.0f),
                "Resample the applied climate field with the draft seasonal/"
                "weather query.")) {
            climateDebugMapDirty_ = true;
        }
        if (!climateField_ || !climateField_->valid()) {
            ImGui::TextDisabled(
                "No applied climate field. Enable climate and press Apply / "
                "Regenerate Terrain.");
            if (climateDebugMapDirty_ || climateDebugField_ != climateField_.get())
                refreshClimateDebugMap();
        } else {
            const bool queryChanged =
                climateDebugField_ != climateField_.get();
            if (climateDebugMapDirty_ || queryChanged ||
                climateDebugChannelLast_ != climateDebugChannel_ ||
                static_cast<int>(climateDebugMap_.size()) !=
                    std::clamp(climateDebugResolution_, 16, 96) *
                        std::clamp(climateDebugResolution_, 16, 96)) {
                refreshClimateDebugMap();
            }
            if (!climateDebugMap_.empty()) {
                const int resolution =
                    std::clamp(climateDebugResolution_, 16, 96);
                const float cell = 120.0f /
                    static_cast<float>(resolution);
                const float mapSize = cell * resolution;
                ImDrawList* draw = ImGui::GetWindowDrawList();
                const ImVec2 origin = ImGui::GetCursorScreenPos();
                for (int row = 0; row < resolution; ++row) {
                    for (int col = 0; col < resolution; ++col) {
                        const std::uint32_t rgb = climateDebugMap_[
                            static_cast<std::size_t>(row) *
                                static_cast<std::size_t>(resolution) +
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
                ImGui::Dummy(ImVec2(mapSize, mapSize));
                ImGui::TextDisabled(
                    "Map %dx%d: columns = X min->max, rows = Z min->max. "
                    "Heat maps use blue->red; wind direction R=+X/B=+Z.",
                    resolution, resolution);
            }
        }
        ImGui::Text("World X / Z sample");
        ImGui::SetNextItemWidth(120.0f);
        ImGui::InputFloat("Sample X", &debugSampleXZ_[0], 16.0f, 64.0f,
                          "%.1f");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(120.0f);
        ImGui::InputFloat("Sample Z", &debugSampleXZ_[1], 16.0f, 64.0f,
                          "%.1f");
        if (climateField_ && climateField_->valid()) {
            ClimateSample sample;
            const ClimateQueryState query =
                climateQueryFromConfig(draft_.climate);
            if (climateField_->sample(
                    debugSampleXZ_[0], debugSampleXZ_[1], query, sample) &&
                sample.valid) {
                ImGui::Text(
                    "T %.1f C  Mean %.1f C  Precip %.0f mm/yr (%.2f mm/h)  RH %.0f%%",
                    sample.temperatureC, sample.meanTemperatureC,
                    sample.precipitationMmPerYear,
                    sample.precipitationMmPerHour,
                    sample.relativeHumidity * 100.0f);
                ImGui::Text(
                    "Wind %.1f m/s (gust %.1f) dir %.0f deg  exposure %.2f  solar %.2f",
                    sample.windSpeedMps, sample.windGustMps,
                    sample.windDirectionDeg, sample.windExposure,
                    sample.solarExposure);
                ImGui::Text(
                    "Moisture %.2f  soil %.2f  wetness %.2f  cloud %.2f  rain shadow %.2f",
                    sample.moistureAvailability, sample.soilMoisture,
                    sample.surfaceWetness, sample.cloudCoverage,
                    sample.rainShadow);
                ImGui::Text(
                    "Snow prob %.2f  snowline %.0f m  accumulation %.2f m  coverage %.2f  melt %.2f",
                    sample.snowProbability, sample.snowlineElevationMeters,
                    sample.snowAccumulationMeters, sample.snowCoverage,
                    sample.snowMeltRate);
                ImGui::Text(
                    "Runoff rain %.2f  snowmelt %.2f  seasonal vegetation %.2f",
                    sample.rainfallRunoff, sample.snowmeltRunoff,
                    sample.seasonalVegetationFactor);
            }
        }
        if (climateField_ && climateField_->valid()) {
            ImGui::TextDisabled(
                "Applied field: %zu cells, %.0f m grid, mean %.1f C / %.0f mm/yr, "
                "rain shadow %.2f, snowline %.0f m, %zu B",
                climateField_->cellCount(), climateField_->cellStepMeters(),
                climateField_->meanTemperatureC(),
                climateField_->meanPrecipitationMmPerYear(),
                climateField_->meanRainShadow(),
                climateField_->meanSnowlineMeters(),
                climateField_->memoryBytes());
        }
        if (changed) climateDebugMapDirty_ = true;
    }
}

void OpenWorldTerrainWidget::refreshErosionDebugMap() {
    erosionDebugMap_.clear();
    erosionDebugField_ = erosionField_.get();
    erosionDebugChannelLast_ = erosionDebugChannel_;
    erosionDebugMapDirty_ = false;
    if (!erosionField_ || !erosionField_->valid()) return;
    const BoundingBox& bounds = erosionField_->bounds();
    const glm::vec3 mn = bounds.getMin();
    const glm::vec3 mx = bounds.getMax();
    if (!(mx.x > mn.x) || !(mx.z > mn.z)) return;
    const int resolution = std::clamp(erosionDebugResolution_, 8, 96);
    erosionDebugMap_.assign(
        static_cast<std::size_t>(resolution) *
            static_cast<std::size_t>(resolution),
        packRgb(24, 24, 24));
    const float cellStep = erosionField_->cellStepMeters();
    const ErosionConfig& cfg = erosionField_->config();
    for (int row = 0; row < resolution; ++row) {
        const float z = mn.z + (mx.z - mn.z) *
            (static_cast<float>(row) + 0.5f) /
            static_cast<float>(resolution);
        for (int col = 0; col < resolution; ++col) {
            const float x = mn.x + (mx.x - mn.x) *
                (static_cast<float>(col) + 0.5f) /
                static_cast<float>(resolution);
            ErosionSample sample;
            std::uint32_t rgb = packRgb(24, 24, 24);
            const bool inside = !cfg.regionBoundsEnabled ||
                (x >= cfg.regionMinX && x <= cfg.regionMaxX &&
                 z >= cfg.regionMinZ && z <= cfg.regionMaxZ);
            if (erosionField_->sample(x, z, sample) && sample.valid) {
                switch (erosionDebugChannel_) {
                    case 0:
                        rgb = heatColor(std::clamp(
                            (sample.initialHeightMeters + 64.0f) / 768.0f,
                            0.0f, 1.0f));
                        break;
                    case 1:
                        rgb = heatColor(std::clamp(
                            (sample.finalHeightMeters + 64.0f) / 768.0f,
                            0.0f, 1.0f));
                        break;
                    case 2:
                        rgb = heatColor(std::clamp(
                            sample.erosionDepthMeters /
                                std::max(cfg.maxErosionDepthMeters, 0.1f) *
                                2.0f,
                            0.0f, 1.0f));
                        break;
                    case 3:
                        rgb = heatColor(std::clamp(
                            sample.depositionHeightMeters /
                                std::max(cfg.maxDepositionHeightMeters, 0.1f) *
                                2.5f,
                            0.0f, 1.0f));
                        break;
                    case 4:
                        rgb = heatColor(std::clamp(
                            sample.hydraulicErosionMeters /
                                std::max(cfg.maxErosionDepthMeters, 0.1f) *
                                2.5f,
                            0.0f, 1.0f));
                        break;
                    case 5:
                        rgb = heatColor(std::clamp(
                            sample.thermalErosionMeters /
                                std::max(cfg.maxErosionDepthMeters, 0.1f) *
                                2.5f,
                            0.0f, 1.0f));
                        break;
                    case 6:
                        rgb = heatColor(std::clamp(
                            sample.sedimentTransportPotential * 4.0f, 0.0f,
                            1.0f));
                        break;
                    case 7:
                        rgb = heatColor(std::clamp(
                            sample.sedimentDeposited * 3.0f, 0.0f, 1.0f));
                        break;
                    case 8:
                        rgb = heatColor(std::clamp(
                            sample.geologicalResistance, 0.0f, 1.0f));
                        break;
                    case 9: {
                        const float hue =
                            static_cast<float>(sample.geologicalLayerId & 15u) /
                            16.0f;
                        rgb = packRgb(
                            static_cast<std::uint8_t>(
                                (0.5f + 0.5f * std::cos(6.283f * hue)) * 255.0f),
                            static_cast<std::uint8_t>(
                                (0.5f + 0.5f * std::cos(6.283f * (hue + 0.33f))) *
                                255.0f),
                            static_cast<std::uint8_t>(
                                (0.5f + 0.5f * std::cos(6.283f * (hue + 0.67f))) *
                                255.0f));
                        break;
                    }
                    case 10:
                        rgb = heatColor(std::clamp(
                            sample.riverIncisionMeters * 3.0f, 0.0f, 1.0f));
                        break;
                    case 11:
                        rgb = heatColor(std::clamp(
                            sample.alluvialDepositMeters * 3.0f, 0.0f, 1.0f));
                        break;
                    case 12: {
                        const float delta = sample.deltaHeightMeters;
                        if (delta < -1.0e-4f) {
                            rgb = packRgb(
                                static_cast<std::uint8_t>(
                                    std::clamp(1.0f + delta * 0.8f, 0.0f, 1.0f) *
                                    90.0f),
                                static_cast<std::uint8_t>(
                                    std::clamp(-delta * 4.0f, 0.0f, 1.0f) *
                                    190.0f + 30.0f),
                                40);
                        } else if (delta > 1.0e-4f) {
                            rgb = packRgb(
                                70,
                                static_cast<std::uint8_t>(
                                    std::clamp(1.0f + delta * 0.7f, 0.0f, 1.0f) *
                                    80.0f),
                                static_cast<std::uint8_t>(
                                    std::clamp(delta * 4.0f, 0.0f, 1.0f) *
                                    210.0f + 30.0f));
                        } else {
                            rgb = packRgb(28, 34, 38);
                        }
                        break;
                    }
                    case 13:
                    default: {
                        const int gc = static_cast<int>(
                            std::floor((x - mn.x) / std::max(cellStep, 1.0f)));
                        const int gr = static_cast<int>(
                            std::floor((z - mn.z) / std::max(cellStep, 1.0f)));
                        const bool checker = ((gc + gr) & 1) == 0;
                        if (!inside) {
                            rgb = checker ? packRgb(20, 20, 30)
                                          : packRgb(28, 28, 40);
                        } else {
                            rgb = checker ? packRgb(42, 76, 68)
                                          : packRgb(52, 92, 80);
                        }
                        break;
                    }
                }
                if (!inside) {
                    const std::uint32_t r = (rgb >> 16u) & 0xffu;
                    const std::uint32_t g = (rgb >> 8u) & 0xffu;
                    const std::uint32_t b = rgb & 0xffu;
                    rgb = packRgb(static_cast<std::uint8_t>(r * 0.45f),
                                  static_cast<std::uint8_t>(g * 0.45f),
                                  static_cast<std::uint8_t>(b * 0.45f));
                }
            }
            erosionDebugMap_[static_cast<std::size_t>(row) *
                                 static_cast<std::size_t>(resolution) +
                             static_cast<std::size_t>(col)] = rgb;
        }
    }
}

void OpenWorldTerrainWidget::drawErosionControls(bool& changed) {
    ErosionConfig& erosion = draft_.erosion;
    if (ImGui::CollapsingHeader("Landscape Evolution and Geological Erosion (Phase 6)")) {
        ImGui::TextWrapped(
            "Deterministic CPU landscape evolution over the selected terrain "
            "and derived hydrology: hydraulic incision, thermal talus/slope "
            "relaxation, geological weathering/resistance, sediment transport, "
            "deposition and alluvial/basin accumulation. Original terrain is "
            "preserved separately; simulation runs during Apply/Regenerate and "
            "never per frame. Procedural approximations, not calibrated "
            "geological-time simulation.");
        changed |= ImGuiComponents::CheckboxField(
            "Enable Landscape Evolution", &erosion.enabled,
            "Run the Phase 6 landscape-evolution field and baked evolved terrain "
            "wrapper before final hydrology/vegetation/water/forest.");
        changed |= ImGuiComponents::CheckboxField(
            "Hydraulic Erosion", &erosion.hydraulicErosion,
            "River/channel incision and hillslope detachment from existing "
            "hydrology flow accumulation.");
        changed |= ImGuiComponents::CheckboxField(
            "Thermal Erosion", &erosion.thermalErosion,
            "Slope-threshold talus redistribution and hillslope relaxation.");
        changed |= ImGuiComponents::CheckboxField(
            "Geological Weathering", &erosion.geologicalWeathering,
            "Weathering/loose-material removal modulated by rock exposure and "
            "resistance.");
        changed |= ImGuiComponents::CheckboxField(
            "Multi-Scale Processing", &erosion.multiScale,
            "Adds coarse-neighbour thermal scale alongside fine detail.");
        changed |= ImGuiComponents::CheckboxField(
            "Recalculate Hydrology After Erosion",
            &erosion.recalculateHydrology,
            "Build final hydrology on evolved terrain; off reuses the "
            "pre-erosion hydrology network.");
        changed |= ImGuiComponents::SliderFloatField(
            "Erosion Intensity", &erosion.erosionIntensity, 0.0f, 3.0f,
            "%.2f", "Overall erosion/deposition multiplier.");
        changed |= ImGuiComponents::SliderFloatField(
            "Simulation Scale", &erosion.simulationScale, 0.05f, 4.0f,
            "%.2f", "Overall numerical simulation scale.");
        changed |= ImGuiComponents::SliderFloatField(
            "Hydraulic Strength", &erosion.hydraulicStrength, 0.0f, 3.0f,
            "%.2f", "River incision / hillslope hydraulic rate.");
        changed |= ImGuiComponents::SliderFloatField(
            "Thermal Strength", &erosion.thermalStrength, 0.0f, 3.0f,
            "%.2f", "Talus redistribution / thermal slope relaxation rate.");
        changed |= ImGuiComponents::SliderFloatField(
            "Weathering Strength", &erosion.weatheringStrength, 0.0f, 3.0f,
            "%.2f", "Geological weathering rate.");
        changed |= ImGuiComponents::SliderFloatField(
            "Sediment Transport Capacity",
            &erosion.sedimentTransportCapacity, 0.0f, 3.0f, "%.2f",
            "Downstream sediment carrying capacity proxy.");
        changed |= ImGuiComponents::SliderFloatField(
            "Deposition Strength", &erosion.depositionStrength, 0.0f, 2.0f,
            "%.2f", "Sediment settling when supply exceeds capacity.");
        changed |= ImGuiComponents::SliderFloatField(
            "Geological Resistance", &erosion.geologicalResistance, 0.0f,
            1.0f, "%.2f",
            "Strength of rock hardness/formation resistance modulation.");
        changed |= ImGuiComponents::SliderFloatField(
            "Slope Stability Threshold", &erosion.slopeStabilityThreshold,
            0.10f, 2.0f, "%.2f",
            "Rise/run slope above which thermal transfer begins.");
        changed |= ImGuiComponents::SliderFloatField(
            "Max Erosion Depth (m)", &erosion.maxErosionDepthMeters, 0.0f,
            40.0f, "%.1f m", "Per-cell cumulative erosion cap.");
        changed |= ImGuiComponents::SliderFloatField(
            "Max Deposition Height (m)", &erosion.maxDepositionHeightMeters,
            0.0f, 40.0f, "%.1f m", "Per-cell cumulative deposition cap.");
        changed |= ImGuiComponents::SliderFloatField(
            "Simulation Resolution (m)", &erosion.resolutionMeters, 16.0f,
            256.0f, "%.0f m", "World-space erosion grid step.");
        changed |= ImGuiComponents::SliderIntField(
            "Iterations", &erosion.iterations, 1, 64, "%d",
            "Deterministic simulation iterations during Open World build.");
        changed |= ImGuiComponents::CheckboxField(
            "Limit to Regional Bounds", &erosion.regionBoundsEnabled,
            "Only evolve cells inside the world XZ rectangle below.");
        if (erosion.regionBoundsEnabled) {
            changed |= ImGuiComponents::SliderFloatField(
                "Region Min X", &erosion.regionMinX, -4096.0f, 4096.0f,
                "%.0f m", "Region minimum X (world metres).");
            changed |= ImGuiComponents::SliderFloatField(
                "Region Max X", &erosion.regionMaxX, -4096.0f, 4096.0f,
                "%.0f m", "Region maximum X (world metres).");
            changed |= ImGuiComponents::SliderFloatField(
                "Region Min Z", &erosion.regionMinZ, -4096.0f, 4096.0f,
                "%.0f m", "Region minimum Z (world metres).");
            changed |= ImGuiComponents::SliderFloatField(
                "Region Max Z", &erosion.regionMaxZ, -4096.0f, 4096.0f,
                "%.0f m", "Region maximum Z (world metres).");
        }
        ImGui::TextDisabled(
            "Original terrain is never destroyed: disabling erosion and "
            "regenerating restores the original generator/geological surface.");

        ImGui::Separator();
        ImGui::TextWrapped("Erosion diagnostics and debug preview");
        const char* channelNames[] = {
            "Original Terrain Elevation", "Evolved Terrain Elevation",
            "Erosion Depth", "Deposition Height",
            "Hydraulic Erosion Influence", "Thermal Erosion Influence",
            "Sediment Transport", "Sediment Accumulation",
            "Geological Resistance", "Exposed Geological Layers",
            "River Incision", "Alluvial Deposits",
            "Terrain Change (iterations)", "Resolution and Active Region"};
        const int channelCount = 14;
        int channel = erosionDebugChannel_;
        if (ImGuiComponents::ComboField(
                "Erosion Debug Channel", &channel, channelNames, channelCount,
                "Select the diagnostic landscape-evolution map.")) {
            erosionDebugChannel_ = channel;
            erosionDebugMapDirty_ = true;
        }
        if (ImGuiComponents::SliderIntField(
                "Erosion Debug Map Resolution", &erosionDebugResolution_, 16,
                96, "%d", "Preview map resolution in cells.")) {
            erosionDebugMapDirty_ = true;
        }
        if (ImGuiComponents::ButtonField(
                "Refresh Erosion Debug Map", ImVec2(0.0f, 0.0f),
                "Resample the applied erosion field.")) {
            erosionDebugMapDirty_ = true;
        }
        if (!erosionField_ || !erosionField_->valid()) {
            ImGui::TextDisabled(
                "No applied erosion field. Enable landscape evolution and "
                "press Apply / Regenerate Terrain.");
            if (erosionDebugMapDirty_ ||
                erosionDebugField_ != erosionField_.get())
                refreshErosionDebugMap();
        } else {
            if (erosionDebugMapDirty_ ||
                erosionDebugField_ != erosionField_.get() ||
                erosionDebugChannelLast_ != erosionDebugChannel_ ||
                static_cast<int>(erosionDebugMap_.size()) !=
                    std::clamp(erosionDebugResolution_, 16, 96) *
                        std::clamp(erosionDebugResolution_, 16, 96)) {
                refreshErosionDebugMap();
            }
            if (!erosionDebugMap_.empty()) {
                const int resolution =
                    std::clamp(erosionDebugResolution_, 16, 96);
                const float cell = 120.0f /
                    static_cast<float>(resolution);
                const float mapSize = cell * resolution;
                ImDrawList* draw = ImGui::GetWindowDrawList();
                const ImVec2 origin = ImGui::GetCursorScreenPos();
                for (int row = 0; row < resolution; ++row) {
                    for (int col = 0; col < resolution; ++col) {
                        const std::uint32_t rgb = erosionDebugMap_[
                            static_cast<std::size_t>(row) *
                                static_cast<std::size_t>(resolution) +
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
                ImGui::Dummy(ImVec2(mapSize, mapSize));
                ImGui::TextDisabled(
                    "Map %dx%d: columns = X min->max, rows = Z min->max. "
                    "Change map: red = eroded, blue = deposited; mode 14 shows "
                    "grid cells/active region.",
                    resolution, resolution);
            }
        }
        if (erosionField_ && erosionField_->valid()) {
            ImGui::Text(
                "Applied: %zu cells @ %.0f m, %d iterations, %.1f ms, %zu changed cells",
                erosionField_->cellCount(),
                erosionField_->cellStepMeters(),
                erosionField_->iterationsCompleted(),
                erosionField_->simulationMs(),
                erosionField_->changedCellCount());
            ImGui::Text(
                "Volumes: %.1f m^3 eroded / %.1f m^3 deposited / %.1f m^3 exported; "
                "accounting error %.2e",
                erosionField_->totalErodedVolumeMeters3(),
                erosionField_->totalDepositedVolumeMeters3(),
                erosionField_->exportedSedimentVolumeMeters3(),
                erosionField_->sedimentAccountingError());
            ImGui::Text(
                "Memory: field %.1f KiB, stats/readouts bilinear; erosion field %zu B",
                static_cast<double>(erosionField_->memoryBytes()) / 1024.0,
                erosionField_->memoryBytes());
        }
        ImGui::Text("World X / Z erosion sample");
        ImGui::SetNextItemWidth(120.0f);
        ImGui::InputFloat("Erosion Sample X", &debugSampleXZ_[0], 16.0f,
                          64.0f, "%.1f");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(120.0f);
        ImGui::InputFloat("Erosion Sample Z", &debugSampleXZ_[1], 16.0f,
                          64.0f, "%.1f");
        if (erosionField_ && erosionField_->valid()) {
            ErosionSample sample;
            if (erosionField_->sample(
                    debugSampleXZ_[0], debugSampleXZ_[1], sample) &&
                sample.valid) {
                ImGui::Text(
                    "Height: initial %.2f m -> final %.2f m (delta %.2f m)",
                    sample.initialHeightMeters, sample.finalHeightMeters,
                    sample.deltaHeightMeters);
                ImGui::Text(
                    "Erosion %.2f m (hydraulic %.2f, thermal %.2f, weathering %.2f)  "
                    "Deposition %.2f m",
                    sample.erosionDepthMeters,
                    sample.hydraulicErosionMeters,
                    sample.thermalErosionMeters,
                    sample.weatheringMeters,
                    sample.depositionHeightMeters);
                ImGui::Text(
                    "River incision %.2f m  alluvial %.2f m  thermal deposit %.2f m  "
                    "sediment flux %.2f m",
                    sample.riverIncisionMeters,
                    sample.alluvialDepositMeters,
                    sample.thermalDepositionMeters,
                    sample.sedimentTransportPotential);
                ImGui::Text(
                    "Resistance %.2f  layer %u  exposed rock %.2f  soil %.2f m  "
                    "slope %.2f -> %.2f",
                    sample.geologicalResistance,
                    static_cast<unsigned>(sample.geologicalLayerId),
                    sample.rockExposure, sample.soilDepthMeters,
                    sample.initialSlope, sample.slope);
            }
        }
        if (changed) erosionDebugMapDirty_ = true;
    }
}

void OpenWorldTerrainWidget::refreshEcosystemDebugMap() {
    ecosystemDebugMap_.clear();
    ecosystemDebugField_ = ecosystemField_.get();
    ecosystemDebugChannelLast_ = ecosystemDebugChannel_;
    ecosystemDebugProfileLast_ = ecosystemDebugProfile_;
    ecosystemDebugMapDirty_ = false;
    if (!ecosystemField_ || !ecosystemField_->valid()) return;
    const BoundingBox& bounds = ecosystemField_->bounds();
    const glm::vec3 mn = bounds.getMin();
    const glm::vec3 mx = bounds.getMax();
    if (!(mx.x > mn.x) || !(mx.z > mn.z)) return;
    const int resolution = std::clamp(ecosystemDebugResolution_, 8, 96);
    ecosystemDebugMap_.assign(
        static_cast<std::size_t>(resolution) *
            static_cast<std::size_t>(resolution),
        packRgb(24, 24, 24));
    ClimateQueryState query = ecosystemField_->baseQuery();
    query.seasonPosition = draft_.climate.seasonPosition();
    query.weatherState = draft_.climate.weatherState;
    query.temperatureOffsetC = 0.0f;
    query.precipitationIntensity = 1.0f;
    static const std::array<std::uint32_t, kEcosystemBiomeCount> biomeColors{{
        packRgb(196, 158, 88), packRgb(72, 148, 78), packRgb(42, 98, 78),
        packRgb(150, 168, 186), packRgb(186, 196, 88),
        packRgb(150, 126, 74), packRgb(54, 150, 176),
        packRgb(64, 118, 150), packRgb(198, 132, 76)}};
    const std::size_t profileCount =
        ecosystemField_->profiles().empty()
            ? 0
            : std::min<std::size_t>(ecosystemField_->profiles().size(), 32u);
    const int profileChoice = profileCount > 0
        ? std::clamp(ecosystemDebugProfile_, 0,
                     static_cast<int>(profileCount) - 1)
        : 0;
    for (int row = 0; row < resolution; ++row) {
        const float z = mn.z + (mx.z - mn.z) *
            (static_cast<float>(row) + 0.5f) /
            static_cast<float>(resolution);
        for (int col = 0; col < resolution; ++col) {
            const float x = mn.x + (mx.x - mn.x) *
                (static_cast<float>(col) + 0.5f) /
                static_cast<float>(resolution);
            EcosystemSample sample;
            std::uint32_t rgb = packRgb(24, 24, 24);
            if (ecosystemField_->sample(x, z, query, sample) &&
                sample.valid) {
                switch (static_cast<EcosystemDebugChannel>(
                    ecosystemDebugChannel_)) {
                    case EcosystemDebugChannel::SpeciesSuitability: {
                        if (profileCount > 0) {
                            EcosystemSpeciesSample ss;
                            if (ecosystemField_->sampleSpecies(
                                    x, z, static_cast<std::size_t>(profileChoice),
                                    query, ss) && ss.valid) {
                                rgb = heatColor(ss.nicheSuitability);
                            }
                        } else {
                            rgb = heatColor(sample.dominantSpeciesSuitability);
                        }
                        break;
                    }
                    case EcosystemDebugChannel::BiomeComposition: {
                        float r = 0.0f, g = 0.0f, b = 0.0f;
                        for (std::size_t i = 0; i < kEcosystemBiomeCount; ++i) {
                            const float w = sample.biomeWeights[i];
                            r += w * ((biomeColors[i] >> 16u) & 0xffu);
                            g += w * ((biomeColors[i] >> 8u) & 0xffu);
                            b += w * (biomeColors[i] & 0xffu);
                        }
                        rgb = packRgb(
                            static_cast<std::uint8_t>(std::clamp(r, 0.0f, 255.0f)),
                            static_cast<std::uint8_t>(std::clamp(g, 0.0f, 255.0f)),
                            static_cast<std::uint8_t>(std::clamp(b, 0.0f, 255.0f)));
                        break;
                    }
                    case EcosystemDebugChannel::SpeciesDensity: {
                        if (profileCount > 0) {
                            EcosystemSpeciesSample ss;
                            if (ecosystemField_->sampleSpecies(
                                    x, z, static_cast<std::size_t>(profileChoice),
                                    query, ss) && ss.valid) {
                                rgb = heatColor(ss.density);
                            }
                        }
                        break;
                    }
                    case EcosystemDebugChannel::CanopyCoverage:
                        rgb = heatColor(sample.canopyCoverage); break;
                    case EcosystemDebugChannel::CompetitionPressure:
                        rgb = heatColor(sample.competitionPressure); break;
                    case EcosystemDebugChannel::SoilRootInfluence:
                        rgb = packRgb(
                            static_cast<std::uint8_t>(sample.rootCohesion * 255.0f),
                            static_cast<std::uint8_t>(sample.organicSoil * 255.0f),
                            static_cast<std::uint8_t>(sample.runoffReduction * 255.0f));
                        break;
                    case EcosystemDebugChannel::SuccessionStage:
                        rgb = heatColor(std::clamp(sample.successionProgress / 5.0f,
                                                   0.0f, 1.0f));
                        break;
                    case EcosystemDebugChannel::DisturbanceHistory:
                        rgb = heatColor(sample.disturbanceHistory); break;
                    case EcosystemDebugChannel::ForestFloor:
                        rgb = packRgb(
                            static_cast<std::uint8_t>(sample.leafLitterCoverage * 255.0f),
                            static_cast<std::uint8_t>(
                                std::max(sample.mossCoverage, sample.fernCoverage) * 255.0f),
                            static_cast<std::uint8_t>(sample.deadwoodCoverage * 255.0f));
                        break;
                    case EcosystemDebugChannel::GroundCover:
                        rgb = packRgb(
                            static_cast<std::uint8_t>(sample.shrubCoverage * 255.0f),
                            static_cast<std::uint8_t>(sample.grassCoverage * 255.0f),
                            static_cast<std::uint8_t>(sample.groundCoverage * 255.0f));
                        break;
                    case EcosystemDebugChannel::SeasonalResponse:
                        rgb = packRgb(
                            static_cast<std::uint8_t>(
                                std::clamp(sample.seasonalGroundFactor, 0.0f, 1.0f) * 255.0f),
                            static_cast<std::uint8_t>(
                                std::clamp(1.0f - sample.droughtStress, 0.0f, 1.0f) * 255.0f),
                            static_cast<std::uint8_t>(
                                std::clamp(1.0f - sample.deciduousLeafLoss, 0.0f, 1.0f) *
                                255.0f));
                        break;
                    case EcosystemDebugChannel::SpeciesRichness:
                    default:
                        rgb = heatColor(sample.speciesDiversity);
                        break;
                }
            }
            ecosystemDebugMap_[static_cast<std::size_t>(row) *
                                   static_cast<std::size_t>(resolution) +
                               static_cast<std::size_t>(col)] = rgb;
        }
    }
}

void OpenWorldTerrainWidget::refreshEcologicalDebugMap() {
    ecologicalDebugMap_.clear();
    ecologicalDebugWorld_ = nullptr;
    ecologicalDebugChannelLast_ = ecologicalDebugChannel_;
    ecologicalDebugResolutionLast_ = ecologicalDebugResolution_;
    ecologicalDebugMapDirty_ = false;
    if (!ecologicalWorld_ || !ecologicalWorld_->valid()) return;
    const auto channel = static_cast<EcologicalDebugChannel>(
        std::clamp(ecologicalDebugChannel_, 0,
                   static_cast<int>(kEcologicalDebugChannelCount) - 1));
    if (EcologicalDebugMap::render(*ecologicalWorld_, channel,
                                   ecologicalDebugResolution_,
                                   ecologicalDebugMap_)) {
        ecologicalDebugWorld_ = ecologicalWorld_.get();
    }
}

void OpenWorldTerrainWidget::drawEcologicalControls(bool& changed) {
    if (!ImGui::CollapsingHeader(
            "Persistent Living Worlds and Long-Term Ecological Evolution (Phase 14)"))
        return;
    EcologicalEvolutionConfig& eco = draft_.ecologicalEvolution;
    ImGui::TextWrapped(
        "Persistent CPU ecological state independent of rendering: individual "
        "trees/shrubs and aggregated grass/ground cohorts grow, compete, "
        "reproduce, die, decompose and recycle nutrients with deterministic "
        "climate/disturbance response, hierarchical LOD transitions, "
        "checkpoints and stable render snapshots consumed by existing tree/"
        "grass placement. No new renderer or GPU resource.");
    changed |= ImGuiComponents::CheckboxField(
        "Enable Ecological Evolution", &eco.enabled,
        "Run Phase 14 after final environment/climate/hydrology/ecosystem "
        "fields and before tree/grass placement; default off preserves exact "
        "legacy behavior.");
    if (!eco.enabled) {
        if (changed) ecologicalDebugMapDirty_ = true;
        return;
    }
    const auto& profiles = defaultEcosystemSpeciesProfiles();
    std::vector<const char*> presetNames;
    for (int i = 0; i < kEcosystemPresetCount; ++i)
        presetNames.push_back(kEcosystemPresetNames[i]);
    int presetIndex = std::clamp(static_cast<int>(eco.preset), 0,
                                 kEcosystemPresetCount - 1);
    if (ImGui::Combo("Ecological Preset", &presetIndex,
                     presetNames.data(), kEcosystemPresetCount)) {
        eco.preset = static_cast<EcosystemPreset>(presetIndex);
        changed = true;
    }
    const char* conditionNames[] = {
        "Bare Ground", "Pioneer Grassland", "Shrubland",
        "Young Woodland", "Mature Forest", "Disturbed Forest"};
    int condition = std::clamp(static_cast<int>(eco.initialCondition), 0, 5);
    if (ImGui::Combo("Initial Ecological Condition", &condition,
                     conditionNames, 6)) {
        eco.initialCondition = static_cast<EcologicalInitialCondition>(
            condition);
        changed = true;
    }
    float simYears = eco.simulationYears;
    if (ImGuiComponents::SliderFloatField(
            "Ecological Simulation Time (years)", &simYears, 1.0f, 2000.0f,
            "%.0f yr", "Accelerated long-term simulation span; bounded "
                       "effective time steps avoid per-frame simulation.")) {
        eco.simulationYears = simYears;
        changed = true;
    }
    float simStep = static_cast<float>(eco.timeStepYears);
    if (ImGuiComponents::SliderFloatField(
            "Ecological Time Step (years)", &simStep, 0.0027f, 100.0f, "%.4f",
            "Requested interval (~1 day to decades); automatically enlarged "
            "when maxSteps would be exceeded.")) {
        eco.timeStepYears = simStep;
        changed = true;
    }
    changed |= ImGuiComponents::SliderIntField(
        "Ecological Max Steps", &eco.maxSteps, 1, 32, "%d",
        "Hard bound on deterministic ecological updates.");
    changed |= ImGuiComponents::SliderFloatField(
        "Ecological Resolution (m)", &eco.resolutionMeters, 8.0f, 256.0f,
        "%.0f m", "Cached environmental/aggregate grid resolution.");
    changed |= ImGuiComponents::SliderFloatField(
        "Ecological Simulation Speed", &eco.simulationSpeed, 0.1f, 4.0f,
        "%.2f", "Process-rate acceleration multiplier within each time step.");
    changed |= ImGuiComponents::SliderFloatField(
        "Ecological Growth Rate", &eco.growthRate, 0.1f, 4.0f, "%.2f",
        "Environmental growth multiplier.");
    changed |= ImGuiComponents::SliderFloatField(
        "Ecological Regeneration Intensity", &eco.regenerationIntensity, 0.0f,
        4.0f, "%.2f", "Seed production/germination/establishment scale.");
    changed |= ImGuiComponents::SliderFloatField(
        "Ecological Environmental Stress", &eco.environmentalStress, 0.0f,
        3.0f, "%.2f", "Drought/heat/cold/flood/competition stress multiplier.");
    changed |= ImGuiComponents::SliderFloatField(
        "Ecological Population Density", &eco.populationDensity, 0.1f, 3.0f,
        "%.2f", "Initial organism/cohort density multiplier.");
    changed |= ImGuiComponents::SliderFloatField(
        "Ecological Disturbance Intensity", &eco.disturbanceIntensity, 0.0f,
        1.0f, "%.2f", "Fire/windthrow/drought/mortality disturbance magnitude.");
    changed |= ImGuiComponents::CheckboxField(
        "Automatic Disturbance Event", &eco.autoDisturbance,
        "Schedule one deterministic disturbance event inside the simulation; "
        "explicit tests/tools can also apply events through the shared API.");
    const char* disturbanceNames[] = {
        "None", "Mortality", "Windthrow", "Drought", "Fire"};
    int disturbance = std::clamp(static_cast<int>(eco.disturbanceType), 0, 4);
    if (ImGui::Combo("Ecological Disturbance Type", &disturbance,
                     disturbanceNames, 5)) {
        eco.disturbanceType =
            static_cast<EcosystemDisturbanceType>(disturbance);
        changed = true;
    }
    changed |= ImGuiComponents::CheckboxField(
        "Ecological Fire Enabled", &eco.fireEnabled,
        "Allow the fire disturbance type (simple mortality/regeneration "
        "event, not wildfire propagation).");
    changed |= ImGuiComponents::SliderFloatField(
        "Ecological Decomposition Rate", &eco.decompositionRate, 0.0f, 4.0f,
        "%.2f", "Litter/deadwood decomposition and nutrient release rate.");
    changed |= ImGuiComponents::SliderFloatField(
        "Ecological Climate Response", &eco.climateResponse, 0.0f, 2.0f,
        "%.2f", "Seasonal/climate stress response strength.");
    changed |= ImGuiComponents::CheckboxField(
        "Recycle Nutrients", &eco.recycleNutrients,
        "Feed decomposed litter/deadwood into bounded soil nutrient pools "
        "used by subsequent growth.");
    changed |= ImGuiComponents::SliderFloatField(
        "Climate Temperature Shift (C)", &eco.climateTemperatureOffsetC,
        -10.0f, 10.0f, "%.1f C", "Static climate forcing offset for ecological "
                               "response/succession tests.");
    changed |= ImGuiComponents::SliderFloatField(
        "Climate Shift per Century (C)", &eco.climateTemperatureDriftCPerCentury,
        -5.0f, 5.0f, "%.2f C", "Gradual temperature drift accumulated over "
                              "simulation time.");
    changed |= ImGuiComponents::SliderFloatField(
        "Climate Precipitation Scale", &eco.climatePrecipitationScale, 0.2f,
        2.5f, "%.2f", "Precipitation multiplier.");
    changed |= ImGuiComponents::SliderFloatField(
        "Climate Moisture Scale", &eco.climateMoistureScale, 0.2f, 2.5f,
        "%.2f", "Soil moisture multiplier.");
    changed |= ImGuiComponents::CheckboxField(
        "Hierarchical Ecological Simulation", &eco.hierarchicalSimulation,
        "Detailed individuals near the focus, species cohorts at intermediate "
        "distance and statistical populations far away with property-preserving "
        "transitions.");
    if (eco.hierarchicalSimulation) {
        changed |= ImGuiComponents::SliderFloatField(
            "Detailed Focus Radius (m)", &eco.detailedRadiusMeters, 0.0f,
            4096.0f, "%.0f m", "Radius around focus simulated as individuals.");
        changed |= ImGuiComponents::SliderFloatField(
            "Cohort Radius (m)", &eco.cohortRadiusMeters, 0.0f, 8192.0f,
            "%.0f m", "Outer radius for cohort representation; beyond it "
                      "statistical population evolution is used.");
        changed |= ImGuiComponents::SliderFloatField(
            "Detail Focus Center X", &eco.detailCenterX, -4096.0f, 4096.0f,
            "%.0f m", "World X of the detailed near-camera focus region.");
        changed |= ImGuiComponents::SliderFloatField(
            "Detail Focus Center Z", &eco.detailCenterZ, -4096.0f, 4096.0f,
            "%.0f m", "World Z of the detailed near-camera focus region.");
    }
    if (ImGui::TreeNode("Selected Ecological Species")) {
        for (std::size_t i = 0; i < profiles.size() && i < 32u; ++i) {
            bool enabled = ((eco.enabledSpeciesMask >> i) & 1u) != 0u;
            if (ImGui::Checkbox(profiles[i].displayName.c_str(), &enabled)) {
                if (enabled)
                    eco.enabledSpeciesMask |=
                        (1u << static_cast<std::uint32_t>(i));
                else
                    eco.enabledSpeciesMask &=
                        ~(1u << static_cast<std::uint32_t>(i));
                changed = true;
            }
        }
        ImGui::TreePop();
    }

    ImGui::Separator();
    if (ecologicalWorld_ && ecologicalWorld_->valid()) {
        EcologicalWorld& world = *ecologicalWorld_;
        const EcologicalMetrics metrics = world.computeMetrics();
        ImGui::Text(
            "Applied: %.0f yr | %zu organisms | %zu cohorts | pop %zu | "
            "%.0f ms-equivalent %s",
            world.currentTimeYears(), world.organismCount(),
            world.cohortCount(), world.totalPopulation(),
            world.effectiveTimeStepYears(), world.paused() ? "paused" : "ready");
        ImGui::Text(
            "Biomass %.0f kg (C %.0f kg) | canopy %.2f | richness %.0f | "
            "diversity %.2f | stability %.2f",
            metrics.totalBiomassKg, metrics.totalCarbonKg,
            metrics.meanCanopyDensity, metrics.speciesRichness,
            metrics.shannonDiversity, metrics.stabilityIndicator);
        ImGui::Text(
            "Deadwood %.0f kg | litter %.0f kg | regeneration %.0f | "
            "mortality %.3f | structural %.2f",
            metrics.deadwoodAbundanceKg, metrics.litterAbundanceKg,
            metrics.regenerationDensity, metrics.mortalityRate,
            metrics.structuralComplexity);
        ImGui::Text("World ID %s | Region %s", world.worldId().c_str(),
                    world.regionId().c_str());
        if (ImGuiComponents::ButtonField(
                "Focus Detail Here", ImVec2(130.0f, 0.0f),
                "Move the hierarchical detailed focus to the inspection "
                "location with the current radii and refresh derived state.")) {
            world.setDetailFocus(glm::vec2(ecologicalSampleXZ_[0],
                                           ecologicalSampleXZ_[1]),
                                 eco.detailedRadiusMeters,
                                 eco.cohortRadiusMeters);
            ecologicalDebugMapDirty_ = true;
        }
        ImGui::SameLine();
        if (ImGuiComponents::ButtonField(
                "Reset Ecology", ImVec2(110.0f, 0.0f),
                "Restore the deterministic initial ecological state; Apply / "
                "Regenerate publishes a new renderer snapshot.")) {
            if (world.reset()) ecologicalDebugMapDirty_ = true;
        }
        if (ImGuiComponents::ButtonField(
                "Pause Ecology", ImVec2(110.0f, 0.0f),
                "Pause the persistent simulation owner.")) {
            world.pause();
        }
        ImGui::SameLine();
        if (ImGuiComponents::ButtonField(
                "Resume Ecology", ImVec2(110.0f, 0.0f),
                "Resume the persistent simulation owner.")) {
            world.resume();
        }
        ImGui::SameLine();
        if (ImGuiComponents::ButtonField(
                "Step Ecology", ImVec2(110.0f, 0.0f),
                "Advance one deterministic ecological step and refresh the "
                "inspection/debug preview. Apply / Regenerate Terrain publishes "
                "the updated snapshot to placement/renderers.")) {
            if (world.step())
                ecologicalDebugMapDirty_ = true;
        }
        if (world.paused()) ImGui::TextColored(ImVec4(1.0f, 0.78f, 0.25f, 1.0f),
                                               "Ecological simulation paused");
        changed |= ImGuiComponents::SliderFloatField(
            "Ecological Sample X", &ecologicalSampleXZ_[0], -4096.0f, 4096.0f,
            "%.0f m", "Inspection location X.");
        changed |= ImGuiComponents::SliderFloatField(
            "Ecological Sample Z", &ecologicalSampleXZ_[1], -4096.0f, 4096.0f,
            "%.0f m", "Inspection location Z.");
        EcologicalSample sample;
        if (world.sample(ecologicalSampleXZ_[0], ecologicalSampleXZ_[1],
                         sample) && sample.valid) {
            ImGui::Text(
                "Cell (%d,%d) %s | T %.1f C P %.0f mm moisture %.2f "
                "fertility %.2f light %.2f",
                sample.cellCol, sample.cellRow,
                ecologicalRepresentationName(
                    static_cast<EcologicalRepresentation>(
                        sample.representation)),
                sample.temperatureC, sample.precipitationMmPerYear,
                sample.moisture, sample.soilFertility,
                sample.understoryLight);
            ImGui::Text(
                "Biomass %.0f kg | canopy %.2f (%.1f m) | health %.2f stress "
                "%.2f | succession %.1f",
                sample.totalBiomassKg, sample.canopyCoverage,
                sample.canopyHeightMeters, sample.meanHealth,
                sample.meanStress, sample.successionProgress);
            ImGui::Text(
                "Seed bank %.3f | regeneration %.0f | mortality %.3f | "
                "deadwood %.1f kg litter %.1f kg | species %.0f",
                sample.seedBank, sample.regenerationDensity,
                sample.mortalityRate, sample.deadwoodKg, sample.litterKg,
                sample.speciesRichness);
            EcologicalOrganism organism;
            if (world.nearestOrganism(ecologicalSampleXZ_[0],
                                      ecologicalSampleXZ_[1], 24.0f,
                                      organism)) {
                const EcosystemSpeciesProfile* p =
                    world.profileAt(organism.speciesIndex);
                ImGui::Text(
                    "Nearest organism: %s | age %.1f yr | height %.1f m | "
                    "biomass %.1f kg | health %.2f stress %.2f%s",
                    p ? p->displayName.c_str() : "?",
                    organism.ageYears, organism.heightMeters,
                    organism.biomassKg, organism.health, organism.totalStress,
                    organism.dead ? " | DEAD" : "");
            }
        }
    } else {
        ImGui::TextDisabled(
            "No applied persistent ecological simulation. Enable it and press "
            "Apply / Regenerate Terrain.");
    }

    ImGui::Separator();
    const int channelCount =
        static_cast<int>(kEcologicalDebugChannelCount);
    std::vector<const char*> channelNames;
    for (int i = 0; i < channelCount; ++i)
        channelNames.push_back(ecologicalDebugChannelName(
            static_cast<EcologicalDebugChannel>(i)));
    int debugChannel = std::clamp(ecologicalDebugChannel_, 0,
                                  channelCount - 1);
    if (ImGui::Combo("Ecological Debug Channel", &debugChannel,
                     channelNames.data(), channelCount)) {
        ecologicalDebugChannel_ = debugChannel;
        ecologicalDebugMapDirty_ = true;
    }
    changed |= ImGuiComponents::SliderIntField(
        "Ecological Debug Resolution", &ecologicalDebugResolution_, 16, 96,
        "%d", "CPU diagnostic map resolution.");
    if (ecologicalDebugMapDirty_ ||
        ecologicalDebugWorld_ !=
            (ecologicalWorld_ ? ecologicalWorld_.get() : nullptr) ||
        ecologicalDebugChannelLast_ != ecologicalDebugChannel_ ||
        ecologicalDebugResolutionLast_ != ecologicalDebugResolution_) {
        refreshEcologicalDebugMap();
    }
    if (!ecologicalDebugMap_.empty()) {
        const int resolution = std::clamp(ecologicalDebugResolution_, 8, 96);
        const float cell = 120.0f / static_cast<float>(resolution);
        const float mapSize = cell * resolution;
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        for (int row = 0; row < resolution; ++row) {
            for (int col = 0; col < resolution; ++col) {
                const std::uint32_t rgba = ecologicalDebugMap_[
                    static_cast<std::size_t>(row) *
                        static_cast<std::size_t>(resolution) +
                    static_cast<std::size_t>(col)];
                const ImU32 color = IM_COL32(
                    static_cast<int>(rgba & 0xffu),
                    static_cast<int>((rgba >> 8u) & 0xffu),
                    static_cast<int>((rgba >> 16u) & 0xffu), 255);
                const ImVec2 a(origin.x + col * cell, origin.y + row * cell);
                draw->AddRectFilled(
                    a, ImVec2(a.x + cell + 0.5f, a.y + cell + 0.5f), color);
            }
        }
        draw->AddRect(origin, ImVec2(origin.x + mapSize, origin.y + mapSize),
                      IM_COL32(160, 170, 184, 255));
        ImGui::Dummy(ImVec2(mapSize, mapSize));
    }
    if (changed) ecologicalDebugMapDirty_ = true;
}

void OpenWorldTerrainWidget::refreshWildlifeDebugMap() {
    wildlifeDebugMap_.clear();
    wildlifeDebugWorld_ = nullptr;
    wildlifeDebugChannelLast_ = wildlifeDebugChannel_;
    wildlifeDebugResolutionLast_ = wildlifeDebugResolution_;
    wildlifeDebugMapDirty_ = false;
    if (!wildlifeWorld_ || !wildlifeWorld_->valid()) return;
    const auto channel = static_cast<WildlifeDebugChannel>(
        std::clamp(wildlifeDebugChannel_, 0,
                   static_cast<int>(kWildlifeDebugChannelCount) - 1));
    if (WildlifeDebugMap::render(*wildlifeWorld_, channel,
                                 wildlifeDebugResolution_,
                                 wildlifeDebugMap_)) {
        wildlifeDebugWorld_ = wildlifeWorld_.get();
    }
}

void OpenWorldTerrainWidget::refreshInsectDebugMap() {
    insectDebugMap_.clear();
    insectDebugWorld_ = nullptr;
    insectDebugChannelLast_ = insectDebugChannel_;
    insectDebugResolutionLast_ = insectDebugResolution_;
    insectDebugMapDirty_ = false;
    if (!insectEcologyWorld_ || !insectEcologyWorld_->valid()) return;
    const auto channel = static_cast<InsectDebugChannel>(
        std::clamp(insectDebugChannel_, 0,
                   static_cast<int>(kInsectDebugChannelCount) - 1));
    if (InsectDebugMap::render(*insectEcologyWorld_, channel,
                               insectDebugResolution_, insectDebugMap_)) {
        insectDebugWorld_ = insectEcologyWorld_.get();
    }
}

void OpenWorldTerrainWidget::drawWildlifeControls(bool& changed) {
    if (!ImGui::CollapsingHeader(
            "Persistent Wildlife and Animal Ecosystem (Phase 15)"))
        return;
    WildlifeConfig& wildlife = draft_.wildlife;
    ImGui::TextWrapped(
        "Persistent CPU wildlife simulation independent of rendering: "
        "data-driven species profiles, needs-driven deterministic behavior, "
        "terrain-aware navigation, social groups, predator-prey dynamics, "
        "bounded feeding/seed/nutrient ecological feedback, reproduction/"
        "regulation, migration and hierarchical region persistence. Renderers "
        "consume an immutable snapshot through the shared dynamic-SDF batcher.");
    changed |= ImGuiComponents::CheckboxField(
        "Enable Wildlife Ecosystem", &wildlife.enabled,
        "Run Phase 15 after the optional ecological world and before placement; "
        "default off preserves exact legacy behavior.");
    if (!wildlife.enabled) {
        if (changed) wildlifeDebugMapDirty_ = true;
        return;
    }
    changed |= ImGuiComponents::SliderFloatField(
        "Wildlife Initial Simulation (years)", &wildlife.initialSimulationYears,
        0.0f, 100.0f, "%.1f yr",
        "Deterministic warm-up years simulated before the snapshot is "
        "published.");
    changed |= ImGuiComponents::SliderFloatField(
        "Wildlife Simulation Speed", &wildlife.simulationSpeed, 0.05f, 16.0f,
        "%.2f", "Runtime accelerated observation multiplier.");
    changed |= ImGuiComponents::SliderFloatField(
        "Wildlife Runtime Time Scale", &wildlife.runtimeTimeScale, 0.0001f,
        5.0f, "%.4f",
        "Simulated years advanced per real second at speed 1.");
    changed |= ImGuiComponents::SliderFloatField(
        "Wildlife Population Density", &wildlife.populationDensity, 0.0f, 4.0f,
        "%.2f", "Initial population density multiplier.");
    changed |= ImGuiComponents::SliderIntField(
        "Wildlife Max Individuals", &wildlife.maxIndividuals, 16, 20000, "%d",
        "Hard bound on detailed individual animals.");
    changed |= ImGuiComponents::SliderIntField(
        "Wildlife Max Cohorts", &wildlife.maxCohorts, 16, 50000, "%d",
        "Hard bound on aggregate cohorts in distant/unloaded regions.");
    changed |= ImGuiComponents::SliderIntField(
        "Wildlife Max Groups", &wildlife.maxGroups, 4, 2000, "%d",
        "Hard bound on persistent social groups.");
    changed |= ImGuiComponents::CheckboxField(
        "Wildlife Movement Enabled", &wildlife.movementEnabled,
        "Terrain-aware movement and navigation; disable to hold positions for "
        "diagnostics.");
    changed |= ImGuiComponents::CheckboxField(
        "Wildlife Reproduction Enabled", &wildlife.reproductionEnabled,
        "Maturity, gestation, births, parental care and density regulation.");
    changed |= ImGuiComponents::CheckboxField(
        "Wildlife Predator/Prey Enabled", &wildlife.predatorPreyEnabled,
        "Detection, stalking, pursuit, escape, defense, kills and carcasses.");
    changed |= ImGuiComponents::CheckboxField(
        "Wildlife Migration Enabled", &wildlife.migrationEnabled,
        "Seasonal/resource/climate migration and dispersal routes.");
    changed |= ImGuiComponents::SliderFloatField(
        "Wildlife Perception Quality", &wildlife.perceptionQuality, 0.1f, 4.0f,
        "%.2f", "Scales vision/hearing/smell/group query ranges.");
    const char* renderQualityNames[] = {"Reduced", "Standard", "Full"};
    int renderQuality = std::clamp(wildlife.renderQuality, 0, 2);
    if (ImGui::Combo("Wildlife Render Quality", &renderQuality,
                     renderQualityNames, 3)) {
        wildlife.renderQuality = renderQuality;
        changed = true;
    }
    changed |= ImGuiComponents::SliderFloatField(
        "Wildlife Near LOD Distance (m)", &wildlife.nearLodDistanceMeters,
        5.0f, 4096.0f, "%.0f m",
        "Distance for full procedural pose and appendages.");
    changed |= ImGuiComponents::SliderFloatField(
        "Wildlife Far LOD Distance (m)", &wildlife.farLodDistanceMeters,
        5.0f, 16384.0f, "%.0f m",
        "Distance for simplified far-field body primitives.");
    changed |= ImGuiComponents::SliderIntField(
        "Wildlife Max Render Bodies", &wildlife.maxRenderBodies, 32, 2048,
        "%d", "Cap on shared dynamic-SDF body records per frame.");
    changed |= ImGuiComponents::SliderFloatField(
        "Wildlife Climate Response", &wildlife.climateResponse, 0.0f, 4.0f,
        "%.2f", "Temperature/snow/wind/flood stress response strength.");
    changed |= ImGuiComponents::SliderFloatField(
        "Wildlife Climate Temperature Shift (C)",
        &wildlife.climateTemperatureOffsetC, -25.0f, 25.0f, "%.1f C",
        "Applied climate forcing offset for wildlife needs/habitat.");
    changed |= ImGuiComponents::SliderFloatField(
        "Wildlife Climate Precipitation Scale",
        &wildlife.climatePrecipitationScale, 0.1f, 4.0f, "%.2f",
        "Applied precipitation multiplier.");
    changed |= ImGuiComponents::SliderFloatField(
        "Wildlife Climate Moisture Scale", &wildlife.climateMoistureScale,
        0.1f, 4.0f, "%.2f", "Applied moisture/water availability multiplier.");
    changed |= ImGuiComponents::SliderFloatField(
        "Wildlife Drought Stress", &wildlife.climateDroughtStress, 0.0f, 1.0f,
        "%.2f", "Extra water scarcity/habitat stress forcing.");
    changed |= ImGuiComponents::CheckboxField(
        "Hierarchical Wildlife Simulation", &wildlife.hierarchicalSimulation,
        "Detailed individuals near focus, aggregate cohorts at mid distance, "
        "statistical populations far away; conversions preserve counts/"
        "biomass/age distributions.");
    if (wildlife.hierarchicalSimulation) {
        changed |= ImGuiComponents::SliderFloatField(
            "Wildlife Detailed Radius (m)", &wildlife.detailedRadiusMeters,
            0.0f, 8192.0f, "%.0f m", "Detailed individual radius around focus.");
        changed |= ImGuiComponents::SliderFloatField(
            "Wildlife Cohort Radius (m)", &wildlife.cohortRadiusMeters, 0.0f,
            16384.0f, "%.0f m", "Aggregate cohort radius around focus.");
        changed |= ImGuiComponents::SliderFloatField(
            "Wildlife Detail Focus X", &wildlife.detailCenterX, -65536.0f,
            65536.0f, "%.0f m", "World X of the detailed focus center.");
        changed |= ImGuiComponents::SliderFloatField(
            "Wildlife Detail Focus Z", &wildlife.detailCenterZ, -65536.0f,
            65536.0f, "%.0f m", "World Z of the detailed focus center.");
    }
    if (ImGui::TreeNode("Selected Wildlife Species and Population Scales")) {
        const auto& profiles = defaultWildlifeSpeciesProfiles();
        for (std::size_t i = 0; i < profiles.size() && i < 32u; ++i) {
            bool enabled = ((wildlife.enabledSpeciesMask >> i) & 1u) != 0u;
            if (ImGui::Checkbox(profiles[i].commonName.c_str(), &enabled)) {
                if (enabled)
                    wildlife.enabledSpeciesMask |=
                        (1u << static_cast<std::uint32_t>(i));
                else
                    wildlife.enabledSpeciesMask &=
                        ~(1u << static_cast<std::uint32_t>(i));
                changed = true;
            }
            if (enabled) {
                ImGui::SameLine();
                ImGui::SetNextItemWidth(120.0f);
                if (ImGui::SliderFloat(
                        ("##scale" + std::to_string(i)).c_str(),
                        &wildlife.speciesPopulationScale[i], 0.0f, 5.0f,
                        "x%.2f")) {
                    changed = true;
                }
            }
        }
        ImGui::TreePop();
    }

    ImGui::Separator();
    if (wildlifeWorld_ && wildlifeWorld_->valid()) {
        WildlifeWorld& world = *wildlifeWorld_;
        const WildlifeMetrics metrics = world.computeMetrics();
        ImGui::Text(
            "Applied: %.2f yr | %zu individuals | %zu cohorts | pop %zu | "
            "%zu groups | %zu carcasses | step %.4f yr %s",
            world.currentTimeYears(), world.individualCount(),
            world.cohortCount(), world.totalPopulation(), world.groupCount(),
            world.carcassCount(), world.effectiveTimeStepYears(),
            world.paused() ? "paused" : "ready");
        ImGui::Text(
            "Biomass %.1f kg | health %.2f | energy %.2f | hunger %.2f | "
            "hydration %.2f | richness %.0f | diversity %.2f",
            metrics.totalBiomassKg, metrics.meanHealth, metrics.meanEnergy,
            metrics.meanHunger, metrics.meanHydration, metrics.speciesRichness,
            metrics.shannonDiversity);
        ImGui::Text(
            "Births %zu | deaths %zu (predation %zu, starvation %zu, "
            "dehydration %zu, age %zu, disease %zu) | matings %zu | "
            "migrations %zu",
            metrics.births, metrics.deaths, metrics.predationDeaths,
            metrics.starvationDeaths, metrics.dehydrationDeaths,
            metrics.ageDeaths, metrics.diseaseDeaths, metrics.matings,
            metrics.migrationsStarted);
        ImGui::Text(
            "Regions: detailed %zu | cohort %zu | statistical %zu | "
            "predator/prey %.2f | carrying pressure %.2f",
            metrics.detailedRegions, metrics.cohortRegions,
            metrics.statisticalRegions, metrics.predatorPreyRatio,
            metrics.carryingPressure);
        ImGui::Text("World ID %s | Region %s", world.worldId().c_str(),
                    world.regionId().c_str());
        if (ImGuiComponents::ButtonField(
                "Focus Wildlife Detail Here", ImVec2(170.0f, 0.0f),
                "Move the hierarchical wildlife detailed focus to the "
                "inspection location and convert region representations.")) {
            world.setDetailFocus(glm::vec2(wildlifeSampleXZ_[0],
                                           wildlifeSampleXZ_[1]),
                                 wildlife.detailedRadiusMeters,
                                 wildlife.cohortRadiusMeters);
            wildlifeDebugMapDirty_ = true;
        }
        ImGui::SameLine();
        if (ImGuiComponents::ButtonField(
                "Reset Wildlife", ImVec2(120.0f, 0.0f),
                "Restore the deterministic initial wildlife state; Apply / "
                "Regenerate publishes a new renderer snapshot.")) {
            if (world.reset()) wildlifeDebugMapDirty_ = true;
        }
        if (ImGuiComponents::ButtonField(
                "Pause Wildlife", ImVec2(120.0f, 0.0f),
                "Pause runtime wildlife stepping.")) {
            world.pause();
        }
        ImGui::SameLine();
        if (ImGuiComponents::ButtonField(
                "Resume Wildlife", ImVec2(120.0f, 0.0f),
                "Resume runtime wildlife stepping.")) {
            world.resume();
        }
        ImGui::SameLine();
        if (ImGuiComponents::ButtonField(
                "Step Wildlife", ImVec2(120.0f, 0.0f),
                "Advance one deterministic wildlife step and refresh "
                "inspection/debug preview.")) {
            if (world.step()) wildlifeDebugMapDirty_ = true;
        }
        if (ImGuiComponents::ButtonField(
                "Advance Wildlife 1 Year", ImVec2(170.0f, 0.0f),
                "Accelerated observation: simulate one year deterministically.")) {
            if (world.simulateYears(1.0f)) wildlifeDebugMapDirty_ = true;
        }
        ImGui::SameLine();
        if (ImGuiComponents::ButtonField(
                "Advance Wildlife 5 Years", ImVec2(170.0f, 0.0f),
                "Accelerated observation: simulate five years deterministically.")) {
            if (world.simulateYears(5.0f)) wildlifeDebugMapDirty_ = true;
        }
        if (world.paused())
            ImGui::TextColored(ImVec4(1.0f, 0.78f, 0.25f, 1.0f),
                               "Wildlife simulation paused");
        changed |= ImGuiComponents::SliderFloatField(
            "Wildlife Sample X", &wildlifeSampleXZ_[0], -4096.0f, 4096.0f,
            "%.0f m", "Inspection location X.");
        changed |= ImGuiComponents::SliderFloatField(
            "Wildlife Sample Z", &wildlifeSampleXZ_[1], -4096.0f, 4096.0f,
            "%.0f m", "Inspection location Z.");
        WildlifeSample sample;
        if (world.sample(wildlifeSampleXZ_[0], wildlifeSampleXZ_[1], sample) &&
            sample.valid) {
            ImGui::Text(
                "Sample %s | T %.1f C moisture %.2f snow %.2f water %.2f | "
                "food %.2f habitat %.2f shelter %.2f",
                wildlifeRepresentationName(
                    static_cast<WildlifeRepresentation>(sample.representation)),
                sample.temperatureC, sample.moisture, sample.snowCoverage,
                sample.waterAvailability, sample.foodAvailability,
                sample.habitatSuitability, sample.shelterCover);
            ImGui::Text(
                "Animals %u cohorts %u groups %u carcasses %u | richness %.0f | "
                "health %.2f energy %.2f hunger %.2f hydration %.2f",
                sample.animalCount, sample.cohortPopulation, sample.groupCount,
                sample.carcassCount, sample.speciesRichness, sample.meanHealth,
                sample.meanEnergy, sample.meanHunger, sample.meanHydration);
        }
        WildlifeInspection inspection;
        if (world.inspectNearestAnimal(wildlifeSampleXZ_[0],
                                       wildlifeSampleXZ_[1], 4096.0f,
                                       inspection) && inspection.valid) {
            const WildlifeSpeciesProfile* p =
                world.profileAt(inspection.speciesIndex);
            ImGui::Text(
                "Nearest: %s | %s | %s | age %.1f yr | mass %.1f kg",
                p ? p->commonName.c_str() : "?",
                wildlifeDevelopmentalStageName(
                    static_cast<WildlifeDevelopmentalStage>(
                        inspection.developmentalStage)),
                wildlifeSexName(static_cast<WildlifeSex>(inspection.sex)),
                inspection.ageYears, inspection.bodyMassKg);
            ImGui::Text(
                "Health %.2f energy %.2f hunger %.2f hydration %.2f stress "
                "%.2f fear %.2f | behavior %s | group %llu (%u)",
                inspection.health, inspection.energy, inspection.hunger,
                inspection.hydration, inspection.stress, inspection.fear,
                wildlifeBehaviorName(
                    static_cast<WildlifeBehavior>(inspection.behavior)),
                static_cast<unsigned long long>(inspection.groupId),
                inspection.groupSize);
            ImGui::Text(
                "Environment: T %.1f C moisture %.2f water %.2f food %.2f "
                "habitat %.2f | home %.0f m | migrating %s",
                inspection.temperatureC, inspection.moisture,
                inspection.waterProximity, inspection.foodAvailability,
                inspection.habitatSuitability, inspection.homeRadiusMeters,
                inspection.migrating ? "yes" : "no");
        }
    } else {
        ImGui::TextDisabled(
            "No applied persistent wildlife simulation. Enable it and press "
            "Apply / Regenerate Terrain.");
    }

    ImGui::Separator();
    const int channelCount = static_cast<int>(kWildlifeDebugChannelCount);
    std::vector<const char*> channelNames;
    for (int i = 0; i < channelCount; ++i)
        channelNames.push_back(wildlifeDebugChannelName(
            static_cast<WildlifeDebugChannel>(i)));
    int debugChannel = std::clamp(wildlifeDebugChannel_, 0, channelCount - 1);
    if (ImGui::Combo("Wildlife Debug Channel", &debugChannel,
                     channelNames.data(), channelCount)) {
        wildlifeDebugChannel_ = debugChannel;
        wildlifeDebugMapDirty_ = true;
    }
    changed |= ImGuiComponents::SliderIntField(
        "Wildlife Debug Resolution", &wildlifeDebugResolution_, 16, 96, "%d",
        "CPU diagnostic map resolution.");
    if (wildlifeDebugMapDirty_ ||
        wildlifeDebugWorld_ !=
            (wildlifeWorld_ ? wildlifeWorld_.get() : nullptr) ||
        wildlifeDebugChannelLast_ != wildlifeDebugChannel_ ||
        wildlifeDebugResolutionLast_ != wildlifeDebugResolution_) {
        refreshWildlifeDebugMap();
    }
    if (!wildlifeDebugMap_.empty()) {
        const int resolution = std::clamp(wildlifeDebugResolution_, 8, 96);
        const float cell = 120.0f / static_cast<float>(resolution);
        const float mapSize = cell * resolution;
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        for (int row = 0; row < resolution; ++row) {
            for (int col = 0; col < resolution; ++col) {
                const std::uint32_t rgba = wildlifeDebugMap_[
                    static_cast<std::size_t>(row) *
                        static_cast<std::size_t>(resolution) +
                    static_cast<std::size_t>(col)];
                const ImU32 color = IM_COL32(
                    static_cast<int>(rgba & 0xffu),
                    static_cast<int>((rgba >> 8u) & 0xffu),
                    static_cast<int>((rgba >> 16u) & 0xffu), 255);
                const ImVec2 a(origin.x + col * cell, origin.y + row * cell);
                draw->AddRectFilled(
                    a, ImVec2(a.x + cell + 0.5f, a.y + cell + 0.5f), color);
            }
        }
        draw->AddRect(origin, ImVec2(origin.x + mapSize, origin.y + mapSize),
                      IM_COL32(160, 170, 184, 255));
        ImGui::Dummy(ImVec2(mapSize, mapSize));
    }
    if (changed) wildlifeDebugMapDirty_ = true;
}

void OpenWorldTerrainWidget::drawInsectEcologyControls(bool& changed) {
    if (!ImGui::CollapsingHeader(
            "Insect, Pollination, Soil and Fungal Ecology (Phase 16)"))
        return;
    InsectEcologyConfig& insect = draft_.insectEcology;
    ImGui::TextWrapped(
        "Persistent CPU insect/pollinator/decomposer/soil-organism and "
        "mycorrhizal-network ecology independent of rendering: data-driven "
        "invertebrate profiles, flowering/pollination service integrated with "
        "the existing ecological world, individual/colony/spatial-population/"
        "soil-field/fungal-network representations, herbivory, decomposition, "
        "nutrient mineralization, bounded wildlife food-web transfer and "
        "hierarchical region persistence.");
    changed |= ImGuiComponents::CheckboxField(
        "Enable Insect Ecology", &insect.enabled,
        "Run Phase 16 after the optional ecological world and before wildlife; "
        "default off preserves exact legacy behavior.");
    if (!insect.enabled) {
        if (changed) insectDebugMapDirty_ = true;
        return;
    }
    changed |= ImGuiComponents::SliderFloatField(
        "Insect Initial Simulation (years)", &insect.initialSimulationYears,
        0.0f, 50.0f, "%.1f yr",
        "Deterministic warm-up years simulated before the snapshot is "
        "published.");
    changed |= ImGuiComponents::SliderFloatField(
        "Insect Simulation Speed", &insect.simulationSpeed, 0.05f, 16.0f,
        "%.2f", "Runtime accelerated observation multiplier.");
    changed |= ImGuiComponents::SliderFloatField(
        "Insect Runtime Time Scale", &insect.runtimeTimeScale, 0.0001f, 5.0f,
        "%.4f", "Simulated years advanced per real second at speed 1.");
    changed |= ImGuiComponents::SliderFloatField(
        "Pollinator Density", &insect.pollinatorDensity, 0.0f, 4.0f, "%.2f",
        "Initial pollinator/colony density multiplier (0 removes pollinators).");
    changed |= ImGuiComponents::SliderFloatField(
        "Insect Population Scale", &insect.insectPopulationScale, 0.0f, 4.0f,
        "%.2f", "Initial non-pollinator insect population density multiplier.");
    changed |= ImGuiComponents::SliderFloatField(
        "Colony Density", &insect.colonyDensity, 0.0f, 4.0f, "%.2f",
        "Initial social bee/ant colony density multiplier.");
    changed |= ImGuiComponents::SliderFloatField(
        "Soil Organism Activity Scale", &insect.soilActivityScale, 0.0f, 4.0f,
        "%.2f", "Scales soil organism/fungal initial biomass and activity.");
    changed |= ImGuiComponents::SliderFloatField(
        "Decomposition Scale", &insect.decompositionScale, 0.0f, 4.0f,
        "%.2f", "Scales litter/deadwood decomposition demand.");
    changed |= ImGuiComponents::SliderFloatField(
        "Herbivory Scale", &insect.herbivoryScale, 0.0f, 4.0f, "%.2f",
        "Scales leaf/flower/fruit/root herbivory demand.");
    changed |= ImGuiComponents::SliderFloatField(
        "Fungal Activity Scale", &insect.fungalActivityScale, 0.0f, 4.0f,
        "%.2f", "Scales saprotrophic and mycorrhizal fungal activity.");
    changed |= ImGuiComponents::SliderFloatField(
        "Mycorrhizal Network Scale", &insect.mycorrhizalNetworkScale, 0.0f,
        4.0f, "%.2f",
        "Scales mycorrhizal network colonization/biomass and connectivity.");
    changed |= ImGuiComponents::CheckboxField(
        "Insect Movement Enabled", &insect.movementEnabled,
        "Deterministic local locomotion/foraging movement.");
    changed |= ImGuiComponents::CheckboxField(
        "Pollination Enabled", &insect.pollinationEnabled,
        "Flower visitation and pollen transfer/pollination service.");
    changed |= ImGuiComponents::CheckboxField(
        "Pollination Gating Enabled", &insect.pollinationGating,
        "Gates ecological seed production for insect-pollinated species on "
        "pollination service (self/wind strategies remain distinct).");
    changed |= ImGuiComponents::CheckboxField(
        "Colonies Enabled", &insect.coloniesEnabled,
        "Social bee/ant colony aggregation, foraging, brood and swarming.");
    changed |= ImGuiComponents::CheckboxField(
        "Soil Processes Enabled", &insect.soilProcessesEnabled,
        "Litter/deadwood decomposition, mineralization, organic carbon and "
        "soil organism fields.");
    changed |= ImGuiComponents::CheckboxField(
        "Mycorrhizal Network Enabled", &insect.mycorrhizalEnabled,
        "Spatial compatible-host mycorrhizal network nodes/edges and bounded "
        "nutrient/health exchange proxies.");
    changed |= ImGuiComponents::CheckboxField(
        "Food Web Enabled", &insect.foodWebEnabled,
        "Predator-prey and wildlife insect/decomposer biomass transfer.");
    changed |= ImGuiComponents::SliderIntField(
        "Insect Max Individuals", &insect.maxIndividuals, 16, 20000, "%d",
        "Hard bound on detailed individual insects.");
    changed |= ImGuiComponents::SliderIntField(
        "Insect Max Colonies", &insect.maxColonies, 4, 4000, "%d",
        "Hard bound on persistent social colonies.");
    changed |= ImGuiComponents::SliderIntField(
        "Insect Max Populations", &insect.maxPopulations, 8, 50000, "%d",
        "Hard bound on spatial aggregate populations.");
    changed |= ImGuiComponents::SliderIntField(
        "Insect Max Network Nodes", &insect.maxNetworkNodes, 8, 50000, "%d",
        "Hard bound on mycorrhizal network nodes.");
    changed |= ImGuiComponents::SliderIntField(
        "Insect Max Network Edges", &insect.maxNetworkEdges, 8, 200000, "%d",
        "Hard bound on mycorrhizal network edges.");
    changed |= ImGuiComponents::SliderFloatField(
        "Flower Update Interval (years)", &insect.flowerUpdateIntervalYears,
        0.004f, 5.0f, "%.3f yr", "Flowering resource update interval.");
    changed |= ImGuiComponents::SliderFloatField(
        "Soil Update Interval (years)", &insect.soilUpdateIntervalYears,
        0.004f, 5.0f, "%.3f yr",
        "Configurable aggregated soil-process update interval.");
    changed |= ImGuiComponents::SliderFloatField(
        "Network Update Interval (years)", &insect.networkUpdateIntervalYears,
        0.004f, 5.0f, "%.3f yr",
        "Configurable mycorrhizal graph update interval.");
    const char* renderQualityNames[] = {"Reduced", "Standard", "Full"};
    int renderQuality = std::clamp(insect.renderQuality, 0, 2);
    if (ImGui::Combo("Insect Render Quality", &renderQuality,
                     renderQualityNames, 3)) {
        insect.renderQuality = renderQuality;
        changed = true;
    }
    changed |= ImGuiComponents::SliderFloatField(
        "Insect Near LOD Distance (m)", &insect.nearLodDistanceMeters, 2.0f,
        4096.0f, "%.0f m", "Distance for full procedural insect body.");
    changed |= ImGuiComponents::SliderFloatField(
        "Insect Far LOD Distance (m)", &insect.farLodDistanceMeters, 2.0f,
        16384.0f, "%.0f m", "Distance for far simplified/aggregate marker.");
    changed |= ImGuiComponents::SliderIntField(
        "Insect Max Render Bodies", &insect.maxRenderBodies, 32, 2048, "%d",
        "Cap on shared dynamic-SDF body records per frame.");
    changed |= ImGuiComponents::SliderFloatField(
        "Insect Climate Response", &insect.climateResponse, 0.0f, 4.0f,
        "%.2f", "Temperature/moisture/wind/precipitation/snow response.");
    changed |= ImGuiComponents::SliderFloatField(
        "Insect Climate Temperature Shift (C)",
        &insect.climateTemperatureOffsetC, -25.0f, 25.0f, "%.1f C",
        "Applied climate forcing offset for insect activity/habitat.");
    changed |= ImGuiComponents::SliderFloatField(
        "Insect Climate Precipitation Scale",
        &insect.climatePrecipitationScale, 0.1f, 4.0f, "%.2f",
        "Applied precipitation multiplier.");
    changed |= ImGuiComponents::SliderFloatField(
        "Insect Climate Moisture Scale", &insect.climateMoistureScale, 0.1f,
        4.0f, "%.2f", "Applied moisture multiplier.");
    changed |= ImGuiComponents::SliderFloatField(
        "Insect Drought Stress", &insect.climateDroughtStress, 0.0f, 1.0f,
        "%.2f", "Extra drought stress forcing.");
    changed |= ImGuiComponents::CheckboxField(
        "Hierarchical Insect Simulation", &insect.hierarchicalSimulation,
        "Detailed individuals near focus and aggregate populations in "
        "distant/unloaded regions; transitions preserve counts and biomass.");
    if (insect.hierarchicalSimulation) {
        changed |= ImGuiComponents::SliderFloatField(
            "Insect Detailed Radius (m)", &insect.detailedRadiusMeters, 0.0f,
            8192.0f, "%.0f m", "Detailed individual radius around focus.");
        changed |= ImGuiComponents::SliderFloatField(
            "Insect Cohort Radius (m)", &insect.cohortRadiusMeters, 0.0f,
            16384.0f, "%.0f m", "Aggregate population radius around focus.");
        changed |= ImGuiComponents::SliderFloatField(
            "Insect Detail Focus X", &insect.detailCenterX, -65536.0f,
            65536.0f, "%.0f m", "World X of the detailed focus center.");
        changed |= ImGuiComponents::SliderFloatField(
            "Insect Detail Focus Z", &insect.detailCenterZ, -65536.0f,
            65536.0f, "%.0f m", "World Z of the detailed focus center.");
    }
    if (ImGui::TreeNode("Selected Invertebrate Species and Population Scales")) {
        const auto& profiles = defaultInvertebrateSpeciesProfiles();
        for (std::size_t i = 0; i < profiles.size() && i < 32u; ++i) {
            bool enabled = ((insect.enabledSpeciesMask >> i) & 1u) != 0u;
            const std::string label = profiles[i].commonName + " [" +
                invertebrateCategoryName(profiles[i].category) + "]";
            if (ImGui::Checkbox(label.c_str(), &enabled)) {
                if (enabled)
                    insect.enabledSpeciesMask |=
                        (1u << static_cast<std::uint32_t>(i));
                else
                    insect.enabledSpeciesMask &=
                        ~(1u << static_cast<std::uint32_t>(i));
                changed = true;
            }
            if (enabled) {
                ImGui::SameLine();
                ImGui::SetNextItemWidth(120.0f);
                if (ImGui::SliderFloat(
                        ("##insectscale" + std::to_string(i)).c_str(),
                        &insect.speciesPopulationScale[i], 0.0f, 5.0f,
                        "x%.2f")) {
                    changed = true;
                }
            }
        }
        ImGui::TreePop();
    }

    ImGui::Separator();
    if (insectEcologyWorld_ && insectEcologyWorld_->valid()) {
        InsectEcologyWorld& world = *insectEcologyWorld_;
        const InsectMetrics metrics = world.computeMetrics();
        ImGui::Text(
            "Applied: %.2f yr | %zu individuals | %zu colonies | %zu "
            "populations | total %zu | step %.4f yr %s",
            world.currentTimeYears(), world.individualCount(),
            world.colonyCount(), world.populationCount(),
            world.totalInsectPopulation(), world.effectiveTimeStepYears(),
            world.paused() ? "paused" : "ready");
        ImGui::Text(
            "Biomass %.3f kg | pollinators %.3f kg | richness %.0f | "
            "diversity %.2f | colony density %.2f/km2",
            metrics.insectBiomassKg, metrics.pollinatorBiomassKg,
            metrics.insectRichness, metrics.insectDiversity,
            metrics.colonyDensity);
        ImGui::Text(
            "Pollination: activity %.2f | service %.2f | success %.2f | "
            "flowers %.2f | visits %.0f (%.1f/yr) | plant repro %.2f",
            metrics.pollinatorActivity, metrics.pollinationService,
            metrics.pollinationSuccess, metrics.flowerAvailability,
            metrics.flowerVisits, metrics.flowerVisitationRate,
            metrics.plantReproductiveSuccess);
        ImGui::Text(
            "Herbivory %.3f | leaf %.3f kg flower/fruit %.3f kg | "
            "predation %.3f kg | wildlife consumed %.3f kg",
            metrics.herbivoryPressure, metrics.leafConsumedKg,
            metrics.flowerConsumedKg, metrics.predationBiomassKg,
            metrics.wildlifeConsumedBiomassKg);
        ImGui::Text(
            "Soil: microbes %.2f kg | fungi %.2f kg | earthworms %.2f kg | "
            "mycorrhiza %.2f kg | activity %.2f | decomposition %.2f kg "
            "(%.2f kg/yr) | mineralized %.2f kg",
            metrics.microbialBiomassKg, metrics.fungalBiomassKg,
            metrics.earthwormBiomassKg, metrics.mycorrhizalBiomassKg,
            metrics.soilOrganismActivity, metrics.decompositionKg,
            metrics.decompositionRate, metrics.nutrientMineralizationKg);
        ImGui::Text(
            "Carbon accumulation %.2f kg | turnover %.2f | network %0.f "
            "nodes/%0.f edges | connectivity %.2f | food web links %.0f "
            "(%.2f)",
            metrics.organicCarbonAccumulationKg, metrics.organicMatterTurnover,
            metrics.mycorrhizalNodes, metrics.mycorrhizalEdges,
            metrics.mycorrhizalConnectivity, metrics.foodWebLinks,
            metrics.foodWebConnectivity);
        ImGui::Text(
            "Regions detailed %zu | aggregate %zu | births %zu | deaths %zu | "
            "swarms %zu | world %s",
            metrics.detailedRegions, metrics.aggregateRegions, metrics.births,
            metrics.deaths, metrics.colonySwarms, world.worldId().c_str());
        if (ImGuiComponents::ButtonField(
                "Focus Insect Detail Here", ImVec2(170.0f, 0.0f),
                "Move the hierarchical insect detailed focus to the inspection "
                "location and convert region representations.")) {
            world.setDetailFocus(glm::vec2(insectSampleXZ_[0],
                                           insectSampleXZ_[1]),
                                 insect.detailedRadiusMeters,
                                 insect.cohortRadiusMeters);
            insectDebugMapDirty_ = true;
        }
        ImGui::SameLine();
        if (ImGuiComponents::ButtonField(
                "Reset Insect Ecology", ImVec2(150.0f, 0.0f),
                "Restore deterministic initial insect/soil state.")) {
            if (world.reset()) insectDebugMapDirty_ = true;
        }
        if (ImGuiComponents::ButtonField(
                "Pause Insects", ImVec2(120.0f, 0.0f),
                "Pause runtime insect ecology stepping.")) {
            world.pause();
        }
        ImGui::SameLine();
        if (ImGuiComponents::ButtonField(
                "Resume Insects", ImVec2(120.0f, 0.0f),
                "Resume runtime insect ecology stepping.")) {
            world.resume();
        }
        ImGui::SameLine();
        if (ImGuiComponents::ButtonField(
                "Step Insects", ImVec2(120.0f, 0.0f),
                "Advance one deterministic insect ecology step.")) {
            if (world.step()) insectDebugMapDirty_ = true;
        }
        if (ImGuiComponents::ButtonField(
                "Advance Insects 1 Year", ImVec2(170.0f, 0.0f),
                "Accelerated observation: simulate one year deterministically.")) {
            if (world.simulateYears(1.0f)) insectDebugMapDirty_ = true;
        }
        ImGui::SameLine();
        if (ImGuiComponents::ButtonField(
                "Advance Insects 5 Years", ImVec2(170.0f, 0.0f),
                "Accelerated observation: simulate five years deterministically.")) {
            if (world.simulateYears(5.0f)) insectDebugMapDirty_ = true;
        }
        if (world.paused())
            ImGui::TextColored(ImVec4(1.0f, 0.78f, 0.25f, 1.0f),
                               "Insect ecology simulation paused");
        ImGui::SliderFloat("Insect Sample X", &insectSampleXZ_[0], -4096.0f,
                           4096.0f, "%.0f m");
        ImGui::SliderFloat("Insect Sample Z", &insectSampleXZ_[1], -4096.0f,
                           4096.0f, "%.0f m");
        InsectSample sample;
        if (world.sample(insectSampleXZ_[0], insectSampleXZ_[1], sample) &&
            sample.valid) {
            ImGui::Text(
                "Sample %s | T %.1f C moisture %.2f season %.2f | flowers "
                "%.2f nectar %.2f pollen %.2f",
                invertebrateRepresentationName(
                    static_cast<InvertebrateRepresentation>(
                        sample.representation)),
                sample.temperatureC, sample.moisture, sample.season,
                sample.flowerAvailability, sample.nectarAvailability,
                sample.pollenAvailability);
            ImGui::Text(
                "Insects %u individuals / %u populations / %u colonies "
                "(workers %.0f) | biomass %.3f kg | pollinators %.3f kg | "
                "activity %.2f | visitation %.1f | pollination %.2f/%.2f",
                sample.insectIndividuals, sample.insectPopulations,
                sample.colonies, sample.colonyWorkers, sample.insectBiomassKg,
                sample.pollinatorBiomassKg, sample.pollinatorActivity,
                sample.flowerVisitation, sample.pollinationService,
                sample.pollinationSuccess);
            ImGui::Text(
                "Herbivory %.3f | soil activity %.2f | decomp %.2f kg/yr | "
                "microbes %.2f fungi %.2f worms %.2f mycorrhiza %.2f | "
                "turnover %.2f | carbon %.2f kg",
                sample.herbivoryPressure, sample.soilOrganismActivity,
                sample.decompositionRate, sample.microbialBiomassKg,
                sample.fungalBiomassKg, sample.earthwormBiomassKg,
                sample.mycorrhizalBiomassKg, sample.organicMatterTurnover,
                sample.organicCarbonKg);
            ImGui::Text(
                "Mycorrhizal connectivity %.2f | food web %.2f | plant "
                "reproductive success %.2f | local richness %.1f",
                sample.mycorrhizalConnectivity, sample.foodWebConnectivity,
                sample.plantReproductiveSuccess, sample.insectRichness);
        }
        InsectInspection inspection;
        if (world.inspectNearest(insectSampleXZ_[0], insectSampleXZ_[1],
                                 4096.0f, inspection) && inspection.valid) {
            const InvertebrateSpeciesProfile* p =
                world.profileAt(inspection.speciesIndex);
            const char* kindName = inspection.entityKind == 0u
                ? "Individual" : inspection.entityKind == 1u
                ? "Colony" : inspection.entityKind == 2u
                ? "Population" : "Soil/Network";
            ImGui::Text(
                "Nearest [%s]: %s | id %llu | %s | age %.2f yr | health %.2f "
                "energy %.2f hydration %.2f stress %.2f",
                kindName, p ? p->commonName.c_str() : "soil/network",
                static_cast<unsigned long long>(inspection.entityId),
                invertebrateBehaviorName(
                    static_cast<InvertebrateBehavior>(inspection.behavior)),
                inspection.ageYears, inspection.health, inspection.energy,
                inspection.hydration, inspection.stress);
            ImGui::Text(
                "Workers %.1f brood %.1f food %.1f count %.0f biomass %.3f kg "
                "| visits %.1f pollen %.3f | feeding %.3f",
                inspection.workers, inspection.brood,
                inspection.foodReserves, inspection.count,
                inspection.biomassKg, inspection.flowerVisits,
                inspection.pollinationDeposited, inspection.feedingPressureKg);
            ImGui::Text(
                "Env T %.1f C moisture %.2f habitat %.2f | flowers %.2f "
                "pollination %.2f | soil act %.2f/%.2f/%.2f decomp %.2f "
                "carbon %.2f | mycorrhiza %.2f/%.2f",
                inspection.temperatureC, inspection.moisture,
                inspection.habitatSuitability,
                inspection.flowerAvailability,
                inspection.pollinationService, inspection.microbialActivity,
                inspection.fungalActivity, inspection.earthwormActivity,
                inspection.decompositionRate, inspection.organicCarbonKg,
                inspection.mycorrhizalColonization,
                inspection.mycorrhizalConnectivity);
            ImGui::Text(
                "Roles: pollinator %s | herbivore %s | predator %s | "
                "decomposer %s",
                inspection.isPollinator ? "yes" : "no",
                inspection.isHerbivore ? "yes" : "no",
                inspection.isPredator ? "yes" : "no",
                inspection.isDecomposer ? "yes" : "no");
        }
    } else {
        ImGui::TextDisabled(
            "No applied insect ecology simulation. Enable it and press "
            "Apply / Regenerate Terrain.");
    }

    ImGui::Separator();
    const int channelCount = static_cast<int>(kInsectDebugChannelCount);
    std::vector<const char*> channelNames;
    for (int i = 0; i < channelCount; ++i)
        channelNames.push_back(insectDebugChannelName(
            static_cast<InsectDebugChannel>(i)));
    int debugChannel = std::clamp(insectDebugChannel_, 0, channelCount - 1);
    if (ImGui::Combo("Insect Ecology Debug Channel", &debugChannel,
                     channelNames.data(), channelCount)) {
        insectDebugChannel_ = debugChannel;
        insectDebugMapDirty_ = true;
    }
    changed |= ImGuiComponents::SliderIntField(
        "Insect Debug Resolution", &insectDebugResolution_, 16, 96, "%d",
        "CPU diagnostic map resolution.");
    if (insectDebugMapDirty_ ||
        insectDebugWorld_ !=
            (insectEcologyWorld_ ? insectEcologyWorld_.get() : nullptr) ||
        insectDebugChannelLast_ != insectDebugChannel_ ||
        insectDebugResolutionLast_ != insectDebugResolution_) {
        refreshInsectDebugMap();
    }
    if (!insectDebugMap_.empty()) {
        const int resolution = std::clamp(insectDebugResolution_, 8, 96);
        const float cell = 120.0f / static_cast<float>(resolution);
        const float mapSize = cell * resolution;
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        for (int row = 0; row < resolution; ++row) {
            for (int col = 0; col < resolution; ++col) {
                const std::uint32_t rgba = insectDebugMap_[
                    static_cast<std::size_t>(row) *
                        static_cast<std::size_t>(resolution) +
                    static_cast<std::size_t>(col)];
                const ImU32 color = IM_COL32(
                    static_cast<int>(rgba & 0xffu),
                    static_cast<int>((rgba >> 8u) & 0xffu),
                    static_cast<int>((rgba >> 16u) & 0xffu), 255);
                const ImVec2 a(origin.x + col * cell, origin.y + row * cell);
                draw->AddRectFilled(
                    a, ImVec2(a.x + cell + 0.5f, a.y + cell + 0.5f), color);
            }
        }
        draw->AddRect(origin, ImVec2(origin.x + mapSize, origin.y + mapSize),
                      IM_COL32(160, 170, 184, 255));
        ImGui::Dummy(ImVec2(mapSize, mapSize));
    }
    if (changed) insectDebugMapDirty_ = true;
}

void OpenWorldTerrainWidget::drawEcosystemControls(bool& changed) {
    EcosystemConfig& eco = draft_.ecosystem;
    if (ImGui::CollapsingHeader(
            "Ecosystems, Ecological Niches and Emergent Biomes (Phase 10)")) {
        ImGui::TextWrapped(
            "Deterministic CPU ecosystem model driven by the existing "
            "geological/soil/environmental/climate/hydrology inputs. It "
            "computes continuous species niches, competition, succession, "
            "canopy/forest-floor structure, root/soil effects and blended "
            "biome composition, then guides the existing tree and SDF grass "
            "placement/rendering pipelines. Disabled preserves previous "
            "behavior exactly.");
        changed |= ImGuiComponents::CheckboxField(
            "Enable Ecosystem Simulation", &eco.enabled,
            "Build the scene-local ecosystem field and route existing tree and "
            "grass placement through it (default off).");
        if (eco.enabled) {
            int presetIndex = static_cast<int>(eco.preset);
            if (ImGuiComponents::ComboField(
                    "Ecosystem Preset", &presetIndex, kEcosystemPresetNames,
                    kEcosystemPresetCount,
                    "Ecological configuration preset (not a geographic map).")) {
                applyEcosystemPreset(
                    static_cast<EcosystemPreset>(presetIndex), eco);
                changed = true;
            }
            changed |= ImGuiComponents::SliderFloatField(
                "Simulation Time (years)", &eco.simulationYears, 0.0f, 400.0f,
                "%.0f yr", "Offline deterministic succession duration.");
            changed |= ImGuiComponents::SliderFloatField(
                "Regeneration Speed", &eco.regenerationSpeed, 0.25f, 2.5f,
                "%.2fx", "Growth/regeneration rate multiplier.");
            changed |= ImGuiComponents::SliderFloatField(
                "Species Diversity", &eco.speciesDiversity, 0.0f, 1.0f,
                "%.2f", "Encourages mixed communities by reducing preset skew.");
            changed |= ImGuiComponents::SliderFloatField(
                "Competition Intensity", &eco.competitionIntensity, 0.0f,
                1.0f, "%.2f",
                "Strength of local canopy/root/crowding competition.");
            changed |= ImGuiComponents::SliderFloatField(
                "Competition Radius (m)", &eco.competitionRadiusMeters, 0.0f,
                1024.0f, "%.0f m",
                "Bounded neighbourhood radius for local competition.");
            changed |= ImGuiComponents::SliderFloatField(
                "Forest Density", &eco.forestDensity, 0.0f, 1.5f, "%.2fx",
                "Woody layer density scale.");
            changed |= ImGuiComponents::SliderFloatField(
                "Canopy Coverage Limit", &eco.canopyCoverage, 0.0f, 1.0f,
                "%.2f", "Upper canopy coverage target for the ecological grid.");
            changed |= ImGuiComponents::SliderFloatField(
                "Disturbance Intensity", &eco.disturbanceIntensity, 0.0f, 1.0f,
                "%.2f",
                "Deterministic spatially coherent mortality/windthrow/drought "
                "damage; recovery follows succession.");
            changed |= ImGuiComponents::SliderFloatField(
                "Seasonal Response", &eco.seasonalResponse, 0.0f, 1.0f,
                "%.2f",
                "Strength of seasonal foliar/ground/regeneration modulation.");
            changed |= ImGuiComponents::SliderFloatField(
                "Root/Soil Influence", &eco.rootSoilInfluence, 0.0f, 1.0f,
                "%.2f",
                "Staged bounded root cohesion/moisture/organic feedback inside "
                "the ecosystem field; source fields are never mutated.");
            changed |= ImGuiComponents::SliderFloatField(
                "Ecosystem Grid Step (m)", &eco.resolutionMeters, 16.0f,
                256.0f, "%.0f m",
                "World-space hierarchical cell size for offline baking.");
            const char* stageNames[] = {
                "Natural (Bare Start)", "Bare Ground", "Pioneer",
                "Grass and Shrub", "Young Woodland", "Developing Forest",
                "Mature Forest"};
            int stageIndex = eco.initialSuccessionStage + 1;
            stageIndex = std::clamp(stageIndex, 0, 6);
            if (ImGuiComponents::ComboField(
                    "Initial Succession Stage", &stageIndex, stageNames, 7,
                    "Natural starts from bare ground and progresses for "
                    "Simulation Time; other entries override the initial "
                    "stage.")) {
                eco.initialSuccessionStage = stageIndex - 1;
                changed = true;
            }
            const char* disturbanceNames[] = {
                "None", "Mortality", "Windthrow", "Drought", "Fire (optional)"};
            int disturbanceIndex = static_cast<int>(eco.disturbanceType);
            disturbanceIndex = std::clamp(disturbanceIndex, 0, 4);
            if (ImGuiComponents::ComboField(
                    "Disturbance Type", &disturbanceIndex, disturbanceNames, 5,
                    "Lightweight deterministic patch mortality; Fire is a "
                    "future-extensible mortality mode, not a wildfire model.")) {
                eco.disturbanceType =
                    static_cast<EcosystemDisturbanceType>(disturbanceIndex);
                changed = true;
            }
            changed |= ImGuiComponents::CheckboxField(
                "Enable Fire Disturbance Mode", &eco.fireEnabled,
                "Optional simple mortality mode (no spread/fuel simulation).");
            changed |= ImGuiComponents::CheckboxField(
                "One-Way Root/Soil Feedback", &eco.rootSoilFeedback,
                "Use staged ecosystem soil moisture/fertility effects for "
                "suitability without writing back to climate/hydrology/erosion.");
            int seedValue = static_cast<int>(eco.seed & 0x7fffffff);
            if (ImGui::InputInt("Ecosystem Seed", &seedValue, 1, 16)) {
                eco.seed = static_cast<std::uint32_t>(seedValue & 0x7fffffff);
                changed = true;
            }
            ImGui::Separator();
            ImGui::TextWrapped("Species configuration");
            const auto& profiles = defaultEcosystemSpeciesProfiles();
            for (std::size_t i = 0; i < profiles.size() && i < 32u; ++i) {
                const std::uint32_t bit = 1u << i;
                bool enabled = (eco.enabledSpeciesMask & bit) != 0u;
                const std::string label = profiles[i].displayName + "##ecoSpecies" +
                                          std::to_string(i);
                const std::string tooltip =
                    "Ecological species profile; layer=" +
                    std::string(vegetationLayerName(profiles[i].vegetationLayer)) +
                    ", structure=" +
                    std::string(ecosystemStructuralLayerName(
                        profiles[i].structuralLayer));
                if (ImGuiComponents::CheckboxField(
                        label.c_str(), &enabled, tooltip.c_str())) {
                    if (enabled) eco.enabledSpeciesMask |= bit;
                    else eco.enabledSpeciesMask &= ~bit;
                    changed = true;
                }
            }
        }

        ImGui::Separator();
        ImGui::TextWrapped("Ecosystem diagnostics and debug modes");
        static const std::array<const char*, kEcosystemDebugChannelCount>
            kEcoChannels = [] {
                std::array<const char*, kEcosystemDebugChannelCount> names{};
                for (std::size_t i = 0; i < kEcosystemDebugChannelCount; ++i) {
                    names[i] = ecosystemDebugChannelName(
                        static_cast<EcosystemDebugChannel>(i));
                }
                return names;
            }();
        int channel = ecosystemDebugChannel_;
        if (ImGuiComponents::ComboField(
                "Ecosystem Debug Mode", &channel, kEcoChannels.data(),
                static_cast<int>(kEcosystemDebugChannelCount),
                "Select the ecosystem diagnostic channel shown in the CPU "
                "preview (no GPU pass or new texture).")) {
            ecosystemDebugChannel_ = channel;
            ecosystemDebugMapDirty_ = true;
        }
        if (ImGuiComponents::SliderIntField(
                "Ecosystem Debug Resolution", &ecosystemDebugResolution_, 16,
                96, "%d", "Preview map resolution in cells.")) {
            ecosystemDebugMapDirty_ = true;
        }
        const auto& previewProfiles =
            ecosystemField_ && !ecosystemField_->profiles().empty()
                ? ecosystemField_->profiles()
                : defaultEcosystemSpeciesProfiles();
        std::vector<const char*> profileNames;
        profileNames.reserve(previewProfiles.size());
        for (const EcosystemSpeciesProfile& profile : previewProfiles)
            profileNames.push_back(profile.displayName.c_str());
        int profileChoice = ecosystemDebugProfile_;
        if (!profileNames.empty() &&
            ImGuiComponents::ComboField(
                "Debug Species Profile", &profileChoice, profileNames.data(),
                static_cast<int>(profileNames.size()),
                "Species used by suitability/density debug modes.")) {
            ecosystemDebugProfile_ = profileChoice;
            ecosystemDebugMapDirty_ = true;
        }
        if (ImGuiComponents::ButtonField(
                "Refresh Ecosystem Debug Map", ImVec2(0.0f, 0.0f),
                "Resample the applied ecosystem field with the draft seasonal/"
                "weather query.")) {
            ecosystemDebugMapDirty_ = true;
        }
        if (!ecosystemField_ || !ecosystemField_->valid()) {
            ImGui::TextDisabled(
                "No applied ecosystem field. Enable ecosystem simulation and "
                "press Apply / Regenerate Terrain.");
            if (ecosystemDebugMapDirty_ ||
                ecosystemDebugField_ != ecosystemField_.get())
                refreshEcosystemDebugMap();
        } else {
            if (ecosystemDebugMapDirty_ ||
                ecosystemDebugField_ != ecosystemField_.get() ||
                ecosystemDebugChannelLast_ != ecosystemDebugChannel_ ||
                ecosystemDebugProfileLast_ != ecosystemDebugProfile_ ||
                static_cast<int>(ecosystemDebugMap_.size()) !=
                    std::clamp(ecosystemDebugResolution_, 16, 96) *
                        std::clamp(ecosystemDebugResolution_, 16, 96)) {
                refreshEcosystemDebugMap();
            }
            if (!ecosystemDebugMap_.empty()) {
                const int resolution =
                    std::clamp(ecosystemDebugResolution_, 16, 96);
                const float cell = 120.0f /
                    static_cast<float>(resolution);
                const float mapSize = cell * resolution;
                ImDrawList* draw = ImGui::GetWindowDrawList();
                const ImVec2 origin = ImGui::GetCursorScreenPos();
                for (int row = 0; row < resolution; ++row) {
                    for (int col = 0; col < resolution; ++col) {
                        const std::uint32_t rgb = ecosystemDebugMap_[
                            static_cast<std::size_t>(row) *
                                static_cast<std::size_t>(resolution) +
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
                ImGui::Dummy(ImVec2(mapSize, mapSize));
                ImGui::TextDisabled(
                    "Map %dx%d: columns = X min->max, rows = Z min->max. "
                    "Species/biome/forest-floor/ground RGB views match the "
                    "documented channel encoding.",
                    resolution, resolution);
            }
        }
        ImGui::Text("World X / Z sample");
        ImGui::SetNextItemWidth(120.0f);
        ImGui::InputFloat("Ecosystem Sample X", &debugSampleXZ_[0], 16.0f,
                          64.0f, "%.1f");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(120.0f);
        ImGui::InputFloat("Ecosystem Sample Z", &debugSampleXZ_[1], 16.0f,
                          64.0f, "%.1f");
        if (ecosystemField_ && ecosystemField_->valid()) {
            EcosystemSample sample;
            if (ecosystemField_->sample(debugSampleXZ_[0], debugSampleXZ_[1],
                                        sample) && sample.valid) {
                ImGui::TextDisabled(
                    "canopy=%.2f height=%.1f m light=%.2f competition=%.2f",
                    sample.canopyCoverage, sample.canopyHeightMeters,
                    sample.understoryLight, sample.competitionPressure);
                ImGui::TextDisabled(
                    "succession=%.2f (%s) diversity=%.2f (%s) history=%.2f "
                    "recovery=%.2f",
                    sample.successionProgress,
                    ecosystemSuccessionStageName(sample.successionStage),
                    sample.speciesDiversity,
                    ecosystemBiomeName(
                        static_cast<EcosystemBiome>(sample.dominantBiome)),
                    sample.disturbanceHistory, sample.recoveryFactor);
                ImGui::TextDisabled(
                    "litter=%.2f deadwood=%.2f moss=%.2f fern=%.2f shrub=%.2f "
                    "grass=%.2f soilMoist=%.2f",
                    sample.leafLitterCoverage, sample.deadwoodCoverage,
                    sample.mossCoverage, sample.fernCoverage,
                    sample.shrubCoverage, sample.grassCoverage,
                    sample.soilMoisture);
                ImGui::TextDisabled(
                    "root=%.2f runoffReduction=%.2f organic=%.2f seasonal=%.2f "
                    "leafLoss=%.2f drought=%.2f",
                    sample.rootCohesion, sample.runoffReduction,
                    sample.organicSoil, sample.seasonalFactor,
                    sample.deciduousLeafLoss, sample.droughtStress);
            } else {
                ImGui::TextDisabled("Sample point outside ecosystem field.");
            }
            ImGui::TextDisabled(
                "Applied field: %zu cells, %.0f m, %zu species, %zu steps, "
                "disturbed=%zu cells, %.0f KiB",
                ecosystemField_->cellCount(), ecosystemField_->cellStepMeters(),
                ecosystemField_->enabledProfileCount(),
                ecosystemField_->simulationSteps(),
                ecosystemField_->disturbedCellCount(),
                static_cast<double>(ecosystemField_->memoryBytes()) / 1024.0);
        }
        if (changed) ecosystemDebugMapDirty_ = true;
    }
}


void OpenWorldTerrainWidget::refreshWorldGenesisDebugMap() {
    worldGenesisDebugMap_.clear();
    worldGenesisDebugField_ = nullptr;
    worldGenesisDebugChannelLast_ = worldGenesisDebugChannel_;
    worldGenesisDebugMapDirty_ = false;
    const EnvironmentalField* env = environmentField_.get();
    if (!env || !env->valid()) return;
    const BoundingBox& bounds = env->bounds();
    const glm::vec3 mn = bounds.getMin();
    const glm::vec3 mx = bounds.getMax();
    if (!(mx.x > mn.x) || !(mx.z > mn.z)) return;
    const int resolution = std::clamp(worldGenesisDebugResolution_, 8, 96);
    worldGenesisDebugMap_.assign(
        static_cast<std::size_t>(resolution) *
            static_cast<std::size_t>(resolution),
        packRgb(22, 24, 28));
    static const std::array<std::uint32_t, kEcosystemBiomeCount> biomeColors{{
        packRgb(196, 158, 88), packRgb(72, 148, 78), packRgb(42, 98, 78),
        packRgb(150, 168, 186), packRgb(186, 196, 88),
        packRgb(150, 126, 74), packRgb(54, 150, 176),
        packRgb(64, 118, 150), packRgb(198, 132, 76)}};
    static const std::array<std::uint32_t, kSurfaceSubstrateCount>
        substrateColors{{packRgb(128, 128, 132), packRgb(142, 138, 122),
                         packRgb(206, 188, 132), packRgb(76, 152, 142),
                         packRgb(142, 108, 72), packRgb(76, 136, 76)}};
    const float chunkSize =
        std::max(1.0f, draft_.worldGenesis.chunkSizeMeters);
    for (int row = 0; row < resolution; ++row) {
        const float z = mn.z + (mx.z - mn.z) *
            (static_cast<float>(row) + 0.5f) /
            static_cast<float>(resolution);
        for (int col = 0; col < resolution; ++col) {
            const float x = mn.x + (mx.x - mn.x) *
                (static_cast<float>(col) + 0.5f) /
                static_cast<float>(resolution);
            const auto channel =
                static_cast<WorldGenerationDebugChannel>(
                    worldGenesisDebugChannel_);
            EnvironmentFieldSample e;
            const bool hasEnv = env->sample(
                x, z, EnvironmentProperty::All, e);
            std::uint32_t rgb = packRgb(22, 24, 28);
            if (hasEnv) {
                ClimateSample c;
                const bool hasClimate = climateField_ && climateField_->valid() &&
                                        climateField_->sample(x, z, c);
                HydrologySample h;
                const bool hasHydro = hydrologyField_ &&
                                      hydrologyField_->valid() &&
                                      hydrologyField_->sample(x, z, h);
                ErosionSample er;
                const bool hasErosion = erosionField_ &&
                                        erosionField_->valid() &&
                                        erosionField_->sample(x, z, er);
                SurfaceFormationSample sf;
                const bool hasSurface = surfaceFormationField_ &&
                                        surfaceFormationField_->valid() &&
                                        surfaceFormationField_->sample(
                                            x, z, sf);
                EcosystemSample eco;
                const bool hasEco = ecosystemField_ &&
                                    ecosystemField_->valid() &&
                                    ecosystemField_->sample(x, z, eco);
                switch (channel) {
                    case WorldGenerationDebugChannel::GeologicalRegions: {
                        const GeologicalFormationClass formation =
                            e.geologicalFormation.formation;
                        if (formation != GeologicalFormationClass::Unknown &&
                            formation != GeologicalFormationClass::Count) {
                            rgb = formationColor(formation);
                        } else {
                            switch (e.geologicalClass) {
                                case GeologicalClass::ExposedRock:
                                    rgb = packRgb(142, 142, 146); break;
                                case GeologicalClass::Sedimentary:
                                    rgb = packRgb(188, 160, 112); break;
                                case GeologicalClass::Soil:
                                    rgb = packRgb(132, 102, 70); break;
                                case GeologicalClass::Sand:
                                    rgb = packRgb(214, 196, 136); break;
                                case GeologicalClass::Gravel:
                                    rgb = packRgb(160, 154, 142); break;
                                case GeologicalClass::AlluvialDeposit:
                                    rgb = packRgb(76, 160, 164); break;
                                default: rgb = packRgb(54, 58, 64); break;
                            }
                        }
                        break;
                    }
                    case WorldGenerationDebugChannel::Elevation:
                        rgb = heatColor(std::clamp(
                            (e.elevationMeters + 256.0f) / 1400.0f, 0.0f,
                            1.0f));
                        break;
                    case WorldGenerationDebugChannel::Slope:
                        rgb = heatColor(std::clamp(e.slope / 1.2f, 0.0f, 1.0f));
                        break;
                    case WorldGenerationDebugChannel::Climate:
                        rgb = heatColor(hasClimate
                            ? std::clamp((c.temperatureC + 25.0f) / 55.0f,
                                         0.0f, 1.0f)
                            : 0.5f);
                        break;
                    case WorldGenerationDebugChannel::Precipitation:
                        rgb = heatColor(hasClimate
                            ? std::clamp(c.precipitationMmPerYear / 2200.0f,
                                         0.0f, 1.0f)
                            : 0.5f);
                        break;
                    case WorldGenerationDebugChannel::Watersheds: {
                        if (hasHydro) {
                            const std::uint32_t hsh = mixDemoHash(
                                h.watershedId * 2654435761u ^ 0x5bd1e995u);
                            rgb = packRgb(
                                static_cast<std::uint8_t>(48u + (hsh & 0x7fu)),
                                static_cast<std::uint8_t>(
                                    48u + ((hsh >> 8u) & 0x7fu)),
                                static_cast<std::uint8_t>(
                                    48u + ((hsh >> 16u) & 0x7fu)));
                            if (h.channelMember)
                                rgb = packRgb(220, 236, 255);
                        }
                        break;
                    }
                    case WorldGenerationDebugChannel::Rivers:
                        if (hasHydro) {
                            if (h.waterBody || h.lake || h.ocean)
                                rgb = packRgb(32, 92, 182);
                            else if (h.channelMember) {
                                const float w = std::clamp(
                                    h.riverWidthMeters / 24.0f, 0.2f, 1.0f);
                                rgb = packRgb(
                                    static_cast<std::uint8_t>(54.0f * w),
                                    static_cast<std::uint8_t>(132.0f * w),
                                    static_cast<std::uint8_t>(228.0f * w));
                            } else {
                                const float g =
                                    std::clamp(e.elevationMeters / 640.0f,
                                               0.0f, 1.0f);
                                rgb = packRgb(
                                    static_cast<std::uint8_t>(32 + 40 * g),
                                    static_cast<std::uint8_t>(44 + 52 * g),
                                    static_cast<std::uint8_t>(36 + 28 * g));
                            }
                        }
                        break;
                    case WorldGenerationDebugChannel::Erosion:
                        if (hasErosion) {
                            const float t = std::clamp(
                                (er.netHeightChangeMeters + 4.0f) / 8.0f,
                                0.0f, 1.0f);
                            rgb = packRgb(
                                static_cast<std::uint8_t>(60.0f + 190.0f * t),
                                static_cast<std::uint8_t>(
                                    80.0f + 80.0f * (1.0f - std::fabs(2.0f * t - 1.0f))),
                                static_cast<std::uint8_t>(210.0f * (1.0f - t) + 50.0f));
                        }
                        break;
                    case WorldGenerationDebugChannel::Soil:
                        if (hasSurface) {
                            rgb = packRgb(
                                static_cast<std::uint8_t>(std::clamp(
                                    sf.soilFertility, 0.0f, 1.0f) * 180.0f),
                                static_cast<std::uint8_t>(std::clamp(
                                    sf.moisture, 0.0f, 1.0f) * 200.0f),
                                static_cast<std::uint8_t>(std::clamp(
                                    sf.organicMatter, 0.0f, 1.0f) * 180.0f));
                        } else {
                            rgb = heatColor(std::clamp(e.moisture, 0.0f, 1.0f));
                        }
                        break;
                    case WorldGenerationDebugChannel::Materials: {
                        if (hasSurface) {
                            float r = 0.0f, g = 0.0f, b = 0.0f;
                            for (std::size_t i = 0;
                                 i < kSurfaceSubstrateCount; ++i) {
                                const float w = sf.materialWeights[i];
                                const std::uint32_t sc = substrateColors[i];
                                r += w * ((sc >> 16u) & 0xffu);
                                g += w * ((sc >> 8u) & 0xffu);
                                b += w * (sc & 0xffu);
                            }
                            const auto& tint =
                                draft_.surfaceFormation.materialTint;
                            r *= 0.65f + 0.35f * tint[0] / 0.5f;
                            g *= 0.65f + 0.35f * tint[1] / 0.5f;
                            b *= 0.65f + 0.35f * tint[2] / 0.5f;
                            rgb = packRgb(
                                static_cast<std::uint8_t>(
                                    std::clamp(r, 0.0f, 255.0f)),
                                static_cast<std::uint8_t>(
                                    std::clamp(g, 0.0f, 255.0f)),
                                static_cast<std::uint8_t>(
                                    std::clamp(b, 0.0f, 255.0f)));
                        }
                        break;
                    }
                    case WorldGenerationDebugChannel::Biomes:
                        if (hasEco) {
                            float r = 0.0f, g = 0.0f, b = 0.0f;
                            for (std::size_t i = 0; i < kEcosystemBiomeCount;
                                 ++i) {
                                const float w = eco.biomeWeights[i];
                                const std::uint32_t bc = biomeColors[i];
                                r += w * ((bc >> 16u) & 0xffu);
                                g += w * ((bc >> 8u) & 0xffu);
                                b += w * (bc & 0xffu);
                            }
                            rgb = packRgb(
                                static_cast<std::uint8_t>(
                                    std::clamp(r, 0.0f, 255.0f)),
                                static_cast<std::uint8_t>(
                                    std::clamp(g, 0.0f, 255.0f)),
                                static_cast<std::uint8_t>(
                                    std::clamp(b, 0.0f, 255.0f)));
                        }
                        break;
                    case WorldGenerationDebugChannel::SpeciesDensity: {
                        float density = 0.0f;
                        if (ecosystemField_ && ecosystemField_->valid()) {
                            for (int family = 0; family < 3; ++family) {
                                EcosystemSpeciesSample ss;
                                if (ecosystemField_->sampleTreeFamily(
                                        x, z, family, ss) && ss.valid)
                                    density = std::max(density, ss.density);
                            }
                            EcosystemSpeciesSample gs;
                            if (ecosystemField_->sampleGroundCover(x, z, gs) &&
                                gs.valid)
                                density = std::max(density, gs.density);
                        }
                        rgb = heatColor(density);
                        break;
                    }
                    case WorldGenerationDebugChannel::StageBoundaries:
                    default: {
                        const float lx = (x - mn.x) / chunkSize;
                        const float lz = (z - mn.z) / chunkSize;
                        const float fx = lx - std::floor(lx);
                        const float fz = lz - std::floor(lz);
                        const float edge = 0.035f;
                        if (fx < edge || fx > 1.0f - edge ||
                            fz < edge || fz > 1.0f - edge) {
                            rgb = packRgb(240, 230, 160);
                        } else {
                            const int cx = static_cast<int>(
                                std::floor((x - mn.x) / chunkSize));
                            const int cz = static_cast<int>(
                                std::floor((z - mn.z) / chunkSize));
                            const std::uint32_t hsh = mixDemoHash(
                                static_cast<std::uint32_t>(cx) *
                                    73856093u ^
                                static_cast<std::uint32_t>(cz) *
                                    19349663u ^ 0x51ed270bu);
                            rgb = packRgb(
                                static_cast<std::uint8_t>(
                                    36u + (hsh & 0x7fu)),
                                static_cast<std::uint8_t>(
                                    36u + ((hsh >> 8u) & 0x7fu)),
                                static_cast<std::uint8_t>(
                                    36u + ((hsh >> 16u) & 0x7fu)));
                        }
                        break;
                    }
                }
            }
            worldGenesisDebugMap_[static_cast<std::size_t>(row) *
                                      static_cast<std::size_t>(resolution) +
                                  static_cast<std::size_t>(col)] = rgb;
        }
    }
    worldGenesisDebugField_ = env;
}

void OpenWorldTerrainWidget::drawWorldGenesisControls(bool& changed) {
    if (!ImGui::CollapsingHeader(
            "World Genesis - Integrated Procedural World Formation (Phase 11)"))
        return;
    WorldGenesisConfig& genesis = draft_.worldGenesis;
    ImGui::TextWrapped(
        "Unified deterministic world-generation dependency graph: foundation "
        "-> geological structure -> climate -> hydrology -> landscape "
        "evolution -> surface formation -> ecosystems -> linear features -> "
        "environment preparation. Stage streams are derived independently "
        "from the world seed; disabled preserve exact legacy Open World "
        "behavior. Generation runs on the existing background content thread; "
        "only compatible stages are reused on incremental Apply.");
    changed |= ImGuiComponents::CheckboxField(
        "Enable World Genesis", &genesis.enabled,
        "Run Open World through the Phase 11 coordinator and stage manifest "
        "(default off preserves exact legacy generation).");
    if (genesis.enabled) {
        int seedValue = static_cast<int>(genesis.seed & 0x7fffffffu);
        if (ImGui::InputInt("World Seed", &seedValue, 1, 64)) {
            genesis.seed = static_cast<std::uint32_t>(seedValue & 0x7fffffff);
            changed = true;
        }
        static const char* kQualityNames[] = {"Draft", "Standard", "High"};
        int quality = std::clamp(
            static_cast<int>(genesis.quality), 0,
            static_cast<int>(WorldGenerationQuality::Count) - 1);
        if (ImGuiComponents::ComboField(
                "Generation Quality", &quality, kQualityNames, 3,
                "Quality scales field grid resolutions (Draft coarser, High "
                "finer); the terrain SDF lattice contract is unchanged.")) {
            genesis.quality =
                static_cast<WorldGenerationQuality>(quality);
            changed = true;
        }
        changed |= ImGuiComponents::SliderFloatField(
            "Resolution Scale", &genesis.resolutionScale, 0.25f, 2.0f,
            "%.2fx", "Multiplier on stage grid resolutions.");
        changed |= ImGuiComponents::SliderFloatField(
            "Chunk Size (m)", &genesis.chunkSizeMeters, 128.0f, 2048.0f,
            "%.0f m", "Deterministic regional/chunk partition size.");
        ImGui::TextDisabled(
            "World extent: %.0f x %.0f m (Open World map box)",
            genesis.worldSizeMeters, genesis.worldSizeMeters);
        changed |= ImGuiComponents::CheckboxField(
            "Preserve Authored Linear Features",
            &genesis.preserveAuthoredLinearFeatures,
            "Keep manually authored road/path data when procedural features "
            "are regenerated.");
        changed |= ImGuiComponents::CheckboxField(
            "Allow Regional Generation", &genesis.allowRegionalGeneration,
            "Use deterministic chunk sampling/regional derived-field rebuild "
            "where compatible.");

        ImGui::Separator();
        ImGui::TextWrapped("Enabled stages (stage mask is authoritative while "
                           "World Genesis is enabled; dependencies must also "
                           "be enabled)");
        for (int i = 0; i < static_cast<int>(kWorldGenerationStageCount);
             ++i) {
            const auto stage = static_cast<WorldGenerationStage>(i);
            const WorldGenerationStageMask bit = worldGenerationStageBit(stage);
            bool on = (genesis.enabledStages & bit) != 0u;
            const std::string label =
                std::string(worldGenerationStageLetter(stage)) + " " +
                worldGenerationStageName(stage) + "##worldgenStage" +
                std::to_string(i);
            if (ImGui::Checkbox(label.c_str(), &on)) {
                if (on) genesis.enabledStages |= bit;
                else genesis.enabledStages &= static_cast<
                    WorldGenerationStageMask>(~bit);
                changed = true;
                worldGenesisDebugMapDirty_ = true;
            }
            if (worldGenerationManifest_) {
                const WorldGenerationStageResult* result =
                    worldGenerationManifest_->stageResult(stage);
                if (result) {
                    ImGui::SameLine();
                    ImGui::TextDisabled("%s",
                        worldGenerationStageStatusName(result->status));
                }
            }
        }

        ImGui::Separator();
        ImGui::TextWrapped("Regeneration stage selection");
        for (int i = 0; i < static_cast<int>(kWorldGenerationStageCount);
             ++i) {
            const auto stage = static_cast<WorldGenerationStage>(i);
            const auto bit = worldGenerationStageBit(stage);
            bool selected = (worldGenesisRegenSelection_ & bit) != 0u;
            const std::string label =
                std::string(worldGenerationStageLetter(stage)) +
                "##worldgenSelect" + std::to_string(i);
            if (ImGui::Checkbox(label.c_str(), &selected)) {
                if (selected) worldGenesisRegenSelection_ |= bit;
                else worldGenesisRegenSelection_ &= static_cast<
                    WorldGenerationStageMask>(~bit);
            }
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", worldGenerationStageName(stage));
            if (i % 3 != 2) ImGui::SameLine();
        }

        auto applyDraft = [&](WorldGenerationStageMask forceStages,
                              const char* successStatus) -> bool {
            OpenWorldTerrainSettings snapshot = draft_;
            snapshot.worldGenesis.regenerateStageMask =
                static_cast<WorldGenerationStageMask>(
                    forceStages & snapshot.worldGenesis.enabledStages);
            snapshot.sanitize();
            if (!onApply_ || !onApply_(snapshot)) {
                status_ = "Could not queue world generation; active scene must "
                          "be Open World and idle.";
                return false;
            }
            draft_ = snapshot;
            applied_ = snapshot;
            draft_.worldGenesis.regenerateStageMask = 0u;
            applied_.worldGenesis.regenerateStageMask = 0u;
            dirty_ = false;
            worldGenesisDebugMapDirty_ = true;
            status_ = successStatus;
            return true;
        };

        if (ImGuiComponents::ButtonField(
                "Generate World", ImVec2(180.0f, 0.0f),
                "Apply the full world configuration and regenerate the "
                "selected stages through the dependency coordinator.")) {
            draft_.worldGenesis.enabled = true;
            applyDraft(draft_.worldGenesis.enabledStages,
                       "Queued full World Genesis generation.");
        }
        ImGui::SameLine();
        if (ImGuiComponents::ButtonField(
                "Regenerate Selected Stages", ImVec2(220.0f, 0.0f),
                "Force regeneration of the checked stages plus their "
                "dependent stages; compatible cached stages are reused.")) {
            const WorldGenerationStageMask selection =
                static_cast<WorldGenerationStageMask>(
                    worldGenesisRegenSelection_ &
                    draft_.worldGenesis.enabledStages);
            if (selection == 0u) {
                status_ = "Select at least one enabled stage to regenerate.";
            } else {
                applyDraft(selection,
                           "Queued selected stage regeneration (dependents "
                           "included).");
            }
        }
        ImGui::SameLine();
        if (ImGuiComponents::ButtonField(
                "Rebuild Invalidated Stages", ImVec2(220.0f, 0.0f),
                "Compute stages invalidated between applied and draft config "
                "through the dependency graph and regenerate only those.")) {
            const WorldGenerationConfig previous =
                applied_.toWorldGenerationConfig();
            const WorldGenerationConfig next =
                draft_.toWorldGenerationConfig();
            const WorldGenerationStageMask invalidated =
                WorldGenerationCoordinator::invalidatedStages(previous, next);
            if (invalidated == 0u) {
                applyDraft(0u,
                           "No generation stages invalidated; applied "
                           "configuration/presentation update only.");
            } else {
                applyDraft(invalidated,
                           "Queued dependency-invalidated stage rebuild.");
            }
        }

        if (ImGuiComponents::ButtonField(
                "Reset to Original Generated Terrain", ImVec2(280.0f, 0.0f),
                "Disable landscape evolution and road terrain modification to "
                "restore the original seed-generated terrain while preserving "
                "authored linear features and the rest of the scene.")) {
            draft_.erosion.enabled = false;
            draft_.linearFeatures.terrainModificationEnabled = false;
            const WorldGenerationStageMask invalidated =
                WorldGenerationCoordinator::invalidatedStages(
                    applied_.toWorldGenerationConfig(),
                    draft_.toWorldGenerationConfig());
            const WorldGenerationStageMask force =
                invalidated != 0u ? invalidated
                                  : static_cast<WorldGenerationStageMask>(
                                        worldGenerationStageBit(
                                            WorldGenerationStage::LandscapeEvolution) |
                                        worldGenerationStageBit(
                                            WorldGenerationStage::LinearFeatures) |
                                        worldGenerationStageBit(
                                            WorldGenerationStage::EnvironmentPreparation));
            applyDraft(force,
                       "Queued restoration of the original generated terrain "
                       "(erosion/road terrain modification disabled).");
        }
        ImGui::SameLine();
        if (ImGuiComponents::ButtonField(
                "Restore Saved Configuration", ImVec2(220.0f, 0.0f),
                "Revert the local draft to the last applied/saved Open World "
                "configuration.")) {
            draft_ = applied_;
            dirty_ = false;
            worldGenesisDebugMapDirty_ = true;
            status_ = "Restored applied/saved Open World configuration.";
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(!onCancelGeneration_);
        if (ImGuiComponents::ButtonField(
                "Cancel Generation", ImVec2(170.0f, 0.0f),
                "Request cooperative cancellation between generation stages. "
                "The active scene remains unchanged until a complete "
                "replacement is published.")) {
            onCancelGeneration_();
            status_ = "World generation cancellation requested; active scene "
                      "remains unchanged until a complete result is ready.";
        }
        ImGui::EndDisabled();

        ImGui::Separator();
        ImGui::TextWrapped("Generation progress and manifest");
        const WorldGenerationProgress* prog =
            worldGenerationProgress_.get();
        if (prog && prog->valid) {
            const char* state = prog->failed ? "FAILED"
                : prog->cancelled ? "CANCELLED"
                : prog->running ? "RUNNING" : "READY";
            ImGui::Text("State: %s | current stage: %s | overall %.0f%%",
                        state, worldGenerationStageName(prog->currentStage),
                        prog->overallProgress * 100.0f);
            ImGui::ProgressBar(std::clamp(prog->overallProgress, 0.0f, 1.0f),
                               ImVec2(0.0f, 0.0f));
            if (!prog->message.empty())
                ImGui::TextDisabled("%s", prog->message.c_str());
            if (!prog->error.empty())
                ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.35f, 1.0f), "%s",
                                   prog->error.c_str());
        } else {
            ImGui::TextDisabled("No generation progress reported yet.");
        }
        if (worldGenerationManifest_ && worldGenerationManifest_->valid) {
            const WorldGenerationManifest& manifest =
                *worldGenerationManifest_;
            ImGui::TextDisabled(
                "worldId=%s seed=%u version=%s",
                manifest.worldId.c_str(), manifest.seed,
                manifest.algorithmVersion.c_str());
            ImGui::TextDisabled(
                "enabled=%u completed=%u rebuilt=%u reused=%u%s",
                static_cast<unsigned>(manifest.enabledStages),
                static_cast<unsigned>(manifest.completedStages),
                static_cast<unsigned>(manifest.rebuiltStages),
                static_cast<unsigned>(manifest.reusedStages),
                manifest.lastRegion.empty() ? "" : " (regional)");
            for (int i = 0; i < static_cast<int>(
                                    kWorldGenerationStageCount);
                 ++i) {
                const WorldGenerationStageResult& r =
                    manifest.stages[static_cast<std::size_t>(i)];
                if (r.status == WorldGenerationStageStatus::Skipped) continue;
                const std::string durationText = r.durationMs > 0.0
                    ? (" (" + std::to_string(r.durationMs).substr(0, 5) +
                       " ms)")
                    : std::string();
                ImGui::TextDisabled(
                    "%s %-22s %-9s %s%s", worldGenerationStageLetter(
                        static_cast<WorldGenerationStage>(i)),
                    worldGenerationStageName(
                        static_cast<WorldGenerationStage>(i)),
                    worldGenerationStageStatusName(r.status),
                    r.regional ? "regional" : "", durationText.c_str());
            }
        } else {
            ImGui::TextDisabled(
                "No manifest yet. Press Generate World / Apply to build the "
                "first coordinated world.");
        }

        ImGui::Separator();
        ImGui::TextWrapped("World generation debug visualization (CPU map)");
        static const std::array<const char*, kWorldGenerationDebugChannelCount>
            kChannels = [] {
                std::array<const char*, kWorldGenerationDebugChannelCount>
                    names{};
                for (std::size_t i = 0;
                     i < kWorldGenerationDebugChannelCount; ++i) {
                    names[i] = worldGenerationDebugChannelName(
                        static_cast<WorldGenerationDebugChannel>(i));
                }
                return names;
            }();
        int channel = worldGenesisDebugChannel_;
        if (ImGuiComponents::ComboField(
                "World Genesis Debug Channel", &channel, kChannels.data(),
                static_cast<int>(kWorldGenerationDebugChannelCount),
                "Select geological regions, elevation, slope, climate, "
                "precipitation, watersheds, rivers, erosion, soil, materials, "
                "biomes, species density or stage/chunk boundaries.")) {
            worldGenesisDebugChannel_ = channel;
            worldGenesisDebugMapDirty_ = true;
        }
        if (ImGuiComponents::SliderIntField(
                "World Genesis Debug Resolution",
                &worldGenesisDebugResolution_, 16, 96, "%d",
                "Preview resolution in cells.")) {
            worldGenesisDebugMapDirty_ = true;
        }
        if (ImGuiComponents::ButtonField(
                "Refresh World Genesis Debug Map", ImVec2(0.0f, 0.0f),
                "Resample all applied world fields with the selected channel.")) {
            worldGenesisDebugMapDirty_ = true;
        }
        const bool hasWorldData =
            environmentField_ && environmentField_->valid();
        if (!hasWorldData) {
            ImGui::TextDisabled(
                "No applied world fields. Enable World Genesis and press "
                "Generate World / Apply.");
            if (worldGenesisDebugMapDirty_) refreshWorldGenesisDebugMap();
        } else {
            const int resolution = std::clamp(
                worldGenesisDebugResolution_, 16, 96);
            if (worldGenesisDebugMapDirty_ ||
                static_cast<int>(worldGenesisDebugMap_.size()) !=
                    resolution * resolution ||
                worldGenesisDebugChannelLast_ != worldGenesisDebugChannel_) {
                refreshWorldGenesisDebugMap();
            }
            if (!worldGenesisDebugMap_.empty()) {
                const float cell = 120.0f /
                    static_cast<float>(resolution);
                const float mapSize = cell * resolution;
                ImDrawList* draw = ImGui::GetWindowDrawList();
                const ImVec2 origin = ImGui::GetCursorScreenPos();
                for (int row = 0; row < resolution; ++row) {
                    for (int col = 0; col < resolution; ++col) {
                        const std::uint32_t rgb = worldGenesisDebugMap_[
                            static_cast<std::size_t>(row) *
                                static_cast<std::size_t>(resolution) +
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
                draw->AddRect(origin,
                              ImVec2(origin.x + mapSize, origin.y + mapSize),
                              IM_COL32(160, 170, 184, 255));
                ImGui::Dummy(ImVec2(mapSize, mapSize));
                ImGui::TextDisabled(
                    "Columns = X min->max, rows = Z min->max; CPU diagnostic "
                    "channel only (no new GPU debug pass/texture).");
            }
        }
    }
    if (changed) worldGenesisDebugMapDirty_ = true;
}


namespace {
const GeologicalState* geologicalStateFromSnapshot(
    const GeologicalEvolutionResult& evolution, int index, int& outIndex) {
    std::vector<const GeologicalState*> states;
    if (evolution.initialState) states.push_back(evolution.initialState.get());
    for (const GeologicalCheckpoint& checkpoint : evolution.checkpoints)
        states.push_back(&checkpoint.state);
    if (evolution.finalState) states.push_back(evolution.finalState.get());
    if (states.empty()) return nullptr;
    outIndex = std::clamp(index, 0, static_cast<int>(states.size()) - 1);
    return states[static_cast<std::size_t>(outIndex)];
}
} // namespace

const GeologicalState* OpenWorldTerrainWidget::geologicalInspectionState()
    const {
    if (!geologicalEvolution_ || !geologicalEvolution_->valid) return nullptr;
    int index = geologicalPreviewIndex_;
    return geologicalStateFromSnapshot(*geologicalEvolution_, index, index);
}

int OpenWorldTerrainWidget::geologicalSnapshotIndexForAge(double ageMa) const {
    if (!geologicalEvolution_ || !geologicalEvolution_->valid) return 0;
    struct AgeEntry {
        double age = 0.0;
        int index = 0;
    };
    int index = 0;
    double bestAge = 0.0;
    double bestDistance = 1.0e30;
    int bestIndex = 0;
    auto consider = [&](const GeologicalState* state) {
        if (!state || !state->valid()) return;
        const double age = state->currentAgeMa();
        const double distance = std::abs(age - ageMa);
        if (distance < bestDistance) {
            bestDistance = distance;
            bestAge = age;
            bestIndex = index;
        }
        (void)age;
        ++index;
    };
    consider(geologicalEvolution_->initialState.get());
    for (const GeologicalCheckpoint& checkpoint :
         geologicalEvolution_->checkpoints) {
        consider(&checkpoint.state);
    }
    consider(geologicalEvolution_->finalState.get());
    (void)bestAge;
    return bestIndex;
}

void OpenWorldTerrainWidget::refreshGeotimeDebugMap() {
    geotimeDebugMap_.clear();
    geotimeDebugState_ = nullptr;
    geotimeDebugChannelLast_ = geotimeDebugChannel_;
    geotimeDebugResolutionLast_ = geotimeDebugResolution_;
    geotimeDebugMapDirty_ = false;
    const GeologicalState* state = geologicalInspectionState();
    if (!state) return;
    const auto channel =
        static_cast<GeologicalDebugChannel>(
            std::clamp(geotimeDebugChannel_, 0,
                       static_cast<int>(GeologicalDebugChannel::Count) - 1));
    if (GeologicalDebugMap::render(*state, channel,
                                   geotimeDebugResolution_,
                                   geotimeDebugMap_)) {
        geotimeDebugState_ = state;
    }
}

void OpenWorldTerrainWidget::refreshGeologicalCrossSection() {
    geologicalCrossSectionPixels_.clear();
    geologicalCrossSectionState_ = nullptr;
    geologicalCrossSectionDirty_ = false;
    const GeologicalState* state = geologicalInspectionState();
    if (!state) return;
    GeologicalCrossSectionSettings settings = geologicalCrossSectionSettings_;
    settings.widthPixels = 64;
    settings.heightPixels = 28;
    if (GeologicalCrossSection::render(*state, settings,
                                       geologicalCrossSectionPixels_)) {
        geologicalCrossSectionState_ = state;
    }
}


void OpenWorldTerrainWidget::refreshHydroEvoDebugMap() {
    hydroEvoDebugMap_.clear();
    hydroEvoDebugField_ = nullptr;
    hydroEvoDebugChannelLast_ = hydroEvoDebugChannel_;
    hydroEvoDebugResolutionLast_ = hydroEvoDebugResolution_;
    hydroEvoDebugMapDirty_ = false;
    if (!hydroEvolution_ || !hydroEvolution_->valid ||
        !hydroEvolution_->field) {
        return;
    }
    const auto channel = static_cast<HydrologyEvolutionDebugChannel>(
        std::clamp(hydroEvoDebugChannel_, 0,
                   static_cast<int>(HydrologyEvolutionDebugChannel::Count) - 1));
    if (HydrologyEvolutionDebugMap::render(
            *hydroEvolution_->field, channel, hydroEvoDebugResolution_,
            hydroEvoDebugMap_)) {
        hydroEvoDebugField_ = hydroEvolution_->field.get();
    }
}

void OpenWorldTerrainWidget::drawHydrologicalEvolutionControls(bool& changed) {
    if (!ImGui::CollapsingHeader(
            "Dynamic Hydrological Landscapes and River Evolution (Phase 13)"))
        return;
    HydrologyEvolutionConfig& evo = draft_.hydrologicalEvolution;
    ImGui::TextWrapped(
        "Deterministic CPU multi-scale hydrological landscape evolution over "
        "the existing HydrologyField/ErosionField/GeologicalState systems: "
        "dynamic river networks/meanders/cutoffs/oxbows, floodplain floods/"
        "levees/soil, grain-sorted sediment accounting/provenance, river "
        "incision/waterfall retreat, lakes, groundwater/wetlands and deltas. "
        "Background preprocessing only, not per-frame fluid simulation.");
    changed |= ImGuiComponents::CheckboxField(
        "Enable Dynamic Hydrological Evolution", &evo.enabled,
        "Run Phase 13 in World Genesis Stage E (after geological time when "
        "enabled) or the legacy loader before final environment/hydrology/"
        "water/forest; default off preserves exact legacy parity.");
    if (!evo.enabled) {
        if (changed) hydroEvoDebugMapDirty_ = true;
        return;
    }
    std::vector<const char*> presetNames;
    for (int i = 0; i < static_cast<int>(kHydrologyLandscapePresetCount); ++i)
        presetNames.push_back(hydrologyLandscapePresetName(
            static_cast<HydrologyLandscapePreset>(i)));
    int presetIndex = std::clamp(static_cast<int>(evo.preset), 0,
                                 static_cast<int>(kHydrologyLandscapePresetCount) - 1);
    if (ImGui::Combo("Hydrological Landscape Preset", &presetIndex,
                     presetNames.data(),
                     static_cast<int>(presetNames.size()))) {
        applyHydrologyLandscapePreset(
            evo, static_cast<HydrologyLandscapePreset>(presetIndex));
        changed = true;
        hydroEvoDebugMapDirty_ = true;
    }
    float simulationYears = static_cast<float>(evo.simulationYears);
    if (ImGuiComponents::SliderFloatField(
            "Evolution Time (years)", &simulationYears, 1.0f, 20000.0f,
            "%.0f yr",
            "Configurable simulation period; bounded effective steps avoid "
            "millions of tiny time steps.")) {
        evo.simulationYears = simulationYears;
        changed = true;
    }
    float timeStep = static_cast<float>(evo.timeStepYears);
    if (ImGuiComponents::SliderFloatField(
            "Evolution Time Step (years)", &timeStep, 0.5f, 500.0f,
            "%.1f yr", "Requested process time step; automatically clamped "
                       "when maxSteps is exceeded.")) {
        evo.timeStepYears = timeStep;
        changed = true;
    }
    changed |= ImGuiComponents::SliderIntField(
        "Evolution Max Steps", &evo.maxSteps, 1, 32, "%d",
        "Hard bound on simulation steps/time slices.");
    changed |= ImGuiComponents::SliderFloatField(
        "Evolution Resolution (m)", &evo.resolutionMeters, 8.0f, 128.0f,
        "%.0f m", "Hydrological evolution/analysis grid resolution.");
    changed |= ImGuiComponents::SliderFloatField(
        "Channel Sample Spacing (m)", &evo.channelSampleSpacingMeters, 2.0f,
        64.0f, "%.0f m", "Finer centerline geometry spacing (hierarchical "
                          "river representation vs coarse field grid).");
    changed |= ImGuiComponents::SliderFloatField(
        "River Migration Rate", &evo.migrationRate, 0.0f, 5.0f, "%.2f",
        "Lateral meander migration amplitude/rate.");
    changed |= ImGuiComponents::SliderFloatField(
        "Bank Erosion Intensity", &evo.migrationErosionIntensity, 0.0f, 4.0f,
        "%.2f", "Outer-bank erosion strength during meander migration.");
    changed |= ImGuiComponents::SliderFloatField(
        "Cutoff Threshold (m)", &evo.cutoffThresholdMeters, 4.0f, 128.0f,
        "%.0f m", "Neck/channel separation threshold that triggers cutoff "
                  "and oxbow lake formation.");
    changed |= ImGuiComponents::SliderFloatField(
        "Meander Curvature Gain", &evo.meanderCurvatureGain, 0.1f, 4.0f,
        "%.2f", "Curvature response multiplier for lateral migration.");
    changed |= ImGuiComponents::SliderFloatField(
        "Erosion Intensity", &evo.erosionIntensity, 0.0f, 4.0f, "%.2f",
        "Channel incision/hillslope erosion strength.");
    changed |= ImGuiComponents::SliderFloatField(
        "Rock Resistance Scale", &evo.rockResistanceScale, 0.1f, 4.0f,
        "%.2f", "Scales sampled geological resistance for incision/migration/"
                "waterfall retreat.");
    changed |= ImGuiComponents::SliderFloatField(
        "Tectonic Uplift (m/yr)", &evo.upliftRateMetersPerYear, -0.005f,
        0.005f, "%.4f m/yr",
        "Relative uplift/sea-level fall rate driving river incision.");
    changed |= ImGuiComponents::SliderFloatField(
        "Waterfall Slope Threshold", &evo.waterfallSlopeThreshold, 0.05f,
        1.0f, "%.2f", "Channel slope above which an abrupt drop becomes a "
                      "knickpoint/waterfall.");
    changed |= ImGuiComponents::SliderFloatField(
        "Waterfall Retreat Rate", &evo.waterfallRetreatRate, 0.0f, 4.0f,
        "%.2f", "Upstream knickpoint/waterfall retreat rate.");
    changed |= ImGuiComponents::CheckboxField(
        "Use Existing Erosion Solver", &evo.useExistingErosionSolver,
        "Delegate regional hillslope/thermal/weathering pass to the existing "
        "ErosionField (accounted separately).");
    changed |= ImGuiComponents::SliderFloatField(
        "Sediment Transport", &evo.sedimentTransport, 0.0f, 4.0f, "%.2f",
        "Sediment entrainment/transport capacity multiplier.");
    changed |= ImGuiComponents::SliderFloatField(
        "Sediment Deposition", &evo.sedimentDeposition, 0.0f, 4.0f, "%.2f",
        "Point-bar/alluvial deposition strength from tracked supply.");
    changed |= ImGuiComponents::SliderFloatField(
        "Flood Frequency", &evo.floodFrequency, 0.0f, 1.0f, "%.2f",
        "Flood recurrence/discharge-spreading control.");
    changed |= ImGuiComponents::SliderFloatField(
        "Floodplain Deposition", &evo.floodplainDeposition, 0.0f, 4.0f,
        "%.2f", "Overbank flood sediment deposition strength.");
    changed |= ImGuiComponents::SliderFloatField(
        "Natural Levees", &evo.leveeFormation, 0.0f, 4.0f, "%.2f",
        "Channel-adjacent levee sediment bonus.");
    changed |= ImGuiComponents::SliderFloatField(
        "Floodplain Soil Formation", &evo.floodplainSoilFormation, 0.0f, 4.0f,
        "%.2f", "Floodplain soil development rate.");
    changed |= ImGuiComponents::SliderFloatField(
        "Lake Evolution Strength", &evo.lakeEvolution, 0.0f, 4.0f, "%.2f",
        "Lake water balance/shoreline/filling evolution strength.");
    changed |= ImGuiComponents::SliderFloatField(
        "Lake Sediment Filling", &evo.lakeSedimentFilling, 0.0f, 4.0f,
        "%.2f", "Lake sediment fill/filling-to-wetland transition strength.");
    changed |= ImGuiComponents::SliderFloatField(
        "Wetland Formation", &evo.wetlandFormation, 0.0f, 4.0f, "%.2f",
        "Groundwater/flood-driven wetland suitability strength.");
    changed |= ImGuiComponents::SliderFloatField(
        "Groundwater Strength", &evo.groundwaterStrength, 0.0f, 4.0f,
        "%.2f", "Simplified regional water-table proximity strength.");
    changed |= ImGuiComponents::SliderFloatField(
        "Groundwater Depth Scale", &evo.groundwaterDepthScale, 0.1f, 4.0f,
        "%.2f", "Scales simplified regional groundwater depth.");
    changed |= ImGuiComponents::SliderFloatField(
        "Seasonal Flooding", &evo.seasonalFlooding, 0.0f, 1.0f, "%.2f",
        "Seasonal discharge/water-table amplitude.");
    changed |= ImGuiComponents::SliderFloatField(
        "Seasonal Water Table Amplitude", &evo.seasonalWaterTableAmplitude,
        0.0f, 2.0f, "%.2f m",
        "Seasonal groundwater/wetland water-table oscillation.");
    changed |= ImGuiComponents::SliderFloatField(
        "Delta Development", &evo.deltaDevelopment, 0.0f, 4.0f, "%.2f",
        "River-mouth delta deposition/lobe/distributary growth strength.");
    changed |= ImGuiComponents::SliderFloatField(
        "Coastal Redistribution", &evo.coastalRedistribution, 0.0f, 4.0f,
        "%.2f", "Longshore/coastal redistribution of tracked suspended "
                "sediment around delta lobes.");
    changed |= ImGuiComponents::CheckboxField(
        "Grain-Size Sorting", &evo.grainSizeSorting,
        "Sort deposited sediment coarser near channels/levees and finer "
        "distally while preserving source provenance.");
    if (evo.grainSizeSorting) {
        changed |= ImGuiComponents::SliderFloatField(
            "Grain Sorting Strength", &evo.grainSortingStrength, 0.0f, 4.0f,
            "%.2f", "Coarse/fine sorting bias strength.");
    }

    ImGui::Separator();
    if (hydroEvolution_ && hydroEvolution_->valid &&
        hydroEvolution_->field) {
        const HydrologyEvolutionField& field = *hydroEvolution_->field;
        const HydrologySedimentBudget& b = field.sedimentBudget();
        ImGui::Text(
            "Applied: channels %zu | lakes %zu | deltas %zu | waterfalls %zu "
            "| steps %zu | sim %.2f ms",
            field.channels().size(), field.lakes().size(),
            field.deltas().size(), field.waterfalls().size(),
            hydroEvolution_->completedSteps, hydroEvolution_->simulationMs);
        ImGui::Text(
            "Sediment budget: eroded %.1f m3 | deposited %.1f | exported %.1f "
            "| suspended %.1f | balance %.4f m3",
            b.erodedVolumeMeters3, b.depositedVolumeMeters3,
            b.exportedVolumeMeters3, b.remainingSuspendedVolumeMeters3,
            b.balanceErrorMeters3);
        changed |= ImGuiComponents::SliderFloatField(
            "Hydrology Evolution Sample X", &hydroEvoSampleXZ_[0], -4096.0f,
            4096.0f, "%.0f m", "Sample location X.");
        changed |= ImGuiComponents::SliderFloatField(
            "Hydrology Evolution Sample Z", &hydroEvoSampleXZ_[1], -4096.0f,
            4096.0f, "%.0f m", "Sample location Z.");
        HydrologyEvolutionSample sample;
        if (field.sample(hydroEvoSampleXZ_[0], hydroEvoSampleXZ_[1], sample) &&
            sample.valid) {
            ImGui::Text(
                "Channel %s w %.1f m d %.1f m Q %.2f | slope %.3f | erosion "
                "%.2f m deposition %.2f m",
                sample.channel ? "yes" : "no", sample.channelWidthMeters,
                sample.channelDepthMeters, sample.dischargeProxy, sample.slope,
                sample.erosionDepthMeters, sample.depositionHeightMeters);
            ImGui::Text(
                "Flood extent %.2f depth %.2f m freq %.2f | GW depth %.2f m "
                "wetland %.2f | lake depth %.2f | delta %.2f m",
                sample.floodExtent, sample.floodDepthMeters,
                sample.floodFrequency, sample.groundwaterDepthMeters,
                sample.wetlandSuitability, sample.lakeDepthMeters,
                sample.deltaThicknessMeters);
            ImGui::Text(
                "Alluvium %.2f m | provenance %s | grains G %.2f S %.2f Si %.2f "
                "C %.2f",
                sample.alluvialThicknessMeters,
                geologicalClassName(sample.provenanceClass),
                sample.grainFractions[0], sample.grainFractions[1],
                sample.grainFractions[2], sample.grainFractions[3]);
        }
        if (ImGui::CollapsingHeader("Hydrological Evolution History")) {
            const auto& history = field.history();
            const int start = std::max(
                0, static_cast<int>(history.size()) - 8);
            for (int i = start; i < static_cast<int>(history.size()); ++i) {
                const HydrologyEvolutionHistoryEntry& h =
                    history[static_cast<std::size_t>(i)];
                ImGui::BulletText(
                    "step %d / %.1f yr: flood %.0f m2 depth %.2f m, wetland "
                    "%.0f m2, delta %.0f m2, migration %.2f m, waterfalls %zu",
                    h.step, h.timeYears, h.floodAreaSquareMeters,
                    h.meanFloodDepthMeters, h.wetlandAreaSquareMeters,
                    h.deltaAreaSquareMeters, h.maxChannelMigrationMeters,
                    h.activeWaterfallCount);
            }
        }
    } else {
        ImGui::TextDisabled(
            "No applied dynamic hydrological landscape yet. Enable World "
            "Genesis or legacy Apply and press Generate World / Apply.");
    }

    ImGui::Separator();
    const int channelCount =
        static_cast<int>(HydrologyEvolutionDebugChannel::Count);
    std::vector<const char*> channelNames;
    for (int i = 0; i < channelCount; ++i) {
        channelNames.push_back(hydrologyEvolutionDebugChannelName(
            static_cast<HydrologyEvolutionDebugChannel>(i)));
    }
    int debugChannel = std::clamp(hydroEvoDebugChannel_, 0,
                                  channelCount - 1);
    if (ImGui::Combo("Hydrology Evolution Debug Channel", &debugChannel,
                     channelNames.data(), channelCount)) {
        hydroEvoDebugChannel_ = debugChannel;
        hydroEvoDebugMapDirty_ = true;
    }
    changed |= ImGuiComponents::SliderIntField(
        "Hydrology Evolution Debug Resolution",
        &hydroEvoDebugResolution_, 16, 96, "%d",
        "CPU diagnostic map resolution.");
    if (hydroEvoDebugMapDirty_ ||
        hydroEvoDebugField_ !=
            (hydroEvolution_ ? hydroEvolution_->field.get() : nullptr) ||
        hydroEvoDebugChannelLast_ != hydroEvoDebugChannel_ ||
        hydroEvoDebugResolutionLast_ != hydroEvoDebugResolution_) {
        refreshHydroEvoDebugMap();
    }
    if (!hydroEvoDebugMap_.empty()) {
        const int resolution = std::clamp(hydroEvoDebugResolution_, 8, 96);
        const float cell = 120.0f / static_cast<float>(resolution);
        const float mapSize = cell * resolution;
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        for (int row = 0; row < resolution; ++row) {
            for (int col = 0; col < resolution; ++col) {
                const std::uint32_t rgba = hydroEvoDebugMap_[
                    static_cast<std::size_t>(row) *
                        static_cast<std::size_t>(resolution) +
                    static_cast<std::size_t>(col)];
                const ImU32 color = IM_COL32(
                    static_cast<int>(rgba & 0xffu),
                    static_cast<int>((rgba >> 8u) & 0xffu),
                    static_cast<int>((rgba >> 16u) & 0xffu), 255);
                const ImVec2 a(origin.x + col * cell, origin.y + row * cell);
                draw->AddRectFilled(
                    a, ImVec2(a.x + cell + 0.5f, a.y + cell + 0.5f), color);
            }
        }
        draw->AddRect(origin, ImVec2(origin.x + mapSize, origin.y + mapSize),
                      IM_COL32(160, 170, 184, 255));
        ImGui::Dummy(ImVec2(mapSize, mapSize));
    }
    if (changed) hydroEvoDebugMapDirty_ = true;
}

void OpenWorldTerrainWidget::drawGeologicalTimeControls(bool& changed) {
    if (!ImGui::CollapsingHeader(
            "Geological Time Machine - Deep-Time Evolution (Phase 12)"))
        return;
    GeologicalTimelineConfig& time = draft_.geologicalTime;
    ImGui::TextWrapped(
        "Deterministic geological timeline: tectonic uplift/subsidence/"
        "mountain building, folding, faulting, sedimentation, compaction, "
        "glacial erosion/deposition, sea-level/coastal evolution, volcanic "
        "landforms and existing ErosionField hydraulic/thermal/weathering/"
        "river-incision events. Approximate CPU models, not full physical "
        "plate/mantle/ice/lava/ocean simulations; no per-frame evolution.");
    changed |= ImGuiComponents::CheckboxField(
        "Enable Geological Time", &time.enabled,
        "Run the geological time machine in World Genesis Stage E (or the "
        "legacy loader when World Genesis is disabled). Default off preserves "
        "exact legacy terrain.");
    if (!time.enabled) {
        if (changed) {
            geotimeDebugMapDirty_ = true;
            geologicalCrossSectionDirty_ = true;
        }
        return;
    }

    static const char* kPresetNames[] = {
        "Ancient Mountain Range", "Young Uplifted Mountains",
        "Eroded Plateau", "Glacial Alpine Landscape", "Volcanic Region",
        "Sedimentary Basin", "River-Carved Canyon", "Coastal Landscape"};
    int presetIndex = std::clamp(static_cast<int>(time.preset), 0,
                                 static_cast<int>(kGeologicalPresetCount) - 1);
    if (ImGuiComponents::ComboField(
            "Geological Preset", &presetIndex, kPresetNames,
            static_cast<int>(kGeologicalPresetCount),
            "Preset populates real event sequences and parameters; edit "
            "events below or regenerate to inspect the history.")) {
        applyGeologicalPreset(
            time, static_cast<GeologicalPreset>(presetIndex));
        geologicalSelectedEvent_ = 0;
        changed = true;
    }
    int seedValue = static_cast<int>(time.seed & 0x7fffffffu);
    if (ImGui::InputInt("Geological Seed", &seedValue, 1, 64)) {
        time.seed = static_cast<std::uint32_t>(seedValue & 0x7fffffff);
        changed = true;
    }
    float startAge = static_cast<float>(time.startAgeMa);
    float endAge = static_cast<float>(time.endAgeMa);
    if (ImGuiComponents::SliderFloatField(
            "Start Age (Ma)", &startAge, 0.0f, 100.0f, "%.2f Ma",
            "Older geological age label at simulation start.")) {
        time.startAgeMa = startAge;
        changed = true;
    }
    if (ImGuiComponents::SliderFloatField(
            "End Age (Ma)", &endAge, 0.0f, 100.0f, "%.2f Ma",
            "Younger geological age label at simulation end.")) {
        time.endAgeMa = endAge;
        changed = true;
    }
    changed |= ImGuiComponents::SliderFloatField(
        "Simulation Resolution (m)", &time.resolutionMeters, 32.0f, 512.0f,
        "%.0f m", "World-space geological simulation grid step.");
    float checkpointMyr = static_cast<float>(
        time.checkpointIntervalYears / 1.0e6);
    if (ImGuiComponents::SliderFloatField(
            "Checkpoint Interval (Myr)", &checkpointMyr, 0.25f, 10.0f,
            "%.2f Myr", "Automatic event-boundary checkpoint interval.")) {
        time.checkpointIntervalYears = checkpointMyr * 1.0e6;
        changed = true;
    }
    changed |= ImGuiComponents::SliderIntField(
        "Max Automatic Checkpoints", &time.maxCheckpoints, 1, 16, "%d",
        "Bounds retained automatic snapshots; intermediate steps are replayed "
        "deterministically rather than all kept in memory.");
    changed |= ImGuiComponents::SliderFloatField(
        "Simulation Speed", &time.simulationSpeed, 0.1f, 20.0f, "%.2f",
        "Timeline preview playback speed (geological simulation itself is "
        "CPU preprocessing, never per-frame).");
    changed |= ImGuiComponents::SliderFloatField(
        "Fallback Air Temperature (C)", &time.fallbackTemperatureC, -20.0f,
        30.0f, "%.1f C",
        "Sea-level temperature used for glacier eligibility when no existing "
        "ClimateField is supplied; height lapse is applied per event.");

    ImGui::Separator();
    ImGui::TextWrapped("Events (%zu) - select to edit; dependencies execute "
                       "in deterministic topological/start order.",
                       time.events.size());
    if (ImGui::Button("Add Event")) {
        GeologicalEvent event;
        int suffix = static_cast<int>(time.events.size()) + 1;
        do {
            event.id = "event-" + std::to_string(suffix++);
        } while (std::any_of(time.events.begin(), time.events.end(),
                             [&](const GeologicalEvent& e) {
                                 return e.id == event.id;
                             }));
        event.label = geologicalEventTypeName(event.type);
        event.startTimeYears = 0.0;
        event.durationYears = 1.0e6;
        event.influence.shape = GeologicalInfluenceShape::WholeMap;
        time.events.push_back(std::move(event));
        geologicalSelectedEvent_ =
            static_cast<int>(time.events.size()) - 1;
        changed = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Remove Event") && !time.events.empty()) {
        geologicalSelectedEvent_ = std::clamp(
            geologicalSelectedEvent_, 0,
            static_cast<int>(time.events.size()) - 1);
        time.events.erase(time.events.begin() + geologicalSelectedEvent_);
        geologicalSelectedEvent_ = std::clamp(
            geologicalSelectedEvent_, 0,
            std::max(0, static_cast<int>(time.events.size()) - 1));
        changed = true;
    }
    if (!time.events.empty()) {
        geologicalSelectedEvent_ = std::clamp(
            geologicalSelectedEvent_, 0,
            static_cast<int>(time.events.size()) - 1);
        std::vector<std::string> labels;
        std::vector<const char*> labelPtrs;
        for (const GeologicalEvent& event : time.events)
            labels.push_back(event.id + " - " +
                             geologicalEventTypeName(event.type));
        for (const std::string& label : labels) labelPtrs.push_back(label.c_str());
        if (ImGui::Combo("Edit Event", &geologicalSelectedEvent_,
                         labelPtrs.data(),
                         static_cast<int>(labelPtrs.size()))) {
            changed = true;
        }
        GeologicalEvent& event = time.events[
            static_cast<std::size_t>(geologicalSelectedEvent_)];
        ImGui::PushID(geologicalSelectedEvent_);
        changed |= ImGuiComponents::CheckboxField(
            "Event Enabled", &event.enabled,
            "Disabled events remain in the history/editor but are skipped.");
        changed |= ImGuiComponents::SliderFloatField(
            "Event Intensity", &event.intensity, 0.0f, 4.0f, "%.2f",
            "Global event intensity/duration scaling.");
        float eventStartAge = static_cast<float>(
            time.ageMaAtElapsed(event.startTimeYears));
        float eventDurationMa = static_cast<float>(
            event.durationYears / 1.0e6);
        if (ImGuiComponents::SliderFloatField(
                "Event Start Age (Ma)", &eventStartAge, 0.0f,
                static_cast<float>(time.startAgeMa), "%.2f Ma",
                "Geological age label at which the event begins.")) {
            event.startTimeYears = time.elapsedYearsAtAgeMa(eventStartAge);
            changed = true;
        }
        if (ImGuiComponents::SliderFloatField(
                "Event Duration (Myr)", &eventDurationMa, 0.05f, 40.0f,
                "%.2f Myr", "Event duration; affects fraction at selected age.")) {
            event.durationYears = eventDurationMa * 1.0e6;
            changed = true;
        }
        static const char* kEventTypes[] = {
            "Tectonic Uplift", "Tectonic Subsidence", "Mountain Building",
            "Folding", "Faulting", "Sedimentation", "Compaction",
            "Hydraulic Erosion", "Thermal Erosion", "Weathering",
            "River Incision", "Glacial", "Sea-Level Change", "Volcanic"};
        int typeIndex = std::clamp(static_cast<int>(event.type), 0,
                                   static_cast<int>(kGeologicalEventTypeCount) - 1);
        if (ImGui::Combo("Event Type", &typeIndex, kEventTypes,
                         static_cast<int>(kGeologicalEventTypeCount))) {
            event.type = static_cast<GeologicalEventType>(typeIndex);
            changed = true;
        }
        static const char* kShapeNames[] = {"Whole Map", "Circle", "Ellipse",
                                            "Band"};
        int shapeIndex = std::clamp(static_cast<int>(event.influence.shape), 0,
                                    static_cast<int>(GeologicalInfluenceShape::Count) - 1);
        if (ImGui::Combo("Spatial Influence", &shapeIndex, kShapeNames, 4)) {
            event.influence.shape =
                static_cast<GeologicalInfluenceShape>(shapeIndex);
            changed = true;
        }
        if (event.influence.shape != GeologicalInfluenceShape::WholeMap) {
            changed |= ImGuiComponents::SliderFloatField(
                "Influence Center X", &event.influence.centerX, -4096.0f,
                4096.0f, "%.0f m", "World X centre.");
            changed |= ImGuiComponents::SliderFloatField(
                "Influence Center Z", &event.influence.centerZ, -4096.0f,
                4096.0f, "%.0f m", "World Z centre.");
            changed |= ImGuiComponents::SliderFloatField(
                "Influence Radius X / Half-Width", &event.influence.radiusX,
                64.0f, 8192.0f, "%.0f m", "Circle radius / ellipse X / band width.");
            if (event.influence.shape == GeologicalInfluenceShape::Ellipse ||
                event.influence.shape == GeologicalInfluenceShape::Band) {
                changed |= ImGuiComponents::SliderFloatField(
                    "Influence Radius Z / Half-Length",
                    &event.influence.radiusZ, 64.0f, 8192.0f, "%.0f m",
                    "Ellipse Z radius / band half-length.");
            }
            changed |= ImGuiComponents::SliderFloatField(
                "Influence Orientation", &event.influence.orientationDegrees,
                -180.0f, 180.0f, "%.1f deg", "Band orientation.");
        }
        ImGui::Separator();
        switch (event.type) {
            case GeologicalEventType::TectonicUplift:
            case GeologicalEventType::TectonicSubsidence:
            case GeologicalEventType::MountainBuilding:
                changed |= ImGuiComponents::SliderFloatField(
                    "Vertical Displacement (m)", &event.verticalDisplacementMeters,
                    0.0f, 2500.0f, "%.0f m", "Broad regional deformation amplitude.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Deformation Wavelength (m)",
                    &event.deformationWavelengthMeters, 128.0f, 8192.0f,
                    "%.0f m", "Regional deformation wavelength.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Orientation (deg)", &event.orientationDegrees, -180.0f,
                    180.0f, "%.1f deg", "Range/fold orientation.");
                break;
            case GeologicalEventType::Folding: {
                static const char* kFoldStyles[] = {"Anticline", "Syncline"};
                int styleIndex =
                    event.foldStyle == GeologicalFoldStyle::Syncline ? 1 : 0;
                if (ImGui::Combo("Fold Style", &styleIndex, kFoldStyles, 2)) {
                    event.foldStyle = styleIndex == 1
                                          ? GeologicalFoldStyle::Syncline
                                          : GeologicalFoldStyle::Anticline;
                    changed = true;
                }
                changed |= ImGuiComponents::SliderFloatField(
                    "Fold Amplitude (m)", &event.foldAmplitudeMeters, 0.0f,
                    500.0f, "%.0f m", "Fold crest/trough displacement.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Fold Wavelength (m)", &event.foldWavelengthMeters, 128.0f,
                    8192.0f, "%.0f m", "Onlap wavelength perpendicular to axis.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Fold Orientation (deg)", &event.orientationDegrees,
                    -180.0f, 180.0f, "%.1f deg", "Fold axis orientation.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Fold Sharpness", &event.foldSharpness, 0.0f, 1.0f,
                    "%.2f", "Hinge sharpening.");
                break;
            }
            case GeologicalEventType::Faulting: {
                static const char* kFaultTypes[] = {"Normal", "Reverse",
                                                    "Strike-Slip"};
                int faultIndex = std::clamp(
                    static_cast<int>(event.faultType), 0, 2);
                if (ImGui::Combo("Fault Type", &faultIndex, kFaultTypes, 3)) {
                    event.faultType =
                        static_cast<GeologicalFaultType>(faultIndex);
                    changed = true;
                }
                changed |= ImGuiComponents::SliderFloatField(
                    "Fault Throw (m)", &event.faultThrowMeters, 0.0f, 600.0f,
                    "%.0f m", "Vertical offset across fault zone.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Fault Zone Width (m)", &event.faultZoneWidthMeters, 8.0f,
                    1024.0f, "%.0f m", "Smooth ramp width preserving SDF continuity.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Fault Length (m)", &event.faultLengthMeters, 64.0f,
                    8192.0f, "%.0f m", "Along-strike length.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Fault Strike (deg)", &event.faultStrikeDegrees, -180.0f,
                    180.0f, "%.1f deg", "Strike direction.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Strike-Slip Offset (m)", &event.strikeSlipMeters, -300.0f,
                    300.0f, "%.0f m", "Horizontal shear offset.");
                break;
            }
            case GeologicalEventType::Sedimentation:
            case GeologicalEventType::Compaction: {
                changed |= ImGuiComponents::SliderFloatField(
                    "Deposit Thickness (m)", &event.depositThicknessMeters,
                    0.0f, 400.0f, "%.0f m", "Layer thickness before compaction.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Compaction Fraction", &event.compactionFraction, 0.0f,
                    0.85f, "%.2f", "Porosity/thickness compaction approximation.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Layer Dip (deg)", &event.layerDipDegrees, -60.0f, 60.0f,
                    "%.1f deg", "Strata orientation metadata.");
                changed |= ImGuiComponents::CheckboxField(
                    "Unconformity Below", &event.unconformity,
                    "Mark this layer boundary as an unconformity.");
                break;
            }
            case GeologicalEventType::Volcanic:
                changed |= ImGuiComponents::SliderFloatField(
                    "Cone Height (m)", &event.volcanicConeHeightMeters, 0.0f,
                    1500.0f, "%.0f m", "Central cone height.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Cone Radius (m)", &event.volcanicConeRadiusMeters, 64.0f,
                    4096.0f, "%.0f m", "Central cone base radius.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Crater Radius (m)", &event.volcanicCraterRadiusMeters,
                    0.0f, 1024.0f, "%.0f m", "Crater radius.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Crater Depth (m)", &event.volcanicCraterDepthMeters, 0.0f,
                    300.0f, "%.0f m", "Crater depression depth.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Caldera Radius (m)", &event.volcanicCalderaRadiusMeters,
                    0.0f, 2048.0f, "%.0f m", "Caldera collapse radius (0 off).");
                changed |= ImGuiComponents::SliderFloatField(
                    "Lava Flow Length (m)", &event.lavaFlowLengthMeters, 0.0f,
                    4096.0f, "%.0f m", "Deterministic lava flow length.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Lava Flow Thickness (m)", &event.lavaFlowThicknessMeters,
                    0.0f, 120.0f, "%.0f m", "Solidified lava layer thickness.");
                break;
            case GeologicalEventType::Glacial:
                changed |= ImGuiComponents::SliderFloatField(
                    "Glacier Temperature Threshold (C)",
                    &event.glacierTemperatureThresholdC, -20.0f, 10.0f,
                    "%.1f C", "Temperature below which snow/ice persists.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Snow Accumulation Scale", &event.snowAccumulationScale,
                    0.0f, 4.0f, "%.2f", "Snow accumulation multiplier.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Glacier Flow Direction (deg)",
                    &event.glacierFlowDirectionDegrees, -180.0f, 180.0f,
                    "%.1f deg", "Directional bias added to downhill ice flow.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Glacier Erosion Intensity",
                    &event.glacierErosionIntensity, 0.0f, 4.0f, "%.2f",
                    "Valley/basin glacial erosion strength.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Moraine Fraction", &event.glacierMoraineFraction, 0.0f,
                    1.0f, "%.2f", "Terminal moraine share of till.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Till Thickness (m)", &event.glacierTillThicknessMeters,
                    0.0f, 80.0f, "%.0f m", "Glacial deposition thickness.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Lake Basin Depth (m)", &event.glacierLakeBasinDepthMeters,
                    0.0f, 80.0f, "%.0f m", "Proglacial overdeepening.");
                break;
            case GeologicalEventType::SeaLevelChange:
                changed |= ImGuiComponents::SliderFloatField(
                    "Target Sea Level (m)", &event.targetSeaLevelMeters,
                    -300.0f, 300.0f, "%.1f m", "Sea-level target at event end.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Coastal Erosion Strength",
                    &event.coastalErosionStrength, 0.0f, 2.0f, "%.2f",
                    "Wave/shoreline erosion approximation.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Coastal Deposition Strength",
                    &event.coastalDepositionStrength, 0.0f, 2.0f, "%.2f",
                    "Nearshore sediment accumulation strength.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Shoreline Band (m)", &event.shorelineBandMeters, 20.0f,
                    1000.0f, "%.0f m", "Coastal response distance from sea level.");
                break;
            case GeologicalEventType::HydraulicErosion:
            case GeologicalEventType::ThermalErosion:
            case GeologicalEventType::Weathering:
            case GeologicalEventType::RiverIncision:
                changed |= ImGuiComponents::SliderIntField(
                    "Erosion Iterations", &event.erosionIterations, 1, 16,
                    "%d", "Iterations of the existing ErosionField solver.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Erosion Intensity", &event.erosionIntensity, 0.0f, 4.0f,
                    "%.2f", "Overall erosion intensity.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Hydraulic Strength", &event.hydraulicStrength, 0.0f,
                    4.0f, "%.2f", "Hydraulic/river incision strength.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Thermal Strength", &event.thermalStrength, 0.0f, 4.0f,
                    "%.2f", "Thermal slope relaxation strength.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Weathering Strength", &event.weatheringStrength, 0.0f,
                    4.0f, "%.2f", "Rock weathering strength.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Max Erosion Depth (m)", &event.maxErosionDepthMeters,
                    0.0f, 80.0f, "%.0f m", "Per-event erosion cap.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Rock Resistance Scale", &event.rockResistanceScale,
                    0.25f, 3.0f, "%.2f", "Multiplier on strata rock resistance.");
                changed |= ImGuiComponents::SliderFloatField(
                    "Erosion Rate Scale", &event.erosionRateScale, 0.25f,
                    3.0f, "%.2f", "Climate/vegetation/geology erosion-rate scale.");
                break;
            default:
                break;
        }
        ImGui::PopID();
    }

    ImGui::Separator();
    ImGui::TextWrapped("Timeline preview, checkpoint navigation and inspection "
                       "(actual simulated snapshots only).");
    if (geologicalEvolution_ && geologicalEvolution_->valid &&
        geologicalEvolution_->initialState && geologicalEvolution_->finalState) {
        std::vector<const GeologicalState*> states;
        std::vector<std::string> labels;
        std::vector<double> ages;
        states.push_back(geologicalEvolution_->initialState.get());
        labels.push_back("Initial");
        ages.push_back(geologicalEvolution_->initialState->currentAgeMa());
        for (const GeologicalCheckpoint& checkpoint :
             geologicalEvolution_->checkpoints) {
            states.push_back(&checkpoint.state);
            labels.push_back(checkpoint.name);
            ages.push_back(checkpoint.ageMa);
        }
        states.push_back(geologicalEvolution_->finalState.get());
        labels.push_back("Final");
        ages.push_back(geologicalEvolution_->finalState->currentAgeMa());
        const int stateCount = static_cast<int>(states.size());
        geologicalPreviewIndex_ =
            std::clamp(geologicalPreviewIndex_, 0, stateCount - 1);
        double minAge = ages.front();
        double maxAge = ages.front();
        for (double age : ages) {
            minAge = std::min(minAge, age);
            maxAge = std::max(maxAge, age);
        }
        if (geologicalPreviewAgeMa_ < minAge ||
            geologicalPreviewAgeMa_ > maxAge) {
            geologicalPreviewAgeMa_ = ages[static_cast<std::size_t>(
                geologicalPreviewIndex_)];
        }
        if (geologicalTimelinePlaying_) {
            const float dt = std::min(ImGui::GetIO().DeltaTime, 0.1f);
            const double span = std::max(0.01, maxAge - minAge);
            geologicalPreviewAgeMa_ -=
                static_cast<double>(dt) * time.simulationSpeed *
                std::max(0.05, span * 0.06);
            if (geologicalPreviewAgeMa_ <= minAge) {
                geologicalPreviewAgeMa_ = minAge;
                geologicalTimelinePlaying_ = false;
            }
            geologicalPreviewIndex_ =
                geologicalSnapshotIndexForAge(geologicalPreviewAgeMa_);
            geologicalPreviewAgeMa_ =
                ages[static_cast<std::size_t>(geologicalPreviewIndex_)];
        }
        if (ImGui::Button(geologicalTimelinePlaying_
                              ? "Pause Simulation Preview"
                              : "Resume / Play Simulation Preview")) {
            geologicalTimelinePlaying_ = !geologicalTimelinePlaying_;
        }
        ImGui::SameLine();
        if (ImGui::Button("Reset Simulation Preview")) {
            geologicalTimelinePlaying_ = false;
            geologicalPreviewIndex_ = 0;
            geologicalPreviewAgeMa_ = ages.front();
            geotimeDebugMapDirty_ = true;
            geologicalCrossSectionDirty_ = true;
        }
        float ageSlider = static_cast<float>(geologicalPreviewAgeMa_);
        if (ImGuiComponents::SliderFloatField(
                "Timeline Age (Ma)", &ageSlider, static_cast<float>(minAge),
                static_cast<float>(maxAge), "%.2f Ma",
                "Scrub available deterministic snapshots (initial, automatic "
                "checkpoints, final).")) {
            geologicalTimelinePlaying_ = false;
            geologicalPreviewAgeMa_ = ageSlider;
            geologicalPreviewIndex_ =
                geologicalSnapshotIndexForAge(geologicalPreviewAgeMa_);
            geologicalPreviewAgeMa_ =
                ages[static_cast<std::size_t>(geologicalPreviewIndex_)];
            geotimeDebugMapDirty_ = true;
            geologicalCrossSectionDirty_ = true;
        }
        std::vector<const char*> snapshotPtrs;
        for (const std::string& label : labels)
            snapshotPtrs.push_back(label.c_str());
        int snapshotChoice = geologicalPreviewIndex_;
        if (ImGui::Combo("Inspect Snapshot", &snapshotChoice,
                         snapshotPtrs.data(), stateCount)) {
            geologicalPreviewIndex_ = snapshotChoice;
            geologicalPreviewAgeMa_ =
                ages[static_cast<std::size_t>(snapshotChoice)];
            geologicalTimelinePlaying_ = false;
            geotimeDebugMapDirty_ = true;
            geologicalCrossSectionDirty_ = true;
        }
        if (ImGui::Button("Create Checkpoint Marker")) {
            const int suffix =
                static_cast<int>(geologicalManualCheckpointNames_.size()) + 1;
            geologicalManualCheckpointNames_.push_back(
                "ui-checkpoint-" + std::to_string(suffix));
            geologicalManualCheckpointAges_.push_back(
                geologicalPreviewAgeMa_);
            geologicalManualCheckpointSelection_ = static_cast<int>(
                geologicalManualCheckpointNames_.size()) - 1;
        }
        ImGui::SameLine();
        if (!geologicalManualCheckpointNames_.empty() &&
            ImGui::Button("Restore Checkpoint Marker")) {
            geologicalManualCheckpointSelection_ = std::clamp(
                geologicalManualCheckpointSelection_, 0,
                static_cast<int>(geologicalManualCheckpointNames_.size()) - 1);
            geologicalPreviewAgeMa_ = geologicalManualCheckpointAges_[
                static_cast<std::size_t>(
                    geologicalManualCheckpointSelection_)];
            geologicalPreviewIndex_ =
                geologicalSnapshotIndexForAge(geologicalPreviewAgeMa_);
            geologicalTimelinePlaying_ = false;
            geotimeDebugMapDirty_ = true;
            geologicalCrossSectionDirty_ = true;
        }
        if (!geologicalManualCheckpointNames_.empty()) {
            std::vector<const char*> markerPtrs;
            for (const std::string& marker : geologicalManualCheckpointNames_)
                markerPtrs.push_back(marker.c_str());
            ImGui::Combo("Checkpoint Marker",
                         &geologicalManualCheckpointSelection_,
                         markerPtrs.data(),
                         static_cast<int>(markerPtrs.size()));
        }
        const GeologicalState* state = geologicalInspectionState();
        if (state && state->valid()) {
            ImGui::Text(
                "Viewing: %s  |  age %.2f Ma  |  elapsed %.2f Myr  |  "
                "events %zu  |  layers %zu  |  sea level %.1f m  |  "
                "sim %.2f ms (CPU)",
                labels[static_cast<std::size_t>(geologicalPreviewIndex_)].c_str(),
                state->currentAgeMa(),
                state->elapsedTimeYears() / 1.0e6,
                state->eventRecords().size(), state->layers().size(),
                state->seaLevelMeters(),
                geologicalEvolution_->simulationMs);

            ImGui::Separator();
            changed |= ImGuiComponents::SliderFloatField(
                "Sample X (m)", &geologicalSampleXZ_[0], -4096.0f, 4096.0f,
                "%.0f m", "Location inspect X.");
            changed |= ImGuiComponents::SliderFloatField(
                "Sample Z (m)", &geologicalSampleXZ_[1], -4096.0f, 4096.0f,
                "%.0f m", "Location inspect Z.");
            GeologicalSample sample;
            if (state->sample(geologicalSampleXZ_[0], geologicalSampleXZ_[1],
                              sample) &&
                sample.valid) {
                ImGui::Text(
                    "Surface %.1f m (initial %.1f m), uplift %.1f, "
                    "subsidence %.1f, fold %.1f, fault %.1f, erosion %.1f, "
                    "deposition %.1f, glacier %.1f m (extent %.2f), "
                    "volcanic %.1f m, resistance %.2f",
                    sample.elevationMeters, sample.initialElevationMeters,
                    sample.tectonicUpliftMeters,
                    sample.tectonicSubsidenceMeters, sample.foldingMeters,
                    sample.faultDisplacementMeters, sample.erosionDepthMeters,
                    sample.depositionHeightMeters,
                    sample.glacierThicknessMeters, sample.glacierExtent,
                    sample.volcanicThicknessMeters,
                    sample.geologicalResistance);
                if (sample.flooded)
                    ImGui::TextDisabled("Flooded: water depth %.1f m",
                                        sample.waterDepthMeters);
            }
            GeologicalColumnSample column;
            if (state->sampleColumn(geologicalSampleXZ_[0],
                                    geologicalSampleXZ_[1], column, 512.0f) &&
                column.valid) {
                ImGui::TextDisabled(
                    "Column: substrate top %.1f m, deposits %.1f m, "
                    "weathering %.1f m, surface %s",
                    column.substrateTopElevationMeters,
                    column.totalDepositThicknessMeters,
                    column.weatheringDepthMeters,
                    geologicalDepositTypeName(column.currentSurfaceDeposit));
                const int maxLayers =
                    std::min<int>(static_cast<int>(column.layers.size()), 8);
                for (int i = 0; i < maxLayers; ++i) {
                    const GeologicalLayerSample& layer =
                        column.layers[static_cast<std::size_t>(i)];
                    ImGui::BulletText(
                        "%s (%s, %s) top %.1f m / %.1f m / age %.2f Ma / "
                        "R %.2f%s",
                        layer.name.c_str(),
                        geologicalDepositTypeName(layer.depositType),
                        geologicalClassName(layer.material), layer.topElevationMeters,
                        layer.thicknessMeters, layer.depositionAgeMa,
                        layer.resistance,
                        layer.exposedAtSurface ? " [exposed]" : "");
                }
            }
            if (ImGui::CollapsingHeader("Event History / Location Effects")) {
                if (state->eventRecords().empty()) {
                    ImGui::TextDisabled("No events applied yet.");
                } else {
                    for (const GeologicalEventRecord& record :
                         state->eventRecords()) {
                        float weight = 1.0f;
                        for (const GeologicalEvent& event : time.events) {
                            if (event.id == record.id) {
                                weight = event.influence.weightAt(
                                    geologicalSampleXZ_[0],
                                    geologicalSampleXZ_[1], state->bounds());
                                break;
                            }
                        }
                        ImGui::BulletText(
                            "%s: %s, applied %.0f%%, local weight %.2f, "
                            "delta %.1f..%.1f m, cells %zu",
                            record.id.c_str(),
                            geologicalEventTypeName(record.type),
                            record.appliedFraction * 100.0, weight,
                            record.minHeightDeltaMeters,
                            record.maxHeightDeltaMeters,
                            record.impactedCells);
                    }
                }
            }
        }
    } else {
        ImGui::TextDisabled(
            "No applied geological evolution yet. Enable World Genesis (or "
            "legacy Apply) and press Generate World / Apply / Regenerate "
            "Terrain to build the timeline.");
    }

    ImGui::Separator();
    ImGui::TextWrapped("Geological visualization (CPU diagnostics, actual "
                       "simulated state; no new GPU passes/textures).");
    changed |= ImGuiComponents::SliderFloatField(
        "Cross-Section Start X", &geologicalCrossSectionSettings_.startX,
        -4096.0f, 4096.0f, "%.0f m", "Cross-section line start X.");
    changed |= ImGuiComponents::SliderFloatField(
        "Cross-Section Start Z", &geologicalCrossSectionSettings_.startZ,
        -4096.0f, 4096.0f, "%.0f m", "Cross-section line start Z.");
    changed |= ImGuiComponents::SliderFloatField(
        "Cross-Section End X", &geologicalCrossSectionSettings_.endX,
        -4096.0f, 4096.0f, "%.0f m", "Cross-section line end X.");
    changed |= ImGuiComponents::SliderFloatField(
        "Cross-Section End Z", &geologicalCrossSectionSettings_.endZ,
        -4096.0f, 4096.0f, "%.0f m", "Cross-section line end Z.");
    changed |= ImGuiComponents::CheckboxField(
        "Cross-Section Water Fill", &geologicalCrossSectionSettings_.showWater,
        "Color water between terrain surface and simulated sea level.");
    if (geologicalCrossSectionDirty_ ||
        geologicalCrossSectionState_ != geologicalInspectionState()) {
        refreshGeologicalCrossSection();
    }
    if (!geologicalCrossSectionPixels_.empty()) {
        const int w = 64;
        const int h = 28;
        if (static_cast<int>(geologicalCrossSectionPixels_.size()) == w * h) {
            const float cell = 3.0f;
            ImDrawList* draw = ImGui::GetWindowDrawList();
            const ImVec2 origin = ImGui::GetCursorScreenPos();
            for (int row = 0; row < h; ++row) {
                for (int col = 0; col < w; ++col) {
                    const std::uint32_t rgba =
                        geologicalCrossSectionPixels_[
                            static_cast<std::size_t>(row) *
                                static_cast<std::size_t>(w) +
                            static_cast<std::size_t>(col)];
                    const ImU32 color = IM_COL32(
                        static_cast<int>(rgba & 0xffu),
                        static_cast<int>((rgba >> 8u) & 0xffu),
                        static_cast<int>((rgba >> 16u) & 0xffu), 255);
                    const ImVec2 a(origin.x + col * cell,
                                   origin.y + row * cell);
                    draw->AddRectFilled(a, ImVec2(a.x + cell + 0.5f,
                                                 a.y + cell + 0.5f), color);
                }
            }
            draw->AddRect(origin,
                          ImVec2(origin.x + w * cell, origin.y + h * cell),
                          IM_COL32(170, 180, 194, 255));
            ImGui::Dummy(ImVec2(w * cell, h * cell));
            ImGui::SameLine();
            ImGui::TextDisabled("Vertical cross-section (actual strata, "
                                "surface, sea level, structures)");
        }
    }

    const int channelCount =
        static_cast<int>(GeologicalDebugChannel::Count);
    std::vector<const char*> channelPtrs;
    for (int i = 0; i < channelCount; ++i) {
        channelPtrs.push_back(geologicalDebugChannelName(
            static_cast<GeologicalDebugChannel>(i)));
    }
    int debugChannel = std::clamp(geotimeDebugChannel_, 0,
                                  channelCount - 1);
    if (ImGui::Combo("Geological Debug Channel", &debugChannel,
                     channelPtrs.data(), channelCount)) {
        geotimeDebugChannel_ = debugChannel;
        geotimeDebugMapDirty_ = true;
    }
    changed |= ImGuiComponents::SliderIntField(
        "Geological Debug Resolution", &geotimeDebugResolution_, 16, 96,
        "%d", "CPU diagnostic map resolution.");
    if (geotimeDebugMapDirty_ ||
        geotimeDebugState_ != geologicalInspectionState() ||
        geotimeDebugChannelLast_ != geotimeDebugChannel_ ||
        geotimeDebugResolutionLast_ != geotimeDebugResolution_) {
        refreshGeotimeDebugMap();
    }
    if (!geotimeDebugMap_.empty()) {
        const int resolution = std::clamp(geotimeDebugResolution_, 8, 96);
        const float cell = 120.0f / static_cast<float>(resolution);
        const float mapSize = cell * resolution;
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        for (int row = 0; row < resolution; ++row) {
            for (int col = 0; col < resolution; ++col) {
                const std::uint32_t rgba = geotimeDebugMap_[
                    static_cast<std::size_t>(row) *
                        static_cast<std::size_t>(resolution) +
                    static_cast<std::size_t>(col)];
                const ImU32 color = IM_COL32(
                    static_cast<int>(rgba & 0xffu),
                    static_cast<int>((rgba >> 8u) & 0xffu),
                    static_cast<int>((rgba >> 16u) & 0xffu), 255);
                const ImVec2 a(origin.x + col * cell, origin.y + row * cell);
                draw->AddRectFilled(
                    a, ImVec2(a.x + cell + 0.5f, a.y + cell + 0.5f), color);
            }
        }
        draw->AddRect(origin, ImVec2(origin.x + mapSize, origin.y + mapSize),
                      IM_COL32(160, 170, 184, 255));
        ImGui::Dummy(ImVec2(mapSize, mapSize));
    }
    if (changed) {
        geotimeDebugMapDirty_ = true;
        geologicalCrossSectionDirty_ = true;
    }
}

void OpenWorldTerrainWidget::drawPhase9AtmosphereControls() {
    if (!ImGui::CollapsingHeader("Atmosphere, Sky & Volumetric Weather (Phase 9)"))
        return;
    if (!liveAtmosphere_ && !liveClouds_ && !liveWeather_) {
        ImGui::TextDisabled("Live atmosphere controls are unavailable until an "
                            "Open World scene is active.");
        return;
    }
    ImGui::TextWrapped(
        "Physically based atmosphere, sky and volumetric weather controls "
        "applied live to the active Open World scene. Scene-local weather "
        "presets, terrain regeneration and the existing renderers are preserved.");

    if (liveAtmosphere_) {
        AtmosphereSettings& a = *liveAtmosphere_;
        const char* modelNames[] = {"Artistic Gradient", "Physical Scattering"};
        int model = a.model == AtmosphereModel::PhysicalScattering ? 1 : 0;
        if (ImGui::Combo("Atmospheric Model", &model, modelNames, 2)) {
            a.model = model == 1 ? AtmosphereModel::PhysicalScattering
                                 : AtmosphereModel::ArtisticGradient;
        }
        const char* qualityNames[] = {"Low", "Medium", "High", "Ultra"};
        int quality = std::clamp(static_cast<int>(a.quality), 0, 3);
        if (ImGui::Combo("Atmosphere Quality", &quality, qualityNames, 4)) {
            a.quality = static_cast<AtmosphereQuality>(quality);
        }
        ImGui::DragFloat("Atmospheric Density (scatter x)", &a.scatteringScale,
                         0.01f, 0.0f, 8.0f, "%.2f");
        glm::vec3 rayleighMicro = a.rayleigh * 1.0e6f;
        if (ImGui::DragFloat3("Rayleigh (1e-6/m)", &rayleighMicro.x, 0.1f,
                              0.0f, 100.0f, "%.2f")) {
            a.rayleigh = glm::max(rayleighMicro, glm::vec3(0.0f)) * 1.0e-6f;
        }
        float mieMicro = a.mie.x * 1.0e6f;
        if (ImGui::DragFloat("Mie (1e-6/m)", &mieMicro, 0.05f, 0.0f, 60.0f,
                             "%.2f")) {
            a.mie = glm::vec3(std::max(mieMicro, 0.0f) * 1.0e-6f);
        }
        ImGui::SliderFloat("Mie Anisotropy", &a.mieAnisotropy, -0.95f, 0.95f,
                           "%.2f");
        ImGui::SliderFloat("Absorption (ozone)", &a.absorption, 0.0f, 4.0f,
                           "%.2f");
        ImGui::SliderFloat("Multiple Scattering", &a.multiScattering, 0.0f,
                           2.0f, "%.2f");
        ImGui::SliderFloat("Sky Exposure", &a.skyExposure, 0.1f, 3.0f, "%.2f");
        ImGui::SliderFloat("Sun Atmospheric Attenuation",
                           &a.sunAttenuation, 0.0f, 1.0f, "%.2f");
        ImGui::SliderFloat("Ambient Sky Lighting", &a.ambientSkyLight, 0.0f,
                           1.0f, "%.2f");
        ImGui::SliderFloat("Fog Density (1/m @ alt)", &a.density, 0.0f,
                           0.0015f, "%.6f");
        ImGui::SliderFloat("Fog Reference Altitude (m)",
                           &a.referenceAltitude, -1000.0f, 6000.0f, "%.0f m");
        ImGui::SliderFloat("Terrain Fog Density (1/m)",
                           &a.localFogDensity, 0.0f, 0.0015f, "%.6f");
        ImGui::SliderFloat("Terrain Fog Height (m)",
                           &a.localFogHeight, 5.0f, 500.0f, "%.0f m");
        ImGui::SliderFloat("Terrain Fog Range (m)",
                           &a.localFogRange, 100.0f, 12000.0f, "%.0f m");
        ImGui::SliderFloat("Terrain Fog Wind Response",
                           &a.localFogWindResponse, 0.0f, 4.0f, "%.2f");
        ImGui::Checkbox("Atmosphere Enabled", &a.enabled);
    }

    if (liveSky_) {
        SkySettings& s = *liveSky_;
        ImGui::SliderFloat("Sun Flare", &s.sunFlare, 0.0f, 2.0f, "%.2f");
    }
    if (liveLights_) {
        if (lighting::DirectionalLight* sun = liveLights_->firstDirectional()) {
            float azimuth = 0.0f, elevation = 0.0f;
            sun->getHorizonSpherical(azimuth, elevation);
            bool changed = false;
            if (ImGui::SliderFloat("Sun Azimuth (deg)", &azimuth, 0.0f,
                                   360.0f, "%.1f deg")) changed = true;
            if (ImGui::SliderFloat("Sun Elevation (deg)", &elevation, -30.0f,
                                   90.0f, "%.1f deg")) changed = true;
            if (changed) sun->setFromHorizonSpherical(azimuth, elevation);
            float intensity = sun->getIntensity();
            if (ImGui::SliderFloat("Sun Intensity", &intensity, 0.0f, 4.0f,
                                   "%.2f")) {
                sun->setIntensity(intensity);
            }
        }
    }
    if (getObserverAltitude_ && setObserverAltitude_) {
        float altitude = getObserverAltitude_();
        if (ImGui::SliderFloat("Observer Altitude (m)", &altitude, -100.0f,
                               6000.0f, "%.0f m")) {
            setObserverAltitude_(altitude);
        }
    }
    if (liveWeather_) {
        weather::WeatherSystem& w = *liveWeather_;
        const int tod = std::clamp(static_cast<int>(w.timeOfDay()), 0,
                                   weather::kTimeOfDayCount - 1);
        int newTod = tod;
        if (ImGui::Combo("Time of Day", &newTod, weather::kTimeOfDayNames,
                         weather::kTimeOfDayCount)) {
            w.setTimeOfDay(static_cast<weather::TimeOfDay>(newTod));
        }
        const int preset = std::clamp(static_cast<int>(w.preset()), 0,
                                      weather::kPresetCount - 1);
        int newPreset = preset;
        if (ImGui::Combo("Weather Preset", &newPreset, weather::kPresetNames,
                         weather::kPresetCount)) {
            w.setPreset(static_cast<weather::Preset>(newPreset));
        }
        ImGui::SliderFloat("Atmospheric Visibility Scale",
                           &w.precipitationSettings().visibilityScale, 0.05f,
                           1.0f, "%.2f");
    }

    if (liveClouds_) {
        CloudSettings& c = *liveClouds_;
        ImGui::SliderFloat("Cloud Coverage (low)", &c.lowCoverage, 0.0f, 1.0f,
                           "%.2f");
        ImGui::SliderFloat("Cloud Altitude (low base, m)",
                           &c.lowBaseHeight, 200.0f, 6000.0f, "%.0f m");
        ImGui::SliderFloat("Cloud Thickness (low, m)",
                           &c.lowThickness, 50.0f, 2500.0f, "%.0f m");
        ImGui::SliderFloat("Cloud Density (low)", &c.lowDensity, 0.0f, 3.0f,
                           "%.2f");
        ImGui::SliderFloat("Cloud Density Scale", &c.densityScale, 0.0f, 3.0f,
                           "%.2f");
        ImGui::SliderFloat("Cloud Wind Response", &c.windResponse, 0.0f,
                           10.0f, "%.2f");
        ImGui::SliderFloat("Cloud Wind Time Scale", &c.timeScale, 0.0f, 0.2f,
                           "%.3f");
        ImGui::SliderFloat("Cloud Shadow Strength", &c.shadowStrength, 0.0f,
                           1.0f, "%.2f");
    }
    if (liveWind_) {
        ImGui::SliderFloat("Shared Wind Speed (m/s)",
                           &liveWind_->fbmAmplitude, 0.0f, 40.0f, "%.1f m/s");
        ImGui::SliderFloat("Shared Wind Evolution", &liveWind_->speed, 0.0f,
                           4.0f, "%.2f");
        ImGui::TextDisabled("Cloud/wind direction follows the shared vector wind field.");
    }
    if (liveDebugMode_) {
        const char* dbgNames[] = {
            "Default (live)", "Atmospheric Scattering", "Cloud Density",
            "Cloud Shadows", "Fog Density (global + terrain)",
            "Atmospheric Extinction", "Precipitation Density"};
        const int dbgValues[] = {
            static_cast<int>(DebugMode::None),
            static_cast<int>(DebugMode::AtmosphereScattering),
            static_cast<int>(DebugMode::CloudFinalDensity),
            static_cast<int>(DebugMode::CloudShadows),
            static_cast<int>(DebugMode::AtmosphereFogDensity),
            static_cast<int>(DebugMode::AtmosphereExtinction),
            static_cast<int>(DebugMode::PrecipitationDensity)};
        int choice = phase9DebugChoice_;
        for (int i = 0; i < 7; ++i) {
            if (*liveDebugMode_ == dbgValues[i]) choice = i;
        }
        if (ImGui::Combo("Atmosphere Debug View", &choice, dbgNames, 7)) {
            phase9DebugChoice_ = choice;
            *liveDebugMode_ = dbgValues[choice];
        }
    }
}

void OpenWorldTerrainWidget::drawGeologicalValidationOverlay() {
    if (!geologicalValidationApplied_) {
        geologicalValidationApplied_ = true;
        if (const char* idx = std::getenv("VULKAN_GEOLOGY_SNAPSHOT_INDEX"))
            geologicalPreviewIndex_ = std::max(0, std::atoi(idx));
        if (const char* channel = std::getenv("VULKAN_GEOLOGY_DEBUG_CHANNEL"))
            geotimeDebugChannel_ = std::max(0, std::atoi(channel));
        if (const char* res = std::getenv("VULKAN_GEOLOGY_DEBUG_RES"))
            geotimeDebugResolution_ = std::clamp(std::atoi(res), 16, 96);
        geologicalCrossSectionSettings_.startX = -3200.0f;
        geologicalCrossSectionSettings_.startZ = 0.0f;
        geologicalCrossSectionSettings_.endX = 3200.0f;
        geologicalCrossSectionSettings_.endZ = 0.0f;
        geologicalCrossSectionSettings_.showWater = true;
        geotimeDebugMapDirty_ = true;
        geologicalCrossSectionDirty_ = true;
    }

    ImGui::SetNextWindowPos(ImVec2(16.0f, 50.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(700.0f, 660.0f), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.94f);
    static bool overlayOpen = true;
    WindowGuard guard("Geology & Timeline Validation (Tasks 27-29)", &overlayOpen,
                      ImGuiWindowFlags_NoCollapse);
    if (!guard.visible()) return;
    ImGui::PushID("geology-validation-overlay");

    const GeologicalTimelineConfig& time = applied_.geologicalTime.enabled
                                               ? applied_.geologicalTime
                                               : draft_.geologicalTime;
    ImGui::Text("Scenario: %s  |  preset=%s  events=%zu  seed=%u",
                geologicalPresetName(time.preset),
                geologicalPresetKey(time.preset), time.events.size(),
                static_cast<unsigned>(time.seed));
    ImGui::Text("Timeline: %.2f -> %.2f Ma, resolution=%.0f m, maxCheckpoints=%d, checkpointInterval=%.2f Myr",
                time.startAgeMa, time.endAgeMa, time.resolutionMeters,
                time.maxCheckpoints, time.checkpointIntervalYears / 1.0e6);

    if (!geologicalEvolution_ || !geologicalEvolution_->valid ||
        !geologicalEvolution_->initialState ||
        !geologicalEvolution_->finalState) {
        ImGui::TextDisabled("No applied geological evolution for this scene.");
        ImGui::PopID();
        return;
    }

    std::vector<const GeologicalState*> states;
    std::vector<std::string> labels;
    std::vector<double> ages;
    states.push_back(geologicalEvolution_->initialState.get());
    labels.push_back("Initial");
    ages.push_back(geologicalEvolution_->initialState->currentAgeMa());
    for (const GeologicalCheckpoint& checkpoint :
         geologicalEvolution_->checkpoints) {
        states.push_back(&checkpoint.state);
        labels.push_back(checkpoint.name);
        ages.push_back(checkpoint.ageMa);
    }
    states.push_back(geologicalEvolution_->finalState.get());
    labels.push_back("Final");
    ages.push_back(geologicalEvolution_->finalState->currentAgeMa());
    const int stateCount = static_cast<int>(states.size());
    geologicalPreviewIndex_ =
        std::clamp(geologicalPreviewIndex_, 0, stateCount - 1);
    geologicalPreviewAgeMa_ =
        ages[static_cast<std::size_t>(geologicalPreviewIndex_)];

    if (ImGui::Button("<< Prev")) {
        geologicalPreviewIndex_ =
            (geologicalPreviewIndex_ + stateCount - 1) % stateCount;
        geologicalPreviewAgeMa_ =
            ages[static_cast<std::size_t>(geologicalPreviewIndex_)];
        geotimeDebugMapDirty_ = true;
        geologicalCrossSectionDirty_ = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Next >>")) {
        geologicalPreviewIndex_ = (geologicalPreviewIndex_ + 1) % stateCount;
        geologicalPreviewAgeMa_ =
            ages[static_cast<std::size_t>(geologicalPreviewIndex_)];
        geotimeDebugMapDirty_ = true;
        geologicalCrossSectionDirty_ = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Initial")) {
        geologicalPreviewIndex_ = 0;
        geologicalPreviewAgeMa_ = ages.front();
        geotimeDebugMapDirty_ = true;
        geologicalCrossSectionDirty_ = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Final")) {
        geologicalPreviewIndex_ = stateCount - 1;
        geologicalPreviewAgeMa_ = ages.back();
        geotimeDebugMapDirty_ = true;
        geologicalCrossSectionDirty_ = true;
    }
    ImGui::SameLine();
    std::vector<const char*> snapshotPtrs;
    for (const std::string& label : labels) snapshotPtrs.push_back(label.c_str());
    int snapshotChoice = geologicalPreviewIndex_;
    if (ImGui::Combo("Snapshot", &snapshotChoice, snapshotPtrs.data(),
                     stateCount)) {
        geologicalPreviewIndex_ = snapshotChoice;
        geologicalPreviewAgeMa_ =
            ages[static_cast<std::size_t>(geologicalPreviewIndex_)];
        geotimeDebugMapDirty_ = true;
        geologicalCrossSectionDirty_ = true;
    }

    const GeologicalState* state = geologicalInspectionState();
    if (!state) {
        ImGui::TextDisabled("Selected snapshot unavailable.");
        ImGui::PopID();
        return;
    }
    ImGui::Text("Viewing '%s': age %.2f Ma  elapsed %.2f Myr  events %zu  layers %zu  sea %.1f m  state %zu B  sim %.2f ms",
                labels[static_cast<std::size_t>(geologicalPreviewIndex_)].c_str(),
                state->currentAgeMa(), state->elapsedTimeYears() / 1.0e6,
                state->eventRecords().size(), state->layers().size(),
                state->seaLevelMeters(), state->memoryBytes(),
                geologicalEvolution_->simulationMs);

    const GeologicalStateComparison cmp =
        compareGeologicalStates(*geologicalEvolution_->initialState, *state);
    if (cmp.valid) {
        ImGui::Text("Initial vs selected: dH max %.1f m meanAbs %.1f meanSigned %.1f | river %.2f soil %.2f erosion %.1f resistance %.3f | strataSame=%s",
                    cmp.maxHeightDifferenceMeters,
                    cmp.meanHeightDifferenceMeters,
                    cmp.signedMeanHeightDifferenceMeters,
                    cmp.maxRiverIncisionDifferenceMeters,
                    cmp.maxSoilDepthDifferenceMeters,
                    cmp.maxErosionDifferenceMeters,
                    cmp.meanResistanceDifference,
                    cmp.identicalStratigraphy ? "yes" : "no");
    }

    // Cross-section and debug map (same deterministic CPU renderers as the
    // interactive Phase 12 controls, drawn larger for native-resolution review).
    refreshGeologicalCrossSection();
    if (!geologicalCrossSectionPixels_.empty()) {
        const int w = 64;
        const int h = 28;
        const float cell = 4.0f;
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        if (static_cast<int>(geologicalCrossSectionPixels_.size()) == w * h) {
            for (int row = 0; row < h; ++row) {
                for (int col = 0; col < w; ++col) {
                    const std::uint32_t rgba =
                        geologicalCrossSectionPixels_[
                            static_cast<std::size_t>(row) * w + col];
                    const ImU32 color = IM_COL32(
                        static_cast<int>(rgba & 0xffu),
                        static_cast<int>((rgba >> 8u) & 0xffu),
                        static_cast<int>((rgba >> 16u) & 0xffu), 255);
                    const ImVec2 a(origin.x + col * cell,
                                   origin.y + row * cell);
                    draw->AddRectFilled(
                        a, ImVec2(a.x + cell + 0.5f, a.y + cell + 0.5f),
                        color);
                }
            }
            draw->AddRect(origin, ImVec2(origin.x + w * cell,
                                         origin.y + h * cell),
                          IM_COL32(180, 190, 204, 255));
            ImGui::Dummy(ImVec2(w * cell, h * cell));
            ImGui::SameLine();
            ImGui::BeginGroup();
            ImGui::TextUnformatted("Cross-section (X -3200..3200, Z 0)");
            const int channelCount =
                static_cast<int>(GeologicalDebugChannel::Count);
            std::vector<const char*> channelPtrs;
            for (int i = 0; i < channelCount; ++i)
                channelPtrs.push_back(geologicalDebugChannelName(
                    static_cast<GeologicalDebugChannel>(i)));
            int channel = std::clamp(geotimeDebugChannel_, 0,
                                     channelCount - 1);
            if (ImGui::Combo("Debug channel", &channel,
                             channelPtrs.data(), channelCount)) {
                geotimeDebugChannel_ = channel;
                geotimeDebugMapDirty_ = true;
            }
            if (ImGui::Button("Refresh maps")) {
                geotimeDebugMapDirty_ = true;
                geologicalCrossSectionDirty_ = true;
            }
            refreshGeotimeDebugMap();
            if (!geotimeDebugMap_.empty()) {
                const int res = std::clamp(geotimeDebugResolution_, 16, 96);
                const float mapCell = 124.0f / static_cast<float>(res);
                ImDrawList* mapDraw = ImGui::GetWindowDrawList();
                const ImVec2 mapOrigin = ImGui::GetCursorScreenPos();
                for (int row = 0; row < res; ++row) {
                    for (int col = 0; col < res; ++col) {
                        const std::uint32_t rgba = geotimeDebugMap_[
                            static_cast<std::size_t>(row) * res + col];
                        const ImU32 color = IM_COL32(
                            static_cast<int>(rgba & 0xffu),
                            static_cast<int>((rgba >> 8u) & 0xffu),
                            static_cast<int>((rgba >> 16u) & 0xffu), 255);
                        const ImVec2 a(mapOrigin.x + col * mapCell,
                                       mapOrigin.y + row * mapCell);
                        mapDraw->AddRectFilled(
                            a, ImVec2(a.x + mapCell + 0.5f,
                                      a.y + mapCell + 0.5f),
                            color);
                    }
                }
                ImGui::Dummy(ImVec2(124.0f, 124.0f));
            }
            ImGui::EndGroup();
        }
    }

    // Rock/soil/environment probe at the map centre.
    const glm::vec3 center = state->bounds().getCenter();
    GeologicalSample sample;
    GeologicalRockSample rock;
    GeologicalExposureSample exposure;
    GeologicalColumnSample column;
    if (state->sample(center.x, center.z, sample) && sample.valid) {
        state->sampleRockProperties(center.x, center.z,
                                    sample.elevationMeters, rock);
        state->sampleGeologicalExposure(center.x, center.z,
                                        sample.elevationMeters, exposure);
        state->sampleColumn(center.x, center.z, column, 256.0f);
        ImGui::Text("Centre probe: surface %.1f m (initial %.1f) uplift %.1f erosion %.1f river %.1f deposit %.1f soil %.1f",
                    sample.elevationMeters, sample.initialElevationMeters,
                    sample.tectonicUpliftMeters, sample.erosionDepthMeters,
                    sample.riverIncisionMeters, sample.depositionHeightMeters,
                    sample.soilDepthMeters);
        ImGui::Text("Rock/soil response: %s strength %.2f drainage %.2f exposure=%s surface=%s layers=%zu",
                    rock.valid
                        ? geologicalRockTypeName(rock.properties.rockType)
                        : "?",
                    rock.properties.rockStrength, rock.properties.drainage,
                    exposure.valid ? "valid" : "none",
                    geologicalDepositTypeName(column.currentSurfaceDeposit),
                    column.layers.size());
    }

    ImGui::SeparatorText("Task 29 deterministic timeline diagnostics");
    if (geologicalHistoryDiagnostics_) {
        if (!geologicalHistoryDiagnostics_->error.empty())
            ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.3f, 1.0f), "%s",
                               geologicalHistoryDiagnostics_->error.c_str());
        if (ImGui::BeginChild("##history-diagnostics",
                              ImVec2(0.0f, 225.0f), true)) {
            for (const std::string& line :
                 geologicalHistoryDiagnostics_->lines) {
                ImGui::TextWrapped("%s", line.c_str());
            }
        }
        ImGui::EndChild();
    } else {
        ImGui::TextDisabled(
            "Task 29 runtime diagnostics unavailable (enable "
            "VULKAN_GEOLOGY_VALIDATION_VIEW at scene load).");
    }
    ImGui::PopID();
}

void OpenWorldTerrainWidget::render() {
    if (!sceneActive_) return;
    static const bool validationView =
        std::getenv("VULKAN_GEOLOGY_VALIDATION_VIEW") != nullptr;
    if (validationView) {
        drawGeologicalValidationOverlay();
        return;
    }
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
    drawWorldGenesisControls(changed);
    ImGui::Separator();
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
    ImGui::Separator();
    drawLinearFeatureControls(changed);
    ImGui::Separator();
    drawHydrologyControls(changed);
    ImGui::Separator();
    drawHydrologicalEvolutionControls(changed);
    ImGui::Separator();
    drawClimateControls(changed);
    ImGui::Separator();
    drawErosionControls(changed);
    ImGui::Separator();
    drawGeologicalTimeControls(changed);
    ImGui::Separator();
    drawEcosystemControls(changed);
    ImGui::Separator();
    drawEcologicalControls(changed);
    ImGui::Separator();
    drawWildlifeControls(changed);
    ImGui::Separator();
    drawInsectEcologyControls(changed);
    ImGui::Separator();
    drawPhase9AtmosphereControls();

    if (changed) {
        draft_.sanitize();
        dirty_ = true;
        worldGenesisDebugMapDirty_ = true;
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
