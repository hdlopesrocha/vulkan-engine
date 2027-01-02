#pragma once

#include <string>

#include <glm/glm.hpp>

// Rigid world placement transform supported by A2: translation in metres plus
// yaw rotation around world +Y in radians (right-handed, matching the existing
// ModelDocument placement convention: x' = cos*x + sin*z, z' = -sin*x + cos*z).
// Pitch, roll, scale and affine components are represented only so callers
// receive an explicit diagnostic instead of silent ignoring; they are never
// accepted by validate() and are not applied. Terrain-normal alignment is not
// part of this contract.
struct BuildingPlacementTransform {
    glm::dvec3 translation{0.0};
    double yawRadians = 0.0;
    double pitchRadians = 0.0;
    double rollRadians = 0.0;
    glm::dvec3 scale{1.0, 1.0, 1.0};
    bool affineSpecified = false;
    glm::dmat4 affine{1.0};

    // Rejects non-finite values, unrepresentable float stamp positions,
    // unsupported pitch/roll, any scale other than exactly (1,1,1) and any
    // supplied affine matrix.
    bool validate(std::string* error = nullptr) const;

    // Applies translation + world Y yaw to a local point. Rotation uses the
    // same float yaw cosine/sine convention as ModelDocument stamping so world
    // bounds match the stamped SDF placement.
    glm::dvec3 apply(const glm::dvec3& localPoint) const;

    static BuildingPlacementTransform fromTranslationYaw(
        const glm::dvec3& translation, double yawRadians);
};
