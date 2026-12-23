#pragma once

#include <cstdint>
#include <map>
#include <utility>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/settings/SdfWallDestructionSettings.hpp"
#include "src/geometry/physics/SdfBroadPhase.hpp"
#include "src/geometry/physics/SdfCollisionDetector.hpp"
#include "src/geometry/physics/SdfContactManifold.hpp"
#include "src/geometry/physics/SdfContactSolver.hpp"
#include "src/geometry/physics/SdfRigidBody.hpp"

// Deterministic fixed-step SDF rigid-body simulation world: static/kinematic/
// dynamic bodies, spatial-hash broad phase, SDF contact manifolds, CCD, solver
// and warm-start contact persistence. No wall-specific logic lives here.
class SdfRigidBodyWorld {
public:
    struct StepStats {
        uint64_t broadPhaseCells = 0u;
        uint64_t broadPhasePairs = 0u;
        uint64_t pairTests = 0u;
        uint64_t sdfEvaluations = 0u;
        uint64_t manifoldCount = 0u;
        uint64_t contactPoints = 0u;
        uint64_t solverIterations = 0u;
        uint64_t continuousHits = 0u;
        uint64_t sleepingBodies = 0u;
        uint64_t wakingEvents = 0u;
    };

    SdfRigidBodyWorld();

    void clear();
    SdfGeometryLibrary& geometryLibrary() { return library_; }
    const SdfGeometryLibrary& geometryLibrary() const { return library_; }

    uint32_t addStaticBody(uint32_t geometryId, const glm::vec3& position = glm::vec3(0.0f),
                           const glm::quat& orientation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
                           float friction = 0.7f, float restitution = 0.0f,
                           uint32_t group = 1u, uint32_t mask = 0xFFFFFFFFu,
                           bool isBrickWall = false);
    uint32_t addKinematicBody(uint32_t geometryId, const glm::vec3& position,
                              const glm::quat& orientation, float friction,
                              float restitution, uint32_t group = 1u,
                              uint32_t mask = 0xFFFFFFFFu);
    uint32_t addDynamicBody(uint32_t geometryId, float density,
                            const glm::vec3& position,
                            const glm::quat& orientation,
                            const glm::vec3& linearVelocity = glm::vec3(0.0f),
                            const glm::vec3& angularVelocity = glm::vec3(0.0f),
                            float friction = 0.55f, float restitution = 0.15f,
                            uint32_t group = 8u, uint32_t mask = 0xFFFFFFFFu,
                            int massResolution = 18);
    uint32_t addDynamicBodyWithMassProperties(
        uint32_t geometryId, float density,
        const SdfGeometryLibrary::MassProperties& massProps,
        const glm::vec3& position, const glm::quat& orientation,
        const glm::vec3& linearVelocity = glm::vec3(0.0f),
        const glm::vec3& angularVelocity = glm::vec3(0.0f),
        float friction = 0.55f, float restitution = 0.15f,
        uint32_t group = 8u, uint32_t mask = 0xFFFFFFFFu);
    bool removeBody(uint32_t id);
    // Converts a body (for example a supported masonry brick) into an
    // independent dynamic rigid body in place, preserving its id and transform.
    bool makeDynamic(uint32_t id, float density,
                     const SdfGeometryLibrary::MassProperties& massProps,
                     const glm::vec3& linearVelocity = glm::vec3(0.0f),
                     const glm::vec3& angularVelocity = glm::vec3(0.0f),
                     uint32_t group = 8u, uint32_t mask = 0xFFFFFFFFu);
    void setBroadPhaseCellSize(float cellSize) { broadPhase_.configure(cellSize); }

    SdfRigidBody* findBody(uint32_t id);
    const SdfRigidBody* findBody(uint32_t id) const;
    std::vector<SdfRigidBody>& bodies() { return bodies_; }
    const std::vector<SdfRigidBody>& bodies() const { return bodies_; }
    const std::map<uint64_t, SdfContactManifold>& manifolds() const { return manfoldsById_; }

    // Replaces a body's local geometry (for example the static wall cut at
    // fracture) while preserving its body id and transform.
    bool replaceGeometry(uint32_t bodyId, uint32_t geometryId, float density = 0.0f);

    void setBodyTransform(uint32_t id, const glm::vec3& position,
                          const glm::quat& orientation);
    void setBodyVelocities(uint32_t id, const glm::vec3& linear,
                           const glm::vec3& angular);
    void setBodyCollisionFilter(uint32_t id, uint32_t group, uint32_t mask);
    void updateBroadPhase();
    void step(float dt, const SdfWallDestructionSettings::Physics& settings);

    const StepStats& lastStepStats() const { return stats_; }
    uint32_t nextBodyId() const { return nextBodyId_; }

    void restoreRaw(std::vector<SdfLocalGeometry> geometries,
                    std::vector<SdfRigidBody> bodies,
                    std::map<uint64_t, SdfContactManifold> manifolds,
                    uint32_t nextBodyId);

private:
    static uint64_t pairKey(uint32_t a, uint32_t b);
    void updateWorldBoundsAll();

    SdfGeometryLibrary library_;
    std::vector<SdfRigidBody> bodies_;
    uint32_t nextBodyId_ = 1u;
    SdfBroadPhase broadPhase_;
    std::map<uint64_t, SdfContactManifold> manfoldsById_;
    StepStats stats_{};
};
