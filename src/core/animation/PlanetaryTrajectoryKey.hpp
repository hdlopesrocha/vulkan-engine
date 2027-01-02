#pragma once

#include <string>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/animation/InterpolationMode.hpp"
#include "src/core/planetary/PlanetaryReferenceFrame.hpp"
#include "src/core/planetary/PlanetaryTangentAnchor.hpp"

// One double-precision physical camera key in the Animation Lab trajectory.
// position is in `frame` units (metres); orientation maps camera-local axes to
// frame axes (Camera convention: forward = rotation * (0,0,-1), up = +Y).
// LocalTangent keys require hasAnchor and use anchor's east/up/north frame.
struct PlanetaryTrajectoryKey {
    double timeSeconds = 0.0;
    PlanetaryReferenceFrame frame = PlanetaryReferenceFrame::AstronomicalInertial;
    bool hasAnchor = false;
    PlanetaryTangentAnchor anchor;
    glm::dvec3 position{0.0};
    glm::dquat orientation{1.0, 0.0, 0.0, 0.0};
    double fovDegrees = 60.0;
    double speedMetersPerSecond = 0.0;
    InterpolationMode interpolation = InterpolationMode::CatmullRom;

    bool isValid(std::string* error = nullptr) const;
    glm::dvec3 lookDirectionInFrame() const;

    static PlanetaryTrajectoryKey fromLookAt(
        double time, PlanetaryReferenceFrame frame, const glm::dvec3& position,
        const glm::dvec3& lookAtTarget, const glm::dvec3& up,
        double fovDegrees = 60.0, double speedMetersPerSecond = 0.0,
        const PlanetaryTangentAnchor* tangentAnchor = nullptr);
};
