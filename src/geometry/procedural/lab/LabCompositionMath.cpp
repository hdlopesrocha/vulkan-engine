#include "src/geometry/procedural/lab/LabCompositionMath.hpp"

#include <algorithm>
#include <cmath>

#include "src/geometry/procedural/lab/LabDistributionSettings.hpp"
#include "src/geometry/procedural/ProceduralTextureStudioCatalog.hpp"

std::vector<uint32_t> labActiveEntryIndices(const ProceduralTextureLabState& state) {
    struct Candidate {
        uint32_t index;
        float amount;
    };
    std::vector<Candidate> candidates;
    for (uint32_t i = 0; i < state.entries.size(); ++i) {
        const LabCompositionEntry& e = state.entries[i];
        if (!e.enabled || !e.settings.sdfEnabled) continue;
        if (!(e.amount > 1.0e-6f) || !std::isfinite(e.amount)) continue;
        candidates.push_back({i, e.amount});
    }
    std::stable_sort(candidates.begin(), candidates.end(),
                     [](const Candidate& a, const Candidate& b) {
                         if (a.amount != b.amount) return a.amount > b.amount;
                         return a.index < b.index;
                     });
    uint32_t limit = std::clamp(state.distribution.maxActiveMaterials, 1u,
                               kLabMaxCompositionEntries);
    if (candidates.size() > limit) candidates.resize(limit);
    std::vector<uint32_t> active;
    active.reserve(candidates.size());
    for (const Candidate& c : candidates) active.push_back(c.index);
    return active;
}

std::vector<float> labNormalizedEntryWeights(const ProceduralTextureLabState& state,
                                             const std::vector<uint32_t>& active) {
    std::vector<float> weights(active.size(), 0.0f);
    double sum = 0.0;
    for (size_t i = 0; i < active.size(); ++i) {
        if (active[i] >= state.entries.size()) continue;
        const float amount = state.entries[active[i]].amount;
        if (amount > 1.0e-6f && std::isfinite(amount)) {
            weights[i] = amount;
            sum += amount;
        }
    }
    if (sum <= 1.0e-9) {
        for (float& w : weights) w = 0.0f;
        return weights;
    }
    for (float& w : weights) w = static_cast<float>(w / sum);
    return weights;
}

float labNormalizedBackgroundCoverage(const ProceduralTextureLabState& state,
                                      bool hasActiveEntries) {
    if (!hasActiveEntries) return 1.0f;
    const float bg = state.distribution.backgroundCoverage;
    if (!std::isfinite(bg)) return 0.0f;
    return std::clamp(bg, 0.0f, 1.0f);
}

float labMaterialCoverage(const ProceduralTextureLabState& state,
                          bool hasActiveEntries) {
    return 1.0f - labNormalizedBackgroundCoverage(state, hasActiveEntries);
}

void sanitizeLabState(ProceduralTextureLabState& state) {
    state.distribution.maxActiveMaterials = std::clamp(
        state.distribution.maxActiveMaterials, 1u, kLabMaxCompositionEntries);
    state.distribution.backgroundCoverage = std::clamp(
        std::isfinite(state.distribution.backgroundCoverage)
            ? state.distribution.backgroundCoverage : 0.0f,
        0.0f, 1.0f);
    state.distribution.octaves = std::clamp(state.distribution.octaves, 1, 6);
    state.distribution.persistence = std::clamp(
        std::isfinite(state.distribution.persistence)
            ? state.distribution.persistence : 0.5f,
        0.0f, 1.0f);
    state.distribution.cellJitter = std::clamp(
        std::isfinite(state.distribution.cellJitter)
            ? state.distribution.cellJitter : 0.75f,
        0.0f, 1.0f);
    state.distribution.contrast = std::clamp(
        std::isfinite(state.distribution.contrast)
            ? state.distribution.contrast : 1.3f,
        0.0f, 8.0f);
    state.distribution.transitionSoftness = std::clamp(
        std::isfinite(state.distribution.transitionSoftness)
            ? state.distribution.transitionSoftness : 0.35f,
        0.0f, 1.0f);
    state.distribution.noiseScale = std::max(
        std::isfinite(state.distribution.noiseScale)
            ? state.distribution.noiseScale : 0.01f,
        1.0e-5f);
    state.distribution.frequency = std::max(
        std::isfinite(state.distribution.frequency)
            ? state.distribution.frequency : 3.0f,
        1.0f);
    if (state.entries.size() > kLabMaxCompositionEntries)
        state.entries.resize(kLabMaxCompositionEntries);
    for (LabCompositionEntry& e : state.entries) {
        if (e.baseMaterial >= 0xFFFFFFFFu) e.baseMaterial = 0u;
        e.baseMaterial = std::min(e.baseMaterial, 112u);
        if (!std::isfinite(e.amount)) e.amount = 0.0f;
        e.amount = std::max(e.amount, 0.0f);
        if (!std::isfinite(e.scale)) e.scale = 1.0f;
        e.scale = std::clamp(e.scale, 0.05f, 16.0f);
        e.blendIntensity = std::clamp(std::isfinite(e.blendIntensity) ? e.blendIntensity : 0.6f, 0.0f, 1.0f);
        e.blendSoftness = std::clamp(std::isfinite(e.blendSoftness) ? e.blendSoftness : 0.35f, 0.0f, 1.0f);
        e.randomVariation = std::clamp(std::isfinite(e.randomVariation) ? e.randomVariation : 0.25f, 0.0f, 1.0f);
        if (!std::isfinite(e.region.x)) e.region.x = 0.0f;
        if (!std::isfinite(e.region.y)) e.region.y = 1.0f;
        e.region.x = std::clamp(e.region.x, 0.0f, 1.0f);
        e.region.y = std::clamp(e.region.y, 0.0f, 1.0f);
        if (e.region.y < e.region.x + 0.01f) {
            e.region.y = std::min(1.0f, e.region.x + 0.01f);
            if (e.region.y <= e.region.x) {
                e.region.x = std::max(0.0f, e.region.y - 0.01f);
            }
        }
        e.regionIntensity = std::clamp(
            std::isfinite(e.regionIntensity) ? e.regionIntensity : 1.0f, 0.0f, 1.0f);
        e.regionSoftness = std::clamp(
            std::isfinite(e.regionSoftness) ? e.regionSoftness : 0.35f, 0.0f, 1.0f);
        if (e.instanceId == 0u) e.instanceId = state.nextInstanceId++;
        // Sanitize/repair the editable graph: empty graphs are filled from the
        // catalog definition, out-of-range fields are clamped without losing
        // unrelated user edits.
        if (e.graph.nodes.empty()) {
            copyProceduralTextureStudioGraph(e.baseMaterial, e.graph);
            e.graphEdited = false;
        }
        if (e.graph.nodes.size() > kProceduralSdfGraphMaxNodes)
            e.graph.nodes.resize(kProceduralSdfGraphMaxNodes);
        if (e.graph.version == 0u) e.graph.version = kProceduralSdfGraphVersion;
        if (e.graph.outputNode == kProceduralSdfNoInput && !e.graph.nodes.empty())
            e.graph.outputNode = static_cast<uint32_t>(e.graph.nodes.size() - 1u);
        if (e.graph.outputNode >= e.graph.nodes.size() && !e.graph.nodes.empty())
            e.graph.outputNode = static_cast<uint32_t>(e.graph.nodes.size() - 1u);
        for (ProceduralSdfGraphNode& n : e.graph.nodes) {
            if (static_cast<uint32_t>(n.op) >= kProceduralSdfNodeOpCount)
                n.op = ProceduralSdfNodeOp::RoundBox;
            n.material = std::min(n.material, kProceduralSdfGraphMaxMaterials - 1u);
            n.scaleLevel = std::min(n.scaleLevel, 2u);
            if (n.inputA >= e.graph.nodes.size() && n.inputA != kProceduralSdfNoInput)
                n.inputA = kProceduralSdfNoInput;
            if (n.inputB >= e.graph.nodes.size() && n.inputB != kProceduralSdfNoInput)
                n.inputB = kProceduralSdfNoInput;
            for (int k = 0; k < 4; ++k) {
                if (!std::isfinite(n.paramsA[k])) n.paramsA[k] = 0.0f;
                if (!std::isfinite(n.paramsB[k])) n.paramsB[k] = 0.0f;
            }
        }
        for (ProceduralSdfGraphMaterial& mat : e.graph.materials) {
            auto clean = [](float v, float lo, float hi) {
                return std::isfinite(v) ? std::clamp(v, lo, hi) : lo;
            };
            mat.albedo.r = clean(mat.albedo.r, 0.0f, 1.0f);
            mat.albedo.g = clean(mat.albedo.g, 0.0f, 1.0f);
            mat.albedo.b = clean(mat.albedo.b, 0.0f, 1.0f);
            mat.roughness = clean(mat.roughness, 0.0f, 1.0f);
            mat.metallic = clean(mat.metallic, 0.0f, 1.0f);
            mat.wetness = clean(mat.wetness, 0.0f, 1.0f);
            mat.reliefScale = clean(mat.reliefScale, 0.0f, 4.0f);
            mat.aoStrength = clean(mat.aoStrength, 0.0f, 1.0f);
        }
        if (!std::isfinite(e.graph.macroScale)) e.graph.macroScale = 1.0f;
        if (!std::isfinite(e.graph.mediumScale)) e.graph.mediumScale = 4.0f;
        if (!std::isfinite(e.graph.microScale)) e.graph.microScale = 16.0f;
    }
    state.viewer.objectScale = std::clamp(
        std::isfinite(state.viewer.objectScale) ? state.viewer.objectScale : 1.0f,
        0.1f, 4.0f);
    state.viewer.mappingScale = std::clamp(
        std::isfinite(state.viewer.mappingScale) ? state.viewer.mappingScale : 1.0f,
        0.05f, 16.0f);
    for (LabStudioLight* light : {&state.studio.key, &state.studio.fill, &state.studio.rim}) {
        if (!std::isfinite(light->intensity)) light->intensity = 0.0f;
        light->intensity = std::max(light->intensity, 0.0f);
        if (!std::isfinite(light->range)) light->range = 0.0f;
        light->range = std::max(light->range, 0.0f);
    }
    if (!std::isfinite(state.studio.ambientIntensity)) state.studio.ambientIntensity = 0.0f;
    state.studio.ambientIntensity = std::max(state.studio.ambientIntensity, 0.0f);
    if (state.entries.empty()) state.selectedEntry = 0u;
    else state.selectedEntry = std::min(state.selectedEntry,
                                        static_cast<uint32_t>(state.entries.size() - 1u));
}
