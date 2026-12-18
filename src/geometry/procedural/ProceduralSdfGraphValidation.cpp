#include "src/geometry/procedural/ProceduralSdfGraphValidation.hpp"

#include <algorithm>
#include <cmath>

namespace {

bool finiteNode(const ProceduralSdfGraphNode& n) {
    for (float f : n.paramsA)
        if (!std::isfinite(f)) return false;
    for (float f : n.paramsB)
        if (!std::isfinite(f)) return false;
    return true;
}

}  // namespace

bool validateProceduralSdfGraph(const ProceduralSdfGraph& graph,
                                ProceduralSdfGraphValidation* out) {
    ProceduralSdfGraphValidation v;
    const uint32_t count = static_cast<uint32_t>(graph.nodes.size());
    v.nodeCount = count;

    if (count == 0u) v.errors.push_back("graph has no nodes");
    if (count > kProceduralSdfGraphMaxNodes)
        v.errors.push_back("graph exceeds 24-node limit");
    if (!(std::isfinite(graph.macroScale) && graph.macroScale >= 0.0f &&
          std::isfinite(graph.mediumScale) && graph.mediumScale >= 0.0f &&
          std::isfinite(graph.microScale) && graph.microScale >= 0.0f))
        v.errors.push_back("graph scale factors must be finite and non-negative");

    std::array<bool, 32> materialUsed{};
    for (uint32_t i = 0; i < count && i < kProceduralSdfGraphMaxNodes; ++i) {
        const ProceduralSdfGraphNode& n = graph.nodes[i];
        const uint32_t op = static_cast<uint32_t>(n.op);
        if (op >= kProceduralSdfNodeOpCount) {
            v.errors.push_back("node " + std::to_string(i) + " has invalid op " +
                               std::to_string(op));
            continue;
        }
        if (!finiteNode(n)) {
            v.errors.push_back("node " + std::to_string(i) +
                               " has non-finite parameters");
            continue;
        }
        if (n.material >= kProceduralSdfGraphMaxMaterials) {
            v.errors.push_back("node " + std::to_string(i) +
                               " material slot out of range");
        }
        if (n.scaleLevel > 2u) {
            v.errors.push_back("node " + std::to_string(i) +
                               " scale level out of range");
        }
        if (!n.enabled) continue;
        ++v.enabledNodes;
        if (n.material < kProceduralSdfGraphMaxMaterials)
            materialUsed[n.material] = true;
        if (n.scaleLevel <= 2u) v.scaleLevels |= (1u << n.scaleLevel);

        if (proceduralSdfNodeOpIsDomain(n.op)) {
            ++v.domainNodes;
            if (n.op == ProceduralSdfNodeOp::Repeat ||
                n.op == ProceduralSdfNodeOp::Instance) {
                if (!(n.paramsA[0] >= 0.25f && n.paramsA[1] >= 0.25f &&
                      n.paramsA[2] >= 0.25f))
                    v.errors.push_back("node " + std::to_string(i) +
                                       " repetition counts must be >= 0.25");
            }
            if (n.inputA != kProceduralSdfNoInput ||
                n.inputB != kProceduralSdfNoInput)
                v.warnings.push_back("node " + std::to_string(i) +
                                     " is a domain node; inputs are ignored");
            continue;
        }
        if (proceduralSdfNodeOpIsPrimitive(n.op)) {
            ++v.geometryNodes;
            if (n.inputA != kProceduralSdfNoInput ||
                n.inputB != kProceduralSdfNoInput)
                v.warnings.push_back("node " + std::to_string(i) +
                                     " is a primitive; inputs are ignored");
            if (!(n.paramsA[0] > 0.0f || n.paramsA[1] > 0.0f ||
                  n.paramsA[2] > 0.0f || n.paramsA[3] > 0.0f))
                v.errors.push_back("node " + std::to_string(i) +
                                   " primitive has zero extent");
            continue;
        }
        if (proceduralSdfNodeOpIsNoise(n.op)) {
            ++v.noiseNodes;
            if (!(n.paramsA[0] >= 1.0f && n.paramsA[1] >= 1.0f &&
                  n.paramsA[2] >= 1.0f))
                v.warnings.push_back("node " + std::to_string(i) +
                                     " noise frequencies are rounded to >= 1");
        } else if (proceduralSdfNodeOpIsCsg(n.op)) {
            ++v.csgNodes;
        } else if (proceduralSdfNodeOpIsDisplacement(n.op)) {
            ++v.displacementNodes;
        } else if (proceduralSdfNodeOpIsRealism(n.op)) {
            ++v.realismNodes;
        } else if (proceduralSdfNodeOpIsMaterial(n.op)) {
            ++v.materialNodes;
        }

        const int required = proceduralSdfNodeOpRequiredInputs(n.op);
        const bool optional = proceduralSdfNodeOpOptionalInput(n.op);
        const uint32_t inputs[2] = {n.inputA, n.inputB};
        for (int slot = 0; slot < 2; ++slot) {
            const uint32_t in = inputs[slot];
            if (in == kProceduralSdfNoInput) {
                if (slot < required && !optional)
                    v.errors.push_back("node " + std::to_string(i) +
                                       " is missing required input " +
                                       std::to_string(slot));
                continue;
            }
            if (in >= i)
                v.errors.push_back("node " + std::to_string(i) +
                                   " input references node " +
                                   std::to_string(in) +
                                   " that is not evaluated earlier");
            else if (!graph.nodes[in].enabled)
                v.errors.push_back("node " + std::to_string(i) +
                                   " references disabled node " +
                                   std::to_string(in));
        }
        if (proceduralSdfNodeOpIsCsg(n.op) && n.inputA == n.inputB)
            v.warnings.push_back("node " + std::to_string(i) +
                                 " CSG inputs are identical");
    }

    if (graph.outputNode == kProceduralSdfNoInput) {
        v.errors.push_back("graph has no output node");
    } else if (graph.outputNode >= count) {
        v.errors.push_back("graph output node index out of range");
    } else if (!graph.nodes[graph.outputNode].enabled) {
        v.errors.push_back("graph output node is disabled");
    }

    for (bool used : materialUsed) {
        if (used) ++v.uniqueMaterials;
    }
    if (v.uniqueMaterials == 0u)
        v.errors.push_back("graph does not reference any material slot");
    if (v.geometryNodes == 0u)
        v.warnings.push_back("graph has no geometry primitive node");
    if (v.noiseNodes == 0u)
        v.warnings.push_back("graph has no noise node");
    if (v.realismNodes == 0u)
        v.warnings.push_back("graph has no realism operator");
    if (v.scaleLevels != 0x7u)
        v.warnings.push_back("graph does not cover all macro/medium/micro scales");
    if (v.uniqueMaterials < 2u)
        v.warnings.push_back("graph uses fewer than two material slots");

    v.complete = v.geometryNodes > 0u && v.noiseNodes > 0u &&
                 v.realismNodes > 0u && v.scaleLevels == 0x7u &&
                 v.uniqueMaterials >= 2u;
    v.valid = v.errors.empty();
    // Quality score is a deterministic authoring heuristic in [0, 1].
    float score = 0.0f;
    score += std::min(v.geometryNodes, 4u) * 0.08f;
    score += std::min(v.csgNodes, 3u) * 0.07f;
    score += std::min(v.noiseNodes, 3u) * 0.07f;
    score += std::min(v.realismNodes, 4u) * 0.06f;
    score += std::min(v.materialNodes, 2u) * 0.04f;
    score += (v.scaleLevels == 0x7u) ? 0.12f : 0.0f;
    score += std::min(v.uniqueMaterials, 4u) * 0.035f;
    if (!v.warnings.empty())
        score -= std::min(0.20f, 0.04f * static_cast<float>(v.warnings.size()));
    if (!v.valid) score = 0.0f;
    v.qualityScore = std::clamp(score, 0.0f, 1.0f);
    if (out) *out = v;
    return v.valid;
}
