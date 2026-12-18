#pragma once

#include <array>
#include <cstdint>

#include <glm/glm.hpp>

#include "src/geometry/procedural/ProceduralCompositionTechnique.hpp"
#include "src/geometry/procedural/ProceduralTextureCatalog.hpp"
#include "src/geometry/procedural/ProceduralTextureSourceFlag.hpp"

// Per-pack measured source metrics used by the Procedural SDF Texture Studio
// for graph authoring, reference-map provenance, quality budgets and
// validation. The values are generated from the audited analysis report; they
// are CPU-side authoring data only and are never sampled as texture pixels.
struct ProceduralTextureSourceMetrics {
    const char* name = "";
    const char* description = "";
    const char* familySubtype = "";
    glm::vec3 albedoMean{0.0f};
    glm::vec3 albedoMedian{0.0f};
    std::array<glm::vec3, 3> palette{};
    std::array<float, 3> paletteWeight{};
    float luminanceMean = 0.0f;
    float luminanceStd = 0.0f;
    float luminanceContrast = 0.0f;
    float saturation = 0.0f;
    float hueDeg = 0.0f;
    float hueSpreadDeg = 0.0f;
    float heightMean = 0.0f;
    float heightStd = 0.0f;
    float heightP5 = 0.0f;
    float heightP95 = 0.0f;
    float gradientRms = 0.0f;
    float normalTiltMeanDeg = 0.0f;
    float normalTiltP95Deg = 0.0f;
    float normalDeviation = 0.0f;
    float normalHighFreqDeg = 0.0f;
    float occlusionMean = 0.0f;
    float occlusionOccludedFraction = 0.0f;
    float cavityStrength = 0.0f;
    float roughnessMean = 0.0f;
    float roughnessStd = 0.0f;
    float roughnessLowFraction = 0.0f;
    float roughnessHighFraction = 0.0f;
    float roughnessHeightCorr = 0.0f;
    float roughnessOcclusionCorr = 0.0f;
    ProceduralCompositionTechnique recommendedTechnique =
        ProceduralCompositionTechnique::Union;
    float wetnessTarget = 0.0f;
    ProceduralTextureSourceFlag flags = ProceduralTextureSourceFlag::None;
    const char* wetnessCategory = "";
    const char* techniqueRationale = "";
    const char* compositionNotes = "";
};

const ProceduralTextureSourceMetrics& proceduralTextureSourceMetrics(
    uint32_t baseIndex);
