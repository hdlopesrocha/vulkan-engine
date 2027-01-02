#pragma once

#include <cstdint>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/planetary/PlanetaryReferenceFrame.hpp"

// Complete evaluated camera state at one animation timestamp. Astronomical
// values are authoritative double precision; framePosition/frameOrientation
// are the same physical pose expressed in the associated reference frame and
// frame uses AstronomicalInertial when the segment crosses frames.
struct PlanetaryCameraPose {
    bool valid = false;
    double timeSeconds = 0.0;
    glm::dvec3 astronomicalPosition{0.0};
    glm::dquat astronomicalOrientation{1.0, 0.0, 0.0, 0.0};
    glm::dvec3 lookDirection{0.0, 0.0, -1.0};
    PlanetaryReferenceFrame frame = PlanetaryReferenceFrame::AstronomicalInertial;
    glm::dvec3 framePosition{0.0};
    glm::dquat frameOrientation{1.0, 0.0, 0.0, 0.0};
    double fovDegrees = 60.0;
    double speedMetersPerSecond = 0.0;
    bool hasRenderRelativePosition = false;
    glm::vec3 renderRelativePosition{0.0f};
};
