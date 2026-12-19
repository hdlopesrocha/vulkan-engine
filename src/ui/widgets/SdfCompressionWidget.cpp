#include "src/ui/widgets/SdfCompressionWidget.hpp"

#include <algorithm>
#include <cstdio>

#include <imgui.h>

#include "src/geometry/octree/compression/SdfCompressionAlgorithm.hpp"
#include "src/geometry/octree/compression/SdfCompressionConfig.hpp"
#include "src/geometry/octree/compression/SdfCompressionDebugView.hpp"
#include "src/geometry/octree/compression/SdfCompressionEngine.hpp"
#include "src/geometry/octree/compression/SdfCompressionPreset.hpp"
#include "src/geometry/octree/compression/SdfCompressionStats.hpp"
#include "src/ui/widgets/components/InputHelpers.hpp"
#include "src/world/layers/Layer.hpp"
#include "src/world/scenes/Scene.hpp"

SdfCompressionWidget::SdfCompressionWidget(std::function<Scene*()> sceneProvider)
    : Widget("SDF Compression", WidgetCategory::Scene, u8"\uf1c0"),
      sceneProvider_(std::move(sceneProvider)) {
    open_ = false;
}

void SdfCompressionWidget::render() {
    WindowGuard guard(displayTitle().c_str(), &open_,
                      ImGuiWindowFlags_HorizontalScrollbar);
    if (!guard.visible()) return;
    Scene* scene = sceneProvider_ ? sceneProvider_() : nullptr;
    if (!scene) {
        ImGui::TextDisabled("No active scene.");
        return;
    }
    SdfCompressionConfig& config = scene->sdfCompression();
    const SdfCompressionStats& stats = scene->sdfCompressionStats();
    ImGui::TextWrapped(
        "Per-scene adaptive SDF compression. The original octree stays the exact fallback; "
        "compressed documents are saved in scene bundle V7 and exported in the Blender sidecar.");
    ImGuiComponents::CheckboxField("Enabled", &config.enabled,
        "Store compressed representations for this scene when saving/exporting.");
    bool changed = false;

    const char* algorithmNames[kSdfCompressionAlgorithmCount];
    for (uint32_t i = 0; i < kSdfCompressionAlgorithmCount; ++i)
        algorithmNames[i] = sdfCompressionAlgorithmName(static_cast<SdfCompressionAlgorithm>(i));
    int algorithmIndex = static_cast<int>(config.algorithm);
    if (ImGuiComponents::ComboField("Algorithm", &algorithmIndex, algorithmNames,
                                    static_cast<int>(kSdfCompressionAlgorithmCount),
            "Recursive exact structural dedup, Symbol Dictionary, Fourier, Wavelet, LowRank or adaptive Hybrid.")) {
        config.algorithm = static_cast<SdfCompressionAlgorithm>(algorithmIndex);
        changed = true;
    }

    const char* presetNames[kSdfCompressionPresetCount];
    for (uint32_t i = 0; i < kSdfCompressionPresetCount; ++i)
        presetNames[i] = sdfCompressionPresetName(static_cast<SdfCompressionPreset>(i));
    int presetIndex = static_cast<int>(config.preset);
    if (ImGuiComponents::ComboField("Quality Preset", &presetIndex, presetNames,
                                    static_cast<int>(kSdfCompressionPresetCount),
            "Maximum Quality, Balanced, Maximum Compression, Maximum Performance or Custom.")) {
        const SdfCompressionPreset preset = static_cast<SdfCompressionPreset>(presetIndex);
        if (preset != SdfCompressionPreset::Custom) config.applyPreset(preset);
        else config.preset = SdfCompressionPreset::Custom;
        changed = true;
    }

    if (ImGui::CollapsingHeader("Quality & Error Limits", ImGuiTreeNodeFlags_DefaultOpen)) {
        changed |= ImGuiComponents::SliderFloatField("Max SDF Error", &config.maxSdfError,
                                                     0.001f, 0.5f, "%.4f");
        changed |= ImGuiComponents::SliderFloatField("Max Surface Displacement",
                                                     &config.maxSurfaceDisplacement,
                                                     0.001f, 0.5f, "%.4f");
        changed |= ImGuiComponents::SliderFloatField("Max Normal Deviation (deg)",
                                                     &config.maxNormalDeviationDegrees,
                                                     0.5f, 90.0f, "%.1f");
        changed |= ImGuiComponents::SliderFloatField("RMS Error Threshold",
                                                     &config.rmsErrorThreshold,
                                                     0.001f, 0.5f, "%.4f");
        static const int densities[] = {4, 8, 16, 32};
        int densityIndex = 0;
        for (int i = 1; i < 4; ++i)
            if (config.samplingDensity >= densities[i]) densityIndex = i;
        const char* densityNames[] = {"4", "8", "16", "32"};
        if (ImGuiComponents::ComboField("Sampling Density", &densityIndex, densityNames, 4,
                    "Samples per axis for region analysis and reconstruction error evaluation."))
            config.samplingDensity = densities[densityIndex];
        changed |= ImGuiComponents::SliderIntField("Max Compression Depth",
                                                   &config.maxCompressionDepth, 0, 8, "%d");
        changed |= ImGuiComponents::SliderFloatField("Minimum Savings Ratio",
                                                     &config.minSavingsRatio, 0.0f, 5.0f, "%.2f");
    }
    if (ImGui::CollapsingHeader("Algorithm Parameters", ImGuiTreeNodeFlags_DefaultOpen)) {
        changed |= ImGuiComponents::SliderIntField("Fourier Max Frequency",
                                                   &config.fourierMaxFrequency, 0, 15, "%d");
        changed |= ImGuiComponents::SliderIntField("Fourier Max Terms",
                                                   &config.fourierMaxTerms, 1, 512, "%d");
        changed |= ImGuiComponents::SliderIntField("Wavelet Levels",
                                                   &config.waveletLevels, 1, 5, "%d");
        changed |= ImGuiComponents::SliderFloatField("Wavelet Threshold",
                                                     &config.waveletThreshold, 0.0f, 0.2f, "%.5f");
        changed |= ImGuiComponents::SliderIntField("Low-Rank Max Rank",
                                                   &config.lowRankMaxRank, 1, 16, "%d");
        changed |= ImGuiComponents::SliderFloatField("Low-Rank Tolerance",
                                                     &config.lowRankTolerance, 0.001f, 0.5f, "%.4f");
        changed |= ImGuiComponents::SliderFloatField("Symbol Tolerance",
                                                     &config.symbolTolerance, 0.001f, 0.5f, "%.4f");
    }
    if (ImGui::CollapsingHeader("Rate-Distortion Optimizer", ImGuiTreeNodeFlags_DefaultOpen)) {
        changed |= ImGuiComponents::SliderFloatField("Quality Weight (lambda)",
                                                     &config.qualityWeightLambda, 0.0f, 20.0f, "%.2f");
        changed |= ImGuiComponents::SliderFloatField("Performance Weight (mu)",
                                                     &config.performanceWeightMu, 0.0f, 5.0f, "%.2f");
        changed |= ImGuiComponents::SliderFloatField("GPU Cost Normalization",
                                                     &config.gpuCostNormalization, 0.1f, 10.0f, "%.2f");
        changed |= ImGuiComponents::CheckboxField("Allow Explicit Method Without Savings",
                                                  &config.allowExplicitMethodNoSavings);
        changed |= ImGuiComponents::CheckboxField("Keep Original Fallback",
                                                  &config.keepOriginalFallback);
    }
    if (ImGui::CollapsingHeader("LOD", ImGuiTreeNodeFlags_DefaultOpen)) {
        changed |= ImGuiComponents::SliderIntField("LOD Levels", &config.lodLevels, 1, 8, "%d");
        changed |= ImGuiComponents::CheckboxField("Automatic LOD", &config.automaticLod,
                    "Select LOD from projected pixel error; disable for explicit selection.");
        changed |= ImGuiComponents::CheckboxField("Explicit LOD Override", &config.explicitLod);
        changed |= ImGuiComponents::SliderIntField("Explicit LOD Level",
                                                   &config.explicitLodLevel, 0, std::max(0, config.lodLevels - 1), "%d");
        changed |= ImGuiComponents::SliderFloatField("Max Screen-Space Error",
                                                     &config.maxScreenSpaceError,
                                                     0.1f, 16.0f, "%.2f px");
        changed |= ImGuiComponents::CheckboxField("Hysteresis", &config.lodHysteresis,
                    "Avoid LOD flapping near the screen-space error threshold.");
        changed |= ImGuiComponents::SliderFloatField("Hysteresis Band",
                                                     &config.lodHysteresisBand, 0.0f, 0.5f, "%.2f");
    }
    const char* debugNames[kSdfCompressionDebugViewCount];
    for (uint32_t i = 0; i < kSdfCompressionDebugViewCount; ++i)
        debugNames[i] = sdfCompressionDebugViewName(static_cast<SdfCompressionDebugView>(i));
    int debugIndex = static_cast<int>(config.debugView);
    if (ImGuiComponents::ComboField("Debug View", &debugIndex, debugNames,
                                    static_cast<int>(kSdfCompressionDebugViewCount),
            "Visualization selector for original/compressed geometry, templates, instances, symbols, reconstructions, residuals, LOD and error."))
        changed = true;
    config.debugView = static_cast<SdfCompressionDebugView>(debugIndex);
    if (changed) config.sanitize();

    ImGui::SeparatorText("Statistics");
    ImGui::Text("Original bytes: %llu", static_cast<unsigned long long>(stats.originalBytes));
    ImGui::Text("Compressed bytes: %llu", static_cast<unsigned long long>(stats.compressedBytes));
    ImGui::Text("Compression ratio: %.2fx", stats.compressionRatio);
    ImGui::Text("Source nodes: %llu  Compressed instances: %llu",
                static_cast<unsigned long long>(stats.sourceNodes),
                static_cast<unsigned long long>(stats.compressedInstances));
    ImGui::Text("Unique templates: %llu", static_cast<unsigned long long>(stats.uniqueTemplates));
    ImGui::Text("Symbols: %llu  reuse: %llu",
                static_cast<unsigned long long>(stats.symbolCount),
                static_cast<unsigned long long>(stats.symbolReuseCount));
    ImGui::Text("Max SDF error: %.5f  RMS: %.5f", stats.maxSdfError, stats.rmsSdfError);
    ImGui::Text("Surface displacement: %.5f  Normal deviation: %.2f deg",
                stats.maxSurfaceDisplacement, stats.maxNormalDeviationDegrees);
    ImGui::Text("GPU evaluation cost estimate: %.2f", stats.gpuEvalCostEstimate);
    if (ImGuiComponents::ButtonField("Analyze Active Scene Layers",
            ImVec2(260.0f, 0.0f),
            "Runs the selected compression strategy over every non-global layer using the current limits and refreshes the statistics above.")) {
        SdfCompressionStats summary;
        summary.compressionTimeMs = 0.0;
        for (size_t i = 0; i < scene->layerCount(); ++i) {
            Layer* layer = scene->layerAt(i);
            if (!layer || layer->isGlobal() || !layer->octree() || !layer->octree()->root)
                continue;
            const SdfCompressedOctree doc =
                SdfCompressionEngine::compress(*layer->octree(), config);
            summary.sourceNodes += doc.stats.sourceNodes;
            summary.surfaceSourceNodes += doc.stats.surfaceSourceNodes;
            summary.uniqueTemplates += doc.stats.uniqueTemplates;
            summary.compressedInstances += doc.stats.compressedInstances;
            summary.originalBytes += doc.stats.originalBytes;
            summary.compressedBytes += doc.stats.compressedBytes;
            summary.symbolCount += doc.stats.symbolCount;
            summary.symbolReuseCount += doc.stats.symbolReuseCount;
            summary.maxSdfError = std::max(summary.maxSdfError, doc.stats.maxSdfError);
            summary.rmsSdfError = std::max(summary.rmsSdfError, doc.stats.rmsSdfError);
            summary.maxSurfaceDisplacement = std::max(summary.maxSurfaceDisplacement,
                                                      doc.stats.maxSurfaceDisplacement);
            summary.maxNormalDeviationDegrees = std::max(
                summary.maxNormalDeviationDegrees, doc.stats.maxNormalDeviationDegrees);
            summary.gpuEvalCostEstimate = std::max(summary.gpuEvalCostEstimate,
                                                   doc.stats.gpuEvalCostEstimate);
            summary.compressionTimeMs += doc.stats.compressionTimeMs;
        }
        if (summary.compressedBytes > 0u)
            summary.compressionRatio =
                static_cast<double>(summary.originalBytes) /
                static_cast<double>(summary.compressedBytes);
        scene->setSdfCompressionStats(summary);
    }
}
