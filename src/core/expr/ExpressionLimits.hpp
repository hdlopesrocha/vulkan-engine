#pragma once

#include <cstddef>

// Resource bounds for the expression language. These limits keep parsing and
// evaluation bounded for untrusted/authoring-time scene programs: no mutable
// globals, no unbounded recursion, and deterministic failure with a clear
// error when a budget is exceeded.
struct ExpressionLimits {
    std::size_t maxParseDepth = 128;
    std::size_t maxParseNodes = 16384;
    std::size_t maxEvalDepth = 256;
    std::size_t maxEvalSteps = 10000000;
    std::size_t maxCallDepth = 64;
    std::size_t maxArrayLength = 100000;
};
