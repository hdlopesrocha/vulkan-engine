#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/settings/SdfWallDestructionSettings.hpp"
#include "src/geometry/physics/SdfDebrisParticle.hpp"
#include "src/geometry/physics/SdfRigidBodyWorld.hpp"

// Reusable deterministic SDF wall destruction simulation: procedural static
// brick wall, sphere rigid body, geometric containment trigger, Voronoi cell
// fracture into independent SDF fragments, impact-driven momentum transfer,
// secondary dust/chips, fixed-step stepping and complete checkpoints.
class SdfWallDestructionSimulation {
public:
    struct Stats {
        uint32_t fragmentCount = 0u;
        uint32_t dustParticles = 0u;
        uint32_t chipParticles = 0u;
        uint64_t totalFixedSteps = 0u;
        uint64_t broadPhasePairs = 0u;
        uint64_t sdfEvaluations = 0u;
        uint64_t contactPoints = 0u;
        uint64_t solverIterations = 0u;
        uint64_t continuousHits = 0u;
        uint64_t sleepingBodies = 0u;
        double physicsTimeMs = 0.0;
        double lastStepMs = 0.0;
        double fractureTimeMs = 0.0;
        float affectedWallVolume = 0.0f;
        float fragmentVolumeSum = 0.0f;
        uint32_t voronoiSeeds = 0u;
        uint32_t voronoiPlanesRetained = 0u;
        uint64_t triggerStep = 0u;
        bool fractured = false;
        bool triggeredByContainment = false;
    };

    SdfWallDestructionSimulation();

    void reset(const SdfWallDestructionSettings& settings);
    // Reconfigures if the settings content changed; otherwise preserves state.
    bool configure(const SdfWallDestructionSettings& settings);
    const SdfWallDestructionSettings& settings() const { return settings_; }

    void stepFixed();
    // Deterministic seek/advance to a local sequence time. Restores the nearest
    // preceding checkpoint when seeking backwards, then advances whole fixed
    // substeps from the exact current state.
    void advanceToTime(double localSeconds);
    int currentStep() const { return currentStep_; }
    double currentTime() const;
    int targetStepForTime(double localSeconds) const;
    bool fractured() const { return fractured_; }
    int fractureStep() const { return fractureStep_; }
    bool sphereContained() const { return sphereContained_; }
    uint32_t sphereBodyId() const { return sphereBodyId_; }
    uint32_t wallBodyId() const { return wallBodyId_; }
    uint32_t groundBodyId() const { return groundBodyId_; }
    const std::vector<uint32_t>& fragmentBodyIds() const { return fragmentBodyIds_; }
    const std::vector<SdfDebrisParticle>& debrisParticles() const { return debris_; }
    const SdfRigidBodyWorld& world() const { return world_; }
    SdfRigidBodyWorld& world() { return world_; }
    const Stats& stats() const { return stats_; }

    uint64_t stateHash() const;
    void setCheckpointEvery(int fixedSteps);
    size_t checkpointCount() const { return checkpoints_.size(); }
    bool hasCheckpointAtStep(int step) const { return checkpoints_.count(step) != 0; }
    // Diagnostic/test geometry query: current affected cut bounds in wall-local
    // coordinates (valid after fracture).
    glm::vec3 fractureBoxMin() const { return fractureBoxMin_; }
    glm::vec3 fractureBoxMax() const { return fractureBoxMax_; }
    float sphereMaxContainmentSdf() const { return lastContainmentSdf_; }

private:
    struct Checkpoint {
        int step = 0;
        std::vector<SdfLocalGeometry> geometries;
        std::vector<SdfRigidBody> bodies;
        std::map<uint64_t, SdfContactManifold> manifolds;
        uint32_t nextBodyId = 1u;
        uint64_t rngState = 1u;
        bool fractured = false;
        int fractureStep = -1;
        uint32_t nextParticleId = 1u;
        std::vector<SdfDebrisParticle> debris;
        std::vector<uint32_t> fragmentBodyIds;
        glm::vec3 fractureBoxMin = glm::vec3(0.0f);
        glm::vec3 fractureBoxMax = glm::vec3(0.0f);
        float affectedVolume = 0.0f;
        float fragmentVolumeSum = 0.0f;
        uint32_t retainedPlanes = 0u;
        uint64_t totalFixedSteps = 0u;
    };

    void stepSubstep(float dt);
    void triggerFracture();
    void updateDebris(float dt);
    void spawnDebris();
    void saveCheckpoint(int step);
    void restoreCheckpoint(const Checkpoint& cp);
    const Checkpoint* nearestCheckpoint(int targetStep) const;
    uint64_t nextRandom();
    float randomUnit();
    glm::vec3 randomInBox(const glm::vec3& mn, const glm::vec3& mx);
    bool sphereInsideWall(float tolerance, float* maxSdf = nullptr) const;
    void synchronizeBodyIds();

    SdfWallDestructionSettings settings_{};
    uint64_t configuredHash_ = 0u;
    bool configured_ = false;
    SdfRigidBodyWorld world_;
    uint32_t wallBodyId_ = 0u;
    uint32_t groundBodyId_ = 0u;
    uint32_t sphereBodyId_ = 0u;
    std::vector<uint32_t> fragmentBodyIds_;
    std::vector<SdfDebrisParticle> debris_;
    uint32_t nextParticleId_ = 1u;
    uint64_t rngState_ = 1u;
    int currentStep_ = 0;
    bool fractured_ = false;
    int fractureStep_ = -1;
    bool sphereContained_ = false;
    float lastContainmentSdf_ = 0.0f;
    bool triggeredByContainment_ = false;
    glm::vec3 fractureBoxMin_ = glm::vec3(0.0f);
    glm::vec3 fractureBoxMax_ = glm::vec3(0.0f);
    float affectedVolume_ = 0.0f;
    float fragmentVolumeSum_ = 0.0f;
    uint32_t retainedPlanes_ = 0u;
    int checkpointEvery_ = 4;
    std::map<int, Checkpoint> checkpoints_;
    Stats stats_{};
};
