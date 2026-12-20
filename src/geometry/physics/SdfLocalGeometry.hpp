#pragma once

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/settings/SdfWallDestructionSettings.hpp"
#include "src/geometry/physics/SdfBrickWallSdf.hpp"

enum class SdfLocalShapeType : uint32_t {
    Sphere = 0,
    Box = 1,
    BrickWall = 2,
    BrickWallFragment = 3,
};

// Immutable local SDF definition shared by reference through a geometry ID.
// Rigid bodies and render records never duplicate the analytic field. Local
// coordinates for dynamic bodies are centred on the body's centre of mass; a
// brick-wall fragment evaluates the shared procedural wall at
// (local + homeCenter).
class SdfLocalGeometry {
public:
    uint32_t id = 0u;
    SdfLocalShapeType type = SdfLocalShapeType::Sphere;

    glm::vec3 localMin = glm::vec3(-1.0f);
    glm::vec3 localMax = glm::vec3(1.0f);
    float radius = 1.0f;
    glm::vec3 halfExtents = glm::vec3(1.0f);

    SdfWallDestructionSettings::Wall wall{};
    glm::vec3 homeCenter = glm::vec3(0.0f); // wall-local centre of the local frame
    // Local half-space constraints: dot(n, local) <= w for each vec4(n, w).
    std::vector<glm::vec4> planes;

    // Optional rectangular cut in wall-local centre coordinates (static wall).
    bool cutEnabled = false;
    glm::vec3 cutMin = glm::vec3(0.0f);
    glm::vec3 cutMax = glm::vec3(0.0f);

    // Optional spherical excavation in wall-local coordinates (the volume
    // crushed by the projectile at fracture time). Fragments overlapping the
    // impact cavity omit that volume so the sphere never spawns overlapping
    // rigid bodies.
    bool carveEnabled = false;
    glm::vec3 carveCenterWall = glm::vec3(0.0f);
    float carveRadius = 0.0f;

    // Deterministic surface sample cloud used by the multi-point contact
    // manifold generator (local coordinates).
    std::vector<glm::vec3> surfaceSamples;

    float evaluateLocal(const glm::vec3& local) const;
    glm::vec3 gradientLocal(const glm::vec3& local, float eps = 0.0025f) const;
    // Solid-region classification for shading: 0 none/outside, 1 brick, 2 mortar,
    // 3 metallic sphere, 4 box/ground.
    uint32_t materialAtLocal(const glm::vec3& local) const;
    float brickVariationAtLocal(const glm::vec3& local) const;
    void recomputeLocalBounds();
};
