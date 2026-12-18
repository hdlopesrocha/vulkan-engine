#pragma once

#include <string>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

// SDF-only description used as the target of BrushEntry interpolation. It is a
// value member (not an index) so undo snapshots and copies stay self-contained:
// editing or removing another brush entry cannot invalidate it.
struct BrushSdfTarget {
    // Primitive ids: see BrushEntry::sdfType.
    int sdfType = 3;
    glm::vec3 scale = glm::vec3(256.0f);
    glm::vec3 translate = glm::vec3(0.0f);
    float yaw = 0.0f, pitch = 0.0f, roll = 0.0f;
    glm::quat rot = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    float minSize = 30.0f;
    glm::vec3 capsuleA = glm::vec3(0.0f, -1.0f, 0.0f);
    glm::vec3 capsuleB = glm::vec3(0.0f, 1.0f, 0.0f);
    float capsuleRadius = 0.5f;
    glm::vec2 torusRadii = glm::vec2(0.5f, 0.25f);
    glm::vec2 taperedCylinderRadii = glm::vec2(0.25f, 0.5f);
    glm::vec2 taperedCapsuleRadii = glm::vec2(0.5f, 0.25f);
    // Prism-specific (sdfType 12): sides, circumradius and half depth along
    // local Z.
    int prismSides = 6;
    float prismRadius = 1.0f;
    float prismHalfDepth = 1.0f;
    bool sweepMode = false;
    glm::vec3 previousTranslate = glm::vec3(0.0f);
    std::string svgPath = "assets/svg/test_logo.svg";
    bool svgTintFromFill = true;
};
