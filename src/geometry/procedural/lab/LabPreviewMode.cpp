#include "src/geometry/procedural/lab/LabPreviewMode.hpp"

const char* labPreviewModeName(LabPreviewMode mode) {
    switch (mode) {
        case LabPreviewMode::Final: return "Final";
        case LabPreviewMode::Albedo: return "Albedo";
        case LabPreviewMode::Normal: return "Normal";
        case LabPreviewMode::HeightRelief: return "Height / Relief";
        case LabPreviewMode::Roughness: return "Roughness";
        case LabPreviewMode::Metallic: return "Metallic";
        case LabPreviewMode::AmbientOcclusion: return "Ambient Occlusion";
        case LabPreviewMode::MaterialDistribution: return "Material Distribution";
        case LabPreviewMode::SdfGeometry: return "SDF Geometry";
        case LabPreviewMode::NoiseVisualization: return "Noise Visualization";
        default: return "Unknown";
    }
}
