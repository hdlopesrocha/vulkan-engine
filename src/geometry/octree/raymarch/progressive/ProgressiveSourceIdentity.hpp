#pragma once

#include <cstdint>

// Explicit value token for the source content/structure a progressive
// representation was captured from. The core never reads LocalScene,
// residency managers or Phase 5B directly; callers supply/update this token,
// and the controller compares it at every staging/eligibility/commit boundary.
struct ProgressiveSourceIdentity {
    std::uint64_t contentEpoch = 0;
    std::uint64_t treeGeneration = 0;
    std::uint64_t sourceRevision = 0;
    std::uint64_t sourceSnapshotId = 0;

    constexpr bool operator==(const ProgressiveSourceIdentity&) const = default;
    constexpr bool operator!=(const ProgressiveSourceIdentity& other) const {
        return !(*this == other);
    }
};
