#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

#include "src/core/memory/MemoryRegionId.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/geotime/GeologicalRegionProfile.hpp"
#include "src/world/geotime/GeologicalTimePoint.hpp"

// Region-local historical cache/profile descriptor. Stores compact
// GeologicalRegionProfile summaries keyed by region and time; never duplicates
// full terrain grids per chunk.
struct GeologicalHistoryRegion {
    MemoryRegionId id = kMemoryRegionGlobal;
    BoundingBox bounds;
    std::string branchId;
    GeologicalTimePoint time;
    bool reconstructible = true;
    std::uint64_t generation = 0u;
    std::shared_ptr<const GeologicalRegionProfile> profile;

    std::size_t memoryBytes() const {
        return sizeof(*this) + branchId.capacity() +
               (profile ? profile->memoryBytes() : 0u);
    }
};
