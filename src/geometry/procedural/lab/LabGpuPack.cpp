#include "src/geometry/procedural/lab/LabGpuPack.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include <glm/gtc/quaternion.hpp>

#include "src/geometry/procedural/ProceduralSdfGraphGpuPack.hpp"
#include "src/geometry/procedural/ProceduralSdfGraphCompiler.hpp"
#include "src/geometry/procedural/ProceduralSdfGraphValidation.hpp"
#include "src/geometry/procedural/ProceduralTextureSettings.hpp"
#include "src/geometry/procedural/ProceduralDisplacementEncoding.hpp"
#include "src/geometry/procedural/ProceduralTextureSourceMetrics.hpp"
#include "src/geometry/procedural/ProceduralTextureStudioCatalog.hpp"
#include "src/geometry/procedural/lab/LabCompositionMath.hpp"

ProceduralLabGpuTable packProceduralLabGpuTable(
    const ProceduralTextureLabState& state,
    const ProceduralSdfSettings* quality) {
    ProceduralTextureLabState clean = state;
    sanitizeLabState(clean);
    ProceduralLabGpuTable out{};
    const std::vector<uint32_t> active = labActiveEntryIndices(clean);
    const bool hasActive = !active.empty();
    const float background = labNormalizedBackgroundCoverage(clean, hasActive);
    const float materialCoverage = labMaterialCoverage(clean, hasActive);
    const std::vector<float> weights = labNormalizedEntryWeights(clean, active);

    // Pack the 113 authored individual GPU graph definitions (static content;
    // uploaded once or when the table is recreated) and the live entry graphs.
    for (uint32_t base = 0; base < kProceduralTextureBaseCount; ++base) {
        const ProceduralTextureStudioDefinition* def =
            proceduralTextureStudioDefinition(base);
        if (def) {
            if (!compileProceduralSdfGraphProgram(def->graph, base,
                                                  out.definitionGraphs[base]))
                packProceduralSdfGraphGpu(def->graph, base,
                                          out.definitionGraphs[base]);
        }
    }

    const LabDistributionSettings& d = clean.distribution;
    out.header = glm::uvec4(
        static_cast<uint32_t>(active.size()),
        static_cast<uint32_t>(d.style),
        static_cast<uint32_t>(d.noiseAlgorithm),
        d.seed);
    out.background = glm::vec4(d.backgroundColor, background);
    out.backgroundResponse = glm::vec4(d.backgroundRoughness,
                                       d.backgroundMetallic,
                                       materialCoverage,
                                       clean.viewer.mappingScale);
    out.noiseA = glm::vec4(d.noiseScale,
                           std::max(d.frequency, 1.0f),
                           static_cast<float>(d.octaves),
                           d.persistence);
    out.noiseB = glm::vec4(d.domainWarp, d.cellJitter,
                           std::max(d.contrast, 0.01f),
                           d.transitionSoftness);

    const glm::quat q =
        glm::angleAxis(glm::radians(clean.viewer.objectRotationDeg.x),
                       glm::vec3(0.0f, 1.0f, 0.0f)) *
        glm::angleAxis(glm::radians(clean.viewer.objectRotationDeg.y),
                       glm::vec3(1.0f, 0.0f, 0.0f)) *
        glm::angleAxis(glm::radians(clean.viewer.objectRotationDeg.z),
                       glm::vec3(0.0f, 0.0f, 1.0f));
    const glm::quat invQ = glm::conjugate(q);
    out.objectInvRotation = glm::vec4(invQ.x, invQ.y, invQ.z, invQ.w);
    const float invScale = 1.0f / std::max(clean.viewer.objectScale, 0.01f);

    float maxRelief = 0.0f;
    float maxBound = 0.0f;
    for (size_t i = 0; i < active.size() && i < out.entries.size(); ++i) {
        const uint32_t stateIndex = active[i];
        const LabCompositionEntry& e = clean.entries[stateIndex];
        ProceduralLabEntryGpu& dst = out.entries[i];
        dst.params = packProceduralTextureParameters(
            e.baseMaterial, e.settings, 1024u, quality);
        dst.coverage = glm::vec4(weights[i],
                                 std::max(e.scale, 0.01f),
                                 e.blendIntensity,
                                 e.blendSoftness);
        dst.identity = glm::vec4(static_cast<float>(e.instanceId),
                                 static_cast<float>(e.baseMaterial),
                                 e.randomVariation,
                                 1.0f);
        dst.region = glm::vec4(
            std::clamp(e.region.x, 0.0f, 1.0f),
            std::clamp(e.region.y, 0.0f, 1.0f),
            std::clamp(e.regionIntensity, 0.0f, 1.0f),
            std::clamp(e.regionSoftness, 0.0f, 1.0f));
        const ProceduralSdfGraph* graph = &e.graph;
        ProceduralSdfGraph fallback;
        if (!e.graphEnabled || e.graph.nodes.empty() ||
            !validateProceduralSdfGraph(e.graph, nullptr)) {
            if (copyProceduralTextureStudioGraph(e.baseMaterial, fallback))
                graph = &fallback;
        }
        if (e.graphEnabled && graph) {
            if (!compileProceduralSdfGraphProgram(*graph, e.baseMaterial,
                                                  out.entryGraphs[i]))
                packProceduralSdfGraphGpu(*graph, e.baseMaterial,
                                          out.entryGraphs[i]);
        }
        else
            out.entryGraphs[i] = ProceduralSdfGraphGpu{};
        // For untouched catalogue graphs keep the existing flat settings
        // editor live by mapping its colour/PBR roles onto material slots
        // 0..4. Editing the graph explicitly (graphEdited) hands full material
        // authority to the node/material editor instead.
        if (e.graphEnabled && !e.graphEdited) {
            ProceduralSdfGraphGpu& gg = out.entryGraphs[i];
            const glm::vec3 cols[4] = {
                e.settings.primaryColor, e.settings.secondaryColor,
                e.settings.jointColor, e.settings.accentColor};
            for (uint32_t k = 0; k < 4; ++k) {
                gg.materials[k].albedo = glm::vec4(
                    std::clamp(cols[k].x, 0.0f, 1.0f),
                    std::clamp(cols[k].y, 0.0f, 1.0f),
                    std::clamp(cols[k].z, 0.0f, 1.0f),
                    k == 0 ? std::clamp(e.settings.roughness, 0.02f, 1.0f)
                           : gg.materials[k].albedo.w);
                if (k == 0) {
                    gg.materials[k].response.x =
                        std::clamp(e.settings.metallic, 0.0f, 1.0f);
                    gg.materials[k].response.y =
                        std::clamp(e.settings.wetness, 0.0f, 1.0f);
                    gg.materials[k].response.w =
                        std::clamp(e.settings.aoStrength, 0.0f, 1.0f);
                }
            }
            gg.materials[4].response.y = std::clamp(
                std::max(e.settings.wetness, proceduralTextureSourceMetrics(
                                                e.baseMaterial).wetnessTarget),
                0.0f, 1.0f);
        }
        const float relief = std::clamp(e.settings.sdfRelief, 0.0f, 8.0f) *
                             std::clamp(e.settings.relief, 0.0f, 2.0f) *
                             std::clamp(e.settings.bumpAmplitude, 0.0f, 2.0f);
        ProceduralDisplacementControls disp;
        disp.positiveGain = e.settings.displacementPositive;
        disp.negativeGain = e.settings.displacementNegative;
        disp.strength = e.settings.displacementStrength;
        disp.detailScale = e.settings.displacementDetailScale;
        disp.noiseIntensity = e.settings.displacementNoiseIntensity;
        disp.scales = e.settings.displacementScales;
        disp.influence = e.settings.displacementInfluence;
        const float gain = std::max(disp.positiveGain, disp.negativeGain);
        const float detailMax = disp.noiseIntensity * 0.24f * 0.8f;
        const float effectiveRelief =
            relief * std::clamp(disp.strength, 0.0f, 1.5f) *
            (std::max(gain, 0.0f) + detailMax);
        maxRelief = std::max(maxRelief, effectiveRelief);
        const float lq = std::max(dst.params.lipParams.x, 1.0e-4f);
        maxBound = std::max(maxBound, effectiveRelief * lq);
    }
    out.mapping = glm::vec4(
        static_cast<float>(static_cast<uint32_t>(clean.viewer.mappingSpace)),
        invScale, maxBound, maxRelief);
    // The test plane spans 2 * kLabPlaneHalfExtentXZ in base coordinates;
    // object-space mapping divides by objectScale, world-space keeps the
    // scaled world extent.
    const float planeHalfSpan =
        clean.viewer.mappingSpace == LabMappingSpace::Object
            ? kLabPlaneHalfExtentXZ
            : kLabPlaneHalfExtentXZ *
                  std::max(clean.viewer.objectScale, 0.01f);
    const float biomeWarp = std::clamp(
        0.08f + 0.20f * std::clamp(d.domainWarp, 0.0f, 4.0f) +
        0.16f * std::clamp(d.transitionSoftness, 0.0f, 1.0f),
        0.0f, 0.55f);
    out.biome = glm::vec4(planeHalfSpan, biomeWarp,
                          std::isfinite(d.flowTimeSeconds)
                              ? d.flowTimeSeconds : 0.0f,
                          0.0f);
    return out;
}
