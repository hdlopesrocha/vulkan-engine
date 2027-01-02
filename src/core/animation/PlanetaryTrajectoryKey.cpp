#include "src/core/animation/PlanetaryTrajectoryKey.hpp"

#include <cmath>

#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

namespace {
bool finiteVec3(const glm::dvec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}
bool finiteQuat(const glm::dquat& q) {
    return std::isfinite(q.w) && std::isfinite(q.x) &&
           std::isfinite(q.y) && std::isfinite(q.z);
}
} // namespace

bool PlanetaryTrajectoryKey::isValid(std::string* error) const {
    auto fail = [&](const char* message) {
        if (error) *error = message;
        return false;
    };
    if (!std::isfinite(timeSeconds) || timeSeconds < 0.0)
        return fail("trajectory key time must be finite and non-negative");
    if (!finiteVec3(position)) return fail("trajectory key position must be finite");
    if (!finiteQuat(orientation)) return fail("trajectory key orientation must be finite");
    const double orientationNorm = std::sqrt(
        orientation.w * orientation.w + orientation.x * orientation.x +
        orientation.y * orientation.y + orientation.z * orientation.z);
    if (!std::isfinite(orientationNorm) || orientationNorm <= 1e-9)
        return fail("trajectory key orientation is degenerate");
    if (!std::isfinite(fovDegrees) || fovDegrees < 1.0 || fovDegrees > 179.0)
        return fail("trajectory key FOV must be in [1, 179] degrees");
    if (!std::isfinite(speedMetersPerSecond) || speedMetersPerSecond < 0.0)
        return fail("trajectory key speed must be finite and non-negative");
    if (frame == PlanetaryReferenceFrame::LocalTangent) {
        if (!hasAnchor || !anchor.isValid())
            return fail("local-tangent trajectory key requires a valid tangent anchor");
    }
    if (interpolation == InterpolationMode::CubicBezier ||
        interpolation == InterpolationMode::Inherit) {
        return fail("trajectory key interpolation must be constant/linear/smoothstep/ease/hermite/catmull_rom");
    }
    return true;
}

glm::dvec3 PlanetaryTrajectoryKey::lookDirectionInFrame() const {
    const double norm = std::sqrt(orientation.w * orientation.w +
                                  orientation.x * orientation.x +
                                  orientation.y * orientation.y +
                                  orientation.z * orientation.z);
    if (!std::isfinite(norm) || norm <= 1e-12) return glm::dvec3(0.0, 0.0, -1.0);
    const glm::dquat q = orientation / norm;
    return glm::normalize(glm::rotate(q, glm::dvec3(0.0, 0.0, -1.0)));
}

PlanetaryTrajectoryKey PlanetaryTrajectoryKey::fromLookAt(
    double time, PlanetaryReferenceFrame frame, const glm::dvec3& position,
    const glm::dvec3& lookAtTarget, const glm::dvec3& up,
    double fovDegrees, double speedMetersPerSecond,
    const PlanetaryTangentAnchor* tangentAnchor) {
    PlanetaryTrajectoryKey key;
    key.timeSeconds = time;
    key.frame = frame;
    key.position = position;
    key.fovDegrees = fovDegrees;
    key.speedMetersPerSecond = speedMetersPerSecond;
    if (tangentAnchor) {
        key.anchor = *tangentAnchor;
        key.hasAnchor = true;
    }
    glm::dvec3 forward = lookAtTarget - position;
    const double forwardLength = glm::length(forward);
    if (!std::isfinite(forwardLength) || forwardLength <= 1e-12) {
        key.orientation = glm::dquat(1.0, 0.0, 0.0, 0.0);
        return key;
    }
    forward /= forwardLength;
    glm::dvec3 right = glm::cross(forward, up);
    const double rightLength = glm::length(right);
    if (!std::isfinite(rightLength) || rightLength <= 1e-12) {
        // Degenerate look-at/up (looking along up): pick a stable orthogonal up.
        const glm::dvec3 fallbackUp = std::fabs(forward.y) < 0.9
            ? glm::dvec3(0.0, 1.0, 0.0) : glm::dvec3(0.0, 0.0, -1.0);
        right = glm::cross(forward, fallbackUp);
        if (glm::length(right) <= 1e-12) right = glm::dvec3(1.0, 0.0, 0.0);
    }
    right = glm::normalize(right);
    const glm::dvec3 upAdjusted = glm::normalize(glm::cross(right, forward));
    // Camera local axes: +X right, +Y up, -Z forward.
    const glm::dmat3 basis(right, upAdjusted, -forward);
    key.orientation = glm::normalize(glm::quat_cast(basis));
    return key;
}
