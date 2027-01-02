#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "src/world/civilizations/BuildingDiagnostic.hpp"
#include "src/world/civilizations/BuildingWorldBounds.hpp"

// Per-placement preflight/stamp result. `preflightOk` records whether the
// placement was valid before any target mutation; `attempted`/`stamped`
// distinguish preflight-only results, successful application and items skipped
// after a post-preflight execution failure.
struct BuildingStampItemResult {
    std::size_t itemIndex = 0;
    std::string siteId;
    std::string rootId;
    std::string layerId;
    bool preflightOk = false;
    bool attempted = false;
    bool stamped = false;
    // Wall-clock time spent in ModelDocument::stampInto for this item during
    // execution (0 in preflight-only results). Diagnostic measurement only;
    // it does not affect octree content or determinism.
    double stampMilliseconds = 0.0;
    std::string error;
    BuildingWorldBounds worldBounds;
    std::vector<BuildingDiagnostic> diagnostics;
};
