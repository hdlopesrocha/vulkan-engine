#pragma once

#include <cstdint>
#include <iosfwd>

#include "src/geometry/octree/compression/SdfCompressionAlgorithm.hpp"
#include "src/geometry/octree/compression/SdfCompressionDebugView.hpp"
#include "src/geometry/octree/compression/SdfCompressionPreset.hpp"
#include "src/geometry/octree/compression/SdfGpuRuntimeStrategy.hpp"

// Per-scene compression configuration. It is stored in scene bundles (V7) and
// exported to the Blender sidecar so both the runtime importer and the Blender
// importer agree on the selected representation and quality limits.
class SdfCompressionConfig {
public:
    bool enabled = false;
    SdfCompressionAlgorithm algorithm = SdfCompressionAlgorithm::Hybrid;
    SdfCompressionPreset preset = SdfCompressionPreset::Balanced;

    float maxSdfError = 0.02f;
    float maxSurfaceDisplacement = 0.02f;
    float maxNormalDeviationDegrees = 12.0f;
    float rmsErrorThreshold = 0.01f;
    int samplingDensity = 8;
    int maxCompressionDepth = 4;

    int fourierMaxFrequency = 4;
    int fourierMaxTerms = 64;
    int waveletLevels = 3;
    float waveletThreshold = 0.004f;
    int lowRankMaxRank = 4;
    float lowRankTolerance = 0.02f;
    float symbolTolerance = 0.025f;
    int adaptiveQuantBits = 0; // 0 = auto (4..16), else explicit 4..16
    int bfpBlockSize = 4;
    int bfpMantissaBits = 0; // 0 = auto (8 then 16), 8, or 16
    bool enableLorenzo = true;
    bool enableBlockFloat = true;
    bool enableAdaptiveQuant = true;
    bool waveletPruneRedundant = true;
    bool lowRankOrientationSearch = true;

    float minSavingsRatio = 1.02f;
    float qualityWeightLambda = 2.0f;
    float performanceWeightMu = 0.15f;
    float memoryAccessWeight = 0.25f;
    float gpuCostNormalization = 1.0f;
    bool allowExplicitMethodNoSavings = true;
    bool keepOriginalFallback = true;

    SdfGpuRuntimeStrategy gpuRuntimeStrategy = SdfGpuRuntimeStrategy::Auto;
    int predecodeResolution = 8;
    bool compactStructuralTopology = true;
    bool mortonDenseLayout = false;

    int lodLevels = 4;
    bool automaticLod = true;
    float maxScreenSpaceError = 2.0f;
    bool lodHysteresis = true;
    float lodHysteresisBand = 0.15f;
    bool explicitLod = false;
    int explicitLodLevel = 0;

    SdfCompressionDebugView debugView = SdfCompressionDebugView::OriginalOctree;

    void applyPreset(SdfCompressionPreset value);
    void sanitize();
    bool valid() const;
    bool operator==(const SdfCompressionConfig& other) const;
    bool operator!=(const SdfCompressionConfig& other) const { return !(*this == other); }

    void write(std::ostream& out) const;
    bool read(std::istream& in);
};
