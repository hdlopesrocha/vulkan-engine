#pragma once

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/settings/SdfWallDestructionSettings.hpp"
#include "src/geometry/physics/SdfContactManifold.hpp"
#include "src/geometry/physics/SdfGeometryLibrary.hpp"
#include "src/geometry/physics/SdfRigidBody.hpp"

// SDF-native collision queries: transformed SDF evaluation, sphere/box/multi-
// point manifold generation, geometric containment, conservative-advancement
// continuous collision and CPU ray casting for rendering-contract tests.
class SdfCollisionDetector {
public:
    struct Stats {
        uint64_t pairTests = 0u;
        uint64_t sdfEvaluations = 0u;
        uint64_t contactPoints = 0u;
    };

    struct RayHit {
        bool hit = false;
        float t = 0.0f;
        uint32_t bodyId = 0u;
        glm::vec3 positionWorld = glm::vec3(0.0f);
        glm::vec3 normalWorld = glm::vec3(0.0f, 1.0f, 0.0f);
        glm::vec3 localPosition = glm::vec3(0.0f);
    };

    struct SphereCastResult {
        bool hit = false;
        float toi = 0.0f;
        glm::vec3 position = glm::vec3(0.0f);
        glm::vec3 normal = glm::vec3(0.0f, 1.0f, 0.0f);
        uint32_t bodyId = 0u;
    };

    static bool rayAabb(const glm::vec3& origin, const glm::vec3& direction,
                        const glm::vec3& boxMin, const glm::vec3& boxMax,
                        float& tEnter, float& tExit);

    // Generate contacts between two bodies. `previous` (optional) supplies
    // warm-starting impulses for spatially matched points.
    static bool detectPair(const SdfRigidBody& bodyA, const SdfRigidBody& bodyB,
                           const SdfGeometryLibrary& library,
                           float contactTolerance, SdfContactManifold& out,
                           const SdfContactManifold* previous,
                           Stats& stats);

    // Strict geometric check: the whole sphere lies inside the container's
    // solid SDF region (all sampled surface points plus centre negative by at
    // least tolerance).
    static bool sphereFullyInside(const SdfRigidBody& sphereBody,
                                  const SdfRigidBody& containerBody,
                                  const SdfGeometryLibrary& library,
                                  float tolerance,
                                  float* outMaxSampleSdf = nullptr);

    // Conservative advancement of a sphere against a (usually static) SDF body.
    static SphereCastResult sphereCast(const glm::vec3& center,
                                       const glm::vec3& velocity,
                                       float radius, float dt,
                                       const SdfRigidBody& target,
                                       const SdfGeometryLibrary& library,
                                       float tolerance = 0.001f);

    // CPU SDF ray cast used by tests and render-query diagnostics.
    static bool rayCastBody(const SdfRigidBody& body,
                            const SdfGeometryLibrary& library,
                            const glm::vec3& origin, const glm::vec3& direction,
                            float tMax, RayHit& out,
                            int maxSteps = 96);
    static bool rayCastScene(const std::vector<SdfRigidBody>& bodies,
                             const SdfGeometryLibrary& library,
                             const glm::vec3& origin, const glm::vec3& direction,
                             float tMax, RayHit& out,
                             int maxSteps = 96);

    static glm::vec3 closestPointOnBody(const SdfRigidBody& body,
                                        const SdfGeometryLibrary& library,
                                        const glm::vec3& worldPoint,
                                        glm::vec3* outNormal);
};
