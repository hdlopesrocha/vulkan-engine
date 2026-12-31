#pragma once

#include <cstdint>
#include <string>

#include "src/app/controllers/progressive/ProgressiveResidencyAvailability.hpp"
#include "src/app/controllers/progressive/ProgressiveResidencyWorkPhase.hpp"
#include "src/geometry/octree/raymarch/progressive/RefinementReadiness.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveStatus.hpp"
#include "src/geometry/octree/residency/ChunkErrorCode.hpp"
#include "src/geometry/octree/residency/ChunkKey.hpp"

struct ProgressiveResidencyWorkDiagnostic {
    ProgressiveResidencyWorkPhase phase =
        ProgressiveResidencyWorkPhase::Registered;
    ProgressiveResidencyAvailability availability =
        ProgressiveResidencyAvailability::MissingRecord;
    RefinementReadiness readiness = RefinementReadiness::Unknown;
    ProgressiveStatus progressiveStatus = ProgressiveStatus::Ok;
    ChunkErrorCode chunkError = ChunkErrorCode::Ok;
    std::uint32_t retryCount = 0u;
    std::uint64_t ownedTicket = 0u;
    bool schedulerSelected = false;
    bool representationDone = false;
    ChunkKey blockingChunk;
    std::string message;
};
