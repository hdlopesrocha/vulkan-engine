#pragma once

#include <cstdint>

#include "src/app/controllers/progressive/ProgressiveGeometryEvidence.hpp"
#include "src/app/controllers/progressive/ProgressiveResidencyMapping.hpp"
#include "src/geometry/octree/residency/ChunkResidencyManager.hpp"

// Explicit pure mapping layer from authoritative Phase 5B residency records to
// Task D RefinementReadiness. Never maps missing/loading/unloading/paged-out/
// corrupt/stale/unsupported sources to Empty/Solid; KnownUnavailableSurface is
// only produced with authoritative Surface evidence.
class ProgressiveResidencyMapper {
public:
    static ProgressiveResidencyMapping map(
        const ChunkKey& key, const ChunkResidencyRecord* record,
        std::uint64_t expectedRevision = 0,
        ProgressiveGeometryEvidence evidence =
            ProgressiveGeometryEvidence::Unknown);

    static ProgressiveResidencyMapping mapFromManager(
        const ChunkResidencyManager& manager, const ChunkKey& key,
        std::uint64_t expectedRevision = 0,
        ProgressiveGeometryEvidence evidence =
            ProgressiveGeometryEvidence::Unknown);
};
