#pragma once

#include <array>
#include <string>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/SkeletonPose.hpp"

// Postural alignment offsets converted into bounded skeleton pose rotations.
// Positive values follow the named anatomical direction (forward head
// flexion, shoulder protraction, thoracic kyphosis, lumbar lordosis, anterior
// pelvic tilt, knee valgus, toe-out foot rotation). Kinematic approximation,
// not a balance/GRF solve.
struct PostureParameters {
    float forwardHeadDeg = 0.0f;
    float roundedShouldersDeg = 0.0f;
    float thoracicKyphosisDeg = 0.0f;
    float lumbarLordosisDeg = 0.0f;
    float pelvicTiltDeg = 0.0f;
    float kneeValgusDeg = 0.0f;
    float footRotationDeg = 0.0f;
    float shoulderDropAsymmetryDeg = 0.0f;

    void sanitize();
    bool valid() const;
    bool neutral() const;
    void applyToPose(SkeletonPose& pose) const;
    float strainMagnitude() const;

    // Joint axis/landmark visualization data: local anatomical axes for a
    // bone in its rest frame (columns: right, up, forward).
    static std::array<glm::vec3, 3> anatomicalAxes();
};
