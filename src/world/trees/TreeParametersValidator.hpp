#pragma once

#include <string>

#include "src/world/trees/TreeParameters.hpp"

namespace tree {

// Validates a TreeParameters snapshot against finite/botanical plausibility
// bounds. Rejects non-finite values, non-positive geometry, invalid enum
// ranges and implausible root/damage/feature fractions before generation or
// export.
class TreeParametersValidator {
public:
    static bool validate(const TreeParameters& params,
                         std::string* error = nullptr);

    // Clamps finite but out-of-range authoring controls into valid ranges;
    // returns false when the snapshot is fundamentally invalid (non-finite or
    // zero trunk/geometry).
    static bool sanitize(TreeParameters& params, std::string* error = nullptr);
};

} // namespace tree
