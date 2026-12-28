#include "src/ui/widgets/OpenWorldTerrainWidget.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include <imgui.h>

#include "src/ui/widgets/components/InputHelpers.hpp"
#include "src/ui/widgets/components/WindowGuard.hpp"
#include "src/world/environment/EnvironmentFieldSample.hpp"
#include "src/world/environment/GeologicalClass.hpp"
#include "src/world/environment/SoilClass.hpp"

namespace {

float wavelengthToFrequency(float wavelength) {
    return 1.0f / std::max(wavelength, 1.0e-6f);
}

float frequencyToWavelength(float frequency) {
    return 1.0f / std::max(frequency, 1.0e-9f);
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
