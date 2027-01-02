#pragma once

#include <string>
#include <vector>

#include "src/core/character/ReferenceCoverageStatus.hpp"

// Documentation record describing how one existing profile parameter is (or is
// not) populated by an individual variation generator for a reference dataset.
struct ReferenceParameterCoverage {
    std::string targetId;
    ReferenceCoverageStatus status = ReferenceCoverageStatus::Unsupported;
    std::vector<std::string> sourceTraits;
    std::string note;
};
