#include "src/world/wildlife/pose/WildlifeTransform.hpp"

#include <cmath>

namespace {

glm::quat normalizeQuat(const glm::quat& q) {
    const float len = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z +
                                q.w * q.w);
    if (!std::isfinite(len) || len < 1.0e-6f)
        return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    return q / len;
}

} // namespace

glm::vec3 WildlifeTransform::applyPoint(const glm::vec3& p) const {
    return rotation * p + translation;
}

glm::vec3 WildlifeTransform::applyVector(const glm::vec3& v) const {
    return rotation * v;
}

bool WildlifeTransform::isIdentity(float eps) const {
    const float qdot = std::fabs(glm::dot(normalizeQuat(rotation),
                                           glm::quat(1.0f, 0.0f, 0.0f, 0.0f)));
    return qdot > 1.0f - eps &&
           glm::length(translation) <= eps;
}

WildlifeTransform wildlifeTransformIdentity() {
    return WildlifeTransform{};
}

WildlifeTransform wildlifeTransformCompose(const WildlifeTransform& parent,
                                           const WildlifeTransform& local) {
    WildlifeTransform out;
    out.rotation = normalizeQuat(parent.rotation * local.rotation);
    out.translation = parent.rotation * local.translation + parent.translation;
    return out;
}

WildlifeTransform wildlifeTransformInverse(const WildlifeTransform& t) {
    WildlifeTransform out;
    const glm::quat r = normalizeQuat(t.rotation);
    out.rotation = glm::conjugate(r);
    out.translation = -(out.rotation * t.translation);
    return out;
}

WildlifeTransform wildlifeTransformAroundPivot(const glm::vec3& pivot,
                                               const glm::quat& rotation) {
    WildlifeTransform out;
    out.rotation = normalizeQuat(rotation);
    out.translation = pivot - out.rotation * pivot;
    return out;
}

WildlifeTransform wildlifeTransformFromPivotOffset(const glm::vec3& pivot,
                                                   const glm::quat& rotation,
                                                   const glm::vec3& offset) {
    WildlifeTransform out;
    out.rotation = normalizeQuat(rotation);
    out.translation = pivot - out.rotation * pivot + offset;
    return out;
}
