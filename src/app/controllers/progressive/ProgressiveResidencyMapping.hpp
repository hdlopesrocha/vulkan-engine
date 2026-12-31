#pragma once

#include <cstdint>
#include <string>

#include "src/app/controllers/progressive/ProgressiveResidencyAvailability.hpp"
#include "src/geometry/octree/raymarch/progressive/RefinementReadiness.hpp"
#include "src/geometry/octree/residency/ChunkKey.hpp"
#include "src/geometry/octree/residency/ChunkRepresentationKind.hpp"
#include "src/geometry/octree/residency/ChunkResidencyState.hpp"

// Typed residency -> Task D readiness mapping result with host diagnostics.
struct ProgressiveResidencyMapping {
    ChunkKey key;
    ProgressiveResidencyAvailability availability =
        ProgressiveResidencyAvailability::MissingRecord;
    RefinementReadiness readiness = RefinementReadiness::Unknown;
    ChunkResidencyState residency = ChunkResidencyState::PagedOut;
    ChunkRepresentationKind representation =
        ChunkRepresentationKind::Unknown;
    std::uint64_t currentRevision = 0;
    std::uint64_t persistedRevision = 0;
    bool canRequestPageIn = false;
    bool residentExact = false;
    bool hasPersistedExact = false;
    bool pendingDetach = false;
    bool loadInFlight = false;
    std::string diagnostic;
};
