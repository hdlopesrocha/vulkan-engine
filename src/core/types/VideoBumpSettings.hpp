#pragma once

#include "src/core/types/VideoBumpExtractionMode.hpp"
#include "src/core/types/VideoBumpTransform.hpp"

// Video Widget parameters for the albedo-derived bump/carving system. Albedo is
// the only source texture: the shader extracts one scalar per Albedo sample,
// applies the selected transformation and contrast, then scales it into a
// world-space height field whose central differences reconstruct the shading
// normal. Stored per material (MaterialProperties::videoBump) and uploaded in
// the packed Material SSBO, so the widget edits the live shader parameters.
//
// Defaults match the Video Widget controls and the shader's fallback values:
// worldHeightScale is metres of relief per unit of normalized height, while
// spatialScale is the world-space feature size (metres per texture repeat).
// They are independent: sign/amplitude of the relief is not the pattern size.
struct VideoBumpSettings {
    bool enabled = true;
    VideoBumpExtractionMode extraction = VideoBumpExtractionMode::Luminance;
    VideoBumpTransform transform = VideoBumpTransform::Linear;

    // Transformation parameters (only the selected function reads its own
    // values, but they are always preserved so switching functions keeps them).
    float powerExponent = 1.0f;
    float smoothstepEdge0 = 0.0f;
    float smoothstepEdge1 = 1.0f;
    float threshold = 0.5f;
    float levelsMin = 0.0f;
    float levelsMax = 1.0f;

    // Independent contrast stage (midpoint 0.5), applied after the selected
    // transformation for every transform. Contrast is not bump intensity: the
    // height amplitude controls below stay independent.
    float contrast = 1.0f;

    // Height-field controls.
    float heightOffset = -0.5f;      // normalized baseline added before scaling
    float bumpStrength = 1.0f;       // relief multiplier, 1 = authored height
    float worldHeightScale = 10.0f;  // metres; sign carves/raises
    float spatialScale = 10.0f;      // metres per Albedo repeat in world space
};
