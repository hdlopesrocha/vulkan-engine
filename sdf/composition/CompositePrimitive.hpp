#pragma once

#include <string>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

// One primitive brush inside a composite. It carries exactly the SDF-relevant
// fields of BrushEntry so an existing *DistanceFunction (and its effect
// wrapper) can be constructed unchanged. materialIndex/hsv are kept so a
// composite can still choose the painted material.
struct CompositePrimitive {
    int sdfType = 3; // 0 sphere .. 12 prism, same ids as BrushEntry.
    int materialIndex = 0;

    glm::vec3 scale = glm::vec3(64.0f);
    glm::vec3 translate = glm::vec3(0.0f);
    glm::quat rot = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    float minSize = 30.0f;

    bool useEffect = false;
    int effectType = 0; // 0 PerlinDistort, 1 PerlinCarve, 2 SineDistort,
                        // 3 VoronoiCarve, 4 RidgedNoiseDistort,
                        // 5 RidgedNoiseCarve.
    float effectAmplitude = 48.0f;
    float effectFrequency = 0.003f;
    float effectThreshold = 0.1f;
    float effectCellSize = 64.0f;
    float effectBrightness = 0.0f;
    float effectContrast = 1.0f;

    glm::vec3 capsuleA = glm::vec3(0.0f, -1.0f, 0.0f);
    glm::vec3 capsuleB = glm::vec3(0.0f, 1.0f, 0.0f);
    float capsuleRadius = 0.5f;
    glm::vec2 torusRadii = glm::vec2(0.5f, 0.25f);
    glm::vec2 taperedCylinderRadii = glm::vec2(0.25f, 0.5f);
    glm::vec2 taperedCapsuleRadii = glm::vec2(0.5f, 0.25f);
    int prismSides = 6;
    float prismRadius = 1.0f;
    float prismHalfDepth = 1.0f;

    bool sweepMode = false;
    glm::vec3 previousTranslate = glm::vec3(0.0f);

    glm::vec3 hsv = glm::vec3(0.0f, 0.5f, 0.5f);
    std::string svgPath = "assets/svg/test_logo.svg";
    bool svgTintFromFill = true;
};

struct BrushEntry; // defined in types/BrushEntry.hpp

// Copy the SDF-relevant subset of a live brush entry into a composite
// primitive, and project a primitive back to a transient BrushEntry so the
// existing primitive factory can be reused. SVG paths stay CPU-side.
CompositePrimitive compositePrimitiveFromEntry(const BrushEntry& entry);
BrushEntry brushEntryFromCompositePrimitive(const CompositePrimitive& primitive);
