#pragma once

#include <cstdint>

// Viewer preview modes exposed by the Procedural Texture Lab. Each mode maps
// to the engine's canonical DebugMode ids in the widget/controller.
enum class LabPreviewMode : uint32_t {
    Final = 0,
    Albedo,
    Normal,
    HeightRelief,
    Roughness,
    Metallic,
    AmbientOcclusion,
    MaterialDistribution,
    SdfGeometry,
    NoiseVisualization,
    Count,
};

inline constexpr uint32_t kLabPreviewModeCount =
    static_cast<uint32_t>(LabPreviewMode::Count);
const char* labPreviewModeName(LabPreviewMode mode);
