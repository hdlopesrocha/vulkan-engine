#pragma once

#include <cstdint>

#include "../vulkan/ssbo/ProceduralSdfGraphGpu.hpp"
#include "ProceduralSdfGraph.hpp"

// Deterministic CPU-side graph packer for GPU upload. No procedural evaluation
// happens here: fields are clamped/copied into the fixed std430 layout only.
void packProceduralSdfGraphGpu(const ProceduralSdfGraph& graph,
                               uint32_t baseMaterial,
                               ProceduralSdfGraphGpu& out);
