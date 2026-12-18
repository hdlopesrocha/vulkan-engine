#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "src/geometry/procedural/ProceduralSdfGraphMaterial.hpp"
#include "src/geometry/procedural/ProceduralSdfGraphNode.hpp"

inline constexpr uint32_t kProceduralSdfGraphVersion = 1u;

// Complete authorable SDF graph definition: a bounded ordered node program,
// per-node material slots, multi-scale factors and an explicit output node.
// CPU code only authors/validates/packs the graph; all field evaluation and
// shading runs in the GPU shader ProceduralSdfGraph.glsl.
struct ProceduralSdfGraph {
    uint32_t version = kProceduralSdfGraphVersion;
    uint32_t flags = 0u;
    uint32_t outputNode = kProceduralSdfNoInput;
    float macroScale = 1.0f;
    float mediumScale = 4.0f;
    float microScale = 16.0f;
    std::array<ProceduralSdfGraphMaterial, kProceduralSdfGraphMaxMaterials>
        materials{};
    std::vector<ProceduralSdfGraphNode> nodes;

    bool operator==(const ProceduralSdfGraph& o) const {
        return version == o.version && flags == o.flags &&
               outputNode == o.outputNode && macroScale == o.macroScale &&
               mediumScale == o.mediumScale && microScale == o.microScale &&
               materials == o.materials && nodes == o.nodes;
    }
    bool operator!=(const ProceduralSdfGraph& o) const { return !(*this == o); }
};

// Constructs a node with sensible defaults for `op` and its reusable GPU
// parameter schema (shared with the node editor and graph builder).
ProceduralSdfGraphNode makeProceduralSdfGraphNode(ProceduralSdfNodeOp op,
                                                  uint32_t material = 0u);
// Convenience: append a node and return its index (or kProceduralSdfNoInput
// when the graph is at the node limit).
uint32_t addProceduralSdfGraphNode(ProceduralSdfGraph& graph,
                                   ProceduralSdfNodeOp op,
                                   uint32_t material = 0u,
                                   uint32_t inputA = kProceduralSdfNoInput,
                                   uint32_t inputB = kProceduralSdfNoInput);
bool removeProceduralSdfGraphNode(ProceduralSdfGraph& graph, uint32_t index);
bool moveProceduralSdfGraphNode(ProceduralSdfGraph& graph, uint32_t index,
                                int delta);
void resetProceduralSdfGraph(ProceduralSdfGraph& graph);
uint64_t proceduralSdfGraphHash(const ProceduralSdfGraph& graph);
