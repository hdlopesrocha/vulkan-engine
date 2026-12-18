#pragma once

#include <cstdint>

#include "src/geometry/procedural/gpu_types/ProceduralSdfGraphGpu.hpp"
#include "src/geometry/procedural/ProceduralSdfGraph.hpp"

// Deterministic CPU-side graph packer for GPU upload. No procedural evaluation
// happens here: fields are clamped/copied into the fixed std430 layout only.
void packProceduralSdfGraphGpu(const ProceduralSdfGraph& graph,
                               uint32_t baseMaterial,
                               ProceduralSdfGraphGpu& out);
