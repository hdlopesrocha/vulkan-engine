#pragma once

#include <compare>
#include <cstdint>

#include "src/geometry/octree/morton/MortonCode.hpp"
#include "src/geometry/octree/traversal/CameraPriorityStatus.hpp"
#include "src/geometry/octree/traversal/CellReadiness.hpp"
#include "src/geometry/octree/traversal/FrustumClassification.hpp"

// Immutable value result of one CameraPriorityEvaluator::evaluate call. It
// stores only calculated values, identifiers and integer bands; no pointers,
// references or external indices escape.
//
// Priority comparator semantics (explicit):
//   * Ascending order. `a < b` means a has STRICTLY HIGHER priority than b; a
//     sorted ascending container presents the best candidate first.
//   * Valid results precede invalid results; invalid results are
//     deterministic lowest-priority values ordered by status, snapshot ID,
//     canonical Morton key, layer ID and work ID.
//   * Valid lexicographic key (all ascending unless noted):
//       1. visibilityBand (Inside=0 < Intersecting=1 < Outside=2)
//       2. detailDeficitBand (0 = highest deficit ... 4095 = no deficit)
//       3. squaredAabbDistance (exact double ascending, finite)
//       4. minCameraDepth (exact double ascending, finite)
//       5. readinessBand (CellReadiness numeric order, lower = more ready)
//       6. fairnessAgeBucket DESCENDING (larger/pre-older bucket first)
//       7. canonical Morton key (ancestor-first Task A comparator)
//       8. layerId ascending
//       9. workId ascending
//      10. snapshotId ascending (final total tie-break across snapshots)
//   * No pointer values, addresses, random numbers, wall-clock time or
//     insertion order participate.
class CellPriority {
public:
    CellPriority() = default;

    bool valid() const { return valid_; }
    CameraPriorityStatus status() const { return status_; }
    std::uint64_t snapshotId() const { return snapshotId_; }
    MortonCode mortonCode() const { return morton_; }
    std::uint32_t layerId() const { return layerId_; }
    std::uint64_t workId() const { return workId_; }
    FrustumClassification frustumClassification() const {
        return frustumClassification_;
    }
    double squaredAabbDistance() const { return squaredAabbDistance_; }
    double minCameraDepth() const { return minCameraDepth_; }
    double maxCameraDepth() const { return maxCameraDepth_; }
    double projectedPixelFootprint() const { return projectedPixelFootprint_; }
    double currentEdgeLength() const { return currentEdgeLength_; }
    double desiredEdgeLength() const { return desiredEdgeLength_; }
    double lodTargetScale() const { return lodTargetScale_; }
    double targetPixelSize() const { return targetPixelSize_; }
    double detailDeficitRatio() const { return detailDeficitRatio_; }
    double screenSpaceErrorPixels() const { return screenSpaceErrorPixels_; }
    CellReadiness readiness() const { return readiness_; }
    std::uint32_t visibilityBand() const { return visibilityBand_; }
    std::uint32_t detailDeficitBand() const { return detailDeficitBand_; }
    std::uint32_t distanceBand() const { return distanceBand_; }
    std::int32_t depthBand() const { return depthBand_; }
    std::uint32_t readinessBand() const { return readinessBand_; }
    std::uint32_t fairnessAgeBucket() const { return fairnessAgeBucket_; }

    // Strict weak/total priority comparator; equal means equivalent priority
    // keys. See class comment for direction and field order.
    static std::strong_ordering comparePriority(const CellPriority& a,
                                                const CellPriority& b);
    static bool higherPriority(const CellPriority& a, const CellPriority& b) {
        return comparePriority(a, b) == std::strong_ordering::less;
    }
    bool operator<(const CellPriority& other) const {
        return comparePriority(*this, other) == std::strong_ordering::less;
    }
    bool operator>(const CellPriority& other) const { return other < *this; }

    // Full value equality (all returned fields), not only priority-key
    // equivalence.
    bool operator==(const CellPriority&) const = default;
    bool operator!=(const CellPriority&) const = default;

private:
    friend class CameraPriorityEvaluator;

    bool valid_ = false;
    CameraPriorityStatus status_ = CameraPriorityStatus::InvalidSnapshot;

    std::uint64_t snapshotId_ = 0;
    MortonCode morton_ = MortonCode::root();
    std::uint32_t layerId_ = 0;
    std::uint64_t workId_ = 0;

    FrustumClassification frustumClassification_ =
        FrustumClassification::Outside;
    double squaredAabbDistance_ = 0.0;
    double minCameraDepth_ = 0.0;
    double maxCameraDepth_ = 0.0;
    double projectedPixelFootprint_ = 0.0;
    double currentEdgeLength_ = 0.0;
    double desiredEdgeLength_ = 0.0;
    double lodTargetScale_ = 1.0;
    double targetPixelSize_ = 0.0;
    double detailDeficitRatio_ = 1.0;
    double screenSpaceErrorPixels_ = 0.0;
    CellReadiness readiness_ = CellReadiness::Unavailable;

    std::uint32_t visibilityBand_ = 2u;
    std::uint32_t detailDeficitBand_ = 4095u;
    std::uint32_t distanceBand_ = 0u;
    std::int32_t depthBand_ = 0;
    std::uint32_t readinessBand_ = 7u;
    std::uint32_t fairnessAgeBucket_ = 0u;
};
