#pragma once

#include <cstddef>

struct ProgressiveTableParityResult {
    bool equal = false;
    bool structureValid = true;
    bool brushMetadataEqual = true;
    std::size_t comparedNodes = 0u;
    std::size_t comparedRoots = 0u;
    std::size_t mismatchedNodes = 0u;
    std::size_t mismatchedRoots = 0u;
};
