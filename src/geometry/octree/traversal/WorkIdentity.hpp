#pragma once

#include <compare>
#include <cstdint>
#include <limits>

#include "src/geometry/octree/morton/MortonCode.hpp"

// Stable value identity of one schedulable work item: canonical Task A Morton
// cell key, layer id and caller-assigned stable work id. No node pointer,
// allocator index, insertion sequence, random value or wall-clock timestamp is
// part of identity. Ordering is deterministic: canonical Morton ancestor-first,
// then layer id, then work id.
class WorkIdentity {
public:
    static constexpr std::uint32_t kInvalidLayerId =
        std::numeric_limits<std::uint32_t>::max();
    static constexpr std::uint64_t kInvalidWorkId =
        std::numeric_limits<std::uint64_t>::max();

    WorkIdentity() = default;
    WorkIdentity(MortonCode mortonCode, std::uint32_t layerId,
                 std::uint64_t workId)
        : morton_(mortonCode), layerId_(layerId), workId_(workId) {}

    MortonCode mortonCode() const { return morton_; }
    std::uint32_t layerId() const { return layerId_; }
    std::uint64_t workId() const { return workId_; }

    bool valid() const {
        return layerId_ != kInvalidLayerId && workId_ != kInvalidWorkId;
    }

    std::strong_ordering compare(const WorkIdentity& other) const;
    bool operator==(const WorkIdentity& other) const {
        return morton_ == other.morton_ && layerId_ == other.layerId_ &&
               workId_ == other.workId_;
    }
    bool operator!=(const WorkIdentity& other) const {
        return !(*this == other);
    }
    bool operator<(const WorkIdentity& other) const {
        return compare(other) == std::strong_ordering::less;
    }
    bool operator>(const WorkIdentity& other) const { return other < *this; }
    bool operator<=(const WorkIdentity& other) const { return !(other < *this); }
    bool operator>=(const WorkIdentity& other) const { return !(*this < other); }

private:
    MortonCode morton_ = MortonCode::root();
    std::uint32_t layerId_ = kInvalidLayerId;
    std::uint64_t workId_ = kInvalidWorkId;
};
