#include "src/geometry/octree/traversal/CellPriority.hpp"

#include "src/geometry/octree/morton/MortonTraversalOrder.hpp"

namespace {

std::strong_ordering compareDoubleAscending(double a, double b) {
    if (a < b) return std::strong_ordering::less;
    if (b < a) return std::strong_ordering::greater;
    return std::strong_ordering::equal;
}

} // namespace

std::strong_ordering CellPriority::comparePriority(const CellPriority& a,
                                                   const CellPriority& b) {
    // Valid results always precede invalid results (higher priority).
    if (a.valid_ != b.valid_)
        return a.valid_ ? std::strong_ordering::less
                        : std::strong_ordering::greater;
    if (!a.valid_) {
        // Invalid results deterministically last, ordered by stable values.
        const auto statusCompare = static_cast<std::uint8_t>(a.status_) <=>
                                   static_cast<std::uint8_t>(b.status_);
        if (statusCompare != std::strong_ordering::equal)
            return statusCompare;
        if (a.snapshotId_ != b.snapshotId_)
            return a.snapshotId_ < b.snapshotId_
                       ? std::strong_ordering::less
                       : std::strong_ordering::greater;
        const std::strong_ordering mortonOrder =
            MortonTraversalOrder::canonical().compare(a.morton_, b.morton_);
        if (mortonOrder != std::strong_ordering::equal)
            return mortonOrder;
        if (a.layerId_ != b.layerId_)
            return a.layerId_ < b.layerId_ ? std::strong_ordering::less
                                           : std::strong_ordering::greater;
        if (a.workId_ != b.workId_)
            return a.workId_ < b.workId_ ? std::strong_ordering::less
                                         : std::strong_ordering::greater;
        return std::strong_ordering::equal;
    }

    if (a.visibilityBand_ != b.visibilityBand_)
        return a.visibilityBand_ < b.visibilityBand_
                   ? std::strong_ordering::less
                   : std::strong_ordering::greater;
    if (a.detailDeficitBand_ != b.detailDeficitBand_)
        return a.detailDeficitBand_ < b.detailDeficitBand_
                   ? std::strong_ordering::less
                   : std::strong_ordering::greater;
    const std::strong_ordering distanceOrder =
        compareDoubleAscending(a.squaredAabbDistance_, b.squaredAabbDistance_);
    if (distanceOrder != std::strong_ordering::equal) return distanceOrder;
    const std::strong_ordering depthOrder =
        compareDoubleAscending(a.minCameraDepth_, b.minCameraDepth_);
    if (depthOrder != std::strong_ordering::equal) return depthOrder;
    if (a.readinessBand_ != b.readinessBand_)
        return a.readinessBand_ < b.readinessBand_
                   ? std::strong_ordering::less
                   : std::strong_ordering::greater;
    // Larger fairness-age bucket means older/deferred work and gets priority.
    if (a.fairnessAgeBucket_ != b.fairnessAgeBucket_)
        return a.fairnessAgeBucket_ > b.fairnessAgeBucket_
                   ? std::strong_ordering::less
                   : std::strong_ordering::greater;
    const std::strong_ordering mortonOrder =
        MortonTraversalOrder::canonical().compare(a.morton_, b.morton_);
    if (mortonOrder != std::strong_ordering::equal) return mortonOrder;
    if (a.layerId_ != b.layerId_)
        return a.layerId_ < b.layerId_ ? std::strong_ordering::less
                                       : std::strong_ordering::greater;
    if (a.workId_ != b.workId_)
        return a.workId_ < b.workId_ ? std::strong_ordering::less
                                     : std::strong_ordering::greater;
    if (a.snapshotId_ != b.snapshotId_)
        return a.snapshotId_ < b.snapshotId_ ? std::strong_ordering::less
                                             : std::strong_ordering::greater;
    return std::strong_ordering::equal;
}
