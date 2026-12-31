#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "src/geometry/octree/raymarch/progressive/ProgressiveDiagnostic.hpp"
#include "src/geometry/octree/raymarch/progressive/RefinementReadiness.hpp"
#include "src/geometry/octree/traversal/WorkIdentity.hpp"

// Exact direct-child group classification for one parent, indexed by the
// existing CUBE_CORNERS child slot order (0..7). Completion requires all eight
// slots to have known classification; exact surface slots carry their child
// identity (and matching record in ProgressiveNodeSet/NodeSetDelta), exact
// non-surface slots carry Empty/Solid, known-unavailable surface slots retain
// parent fallback semantics, and loading/unknown/stale/invalid slots defer or
// reject replacement.
struct ProgressiveChildGroup {
    WorkIdentity parent;
    bool expanded = false;
    std::array<RefinementReadiness, 8> slotReadiness{};
    std::array<std::optional<WorkIdentity>, 8> slotChild{};

    bool complete() const;
    std::uint8_t surfaceChildMask() const;
    std::uint8_t fallbackMask() const;
    std::uint8_t prunedMask() const { return fallbackMask(); }
    std::array<std::uint8_t, 8> childTypeCodes() const;
    ProgressiveStatus validateStructure(ProgressiveDiagnostic* diagnostic = nullptr) const;

    bool operator==(const ProgressiveChildGroup&) const = default;
    bool operator!=(const ProgressiveChildGroup&) const = default;
};
