#include "src/geometry/octree/traversal/WorkIdentity.hpp"

#include "src/geometry/octree/morton/MortonTraversalOrder.hpp"

std::strong_ordering WorkIdentity::compare(const WorkIdentity& other) const {
    const std::strong_ordering mortonOrder =
        MortonTraversalOrder::canonical().compare(morton_, other.morton_);
    if (mortonOrder != std::strong_ordering::equal) return mortonOrder;
    if (layerId_ != other.layerId_)
        return layerId_ < other.layerId_ ? std::strong_ordering::less
                                         : std::strong_ordering::greater;
    if (workId_ != other.workId_)
        return workId_ < other.workId_ ? std::strong_ordering::less
                                       : std::strong_ordering::greater;
    return std::strong_ordering::equal;
}
