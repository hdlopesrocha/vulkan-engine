#pragma once

#include <variant>
#include <vector>

#include "src/geometry/sdf/composition/BlendParameters.hpp"
#include "src/geometry/sdf/composition/BrushOperand.hpp"
#include "src/geometry/sdf/composition/CompositeOperationType.hpp"
#include "src/geometry/sdf/composition/IntersectionParameters.hpp"
#include "src/geometry/sdf/composition/SmoothOperationParameters.hpp"
#include "src/geometry/sdf/composition/SubtractionParameters.hpp"
#include "src/geometry/sdf/composition/UnionParameters.hpp"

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
