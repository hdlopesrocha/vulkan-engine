#include "src/geometry/octree/compression/SdfCompressionConfig.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <istream>
#include <ostream>
#include <string>

namespace {
constexpr uint32_t kConfigBlockMagic = 0x53434647u; // "SCFG"
constexpr uint32_t kConfigBlockVersion = 2u;

template <typename T>
void writeValue(std::ostream& out, const T& value) {
    out.write(reinterpret_cast<const char*>(&value), sizeof(T));
}
template <typename T>
bool readValue(std::istream& in, T& value) {
    in.read(reinterpret_cast<char*>(&value), sizeof(T));
    return static_cast<bool>(in);
}
} // namespace

void SdfCompressionConfig::applyPreset(SdfCompressionPreset value) {
    preset = value;
    switch (value) {
        case SdfCompressionPreset::MaximumQuality:
            maxSdfError = 0.005f;
            maxSurfaceDisplacement = 0.005f;
            maxNormalDeviationDegrees = 5.0f;
            rmsErrorThreshold = 0.002f;
            samplingDensity = 16;
            waveletThreshold = 0.001f;
            lowRankTolerance = 0.005f;
            symbolTolerance = 0.01f;
            adaptiveQuantBits = 0;
            bfpMantissaBits = 0;
            minSavingsRatio = 1.0f;
            qualityWeightLambda = 4.0f;
            performanceWeightMu = 0.15f;
            memoryAccessWeight = 0.15f;
            gpuRuntimeStrategy = SdfGpuRuntimeStrategy::Auto;
            predecodeResolution = 16;
            lodLevels = 6;
            maxScreenSpaceError = 0.75f;
            break;
        case SdfCompressionPreset::MaximumCompression:
            maxSdfError = 0.04f;
            maxSurfaceDisplacement = 0.04f;
            maxNormalDeviationDegrees = 20.0f;
            rmsErrorThreshold = 0.02f;
            samplingDensity = 8;
            waveletThreshold = 0.01f;
            lowRankTolerance = 0.04f;
            symbolTolerance = 0.05f;
            adaptiveQuantBits = 0;
            bfpMantissaBits = 0;
            minSavingsRatio = 1.15f;
            qualityWeightLambda = 1.0f;
            performanceWeightMu = 0.30f;
            memoryAccessWeight = 0.20f;
            gpuRuntimeStrategy = SdfGpuRuntimeStrategy::Auto;
            predecodeResolution = 8;
            lodLevels = 3;
            maxScreenSpaceError = 4.0f;
            break;
        case SdfCompressionPreset::MaximumPerformance:
            maxSdfError = 0.025f;
            maxSurfaceDisplacement = 0.02f;
            maxNormalDeviationDegrees = 14.0f;
            rmsErrorThreshold = 0.012f;
            samplingDensity = 8;
            waveletThreshold = 0.004f;
            lowRankTolerance = 0.025f;
            symbolTolerance = 0.03f;
            adaptiveQuantBits = 0;
            bfpMantissaBits = 0;
            minSavingsRatio = 1.05f;
            qualityWeightLambda = 1.5f;
            performanceWeightMu = 1.0f;
            memoryAccessWeight = 0.75f;
            gpuRuntimeStrategy = SdfGpuRuntimeStrategy::Auto;
            predecodeResolution = 8;
            lodLevels = 2;
            maxScreenSpaceError = 3.0f;
            break;
        case SdfCompressionPreset::Balanced:
        case SdfCompressionPreset::Custom:
        default:
            maxSdfError = 0.02f;
            maxSurfaceDisplacement = 0.02f;
            maxNormalDeviationDegrees = 12.0f;
            rmsErrorThreshold = 0.01f;
            samplingDensity = 8;
            maxCompressionDepth = 4;
            fourierMaxFrequency = 4;
            fourierMaxTerms = 64;
            waveletLevels = 3;
            waveletThreshold = 0.004f;
            lowRankMaxRank = 4;
            lowRankTolerance = 0.02f;
            symbolTolerance = 0.025f;
            adaptiveQuantBits = 0;
            bfpBlockSize = 4;
            bfpMantissaBits = 0;
            minSavingsRatio = 1.02f;
            qualityWeightLambda = 2.0f;
            performanceWeightMu = 0.15f;
            memoryAccessWeight = 0.25f;
            gpuCostNormalization = 1.0f;
            gpuRuntimeStrategy = SdfGpuRuntimeStrategy::Auto;
            predecodeResolution = 8;
            compactStructuralTopology = true;
            mortonDenseLayout = false;
            lodLevels = 4;
            maxScreenSpaceError = 2.0f;
            break;
    }
}

void SdfCompressionConfig::sanitize() {
    if (static_cast<uint32_t>(algorithm) >= kSdfCompressionAlgorithmCount)
        algorithm = SdfCompressionAlgorithm::Hybrid;
    if (static_cast<uint32_t>(preset) >= kSdfCompressionPresetCount)
        preset = SdfCompressionPreset::Balanced;
    if (static_cast<uint32_t>(debugView) >= kSdfCompressionDebugViewCount)
        debugView = SdfCompressionDebugView::OriginalOctree;
    if (static_cast<uint32_t>(gpuRuntimeStrategy) >= kSdfGpuRuntimeStrategyCount)
        gpuRuntimeStrategy = SdfGpuRuntimeStrategy::Auto;
    auto finite = [](float v, float fallback) {
        return std::isfinite(v) ? v : fallback;
    };
    maxSdfError = std::clamp(finite(maxSdfError, 0.02f), 1.0e-5f, 2.0f);
    maxSurfaceDisplacement = std::clamp(finite(maxSurfaceDisplacement, 0.02f), 1.0e-5f, 2.0f);
    maxNormalDeviationDegrees = std::clamp(finite(maxNormalDeviationDegrees, 12.0f), 0.1f, 90.0f);
    rmsErrorThreshold = std::clamp(finite(rmsErrorThreshold, 0.01f), 1.0e-5f, 2.0f);
    samplingDensity = std::clamp(samplingDensity, 4, 32);
    if (samplingDensity & (samplingDensity - 1))
        samplingDensity = 4;
    maxCompressionDepth = std::clamp(maxCompressionDepth, 0, 8);
    fourierMaxFrequency = std::clamp(fourierMaxFrequency, 0, 15);
    fourierMaxTerms = std::clamp(fourierMaxTerms, 1, 4096);
    waveletLevels = std::clamp(waveletLevels, 1, 5);
    waveletThreshold = std::clamp(finite(waveletThreshold, 0.004f), 1.0e-6f, 2.0f);
    lowRankMaxRank = std::clamp(lowRankMaxRank, 1, 32);
    lowRankTolerance = std::clamp(finite(lowRankTolerance, 0.02f), 1.0e-5f, 2.0f);
    symbolTolerance = std::clamp(finite(symbolTolerance, 0.025f), 1.0e-5f, 2.0f);
    adaptiveQuantBits = std::clamp(adaptiveQuantBits, 0, 16);
    if (adaptiveQuantBits > 0 && adaptiveQuantBits < 4) adaptiveQuantBits = 4;
    bfpBlockSize = std::clamp(bfpBlockSize, 2, 8);
    if (bfpMantissaBits != 0 && bfpMantissaBits != 8 && bfpMantissaBits != 16)
        bfpMantissaBits = 0;
    minSavingsRatio = std::clamp(finite(minSavingsRatio, 1.02f), 0.0f, 100.0f);
    qualityWeightLambda = std::clamp(finite(qualityWeightLambda, 2.0f), 0.0f, 1000.0f);
    performanceWeightMu = std::clamp(finite(performanceWeightMu, 0.15f), 0.0f, 1000.0f);
    memoryAccessWeight = std::clamp(finite(memoryAccessWeight, 0.25f), 0.0f, 1000.0f);
    gpuCostNormalization = std::clamp(finite(gpuCostNormalization, 1.0f), 1.0e-3f, 1.0e6f);
    predecodeResolution = std::clamp(predecodeResolution, 2, 16);
    lodLevels = std::clamp(lodLevels, 1, 8);
    maxScreenSpaceError = std::clamp(finite(maxScreenSpaceError, 2.0f), 0.01f, 512.0f);
    lodHysteresisBand = std::clamp(finite(lodHysteresisBand, 0.15f), 0.0f, 1.0f);
    explicitLodLevel = std::clamp(explicitLodLevel, 0, lodLevels - 1);
}

bool SdfCompressionConfig::valid() const {
    return static_cast<uint32_t>(algorithm) < kSdfCompressionAlgorithmCount &&
           static_cast<uint32_t>(preset) < kSdfCompressionPresetCount &&
           static_cast<uint32_t>(debugView) < kSdfCompressionDebugViewCount &&
           static_cast<uint32_t>(gpuRuntimeStrategy) < kSdfGpuRuntimeStrategyCount &&
           std::isfinite(maxSdfError) && maxSdfError > 0.0f &&
           std::isfinite(maxSurfaceDisplacement) && maxSurfaceDisplacement > 0.0f &&
           std::isfinite(maxNormalDeviationDegrees) && maxNormalDeviationDegrees > 0.0f &&
           samplingDensity >= 4 && samplingDensity <= 32 &&
           maxCompressionDepth >= 0 && maxCompressionDepth <= 8 &&
           lodLevels >= 1 && lodLevels <= 8 &&
           predecodeResolution >= 2 && predecodeResolution <= 16 &&
           adaptiveQuantBits >= 0 && adaptiveQuantBits <= 16 &&
           bfpBlockSize >= 2 && bfpBlockSize <= 8 &&
           (bfpMantissaBits == 0 || bfpMantissaBits == 8 || bfpMantissaBits == 16);
}

bool SdfCompressionConfig::operator==(const SdfCompressionConfig& other) const {
    return enabled == other.enabled && algorithm == other.algorithm &&
           preset == other.preset && maxSdfError == other.maxSdfError &&
           maxSurfaceDisplacement == other.maxSurfaceDisplacement &&
           maxNormalDeviationDegrees == other.maxNormalDeviationDegrees &&
           rmsErrorThreshold == other.rmsErrorThreshold &&
           samplingDensity == other.samplingDensity &&
           maxCompressionDepth == other.maxCompressionDepth &&
           fourierMaxFrequency == other.fourierMaxFrequency &&
           fourierMaxTerms == other.fourierMaxTerms &&
           waveletLevels == other.waveletLevels &&
           waveletThreshold == other.waveletThreshold &&
           lowRankMaxRank == other.lowRankMaxRank &&
           lowRankTolerance == other.lowRankTolerance &&
           symbolTolerance == other.symbolTolerance &&
           adaptiveQuantBits == other.adaptiveQuantBits &&
           bfpBlockSize == other.bfpBlockSize &&
           bfpMantissaBits == other.bfpMantissaBits &&
           enableLorenzo == other.enableLorenzo &&
           enableBlockFloat == other.enableBlockFloat &&
           enableAdaptiveQuant == other.enableAdaptiveQuant &&
           waveletPruneRedundant == other.waveletPruneRedundant &&
           lowRankOrientationSearch == other.lowRankOrientationSearch &&
           minSavingsRatio == other.minSavingsRatio &&
           qualityWeightLambda == other.qualityWeightLambda &&
           performanceWeightMu == other.performanceWeightMu &&
           memoryAccessWeight == other.memoryAccessWeight &&
           gpuCostNormalization == other.gpuCostNormalization &&
           allowExplicitMethodNoSavings == other.allowExplicitMethodNoSavings &&
           keepOriginalFallback == other.keepOriginalFallback &&
           gpuRuntimeStrategy == other.gpuRuntimeStrategy &&
           predecodeResolution == other.predecodeResolution &&
           compactStructuralTopology == other.compactStructuralTopology &&
           mortonDenseLayout == other.mortonDenseLayout &&
           lodLevels == other.lodLevels && automaticLod == other.automaticLod &&
           maxScreenSpaceError == other.maxScreenSpaceError &&
           lodHysteresis == other.lodHysteresis &&
           lodHysteresisBand == other.lodHysteresisBand &&
           explicitLod == other.explicitLod &&
           explicitLodLevel == other.explicitLodLevel && debugView == other.debugView;
}

void SdfCompressionConfig::write(std::ostream& out) const {
    writeValue(out, kConfigBlockMagic);
    writeValue(out, kConfigBlockVersion);
    writeValue(out, static_cast<uint8_t>(enabled ? 1u : 0u));
    writeValue(out, static_cast<uint32_t>(algorithm));
    writeValue(out, static_cast<uint32_t>(preset));
    writeValue(out, maxSdfError);
    writeValue(out, maxSurfaceDisplacement);
    writeValue(out, maxNormalDeviationDegrees);
    writeValue(out, rmsErrorThreshold);
    writeValue(out, static_cast<int32_t>(samplingDensity));
    writeValue(out, static_cast<int32_t>(maxCompressionDepth));
    writeValue(out, static_cast<int32_t>(fourierMaxFrequency));
    writeValue(out, static_cast<int32_t>(fourierMaxTerms));
    writeValue(out, static_cast<int32_t>(waveletLevels));
    writeValue(out, waveletThreshold);
    writeValue(out, static_cast<int32_t>(lowRankMaxRank));
    writeValue(out, lowRankTolerance);
    writeValue(out, symbolTolerance);
    writeValue(out, minSavingsRatio);
    writeValue(out, qualityWeightLambda);
    writeValue(out, performanceWeightMu);
    writeValue(out, gpuCostNormalization);
    writeValue(out, static_cast<uint8_t>(allowExplicitMethodNoSavings ? 1u : 0u));
    writeValue(out, static_cast<uint8_t>(keepOriginalFallback ? 1u : 0u));
    writeValue(out, static_cast<int32_t>(lodLevels));
    writeValue(out, static_cast<uint8_t>(automaticLod ? 1u : 0u));
    writeValue(out, maxScreenSpaceError);
    writeValue(out, static_cast<uint8_t>(lodHysteresis ? 1u : 0u));
    writeValue(out, lodHysteresisBand);
    writeValue(out, static_cast<uint8_t>(explicitLod ? 1u : 0u));
    writeValue(out, static_cast<int32_t>(explicitLodLevel));
    writeValue(out, static_cast<uint32_t>(debugView));
    // Version 2 additions. Older v1 blocks end above and read defaults.
    writeValue(out, static_cast<int32_t>(adaptiveQuantBits));
    writeValue(out, static_cast<int32_t>(bfpBlockSize));
    writeValue(out, static_cast<int32_t>(bfpMantissaBits));
    writeValue(out, static_cast<uint8_t>(enableLorenzo ? 1u : 0u));
    writeValue(out, static_cast<uint8_t>(enableBlockFloat ? 1u : 0u));
    writeValue(out, static_cast<uint8_t>(enableAdaptiveQuant ? 1u : 0u));
    writeValue(out, static_cast<uint8_t>(waveletPruneRedundant ? 1u : 0u));
    writeValue(out, static_cast<uint8_t>(lowRankOrientationSearch ? 1u : 0u));
    writeValue(out, memoryAccessWeight);
    writeValue(out, static_cast<uint32_t>(gpuRuntimeStrategy));
    writeValue(out, static_cast<int32_t>(predecodeResolution));
    writeValue(out, static_cast<uint8_t>(compactStructuralTopology ? 1u : 0u));
    writeValue(out, static_cast<uint8_t>(mortonDenseLayout ? 1u : 0u));
}

bool SdfCompressionConfig::read(std::istream& in) {
    uint32_t magic = 0u, version = 0u;
    if (!readValue(in, magic) || magic != kConfigBlockMagic) return false;
    if (!readValue(in, version) || version < 1u || version > kConfigBlockVersion)
        return false;
    uint8_t enabledByte = 0, allowByte = 0, keepByte = 0, autoLodByte = 0;
    uint8_t hystByte = 0, explicitByte = 0;
    uint32_t algorithmValue = 0, presetValue = 0, debugValue = 0;
    int32_t density = 8, depth = 4, maxFreq = 4, maxTerms = 64;
    int32_t waveletLevelCount = 3, maxRank = 4, lodCount = 4, explicitLevel = 0;
    if (!readValue(in, enabledByte) || !readValue(in, algorithmValue) ||
        !readValue(in, presetValue) || !readValue(in, maxSdfError) ||
        !readValue(in, maxSurfaceDisplacement) ||
        !readValue(in, maxNormalDeviationDegrees) ||
        !readValue(in, rmsErrorThreshold) || !readValue(in, density) ||
        !readValue(in, depth) || !readValue(in, maxFreq) ||
        !readValue(in, maxTerms) || !readValue(in, waveletLevelCount) ||
        !readValue(in, waveletThreshold) || !readValue(in, maxRank) ||
        !readValue(in, lowRankTolerance) || !readValue(in, symbolTolerance) ||
        !readValue(in, minSavingsRatio) || !readValue(in, qualityWeightLambda) ||
        !readValue(in, performanceWeightMu) ||
        !readValue(in, gpuCostNormalization) || !readValue(in, allowByte) ||
        !readValue(in, keepByte) || !readValue(in, lodCount) ||
        !readValue(in, autoLodByte) || !readValue(in, maxScreenSpaceError) ||
        !readValue(in, hystByte) || !readValue(in, lodHysteresisBand) ||
        !readValue(in, explicitByte) || !readValue(in, explicitLevel) ||
        !readValue(in, debugValue))
        return false;
    enabled = enabledByte != 0;
    algorithm = static_cast<SdfCompressionAlgorithm>(algorithmValue);
    preset = static_cast<SdfCompressionPreset>(presetValue);
    samplingDensity = density;
    maxCompressionDepth = depth;
    fourierMaxFrequency = maxFreq;
    fourierMaxTerms = maxTerms;
    waveletLevels = waveletLevelCount;
    lowRankMaxRank = maxRank;
    allowExplicitMethodNoSavings = allowByte != 0;
    keepOriginalFallback = keepByte != 0;
    lodLevels = lodCount;
    automaticLod = autoLodByte != 0;
    lodHysteresis = hystByte != 0;
    explicitLod = explicitByte != 0;
    explicitLodLevel = explicitLevel;
    debugView = static_cast<SdfCompressionDebugView>(debugValue);
    if (version < 2u) {
        adaptiveQuantBits = 0;
        bfpBlockSize = 4;
        bfpMantissaBits = 0;
        enableLorenzo = true;
        enableBlockFloat = true;
        enableAdaptiveQuant = true;
        waveletPruneRedundant = true;
        lowRankOrientationSearch = true;
        memoryAccessWeight = 0.25f;
        gpuRuntimeStrategy = SdfGpuRuntimeStrategy::Auto;
        predecodeResolution = 8;
        compactStructuralTopology = true;
        mortonDenseLayout = false;
    }
    if (version >= 2u) {
        int32_t quantBits = 0, bfpSize = 4, bfpBits = 0;
        uint8_t lorenzoByte = 1, bfpByte = 1, quantByte = 1;
        uint8_t waveletPruneByte = 1, lowRankOrientByte = 1;
        uint32_t runtimeValue = 0;
        int32_t predecode = 8;
        uint8_t compactByte = 1, mortonByte = 0;
        if (!readValue(in, quantBits) || !readValue(in, bfpSize) ||
            !readValue(in, bfpBits) || !readValue(in, lorenzoByte) ||
            !readValue(in, bfpByte) || !readValue(in, quantByte) ||
            !readValue(in, waveletPruneByte) ||
            !readValue(in, lowRankOrientByte) ||
            !readValue(in, memoryAccessWeight) ||
            !readValue(in, runtimeValue) || !readValue(in, predecode) ||
            !readValue(in, compactByte) || !readValue(in, mortonByte))
            return false;
        adaptiveQuantBits = quantBits;
        bfpBlockSize = bfpSize;
        bfpMantissaBits = bfpBits;
        enableLorenzo = lorenzoByte != 0;
        enableBlockFloat = bfpByte != 0;
        enableAdaptiveQuant = quantByte != 0;
        waveletPruneRedundant = waveletPruneByte != 0;
        lowRankOrientationSearch = lowRankOrientByte != 0;
        gpuRuntimeStrategy = static_cast<SdfGpuRuntimeStrategy>(runtimeValue);
        predecodeResolution = predecode;
        compactStructuralTopology = compactByte != 0;
        mortonDenseLayout = mortonByte != 0;
    }
    if (static_cast<uint32_t>(algorithm) >= kSdfCompressionAlgorithmCount ||
        static_cast<uint32_t>(preset) >= kSdfCompressionPresetCount ||
        static_cast<uint32_t>(debugView) >= kSdfCompressionDebugViewCount ||
        static_cast<uint32_t>(gpuRuntimeStrategy) >= kSdfGpuRuntimeStrategyCount)
        return false;
    sanitize();
    return true;
}
