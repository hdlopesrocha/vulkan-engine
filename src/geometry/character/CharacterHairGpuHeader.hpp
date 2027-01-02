#pragma once

#include <cstdint>

// Decoded CPU mirror of the version-1 compact hair GPU header. The header is
// eight vec4 words at the start of the hair block appended immediately after
// the unchanged 286-word v3 CharacterSkinGpuSidecar inside set-2 binding 7.
struct CharacterHairGpuHeader {
    uint32_t version = 0u;
    uint32_t headerWords = 0u;
    uint32_t strandWords = 0u;
    uint32_t nodeWords = 0u;
    uint32_t totalWords = 0u;
    uint32_t strandOffset = 0u;
    uint32_t strandCount = 0u;
    uint32_t nodeOffset = 0u;
    uint32_t nodeCount = 0u;
    uint32_t rootNode = 0u;
    uint32_t flags = 0u;
    uint32_t diagnosticMode = 0u;
    float eumelanin = 0.0f;
    float pheomelanin = 0.0f;
    float greyWhiteFraction = 0.0f;
    float fibreVariation = 0.0f;
    float roughness = 0.0f;
    float specularStrength = 0.0f;
    float clumping = 0.0f;
    float asymmetry = 0.0f;
    float curlRadiusMm = 0.0f;
    float waviness = 0.0f;
    float taper = 0.0f;
    float inclinationDegrees = 0.0f;
    float nearDistance = 0.0f;
    float mediumDistance = 0.0f;
    float farDistance = 0.0f;
    float densityScale = 0.0f;
    float minRenderRadiusMicrometres = 0.0f;
    float capBlend = 0.0f;
    float hairlineHeight = 0.5f;   // header h7.z (diagnostic/readout)
    float temporalRecession = 0.0f; // header h7.w (diagnostic/readout)

    uint32_t wordCount() const { return totalWords; }
    bool valid() const;
};
