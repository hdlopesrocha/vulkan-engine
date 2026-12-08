#pragma once

#include <variant>
#include <vector>

#include "BlendParameters.hpp"
#include "BrushOperand.hpp"
#include "CompositeOperationType.hpp"
#include "IntersectionParameters.hpp"
#include "SmoothOperationParameters.hpp"
#include "SubtractionParameters.hpp"
#include "UnionParameters.hpp"

// One configurable operation node. Each node owns its own parameter structure;
// no settings live directly on the node itself.
struct OperationNode {
    using Parameters = std::variant<UnionParameters, IntersectionParameters,
                                    SubtractionParameters, SmoothOperationParameters,
                                    BlendParameters>;

    CompositeOperationType type = CompositeOperationType::Union;
    Parameters parameters = UnionParameters{};
    std::vector<BrushOperand> operands;
    uint64_t revision = 1; // bumped whenever this node or one of its operands changes
};
