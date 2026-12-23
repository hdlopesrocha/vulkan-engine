#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/settings/SdfMasonryWallDestructionSettings.hpp"
#include "src/geometry/physics/SdfDebrisParticle.hpp"
#include "src/geometry/physics/SdfRigidBodyWorld.hpp"

// Deterministic individual-brick masonry destruction simulation.
//
// The wall is a running-bond layout of separate rectangular clay bricks. Each
// brick is a rigid body in SdfRigidBodyWorld; intact bricks are static and
// become dynamic in place when mortar/support fails. A simplified bond/support
// graph models local mortar failure and progressive collapse. No Voronoi
// cells, half-spaces or procedural brick fragmentation are used.
class SdfMasonryWallSimulation {
public:
    struct Brick {
        uint32_t id = 0u;
        int row = 0;
        int col = 0;
        uint32_t seed = 0u;
        glm::vec3 localCenter = glm::vec3(0.0f);
        glm::vec3 halfExtents = glm::vec3(0.0f);
        bool halfBat = false;
        int expectedBelow = 0;
        uint32_t bodyId = 0u;
        bool dynamic = false;
        bool pendingDetach = false;
        float detachTimer = 0.0f;
        float damage = 0.0f;
        float load = 0.0f;
        float unsupportedTime = 0.0f;
        bool crackApplied = false;
        float crackArrival = 0.0f;
        float crackSeverity = 0.0f;
        bool hadGroundContact = false;
    };

    struct Bond {
        uint32_t a = 0u;
        uint32_t b = 0u;
        float integrity = 1.0f;
        bool broken = false;
    };

    struct Stats {
        uint32_t brickCount = 0u;
        uint32_t fullBrickCount = 0u;
        uint32_t halfBrickCount = 0u;
        uint32_t detachedBrickCount = 0u;
        uint32_t sleepingBrickCount = 0u;
        uint32_t bondCount = 0u;
        uint32_t brokenBondCount = 0u;
        uint32_t dustParticles = 0u;
        uint32_t chipParticles = 0u;
        uint32_t rows = 0u;
        uint32_t columns = 0u;
        uint64_t totalFixedSteps = 0u;
        uint64_t broadPhasePairs = 0u;
        uint64_t contactPoints = 0u;
        uint64_t sdfEvaluations = 0u;
        uint64_t solverIterations = 0u;
        uint64_t continuousHits = 0u;
        uint64_t impactStep = 0u;
        double physicsTimeMs = 0.0;
        double lastStepMs = 0.0;
        double impactTimeMs = 0.0;
        float mortarIntegrityAverage = 1.0f;
        bool impacted = false;
    };

    SdfMasonryWallSimulation();

    void reset(const SdfMasonryWallDestructionSettings& settings);
    bool configure(const SdfMasonryWallDestructionSettings& settings);
    const SdfMasonryWallDestructionSettings& settings() const { return settings_; }

    void stepFixed();
    void advanceToTime(double localSeconds);
    int currentStep() const { return currentStep_; }
    double currentTime() const;
    int targetStepForTime(double localSeconds) const;

    bool impacted() const { return impacted_; }
    uint64_t impactStep() const { return impactStep_; }
    glm::vec3 impactLocal() const { return impactLocal_; }
    glm::vec3 impactWorld() const { return impactWorld_; }

    uint32_t sphereBodyId() const { return sphereBodyId_; }
    uint32_t groundBodyId() const { return groundBodyId_; }
    uint32_t fullBrickGeometryId() const { return fullGeometryId_; }
    uint32_t halfBrickGeometryId() const { return halfGeometryId_; }
    glm::vec3 wallPosition() const { return wallPosition_; }
    glm::vec3 wallHalfExtents() const { return wallHalfExtents_; }
    glm::vec3 mortarHalfExtents() const;
    uint32_t brickCount() const { return static_cast<uint32_t>(bricks_.size()); }
    const std::vector<Brick>& bricks() const { return bricks_; }
    const std::vector<Bond>& bonds() const { return bonds_; }
    const std::vector<SdfDebrisParticle>& debrisParticles() const { return debris_; }
    const SdfRigidBodyWorld& world() const { return world_; }
    SdfRigidBodyWorld& world() { return world_; }
    const Stats& stats() const { return stats_; }
    // Converts a currently embedded brick to an independent dynamic body at
    // the requested time (used by tests and diagnostic controls).
    bool detachBrick(uint32_t brickIndex, const glm::vec3& impulseVelocity = glm::vec3(0.0f));

    uint64_t stateHash() const;
    void setCheckpointEvery(int fixedSteps);
    size_t checkpointCount() const { return checkpoints_.size(); }
    bool hasCheckpointAtStep(int step) const { return checkpoints_.count(step) != 0; }

private:
    struct Checkpoint {
        int step = 0;
        std::vector<SdfLocalGeometry> geometries;
        std::vector<SdfRigidBody> bodies;
        std::map<uint64_t, SdfContactManifold> manifolds;
        uint32_t nextBodyId = 1u;
        uint64_t rngState = 1u;
        bool impacted = false;
        uint64_t impactStep = 0u;
        glm::vec3 impactLocal = glm::vec3(0.0f);
        glm::vec3 impactWorld = glm::vec3(0.0f);
        std::vector<Brick> bricks;
        std::vector<Bond> bonds;
        std::vector<SdfDebrisParticle> debris;
        uint32_t nextParticleId = 1u;
        uint64_t totalFixedSteps = 0u;
    };

    void stepSubstep(float dt);
    void buildLayout();
    void buildBonds(const std::vector<std::vector<uint32_t>>& rowBricks);
    void updateStructure(float dt);
    void updateDebris(float dt);
    void updateStats();
    void triggerImpact(SdfRigidBody& sphere);
    bool detachBrickInternal(uint32_t brickIndex, const glm::vec3& baseVelocity,
                             bool fromImpact, float impulseScale);
    void spawnImpactDebris(const glm::vec3& center, const glm::vec3& direction);
    void spawnDetachDebris(const Brick& brick, const glm::vec3& velocity);
    void spawnGroundDebris(const Brick& brick, const glm::vec3& position,
                           const glm::vec3& velocity);
    void addParticle(uint32_t kind, const glm::vec3& position,
                     const glm::vec3& velocity, float radius, float lifetime);
    void saveCheckpoint(int step);
    void restoreCheckpoint(const Checkpoint& cp);
    const Checkpoint* nearestCheckpoint(int targetStep) const;
    uint64_t nextRandom();
    float randomUnit();
    glm::vec3 randomInBox(const glm::vec3& mn, const glm::vec3& mx);
    uint32_t findBrickIndexByBody(uint32_t bodyId) const;
    void rebuildBodyMap();

    SdfMasonryWallDestructionSettings settings_{};
    SdfWallDestructionSettings::Physics worldPhysics_{};
    uint64_t configuredHash_ = 0u;
    bool configured_ = false;
    SdfRigidBodyWorld world_;
    uint32_t groundBodyId_ = 0u;
    uint32_t sphereBodyId_ = 0u;
    uint32_t fullGeometryId_ = 0u;
    uint32_t halfGeometryId_ = 0u;
    glm::vec3 wallPosition_ = glm::vec3(0.0f);
    glm::vec3 wallHalfExtents_ = glm::vec3(0.0f);
    uint32_t rows_ = 0u;
    uint32_t columns_ = 0u;
    std::vector<Brick> bricks_;
    std::vector<Bond> bonds_;
    std::vector<std::vector<uint32_t>> adjacency_;
    std::unordered_map<uint32_t, uint32_t> bodyToBrick_;
    std::vector<SdfDebrisParticle> debris_;
    uint32_t nextParticleId_ = 1u;
    uint64_t rngState_ = 1u;
    int currentStep_ = 0;
    bool impacted_ = false;
    uint64_t impactStep_ = 0u;
    glm::vec3 impactLocal_ = glm::vec3(0.0f);
    glm::vec3 impactWorld_ = glm::vec3(0.0f);
    int checkpointEvery_ = 30;
    std::map<int, Checkpoint> checkpoints_;
    Stats stats_{};
};
