#include "src/core/planetary/PlanetaryFrameSystem.hpp"

#include <cmath>

#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/quaternion.hpp>

#include "src/core/planetary/PlanetaryRenderOrigin.hpp"

namespace {
bool finiteVec3(const glm::dvec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}
bool finiteQuat(const glm::dquat& q) {
    return std::isfinite(q.w) && std::isfinite(q.x) &&
           std::isfinite(q.y) && std::isfinite(q.z);
}
} // namespace

PlanetaryFrameSystem::PlanetaryFrameSystem()
    : earth_(CelestialBodyState::earth(glm::dvec3(0.0))),
      moon_(CelestialBodyState::moon(glm::dvec3(0.0, 0.0, 384400000.0))) {}

void PlanetaryFrameSystem::setEarth(const CelestialBodyState& state) {
    // Store the caller's state as-is; factories already normalize valid
    // states and validate()/transforms reject degenerate manual states instead
    // of silently repairing them.
    earth_ = state;
    earth_.id = PlanetaryBodyId::Earth;
}

void PlanetaryFrameSystem::setMoon(const CelestialBodyState& state) {
    moon_ = state;
    moon_.id = PlanetaryBodyId::Moon;
}

const CelestialBodyState& PlanetaryFrameSystem::body(PlanetaryBodyId id) const {
    return id == PlanetaryBodyId::Moon ? moon_ : earth_;
}

void PlanetaryFrameSystem::setLocalTangentAnchor(const PlanetaryTangentAnchor& anchor) {
    localTangentAnchor_ = anchor;
}

bool PlanetaryFrameSystem::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (!earth_.isValid()) return fail("invalid Earth body state");
    if (!moon_.isValid()) return fail("invalid Moon body state");
    if (earth_.id != PlanetaryBodyId::Earth || moon_.id != PlanetaryBodyId::Moon)
        return fail("body state identity mismatch");
    if (!std::isfinite(earth_.radiusMeters) || earth_.radiusMeters <= 0.0 ||
        !std::isfinite(moon_.radiusMeters) || moon_.radiusMeters <= 0.0)
        return fail("invalid body radius");
    if (!localTangentAnchor_.isValid())
        return fail("invalid local tangent anchor");
    return true;
}

bool PlanetaryFrameSystem::tangentFrameToAstronomical(
    const PlanetaryTangentAnchor& anchor,
    PlanetaryRigidTransform* out) const {
    if (!anchor.isValid() || !anchor.coordinate.isValid()) return false;
    const CelestialBodyState& targetBody = body(anchor.body);
    if (!targetBody.isValid()) return false;
    const PlanetaryRigidTransform bodyTransform =
        PlanetaryRigidTransform::fromPositionRotation(targetBody.centreAstronomical,
                                                       targetBody.bodyFixedToAstronomical);
    const glm::dmat3 basis = anchor.coordinate.tangentBasis();
    const glm::dquat basisRotation = glm::normalize(glm::quat_cast(basis));
    const PlanetaryRigidTransform localToBodyFixed =
        PlanetaryRigidTransform::fromPositionRotation(anchor.coordinate.toPlanetFixed(),
                                                       basisRotation);
    if (!bodyTransform.isValid() || !localToBodyFixed.isValid() ||
        !finiteVec3(localToBodyFixed.translation))
        return false;
    if (out) *out = bodyTransform * localToBodyFixed;
    return out ? out->isValid() : true;
}

bool PlanetaryFrameSystem::frameToAstronomical(
    PlanetaryReferenceFrame frame,
    const PlanetaryTangentAnchor* anchorOverride,
    const PlanetaryRenderOrigin* renderOrigin,
    PlanetaryRigidTransform* out) const {
    PlanetaryRigidTransform transform = PlanetaryRigidTransform::identity();
    switch (frame) {
        case PlanetaryReferenceFrame::AstronomicalInertial:
            break;
        case PlanetaryReferenceFrame::EarthCentred: {
            if (!earth_.isValid()) return false;
            transform.translation = earth_.centreAstronomical;
            break;
        }
        case PlanetaryReferenceFrame::EarthFixed: {
            if (!earth_.isValid()) return false;
            transform.translation = earth_.centreAstronomical;
            transform.rotation = earth_.bodyFixedToAstronomical;
            break;
        }
        case PlanetaryReferenceFrame::MoonCentred: {
            if (!moon_.isValid()) return false;
            transform.translation = moon_.centreAstronomical;
            break;
        }
        case PlanetaryReferenceFrame::MoonFixed: {
            if (!moon_.isValid()) return false;
            transform.translation = moon_.centreAstronomical;
            transform.rotation = moon_.bodyFixedToAstronomical;
            break;
        }
        case PlanetaryReferenceFrame::LocalTangent: {
            const PlanetaryTangentAnchor& anchor =
                anchorOverride ? *anchorOverride : localTangentAnchor_;
            if (!tangentFrameToAstronomical(anchor, &transform))
                return false;
            break;
        }
        case PlanetaryReferenceFrame::CameraRelative: {
            if (!renderOrigin || !renderOrigin->hasValidOrigin()) return false;
            transform.translation = renderOrigin->originAstronomical();
            transform.rotation = glm::dquat(1.0, 0.0, 0.0, 0.0);
            break;
        }
        default:
            return false;
    }
    if (!transform.isValid()) return false;
    if (out) *out = transform;
    return true;
}

bool PlanetaryFrameSystem::astronomicalToFrame(
    PlanetaryReferenceFrame frame,
    const PlanetaryTangentAnchor* anchorOverride,
    const PlanetaryRenderOrigin* renderOrigin,
    PlanetaryRigidTransform* out) const {
    PlanetaryRigidTransform forward;
    if (!frameToAstronomical(frame, anchorOverride, renderOrigin, &forward))
        return false;
    if (out) *out = forward.inverse();
    return true;
}

bool PlanetaryFrameSystem::framePositionToAstronomical(
    PlanetaryReferenceFrame frame, const glm::dvec3& position,
    glm::dvec3& out, const PlanetaryTangentAnchor* anchorOverride,
    const PlanetaryRenderOrigin* renderOrigin) const {
    if (!finiteVec3(position)) return false;
    PlanetaryRigidTransform transform;
    if (!frameToAstronomical(frame, anchorOverride, renderOrigin, &transform))
        return false;
    const glm::dvec3 result = transform.transformPoint(position);
    if (!finiteVec3(result)) return false;
    out = result;
    return true;
}

bool PlanetaryFrameSystem::astronomicalPositionToFrame(
    PlanetaryReferenceFrame frame, const glm::dvec3& astronomicalPosition,
    glm::dvec3& out, const PlanetaryTangentAnchor* anchorOverride,
    const PlanetaryRenderOrigin* renderOrigin) const {
    if (!finiteVec3(astronomicalPosition)) return false;
    PlanetaryRigidTransform transform;
    if (!astronomicalToFrame(frame, anchorOverride, renderOrigin, &transform))
        return false;
    const glm::dvec3 result = transform.transformPoint(astronomicalPosition);
    if (!finiteVec3(result)) return false;
    out = result;
    return true;
}

bool PlanetaryFrameSystem::frameOrientationToAstronomical(
    PlanetaryReferenceFrame frame, const glm::dquat& orientation,
    glm::dquat& out, const PlanetaryTangentAnchor* anchorOverride) const {
    if (!finiteQuat(orientation)) return false;
    const double norm = std::sqrt(orientation.w * orientation.w +
                                  orientation.x * orientation.x +
                                  orientation.y * orientation.y +
                                  orientation.z * orientation.z);
    if (!std::isfinite(norm) || norm <= 1e-12) return false;
    glm::dquat frameRotation(1.0, 0.0, 0.0, 0.0);
    if (frame == PlanetaryReferenceFrame::LocalTangent) {
        const PlanetaryTangentAnchor& anchor =
            anchorOverride ? *anchorOverride : localTangentAnchor_;
        if (!anchor.isValid()) return false;
        const CelestialBodyState& targetBody = body(anchor.body);
        if (!targetBody.isValid()) return false;
        frameRotation = glm::normalize(
            targetBody.bodyFixedToAstronomical *
            anchor.coordinate.tangentOrientation());
    } else if (frame != PlanetaryReferenceFrame::CameraRelative) {
        PlanetaryRigidTransform transform;
        if (!frameToAstronomical(frame, anchorOverride, nullptr, &transform))
            return false;
        frameRotation = transform.rotation;
    }
    const glm::dquat q = orientation / norm;
    out = glm::normalize(frameRotation * q);
    return finiteQuat(out);
}

bool PlanetaryFrameSystem::astronomicalOrientationToFrame(
    PlanetaryReferenceFrame frame, const glm::dquat& orientation,
    glm::dquat& out, const PlanetaryTangentAnchor* anchorOverride) const {
    if (!finiteQuat(orientation)) return false;
    const double norm = std::sqrt(orientation.w * orientation.w +
                                  orientation.x * orientation.x +
                                  orientation.y * orientation.y +
                                  orientation.z * orientation.z);
    if (!std::isfinite(norm) || norm <= 1e-12) return false;
    glm::dquat frameRotation(1.0, 0.0, 0.0, 0.0);
    if (frame == PlanetaryReferenceFrame::LocalTangent) {
        const PlanetaryTangentAnchor& anchor =
            anchorOverride ? *anchorOverride : localTangentAnchor_;
        if (!anchor.isValid()) return false;
        const CelestialBodyState& targetBody = body(anchor.body);
        if (!targetBody.isValid()) return false;
        frameRotation = glm::normalize(
            targetBody.bodyFixedToAstronomical *
            anchor.coordinate.tangentOrientation());
    } else if (frame != PlanetaryReferenceFrame::CameraRelative) {
        PlanetaryRigidTransform transform;
        if (!frameToAstronomical(frame, anchorOverride, nullptr, &transform))
            return false;
        frameRotation = transform.rotation;
    }
    const glm::dquat q = orientation / norm;
    out = glm::normalize(glm::conjugate(frameRotation) * q);
    return finiteQuat(out);
}

bool PlanetaryFrameSystem::transformPosition(
    PlanetaryReferenceFrame from, const glm::dvec3& fromPosition,
    PlanetaryReferenceFrame to, glm::dvec3& out,
    const PlanetaryTangentAnchor* fromAnchor,
    const PlanetaryTangentAnchor* toAnchor,
    const PlanetaryRenderOrigin* renderOrigin) const {
    glm::dvec3 astronomicalPosition;
    if (!framePositionToAstronomical(from, fromPosition, astronomicalPosition,
                                     fromAnchor, renderOrigin))
        return false;
    return astronomicalPositionToFrame(to, astronomicalPosition, out,
                                       toAnchor, renderOrigin);
}

bool PlanetaryFrameSystem::transformOrientation(
    PlanetaryReferenceFrame from, const glm::dquat& fromOrientation,
    PlanetaryReferenceFrame to, glm::dquat& out,
    const PlanetaryTangentAnchor* fromAnchor,
    const PlanetaryTangentAnchor* toAnchor) const {
    glm::dquat astronomicalOrientation;
    if (!frameOrientationToAstronomical(from, fromOrientation,
                                        astronomicalOrientation, fromAnchor))
        return false;
    return astronomicalOrientationToFrame(to, astronomicalOrientation, out,
                                          toAnchor);
}

bool PlanetaryFrameSystem::transformRigid(
    PlanetaryReferenceFrame from, const PlanetaryRigidTransform& fromTransform,
    PlanetaryReferenceFrame to, PlanetaryRigidTransform& out,
    const PlanetaryTangentAnchor* fromAnchor,
    const PlanetaryTangentAnchor* toAnchor,
    const PlanetaryRenderOrigin* renderOrigin) const {
    if (!fromTransform.isValid()) return false;
    PlanetaryRigidTransform fromToAstronomical;
    if (!frameToAstronomical(from, fromAnchor, renderOrigin, &fromToAstronomical))
        return false;
    PlanetaryRigidTransform toToAstronomical;
    if (!frameToAstronomical(to, toAnchor, renderOrigin, &toToAstronomical))
        return false;
    const PlanetaryRigidTransform astronomicalTransform =
        fromToAstronomical * fromTransform;
    const PlanetaryRigidTransform result =
        toToAstronomical.inverse() * astronomicalTransform;
    if (!result.isValid()) return false;
    out = result;
    return true;
}

bool PlanetaryFrameSystem::bodyFixedOriginAstronomical(
    PlanetaryBodyId bodyId, glm::dvec3& out) const {
    const CelestialBodyState& targetBody = body(bodyId);
    if (!targetBody.isValid()) return false;
    out = targetBody.centreAstronomical;
    return true;
}
