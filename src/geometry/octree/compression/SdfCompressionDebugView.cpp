#include "src/geometry/octree/compression/SdfCompressionDebugView.hpp"

const char* sdfCompressionDebugViewName(SdfCompressionDebugView view) {
    switch (view) {
        case SdfCompressionDebugView::OriginalOctree: return "Original Octree";
        case SdfCompressionDebugView::CompressedOctree: return "Compressed Octree";
        case SdfCompressionDebugView::SharedTemplates: return "Shared Templates";
        case SdfCompressionDebugView::SpatialInstances: return "Spatial Instances";
        case SdfCompressionDebugView::SymbolDictionary: return "Symbol Dictionary";
        case SdfCompressionDebugView::FourierReconstruction: return "Fourier Reconstruction";
        case SdfCompressionDebugView::WaveletReconstruction: return "Wavelet Reconstruction";
        case SdfCompressionDebugView::LowRankReconstruction: return "LowRank Reconstruction";
        case SdfCompressionDebugView::ResidualLayers: return "Residual Layers";
        case SdfCompressionDebugView::LodLevel: return "LOD Level";
        case SdfCompressionDebugView::ApproximationError: return "Approximation Error";
        case SdfCompressionDebugView::RuntimeStrategy: return "Runtime Strategy";
        case SdfCompressionDebugView::QuantizationResidual: return "Quantization Residual";
        default: return "Unknown";
    }
}
