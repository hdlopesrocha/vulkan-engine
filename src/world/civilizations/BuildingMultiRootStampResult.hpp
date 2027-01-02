#pragma once

#include <vector>

#include "src/world/civilizations/BuildingDiagnostic.hpp"
#include "src/world/civilizations/BuildingRootStampResult.hpp"

// Result of a multi-root preflight/stamp call. Root results stay in input
// group order (deterministic ids/assignments). All groups are preflighted
// before any target is mutated; after preflight succeeds each root is
// configured+reset once and stamped independently. A failed group never
// reports overall success.
struct BuildingMultiRootStampResult {
    bool success = false;
    bool preflightSucceeded = false;
    bool anyTargetMutated = false;
    bool preflightOnly = false;
    std::vector<BuildingRootStampResult> roots;
    std::vector<BuildingDiagnostic> diagnostics;

    bool succeeded() const { return success; }
};
