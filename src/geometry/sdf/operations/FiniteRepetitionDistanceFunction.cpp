#include "src/geometry/sdf/operations/FiniteRepetitionDistanceFunction.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace {

constexpr float kMinExtent = 1.0e-4f;
constexpr float kEmptyDistance = 1.0e6f;

glm::vec3 safeAbsScale(const glm::vec3& scale) {
    return glm::max(glm::abs(scale), glm::vec3(kMinExtent));
}

} // namespace

FiniteRepetitionDistanceFunction::FiniteRepetitionDistanceFunction(
    const SignedDistanceFunction& child, const glm::ivec3& counts,
    const glm::vec3& spacing, const glm::vec3& origin,
    const Transformation& model, float bias)
    : SignedDistanceFunction(model.translate, model),
      child_(child), counts_(counts), spacing_(spacing), origin_(origin) {
    counts_.x = std::max(counts_.x, 0);
    counts_.y = std::max(counts_.y, 0);
    counts_.z = std::max(counts_.z, 0);
    spacing_ = glm::max(glm::abs(spacing_), glm::vec3(kMinExtent));
    const glm::vec3 scale = safeAbsScale(model.scale);
    minScale_ = std::min(scale.x, std::min(scale.y, scale.z));

    // Enclose every finite copy of the child's bound in local space.
    const BoundingSphere childBound = child_.getBoundingSphere();
    if (counts_.x == 0 || counts_.y == 0 || counts_.z == 0) {
        localBounds_ = BoundingSphere(origin_, 0.0f);
    } else if (child_.isInfinite()) {
        localBounds_ = BoundingSphere(origin_, 1.0e6f);
    } else {
        const glm::vec3 lo = origin_ + childBound.center -
                             glm::vec3(childBound.radius);
        const glm::vec3 hi = origin_ + childBound.center +
                             glm::vec3(childBound.radius);
        const glm::vec3 firstShift(0.0f);
        const glm::vec3 lastShift(
            static_cast<float>(counts_.x - 1) * spacing_.x,
            static_cast<float>(counts_.y - 1) * spacing_.y,
            static_cast<float>(counts_.z - 1) * spacing_.z);
        const glm::vec3 mn = glm::min(lo, hi) + glm::min(firstShift, lastShift);
        const glm::vec3 mx = glm::max(lo, hi) + glm::max(firstShift, lastShift);
        localBounds_ = BoundingSphere(0.5f * (mn + mx),
                                      0.5f * glm::length(mx - mn));
    }
    m_sphere = getSphere(model, bias);
    m_center = m_sphere.center;
}

float FiniteRepetitionDistanceFunction::distance(const glm::vec3& p) const {
    if (counts_.x <= 0 || counts_.y <= 0 || counts_.z <= 0) {
        return kEmptyDistance;
    }
    if (child_.isInfinite()) return child_.distance(p);

    const glm::vec3 scale = safeAbsScale(m_model.scale);
    glm::vec3 local = glm::inverse(m_model.quaternion) * (p - m_model.translate);
    local /= scale;

    // Nearest integer cell on each axis, clamped to the finite lattice.
    const glm::vec3 cellF = (local - origin_) / spacing_;
    glm::ivec3 base;
    base.x = std::clamp(static_cast<int>(std::llround(cellF.x)), 0, counts_.x - 1);
    base.y = std::clamp(static_cast<int>(std::llround(cellF.y)), 0, counts_.y - 1);
    base.z = std::clamp(static_cast<int>(std::llround(cellF.z)), 0, counts_.z - 1);

    // Include immediate neighbours along repeated axes so a child that is
    // wider than the spacing still produces a conservative union distance.
    auto axisCandidates = [](int cell, int count) {
        int values[3] = {cell, cell, cell};
        int n = 1;
        if (count > 1) {
            if (cell > 0) values[n++] = cell - 1;
            if (cell + 1 < count) values[n++] = cell + 1;
        }
        return std::array<int, 3>{values[0], values[1], values[2]};
    };
    const auto cx = axisCandidates(base.x, counts_.x);
    const auto cy = axisCandidates(base.y, counts_.y);
    const auto cz = axisCandidates(base.z, counts_.z);

    float best = std::numeric_limits<float>::max();
    for (int ix = 0; ix < 3; ++ix) {
        if (ix > 0 && (counts_.x <= 1 || cx[ix] == cx[0])) continue;
        const float ox = static_cast<float>(cx[ix]) * spacing_.x;
        for (int iy = 0; iy < 3; ++iy) {
            if (iy > 0 && (counts_.y <= 1 || cy[iy] == cy[0])) continue;
            const float oy = static_cast<float>(cy[iy]) * spacing_.y;
            for (int iz = 0; iz < 3; ++iz) {
                if (iz > 0 && (counts_.z <= 1 || cz[iz] == cz[0])) continue;
                const float oz = static_cast<float>(cz[iz]) * spacing_.z;
                const glm::vec3 sample = local -
                    (origin_ + glm::vec3(ox, oy, oz));
                best = std::min(best, child_.distance(sample));
            }
        }
    }
    return best * minScale_;
}

BoundingSphere FiniteRepetitionDistanceFunction::getSphere(
    const Transformation& model, float bias) const {
    const glm::vec3 scale = safeAbsScale(model.scale);
    const glm::vec3 center =
        model.translate + model.quaternion * (scale * localBounds_.center);
    const float radius =
        localBounds_.radius * glm::length(scale) + std::max(bias, 0.0f);
    return BoundingSphere(center, radius);
}
