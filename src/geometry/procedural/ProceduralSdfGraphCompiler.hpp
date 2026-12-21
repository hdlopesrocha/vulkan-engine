#pragma once

#include <cstdint>
#include <string>

#include "src/geometry/procedural/ProceduralSdfGraph.hpp"
#include "src/geometry/procedural/gpu_types/ProceduralSdfGraphGpu.hpp"

// CPU-side graph compiler for the generic GPU Graph interpreter. It performs
// validation, dependency resolution, dead/disabled-node elimination and
// compaction/remapping of node operands and the output index into the fixed
// ProceduralSdfGraphGpu program record. Graph edits only update this data
// program; no shader recompilation is required.
struct ProceduralSdfGraphCompileStats {
    uint32_t inputNodes = 0u;
    uint32_t compiledNodes = 0u;
    uint32_t removedNodes = 0u;
    uint32_t outputNode = 0u;
    bool valid = false;
};

bool compileProceduralSdfGraphProgram(const ProceduralSdfGraph& graph,
                                      uint32_t baseMaterial,
                                      ProceduralSdfGraphGpu& out,
                                      ProceduralSdfGraphCompileStats* stats = nullptr,
                                      std::string* error = nullptr);
