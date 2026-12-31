#include "src/geometry/octree/morton/MortonCode.hpp"

namespace {

constexpr std::uint64_t kCoordLimitForDepth(std::uint32_t depth) {
    return std::uint64_t{1} << depth;
}

} // namespace

bool MortonCode::tryFromLocal(const glm::i64vec3& localCoord,
                              std::uint32_t depth, MortonCode& out) {
    if (depth > kMaxDepth) return false;
    const std::uint64_t limit = kCoordLimitForDepth(depth);
    if (localCoord.x < 0 || localCoord.y < 0 || localCoord.z < 0)
        return false;
    if (static_cast<std::uint64_t>(localCoord.x) >= limit ||
        static_cast<std::uint64_t>(localCoord.y) >= limit ||
        static_cast<std::uint64_t>(localCoord.z) >= limit)
        return false;
    const std::uint64_t x = static_cast<std::uint64_t>(localCoord.x);
    const std::uint64_t y = static_cast<std::uint64_t>(localCoord.y);
    const std::uint64_t z = static_cast<std::uint64_t>(localCoord.z);
    std::uint64_t code = 0;
    for (std::uint32_t bit = 0; bit < depth; ++bit) {
        const std::uint64_t xb = (x >> bit) & 1u;
        const std::uint64_t yb = (y >> bit) & 1u;
        const std::uint64_t zb = (z >> bit) & 1u;
        code |= (xb << 2 | yb << 1 | zb) << (kBitsPerLevel * bit);
    }
    out.depth_ = static_cast<std::uint8_t>(depth);
    out.code_ = code;
    return true;
}

bool MortonCode::tryFromOctants(std::span<const std::uint8_t> octants,
                                MortonCode& out) {
    if (octants.size() > kMaxDepth) return false;
    std::uint64_t code = 0;
    for (const std::uint8_t octant : octants) {
        if (octant > 7u) return false;
        code = (code << kBitsPerLevel) | static_cast<std::uint64_t>(octant);
    }
    out.depth_ = static_cast<std::uint8_t>(octants.size());
    out.code_ = code;
    return true;
}

bool MortonCode::tryOctantAt(std::uint32_t level,
                             std::uint8_t& outOctant) const {
    if (level >= depth_) return false;
    const std::uint32_t shift = kBitsPerLevel * (depth_ - 1u - level);
    outOctant = static_cast<std::uint8_t>((code_ >> shift) & 7u);
    return true;
}

std::array<std::uint8_t, MortonCode::kMaxDepth> MortonCode::octantPath(
    std::uint32_t& count) const {
    std::array<std::uint8_t, kMaxDepth> path{};
    count = depth_;
    for (std::uint32_t level = 0; level < depth_; ++level) {
        const std::uint32_t shift = kBitsPerLevel * (depth_ - 1u - level);
        path[level] = static_cast<std::uint8_t>((code_ >> shift) & 7u);
    }
    return path;
}

bool MortonCode::tryLocal(glm::i64vec3& localCoord) const {
    std::uint64_t x = 0;
    std::uint64_t y = 0;
    std::uint64_t z = 0;
    for (std::uint32_t bit = 0; bit < depth_; ++bit) {
        const std::uint64_t digit =
            (code_ >> (kBitsPerLevel * bit)) & 7u;
        x |= ((digit >> 2) & 1u) << bit;
        y |= ((digit >> 1) & 1u) << bit;
        z |= (digit & 1u) << bit;
    }
    localCoord = glm::i64vec3(static_cast<std::int64_t>(x),
                              static_cast<std::int64_t>(y),
                              static_cast<std::int64_t>(z));
    return true;
}

bool MortonCode::tryFixedCode(std::uint32_t targetDepth,
                              std::uint64_t& out) const {
    if (targetDepth < depth_ || targetDepth > kMaxDepth) return false;
    const std::uint32_t shift = kBitsPerLevel * (targetDepth - depth_);
    out = code_ << shift;
    return true;
}

bool MortonCode::tryAncestorAt(std::uint32_t ancestorDepth,
                               MortonCode& out) const {
    if (ancestorDepth > depth_) return false;
    if (ancestorDepth == depth_) {
        out = *this;
        return true;
    }
    const std::uint32_t shift = kBitsPerLevel * (depth_ - ancestorDepth);
    out.depth_ = static_cast<std::uint8_t>(ancestorDepth);
    out.code_ = code_ >> shift;
    return true;
}

bool MortonCode::tryParent(MortonCode& out) const {
    if (depth_ == 0) return false;
    return tryAncestorAt(depth_ - 1u, out);
}

bool MortonCode::tryChild(std::uint8_t octant, MortonCode& out) const {
    if (octant > 7u || depth_ >= kMaxDepth) return false;
    out.depth_ = static_cast<std::uint8_t>(depth_ + 1u);
    out.code_ = (code_ << kBitsPerLevel) | static_cast<std::uint64_t>(octant);
    return true;
}

bool MortonCode::isAncestorOf(const MortonCode& other) const {
    if (depth_ >= other.depth_) return false;
    MortonCode ancestor;
    return other.tryAncestorAt(depth_, ancestor) && ancestor == *this;
}

bool MortonCode::isPrefixOf(const MortonCode& other) const {
    return *this == other || isAncestorOf(other);
}

std::strong_ordering MortonCode::compareSpatial(
    const MortonCode& other) const {
    const std::uint32_t common = depth_ < other.depth_ ? depth_ : other.depth_;
    for (std::uint32_t level = 0; level < common; ++level) {
        std::uint8_t a = 0;
        std::uint8_t b = 0;
        (void)tryOctantAt(level, a);
        (void)other.tryOctantAt(level, b);
        if (a < b) return std::strong_ordering::less;
        if (a > b) return std::strong_ordering::greater;
    }
    if (depth_ < other.depth_) return std::strong_ordering::less;
    if (depth_ > other.depth_) return std::strong_ordering::greater;
    return std::strong_ordering::equal;
}
