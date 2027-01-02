#pragma once

#include <cstdint>

// Bounded constant-time diagnostics collected by one pose solve. Counters are
// cheap integer/float increments on the hot path; verbose logging is gated
// separately. Renderer aggregate stats sum these per visible pose solve.
struct WildlifePoseSolveStats {
    std::uint32_t groundQueries = 0u;
    std::uint32_t groundQuerySuccess = 0u;
    std::uint32_t groundQueryFailures = 0u;
    std::uint32_t duplicateQueriesSaved = 0u;
    std::uint32_t terrainContacts = 0u;
    std::uint32_t planarContacts = 0u;
    std::uint32_t midTangentContacts = 0u;
    std::uint32_t invalidTargets = 0u;
    std::uint32_t unreachableTargets = 0u;
    std::uint32_t solverIterations = 0u;
    std::uint32_t jointLimitViolations = 0u;
    std::uint32_t jointLimitClamps = 0u;
    float maxSegmentLengthError = 0.0f;
};
