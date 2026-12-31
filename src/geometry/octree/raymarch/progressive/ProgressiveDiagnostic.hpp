#pragma once

#include <cstdint>

#include "src/geometry/octree/raymarch/progressive/ProgressiveStatus.hpp"
#include "src/geometry/octree/traversal/WorkIdentity.hpp"

// Small typed diagnostic value optionally filled by validation/staging APIs.
// It carries no pointers and is safe to inspect after any rejected operation.
struct ProgressiveDiagnostic {
    ProgressiveStatus status = ProgressiveStatus::Ok;
    WorkIdentity identity;
    std::int32_t slot = -1;

    bool ok() const { return status == ProgressiveStatus::Ok; }
    void clear() {
        status = ProgressiveStatus::Ok;
        identity = WorkIdentity{};
        slot = -1;
    }
};
