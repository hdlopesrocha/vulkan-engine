#include "src/ui/widgets/SdfCompressionWidget.hpp"

#include <algorithm>
#include <cstdio>

#include <imgui.h>

#include "src/geometry/octree/compression/SdfCompressionAlgorithm.hpp"
#include "src/geometry/octree/compression/SdfCompressionBenchmark.hpp"
#include "src/geometry/octree/compression/SdfCompressionConfig.hpp"
#include "src/geometry/octree/compression/SdfCompressionDebugView.hpp"
#include "src/geometry/octree/compression/SdfCompressionEngine.hpp"
#include "src/geometry/octree/compression/SdfGpuRuntimeStrategy.hpp"
#include "src/geometry/octree/compression/SdfCompressionPreset.hpp"
#include "src/ui/widgets/components/InputHelpers.hpp"
#include "src/world/layers/Layer.hpp"
#include "src/world/scenes/Scene.hpp"

namespace {

std::string formatBytes(uint64_t bytes) {
    char buffer[64];
    if (bytes >= (1ull << 30u)) {
        std::snprintf(buffer, sizeof(buffer), "%.2f GiB",
                      static_cast<double>(bytes) / static_cast<double>(1ull << 30u));
    } else if (bytes >= (1ull << 20u)) {
        std::snprintf(buffer, sizeof(buffer), "%.2f MiB",
                      static_cast<double>(bytes) / static_cast<double>(1ull << 20u));
    } else if (bytes >= (1ull << 10u)) {
        std::snprintf(buffer, sizeof(buffer), "%.2f KiB",
                      static_cast<double>(bytes) / static_cast<double>(1ull << 10u));
    } else {
        std::snprintf(buffer, sizeof(buffer), "%llu B",
                      static_cast<unsigned long long>(bytes));
    }
    return std::string(buffer);
}

std::string formatBytesWithRaw(uint64_t bytes) {
    char buffer[128];
    std::snprintf(buffer, sizeof(buffer), "%llu B (%s)",
                  static_cast<unsigned long long>(bytes),
                  formatBytes(bytes).c_str());
    return std::string(buffer);
}

void accumulateStats(SdfCompressionStats& summary, const SdfCompressionStats& doc,
                     double& gpuCostWeighted, uint64_t& gpuCostInstances) {
    summary.sourceNodes += doc.sourceNodes;
    summary.surfaceSourceNodes += doc.surfaceSourceNodes;
    summary.compressedNodes += doc.compressedNodes;
    summary.uniqueTemplates += doc.uniqueTemplates;
    summary.compressedInstances += doc.compressedInstances;
    summary.symbolCount += doc.symbolCount;
    summary.symbolReuseCount += doc.symbolReuseCount;
    summary.originalBytes += doc.originalBytes;
    summary.compressedBytes += doc.compressedBytes;
    summary.templateBytes += doc.templateBytes;
    summary.instanceBytes += doc.instanceBytes;
    summary.coefficientBytes += doc.coefficientBytes;
    summary.residualBytes += doc.residualBytes;
    summary.structuralRegions += doc.structuralRegions;
    summary.symbolRegions += doc.symbolRegions;
    summary.fourierRegions += doc.fourierRegions;
    summary.waveletRegions += doc.waveletRegions;
    summary.lowRankRegions += doc.lowRankRegions;
    summary.progressiveRegions += doc.progressiveRegions;
    summary.lorenzoRegions += doc.lorenzoRegions;
    summary.blockFloatRegions += doc.blockFloatRegions;
    summary.adaptiveQuantRegions += doc.adaptiveQuantRegions;
    summary.originalFallbackRegions += doc.originalFallbackRegions;
    summary.runtimeDirectTemplates += doc.runtimeDirectTemplates;
    summary.runtimePredecodedTemplates += doc.runtimePredecodedTemplates;
    summary.compressionTimeMs += doc.compressionTimeMs;
    summary.hashingTimeMs += doc.hashingTimeMs;
    summary.candidateSearchTimeMs += doc.candidateSearchTimeMs;
    summary.symbolTimeMs += doc.symbolTimeMs;
    summary.fourierTimeMs += doc.fourierTimeMs;
    summary.waveletTimeMs += doc.waveletTimeMs;
    summary.lowRankTimeMs += doc.lowRankTimeMs;
    summary.lorenzoTimeMs += doc.lorenzoTimeMs;
    summary.blockFloatTimeMs += doc.blockFloatTimeMs;
    summary.adaptiveQuantTimeMs += doc.adaptiveQuantTimeMs;
    summary.optimizationTimeMs += doc.optimizationTimeMs;
    summary.serializationTimeMs += doc.serializationTimeMs;
    summary.deserializationTimeMs += doc.deserializationTimeMs;
    summary.maxSdfError = std::max(summary.maxSdfError, doc.maxSdfError);
    summary.rmsSdfError = std::max(summary.rmsSdfError, doc.rmsSdfError);
    summary.maxSurfaceDisplacement = std::max(summary.maxSurfaceDisplacement,
                                              doc.maxSurfaceDisplacement);
    summary.maxNormalDeviationDegrees = std::max(
        summary.maxNormalDeviationDegrees, doc.maxNormalDeviationDegrees);
    gpuCostWeighted += static_cast<double>(doc.gpuEvalCostEstimate) *
                       static_cast<double>(doc.compressedInstances);
    gpuCostInstances += doc.compressedInstances;
}

} // namespace

SdfCompressionWidget::SdfCompressionWidget(std::function<Scene*()> sceneProvider)
    : Widget("SDF Compression", WidgetCategory::Scene, u8"\uf1c0"),
      sceneProvider_(std::move(sceneProvider)) {
    open_ = false;
}

void SdfCompressionWidget::runBenchmark(int depth) {
    const int clampedDepth = std::clamp(depth, 1, 3);
    benchmarkDepth_ = clampedDepth;
    benchmark_ = SdfCompressionBenchmark::runSynthetic(clampedDepth);
    hasBenchmark_ = true;
    char status[160];
    std::snprintf(status, sizeof(status),
                  "Measured %llu source nodes / %llu source bytes at synthetic "
                  "octree depth %d (CPU timings are host-dependent).",
                  static_cast<unsigned long long>(benchmark_.sourceNodes),
                  static_cast<unsigned long long>(benchmark_.originalBytes),
                  clampedDepth);
    benchmarkStatus_ = status;
}

void SdfCompressionWidget::drawStatistics(const SdfCompressionStats& stats) {
    ImGui::SeparatorText("Current Scene Compression Statistics");
    if (stats.sourceNodes == 0u && stats.compressedBytes == 0u &&
        stats.originalBytes == 0u) {
        ImGui::TextDisabled(
            "No analysis yet. Press Analyze Active Scene Layers to measure this "
            "scene.");
        return;
    }

    ImGui::Text("Original: %s", formatBytesWithRaw(stats.originalBytes).c_str());
    ImGui::Text("Compressed: %s",
                formatBytesWithRaw(stats.compressedBytes).c_str());
    ImGui::Text("Compression ratio: %.2fx  Memory saved: %+.1f%%",
                stats.compressionRatio,
                100.0f * (1.0f - 1.0f / std::max(stats.compressionRatio, 1.0e-6)));
    ImGui::Text("Source nodes: %llu  Surface source nodes: %llu  Compressed nodes: %llu",
                static_cast<unsigned long long>(stats.sourceNodes),
                static_cast<unsigned long long>(stats.surfaceSourceNodes),
                static_cast<unsigned long long>(stats.compressedNodes));
    ImGui::Text("Unique templates: %llu  Compressed instances: %llu",
                static_cast<unsigned long long>(stats.uniqueTemplates),
                static_cast<unsigned long long>(stats.compressedInstances));
    ImGui::Text("Symbols: %llu  Symbol reuse: %llu",
                static_cast<unsigned long long>(stats.symbolCount),
                static_cast<unsigned long long>(stats.symbolReuseCount));
    ImGui::Text("Quality: max SDF error %.5f  RMS %.5f",
                stats.maxSdfError, stats.rmsSdfError);
    ImGui::Text("Surface displacement: %.5f  Max normal deviation: %.2f deg",
                stats.maxSurfaceDisplacement,
                stats.maxNormalDeviationDegrees);
    ImGui::Text("Estimated GPU evaluation cost: %.2f",
                stats.gpuEvalCostEstimate);
    ImGui::Text("GPU runtime plan: %u direct templates, %u predecoded templates",
                stats.runtimeDirectTemplates, stats.runtimePredecodedTemplates);
}

void SdfCompressionWidget::drawRegionAndPayloadBreakdown(
    const SdfCompressionStats& stats) {
    if (!ImGui::CollapsingHeader("Payload & Region Breakdown",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        return;
    }
    ImGui::Text("Template bytes: %s",
                formatBytesWithRaw(stats.templateBytes).c_str());
    ImGui::Text("Instance bytes: %s",
                formatBytesWithRaw(stats.instanceBytes).c_str());
    ImGui::Text("Coefficient bytes: %s",
                formatBytesWithRaw(stats.coefficientBytes).c_str());
    ImGui::Text("Residual bytes: %s",
                formatBytesWithRaw(stats.residualBytes).c_str());
    ImGui::Text("Regions: structural %u  symbol %u  Fourier %u  Wavelet %u",
                stats.structuralRegions, stats.symbolRegions,
                stats.fourierRegions, stats.waveletRegions);
    ImGui::Text("Regions: low-rank %u  progressive %u  original fallback %u",
                stats.lowRankRegions, stats.progressiveRegions,
                stats.originalFallbackRegions);
    ImGui::Text("Regions: Lorenzo %u  BlockFloat %u  AdaptiveQuant %u",
                stats.lorenzoRegions, stats.blockFloatRegions,
                stats.adaptiveQuantRegions);
}

void SdfCompressionWidget::drawTimings(const SdfCompressionStats& stats) {
    if (!ImGui::CollapsingHeader("Compression Performance / Timings",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        return;
    }
    ImGui::Text("Total compression time: %.3f ms", stats.compressionTimeMs);
    ImGui::Text("Hashing: %.3f ms  Candidate search: %.3f ms",
                stats.hashingTimeMs, stats.candidateSearchTimeMs);
    ImGui::Text("Symbol: %.3f ms  Fourier: %.3f ms  Wavelet: %.3f ms",
                stats.symbolTimeMs, stats.fourierTimeMs, stats.waveletTimeMs);
    ImGui::Text("Low-rank: %.3f ms  Optimization: %.3f ms",
                stats.lowRankTimeMs, stats.optimizationTimeMs);
    ImGui::Text("Lorenzo: %.3f ms  BlockFloat: %.3f ms  AdaptiveQuant: %.3f ms",
                stats.lorenzoTimeMs, stats.blockFloatTimeMs,
                stats.adaptiveQuantTimeMs);
    ImGui::Text("Serialization: %.3f ms  Deserialization: %.3f ms",
                stats.serializationTimeMs, stats.deserializationTimeMs);
}

void SdfCompressionWidget::drawLayerAnalysis() {
    if (analyzedLayerNames_.empty() ||
        !ImGui::CollapsingHeader("Per-Layer Analysis Results",
                                 ImGuiTreeNodeFlags_DefaultOpen)) {
        return;
    }
    const ImGuiTableFlags flags = ImGuiTableFlags_Borders |
                                  ImGuiTableFlags_RowBg |
                                  ImGuiTableFlags_SizingStretchProp |
                                  ImGuiTableFlags_ScrollX;
    if (ImGui::BeginTable("##sdf-compression-layer-results", 9, flags)) {
        ImGui::TableSetupColumn("Layer");
        ImGui::TableSetupColumn("Algorithm");
        ImGui::TableSetupColumn("Original");
        ImGui::TableSetupColumn("Compressed");
        ImGui::TableSetupColumn("Ratio");
        ImGui::TableSetupColumn("Templates");
        ImGui::TableSetupColumn("Instances");
        ImGui::TableSetupColumn("CPU ms");
        ImGui::TableSetupColumn("Max error");
        ImGui::TableHeadersRow();
        for (size_t i = 0; i < analyzedLayerNames_.size(); ++i) {
            const SdfCompressionStats& s = analyzedLayerStats_[i];
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextUnformatted(analyzedLayerNames_[i].c_str());
            ImGui::TableSetColumnIndex(1);
            ImGui::TextUnformatted(
                sdfCompressionAlgorithmName(analyzedLayerAlgorithms_[i]));
            ImGui::TableSetColumnIndex(2);
            ImGui::TextUnformatted(formatBytes(s.originalBytes).c_str());
            ImGui::TableSetColumnIndex(3);
            ImGui::TextUnformatted(formatBytes(s.compressedBytes).c_str());
            ImGui::TableSetColumnIndex(4);
            ImGui::Text("%.2fx", s.compressionRatio);
            ImGui::TableSetColumnIndex(5);
            ImGui::Text("%llu", static_cast<unsigned long long>(s.uniqueTemplates));
            ImGui::TableSetColumnIndex(6);
            ImGui::Text("%llu", static_cast<unsigned long long>(s.compressedInstances));
            ImGui::TableSetColumnIndex(7);
            ImGui::Text("%.2f", s.compressionTimeMs);
            ImGui::TableSetColumnIndex(8);
            ImGui::Text("%.5f", s.maxSdfError);
        }
        ImGui::EndTable();
    }
}

void SdfCompressionWidget::drawBenchmark() {
    if (!ImGui::CollapsingHeader("Algorithm Benchmark (All Nine Methods)",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        return;
    }
    ImGui::TextWrapped(
        "Runs the deterministic smooth analytic SDF benchmark for all nine "
        "algorithms with the same source octree and Balanced settings. CPU "
        "times are real wall-clock measurements and vary by host; GPU cost is "
        "the optimizer's relative estimate, not a GPU frame-time measurement.");
    ImGuiComponents::SliderIntField(
        "Benchmark Octree Depth", &benchmarkDepth_, 1, 3, "%d",
        "Synthetic octree depth: 1 = 9 nodes, 2 = 73 nodes, 3 = 585 nodes. "
        "Depth 3 is slower, especially for Fourier.");
    if (ImGuiComponents::ButtonField(
            "Run Synthetic Compression Benchmark", ImVec2(300.0f, 0.0f),
            "Runs SdfCompressionBenchmark::runSynthetic for every algorithm and "
            "shows measured memory, ratio, instances, error and CPU timing.")) {
        runBenchmark(benchmarkDepth_);
    }
    if (!benchmarkStatus_.empty()) {
        ImGui::TextWrapped("%s", benchmarkStatus_.c_str());
    }
    if (!hasBenchmark_) {
        ImGui::TextDisabled("No benchmark run yet.");
        return;
    }
    ImGui::Text("Source: %llu nodes, %s",
                static_cast<unsigned long long>(benchmark_.sourceNodes),
                formatBytesWithRaw(benchmark_.originalBytes).c_str());
    const ImGuiTableFlags flags = ImGuiTableFlags_Borders |
                                  ImGuiTableFlags_RowBg |
                                  ImGuiTableFlags_SizingStretchProp |
                                  ImGuiTableFlags_ScrollX;
    if (ImGui::BeginTable("##sdf-compression-benchmark-results", 11, flags)) {
        ImGui::TableSetupColumn("Algorithm");
        ImGui::TableSetupColumn("Compressed");
        ImGui::TableSetupColumn("Ratio");
        ImGui::TableSetupColumn("Templates");
        ImGui::TableSetupColumn("Instances");
        ImGui::TableSetupColumn("Symbol reuse");
        ImGui::TableSetupColumn("Max error");
        ImGui::TableSetupColumn("RMS error");
        ImGui::TableSetupColumn("Disp.");
        ImGui::TableSetupColumn("GPU cost");
        ImGui::TableSetupColumn("CPU ms");
        ImGui::TableHeadersRow();
        for (const SdfCompressionBenchmarkRow& row : benchmark_.rows) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextUnformatted(sdfCompressionAlgorithmName(row.algorithm));
            ImGui::TableSetColumnIndex(1);
            ImGui::TextUnformatted(formatBytes(row.compressedBytes).c_str());
            ImGui::TableSetColumnIndex(2);
            ImGui::Text("%.2fx", row.compressionRatio);
            ImGui::TableSetColumnIndex(3);
            ImGui::Text("%u", row.uniqueTemplates);
            ImGui::TableSetColumnIndex(4);
            ImGui::Text("%u", row.instances);
            ImGui::TableSetColumnIndex(5);
            ImGui::Text("%u", row.symbolReuse);
            ImGui::TableSetColumnIndex(6);
            ImGui::Text("%.5f", row.maxSdfError);
            ImGui::TableSetColumnIndex(7);
            ImGui::Text("%.5f", row.rmsSdfError);
            ImGui::TableSetColumnIndex(8);
            ImGui::Text("%.5f", row.maxSurfaceDisplacement);
            ImGui::TableSetColumnIndex(9);
            ImGui::Text("%.2f", row.gpuEvalCost);
            ImGui::TableSetColumnIndex(10);
            ImGui::Text("%.2f", row.cpuTimeMs);
        }
        ImGui::EndTable();
    }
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
        "Per-scene adaptive SDF compression. The original octree stays the exact "
        "fallback; compressed documents are saved in scene bundle V7 and exported "
        "in the Blender sidecar.");
    ImGuiComponents::CheckboxField("Enabled", &config.enabled,
        "Store compressed representations for this scene when saving/exporting.");
    bool changed = false;

    const char* algorithmNames[kSdfCompressionAlgorithmCount];
    for (uint32_t i = 0; i < kSdfCompressionAlgorithmCount; ++i)
        algorithmNames[i] = sdfCompressionAlgorithmName(static_cast<SdfCompressionAlgorithm>(i));
    int algorithmIndex = static_cast<int>(config.algorithm);
    if (ImGuiComponents::ComboField("Algorithm", &algorithmIndex, algorithmNames,
                                    static_cast<int>(kSdfCompressionAlgorithmCount),
            "Recursive exact structural dedup, Symbol Dictionary, Fourier, Wavelet, LowRank, Lorenzo, BlockFloat, AdaptiveQuant or adaptive Hybrid.")) {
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
        changed |= ImGuiComponents::SliderIntField("Adaptive Quant Bits (0 = auto)",
                                                   &config.adaptiveQuantBits, 0, 16, "%d");
        changed |= ImGuiComponents::SliderIntField("BlockFloat Block Size",
                                                   &config.bfpBlockSize, 2, 8, "%d");
        static const int bfpBits[] = {0, 8, 16};
        static const char* bfpBitNames[] = {"Auto", "8-bit", "16-bit"};
        int bfpIndex = config.bfpMantissaBits == 8 ? 1
            : (config.bfpMantissaBits == 16 ? 2 : 0);
        if (ImGuiComponents::ComboField("BlockFloat Mantissa Bits", &bfpIndex,
                                        bfpBitNames, 3,
                "Auto tries 8-bit mantissas first and falls back to 16-bit when the requested error bound requires it.")) {
            config.bfpMantissaBits = bfpBits[bfpIndex];
            changed = true;
        }
        changed |= ImGuiComponents::CheckboxField("Enable Lorenzo Predictive",
                                                  &config.enableLorenzo);
        changed |= ImGuiComponents::CheckboxField("Enable Block Floating Point",
                                                  &config.enableBlockFloat);
        changed |= ImGuiComponents::CheckboxField("Enable Adaptive Quantization",
                                                  &config.enableAdaptiveQuant);
        changed |= ImGuiComponents::CheckboxField("Prune Redundant Wavelet Details",
                                                  &config.waveletPruneRedundant);
        changed |= ImGuiComponents::CheckboxField("Low-Rank Orientation Search",
                                                  &config.lowRankOrientationSearch);
    }
    if (ImGui::CollapsingHeader("Rate-Distortion Optimizer", ImGuiTreeNodeFlags_DefaultOpen)) {
        changed |= ImGuiComponents::SliderFloatField("Quality Weight (lambda)",
                                                     &config.qualityWeightLambda, 0.0f, 20.0f, "%.2f");
        changed |= ImGuiComponents::SliderFloatField("Performance Weight (mu)",
                                                     &config.performanceWeightMu, 0.0f, 5.0f, "%.2f");
        changed |= ImGuiComponents::SliderFloatField("Memory Access Weight",
                                                     &config.memoryAccessWeight, 0.0f, 5.0f, "%.2f");
        changed |= ImGuiComponents::SliderFloatField("GPU Cost Normalization",
                                                     &config.gpuCostNormalization, 0.1f, 10.0f, "%.2f");
        changed |= ImGuiComponents::CheckboxField("Allow Explicit Method Without Savings",
                                                  &config.allowExplicitMethodNoSavings);
        changed |= ImGuiComponents::CheckboxField("Keep Original Fallback",
                                                  &config.keepOriginalFallback);
    }
    if (ImGui::CollapsingHeader("GPU Runtime Representation", ImGuiTreeNodeFlags_DefaultOpen)) {
        const char* strategyNames[kSdfGpuRuntimeStrategyCount];
        for (uint32_t i = 0; i < kSdfGpuRuntimeStrategyCount; ++i)
            strategyNames[i] = sdfGpuRuntimeStrategyName(
                static_cast<SdfGpuRuntimeStrategy>(i));
        int strategyIndex = static_cast<int>(config.gpuRuntimeStrategy);
        if (ImGuiComponents::ComboField("Runtime Strategy", &strategyIndex,
                                        strategyNames,
                                        static_cast<int>(kSdfGpuRuntimeStrategyCount),
                "Auto selects direct compressed evaluation or predecoded dense lattices per template from the cost model.")) {
            config.gpuRuntimeStrategy =
                static_cast<SdfGpuRuntimeStrategy>(strategyIndex);
            changed = true;
        }
        changed |= ImGuiComponents::SliderIntField("Predecode Resolution",
                                                   &config.predecodeResolution, 2, 16, "%d");
        changed |= ImGuiComponents::CheckboxField("Compact Structural Topology",
                    &config.compactStructuralTopology,
                    "Pack structural child ids and masks into compact payloads.");
        changed |= ImGuiComponents::CheckboxField("Morton Dense Layout (experiment)",
                    &config.mortonDenseLayout,
                    "Reorder dense lattice payloads in Morton order; measured as an A/B layout option.");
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
    if (changed) scene->markSdfCompressionChanged();

    drawStatistics(stats);
    drawRegionAndPayloadBreakdown(stats);
    drawTimings(stats);
    ImGui::SeparatorText("Scene Layer Analysis");
    if (ImGuiComponents::ButtonField("Analyze Active Scene Layers",
            ImVec2(260.0f, 0.0f),
            "Runs the selected compression strategy over every non-global layer using the current limits, stores per-layer results and refreshes the statistics above.")) {
        SdfCompressionStats summary;
        summary.compressionTimeMs = 0.0;
        double gpuCostWeighted = 0.0;
        uint64_t gpuCostInstances = 0u;
        analyzedLayerNames_.clear();
        analyzedLayerAlgorithms_.clear();
        analyzedLayerStats_.clear();
        std::vector<Layer::Id> documentIds;
        std::vector<SdfCompressedOctree> documents;
        for (size_t i = 0; i < scene->layerCount(); ++i) {
            Layer* layer = scene->layerAt(i);
            if (!layer || layer->isGlobal() || !layer->octree() || !layer->octree()->root)
                continue;
            SdfCompressedOctree doc =
                SdfCompressionEngine::compress(*layer->octree(), config);
            accumulateStats(summary, doc.stats, gpuCostWeighted, gpuCostInstances);
            analyzedLayerNames_.push_back(layer->name());
            analyzedLayerAlgorithms_.push_back(config.algorithm);
            analyzedLayerStats_.push_back(doc.stats);
            if (!doc.empty()) {
                documentIds.push_back(layer->id());
                documents.push_back(std::move(doc));
            }
        }
        if (summary.compressedBytes > 0u)
            summary.compressionRatio =
                static_cast<double>(summary.originalBytes) /
                static_cast<double>(summary.compressedBytes);
        if (gpuCostInstances > 0u) {
            summary.gpuEvalCostEstimate =
                static_cast<float>(gpuCostWeighted /
                                   static_cast<double>(gpuCostInstances));
        }
        scene->setSdfCompressionStats(summary);
        // Publish the analyzed documents to the active scene so the host can
        // pack and upload the live GPU table for the renderer's compressed
        // crossing path. The original octrees remain the exact fallback.
        scene->setCompressedLayerDocuments(std::move(documentIds),
                                           std::move(documents));
    }
    drawLayerAnalysis();
    drawBenchmark();
}
