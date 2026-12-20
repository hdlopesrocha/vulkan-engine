#pragma once

#include <cstdint>

enum class SdfCompressionDebugView : uint32_t {
    OriginalOctree = 0,
    CompressedOctree,
    SharedTemplates,
    SpatialInstances,
    SymbolDictionary,
    FourierReconstruction,
    WaveletReconstruction,
    LowRankReconstruction,
    ResidualLayers,
    LodLevel,
    ApproximationError,
    RuntimeStrategy,
    QuantizationResidual,
    Count
};

inline constexpr uint32_t kSdfCompressionDebugViewCount =
    static_cast<uint32_t>(SdfCompressionDebugView::Count);

const char* sdfCompressionDebugViewName(SdfCompressionDebugView view);
