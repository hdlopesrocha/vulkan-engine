#include "src/geometry/octree/morton/MortonLattice.hpp"

#include <cmath>
#include <limits>

#include "src/core/math/Common.hpp"
#include "src/core/math/geometry/BoundingCube.hpp"

namespace {

bool finiteVec3(const glm::vec3& value) {
    return std::isfinite(value.x) && std::isfinite(value.y) &&
           std::isfinite(value.z);
}

} // namespace

std::optional<MortonLattice> MortonLattice::create(
    const glm::vec3& rootMin, float rootLength, std::uint32_t maxDepth) {
    if (!finiteVec3(rootMin) || !std::isfinite(rootLength) ||
        rootLength <= 0.0f || maxDepth > MortonCode::kMaxDepth)
        return std::nullopt;
    MortonLattice lattice;
    lattice.valid_ = true;
    lattice.origin_ = rootMin;
    lattice.rootLength_ = rootLength;
    lattice.maxDepth_ = maxDepth;
    return lattice;
}

std::optional<MortonLattice> MortonLattice::fromBoundingCube(
    const BoundingCube& cube, std::uint32_t maxDepth) {
    return create(cube.getMin(), cube.getLengthX(), maxDepth);
}

double MortonLattice::cellEdgeLength(std::uint32_t depth) const {
    if (!valid_ || depth > MortonCode::kMaxDepth) return 0.0;
    return std::ldexp(static_cast<double>(rootLength_), -static_cast<int>(depth));
}

bool MortonLattice::tryEncodeLocal(const glm::i64vec3& localCoord,
                                   std::uint32_t depth,
                                   MortonCode& out) const {
    if (!valid_ || depth > maxDepth_) return false;
    return MortonCode::tryFromLocal(localCoord, depth, out);
}

bool MortonLattice::tryEncodeCube(const glm::vec3& cubeMin,
                                  float cubeLength, MortonCode& out,
                                  double tolerance) const {
    if (!valid_ || !finiteVec3(cubeMin) || !std::isfinite(cubeLength) ||
        cubeLength <= 0.0f || !std::isfinite(tolerance) || tolerance < 0.0)
        return false;
    const double ratio = static_cast<double>(rootLength_) /
                         static_cast<double>(cubeLength);
    if (!(ratio >= 1.0)) return false;
    const double depthValue = std::log2(ratio);
    const long depthRounded = std::lround(depthValue);
    if (depthRounded < 0 ||
        depthRounded > static_cast<long>(maxDepth_))
        return false;
    const std::uint32_t depth = static_cast<std::uint32_t>(depthRounded);
    const double edge = cellEdgeLength(depth);
    const double worldTol =
        tolerance * std::max(1.0, static_cast<double>(rootLength_));
    if (!std::isfinite(edge) || edge <= 0.0 ||
        std::fabs(edge - static_cast<double>(cubeLength)) > worldTol)
        return false;
    const std::uint64_t limit = std::uint64_t{1} << depth;
    glm::i64vec3 local(0);
    for (int axis = 0; axis < 3; ++axis) {
        const double relative =
            (static_cast<double>(cubeMin[axis]) -
             static_cast<double>(origin_[axis])) /
            edge;
        if (relative < -worldTol / edge ||
            relative >= static_cast<double>(limit) + worldTol / edge)
            return false;
        const long long rounded = std::llround(relative);
        if (rounded < 0 ||
            static_cast<std::uint64_t>(rounded) >= limit)
            return false;
        const double reconstructed =
            static_cast<double>(origin_[axis]) +
            static_cast<double>(rounded) * edge;
        if (std::fabs(reconstructed -
                      static_cast<double>(cubeMin[axis])) > worldTol)
            return false;
        local[axis] = static_cast<std::int64_t>(rounded);
    }
    return tryEncodeLocal(local, depth, out);
}

bool MortonLattice::tryCellBounds(const MortonCode& key, glm::vec3& cubeMin,
                                  float& cubeLength) const {
    if (!valid_ || key.depth() > maxDepth_) return false;
    glm::i64vec3 local(0);
    if (!key.tryLocal(local)) return false;
    const double edge = cellEdgeLength(key.depth());
    if (!std::isfinite(edge) || edge <= 0.0) return false;
    const double x = static_cast<double>(origin_.x) +
                     static_cast<double>(local.x) * edge;
    const double y = static_cast<double>(origin_.y) +
                     static_cast<double>(local.y) * edge;
    const double z = static_cast<double>(origin_.z) +
                     static_cast<double>(local.z) * edge;
    const float edgeFloat = static_cast<float>(edge);
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) ||
        !std::isfinite(edgeFloat) || edgeFloat <= 0.0f)
        return false;
    cubeMin = glm::vec3(static_cast<float>(x), static_cast<float>(y),
                        static_cast<float>(z));
    cubeLength = edgeFloat;
    return finiteVec3(cubeMin);
}

bool MortonLattice::tryCellBoundingCube(const MortonCode& key,
                                        BoundingCube& out) const {
    glm::vec3 min(0.0f);
    float length = 0.0f;
    if (!tryCellBounds(key, min, length)) return false;
    out = BoundingCube(min, length);
    return true;
}

bool MortonLattice::tryWorldPointCell(const glm::vec3& point,
                                      std::uint32_t depth,
                                      MortonCode& out) const {
    if (!valid_ || depth > maxDepth_ || !finiteVec3(point)) return false;
    const double edge = cellEdgeLength(depth);
    if (!std::isfinite(edge) || edge <= 0.0) return false;
    const double limit = static_cast<double>(std::uint64_t{1} << depth);
    glm::i64vec3 local(0);
    for (int axis = 0; axis < 3; ++axis) {
        const double relative =
            (static_cast<double>(point[axis]) -
             static_cast<double>(origin_[axis])) /
            edge;
        if (!std::isfinite(relative) || relative < 0.0 || relative >= limit)
            return false;
        const double floored = std::floor(relative);
        if (floored + 1.0 > limit) return false;
        local[axis] = static_cast<std::int64_t>(floored);
    }
    return tryEncodeLocal(local, depth, out);
}

std::optional<MortonLattice> MortonLattice::expandedRoot(
    std::uint8_t oldRootOctant) const {
    if (!valid_ || oldRootOctant > 7u ||
        maxDepth_ >= MortonCode::kMaxDepth)
        return std::nullopt;
    const glm::ivec3 corner = CUBE_CORNERS[oldRootOctant];
    const glm::vec3 offset = glm::vec3(corner) * rootLength_;
    const glm::vec3 newOrigin = origin_ - offset;
    const float newLength = rootLength_ * 2.0f;
    if (!finiteVec3(newOrigin) || !std::isfinite(newLength) ||
        newLength <= 0.0f)
        return std::nullopt;
    return create(newOrigin, newLength, maxDepth_ + 1u);
}
