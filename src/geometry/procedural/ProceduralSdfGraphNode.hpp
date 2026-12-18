#pragma once

#include <cstdint>

#include "src/geometry/procedural/ProceduralSdfNodeOp.hpp"

inline constexpr uint32_t kProceduralSdfNoInput = 0xFFFFFFFFu;
inline constexpr uint32_t kProceduralSdfGraphMaxNodes = 24u;
inline constexpr uint32_t kProceduralSdfGraphMaxMaterials = 6u;

// One numbered node of the reusable GPU SDF graph. Nodes are evaluated in
// index order; inputs always reference earlier nodes, which gives a compact,
// bounded sequential DAG with no GPU recursion. `paramsA`/`paramsB` carry
// op-specific values (see proceduralSdfNodeParamName). `scaleLevel` tags the
// node as macro (0), medium (1) or micro (2) geometry.
struct ProceduralSdfGraphNode {
    ProceduralSdfNodeOp op = ProceduralSdfNodeOp::RoundBox;
    uint32_t inputA = kProceduralSdfNoInput;
    uint32_t inputB = kProceduralSdfNoInput;
    uint32_t material = 0u;
    uint32_t scaleLevel = 1u;
    uint32_t seed = 0u;
    bool enabled = true;
    float paramsA[4] = {0.35f, 0.35f, 0.35f, 0.08f};
    float paramsB[4] = {1.0f, 0.0f, 0.0f, 0.0f};

    bool operator==(const ProceduralSdfGraphNode& o) const {
        if (op != o.op || inputA != o.inputA || inputB != o.inputB ||
            material != o.material || scaleLevel != o.scaleLevel ||
            seed != o.seed || enabled != o.enabled)
            return false;
        for (int i = 0; i < 4; ++i)
            if (paramsA[i] != o.paramsA[i] || paramsB[i] != o.paramsB[i])
                return false;
        return true;
    }
    bool operator!=(const ProceduralSdfGraphNode& o) const {
        return !(*this == o);
    }
};
