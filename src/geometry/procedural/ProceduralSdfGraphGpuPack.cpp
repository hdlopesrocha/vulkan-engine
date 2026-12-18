#include "src/geometry/procedural/ProceduralSdfGraphGpuPack.hpp"

#include <algorithm>
#include <cmath>

namespace {

float safe(float v) { return std::isfinite(v) ? v : 0.0f; }

}  // namespace

void packProceduralSdfGraphGpu(const ProceduralSdfGraph& graph,
                               uint32_t baseMaterial,
                               ProceduralSdfGraphGpu& out) {
    out = ProceduralSdfGraphGpu{};
    const uint32_t count = std::min<uint32_t>(
        static_cast<uint32_t>(graph.nodes.size()),
        kProceduralSdfGraphGpuMaxNodes);
    out.header = glm::uvec4(
        count, baseMaterial, graph.version,
        graph.outputNode == kProceduralSdfNoInput
            ? (count > 0u ? count - 1u : kProceduralSdfNoInput)
            : std::min(graph.outputNode, count > 0u ? count - 1u : 0u));
    out.params = glm::vec4(safe(graph.macroScale), safe(graph.mediumScale),
                           safe(graph.microScale),
                           static_cast<float>(graph.flags));

    const uint32_t mats = std::min<uint32_t>(
        static_cast<uint32_t>(graph.materials.size()),
        kProceduralSdfGraphGpuMaxMaterials);
    for (uint32_t i = 0; i < mats; ++i) {
        const ProceduralSdfGraphMaterial& m = graph.materials[i];
        out.materials[i].albedo = glm::vec4(
            std::clamp(safe(m.albedo.x), 0.0f, 1.0f),
            std::clamp(safe(m.albedo.y), 0.0f, 1.0f),
            std::clamp(safe(m.albedo.z), 0.0f, 1.0f),
            std::clamp(safe(m.roughness), 0.0f, 1.0f));
        out.materials[i].response = glm::vec4(
            std::clamp(safe(m.metallic), 0.0f, 1.0f),
            std::clamp(safe(m.wetness), 0.0f, 1.0f),
            std::clamp(safe(m.reliefScale), 0.0f, 4.0f),
            std::clamp(safe(m.aoStrength), 0.0f, 1.0f));
    }

    for (uint32_t i = 0; i < count; ++i) {
        const ProceduralSdfGraphNode& n = graph.nodes[i];
        ProceduralSdfGraphNodeGpu& d = out.nodes[i];
        d.code = glm::uvec4(
            static_cast<uint32_t>(n.op),
            n.enabled ? 1u : 0u,
            n.inputA == kProceduralSdfNoInput ? 0xFFFFFFFFu : n.inputA,
            n.inputB == kProceduralSdfNoInput ? 0xFFFFFFFFu : n.inputB);
        d.paramsA = glm::vec4(safe(n.paramsA[0]), safe(n.paramsA[1]),
                              safe(n.paramsA[2]), safe(n.paramsA[3]));
        d.paramsB = glm::vec4(safe(n.paramsB[0]), safe(n.paramsB[1]),
                              safe(n.paramsB[2]), safe(n.paramsB[3]));
        d.meta = glm::uvec4(
            std::min(n.material, kProceduralSdfGraphGpuMaxMaterials - 1u),
            std::min(n.scaleLevel, 2u), n.seed, 0u);
    }
}
