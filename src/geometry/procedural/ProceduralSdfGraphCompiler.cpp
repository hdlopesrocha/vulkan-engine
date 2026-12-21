#include "src/geometry/procedural/ProceduralSdfGraphCompiler.hpp"

#include <algorithm>
#include <vector>

#include "src/geometry/procedural/ProceduralSdfGraphGpuPack.hpp"
#include "src/geometry/procedural/ProceduralSdfGraphValidation.hpp"

bool compileProceduralSdfGraphProgram(const ProceduralSdfGraph& graph,
                                      uint32_t baseMaterial,
                                      ProceduralSdfGraphGpu& out,
                                      ProceduralSdfGraphCompileStats* stats,
                                      std::string* error) {
    out = ProceduralSdfGraphGpu{};
    if (stats) *stats = ProceduralSdfGraphCompileStats{};
    if (error) error->clear();
    if (graph.nodes.empty() || graph.outputNode == kProceduralSdfNoInput) {
        if (error) *error = "graph is empty";
        return false;
    }
    ProceduralSdfGraphValidation validation;
    if (!validateProceduralSdfGraph(graph, &validation)) {
        if (error) {
            *error = validation.errors.empty() ? "invalid procedural graph"
                                               : validation.errors.front();
        }
        return false;
    }
    const uint32_t count = std::min<uint32_t>(
        static_cast<uint32_t>(graph.nodes.size()),
        kProceduralSdfGraphMaxNodes);
    if (graph.outputNode >= count) {
        if (error) *error = "graph output node out of range";
        return false;
    }
    // Dependency resolution: walk backwards from the output through enabled
    // inputs. Disabled nodes and nodes not feeding the output are eliminated.
    std::vector<uint8_t> live(count, 0u);
    std::vector<uint32_t> stack;
    stack.push_back(graph.outputNode);
    while (!stack.empty()) {
        const uint32_t index = stack.back();
        stack.pop_back();
        if (index >= count || live[index] != 0u) continue;
        if (!graph.nodes[index].enabled) continue;
        live[index] = 1u;
        const ProceduralSdfGraphNode& node = graph.nodes[index];
        if (node.inputA != kProceduralSdfNoInput && node.inputA < count)
            stack.push_back(node.inputA);
        if (node.inputB != kProceduralSdfNoInput && node.inputB < count)
            stack.push_back(node.inputB);
    }
    if (live[graph.outputNode] == 0u) {
        if (error) *error = "graph output node is disabled";
        return false;
    }
    std::vector<uint32_t> remap(count, kProceduralSdfNoInput);
    ProceduralSdfGraph compact = graph;
    compact.nodes.clear();
    for (uint32_t i = 0; i < count; ++i) {
        if (live[i] == 0u) continue;
        remap[i] = static_cast<uint32_t>(compact.nodes.size());
        compact.nodes.push_back(graph.nodes[i]);
    }
    for (uint32_t i = 0; i < compact.nodes.size(); ++i) {
        ProceduralSdfGraphNode& node = compact.nodes[i];
        node.enabled = true;
        if (node.inputA != kProceduralSdfNoInput) {
            node.inputA = (node.inputA < count)
                ? remap[node.inputA] : kProceduralSdfNoInput;
        }
        if (node.inputB != kProceduralSdfNoInput) {
            node.inputB = (node.inputB < count)
                ? remap[node.inputB] : kProceduralSdfNoInput;
        }
    }
    compact.outputNode = remap[graph.outputNode];
    packProceduralSdfGraphGpu(compact, baseMaterial, out);
    if (stats) {
        stats->inputNodes = count;
        stats->compiledNodes = static_cast<uint32_t>(compact.nodes.size());
        stats->removedNodes = count - stats->compiledNodes;
        stats->outputNode = compact.outputNode;
        stats->valid = true;
    }
    return true;
}
