#pragma once

#include <array>
#include <cstddef>

#include "src/world/trees/TaperFunction.hpp"

namespace tree {

// Species branch-thickness configuration. Maps onto the existing taper
// functions and adds branch-order multipliers and deterministic variation.
struct ThicknessProfile {
    TaperFunction taperFunction = TaperFunction::Exponential;
    float rootRadius = 0.045f;
    float minimumRadius = 0.020f;
    float taper = 0.965f;
    float taperRate = 0.06f;
    float pipeExponent = 2.3f;
    std::array<float, 8> branchOrderRadiusScale{
        1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f};
    float radiusVariation = 0.0f;

    bool operator==(const ThicknessProfile&) const = default;
};

} // namespace tree
