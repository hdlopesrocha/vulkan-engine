#pragma once

#include <cstdint>
#include <memory>
#include <string>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/planetary/CelestialBodyState.hpp"
#include "src/core/planetary/PlanetaryGeodeticCoordinate.hpp"
#include "src/core/planetary/PlanetaryRigidTransform.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/world/planetary/MoonLodPlan.hpp"
#include "src/world/planetary/MoonLodSettings.hpp"
#include "src/world/planetary/MoonLodTier.hpp"
#include "src/world/planetary/MoonRefinementStats.hpp"
#include "src/world/planetary/MoonTerrainParameters.hpp"
#include "src/world/planetary/MoonTerrainSdf.hpp"

class MemoryBudgetController;

// Persistent Moon-owned octree in Moon-local coordinates. The complete lunar
// volume is one root cube centred at the Moon centre (4,194,304 m across),
// subdivided by the existing Octree/OctreeNode representation and SDF corner
// conventions. Its identity and content belong to the stable Moon body, not to
// the camera or the Moon's astronomical position: updating the orbital
// position, rotation or orientation only updates the separate body transform
// and never resets, rebuilds, pages or re-evaluates the octree. Camera-driven
// progressive refinement adds higher-resolution nodes in a bounded local
// region while retaining the whole-Moon coarse representation.
class MoonTerrainOctree {
public:
    static constexpr float kRootHalfExtentMeters = 2097152.0f; // 2^21 m
    static constexpr float kRootLengthMeters = kRootHalfExtentMeters * 2.0f;
    static constexpr float kChunkCellSizeMeters = 262144.0f;   // 256 km
    static constexpr int kMaxChunkLevel = 12;

    explicit MoonTerrainOctree(
        const MoonTerrainParameters& parameters = {},
        MemoryBudgetController* memoryBudget = nullptr);
    MoonTerrainOctree(const MoonTerrainParameters& parameters,
                      const MoonLodSettings& lodSettings,
                      MemoryBudgetController* memoryBudget = nullptr);
    // Non-owning wrapper for an octree already owned by a scene layer. The
    // scene loader uses this overload so the live SDF layer itself is the
    // persistent lunar octree and no node data is copied or duplicated.
    MoonTerrainOctree(const MoonTerrainParameters& parameters,
                      const MoonLodSettings& lodSettings,
                      MemoryBudgetController* memoryBudget,
                      Octree* externalOctree);
    ~MoonTerrainOctree();

    MoonTerrainOctree(const MoonTerrainOctree&) = delete;
    MoonTerrainOctree& operator=(const MoonTerrainOctree&) = delete;

    // Configures the Moon-local root cube and builds the global whole-Moon
    // octree representation at the configured global cell size. Idempotent
    // only in the sense that it fails if already initialized; the octree is
    // built once and persists for the object's lifetime.
    bool initialize(std::string* error = nullptr);
    bool isInitialized() const { return initialized_; }

    // Applies the current camera-dependent LOD policy. The global octree is
    // always kept; a finer tier refines only the spherical Moon-local region
    // around the camera's sub-surface point.
    MoonRefinementStats refineForCamera(
        const glm::vec3& cameraMoonLocal,
        Octree::OctreeNodeDataHandler updateHandler = {},
        Octree::OctreeNodeDataHandler deleteHandler = {});

    // Pure lookup of the LOD plan for a camera position without mutating the
    // octree or cached tier.
    MoonLodPlan evaluateLodPlan(const glm::vec3& cameraMoonLocal) const;

    // ── Persistent octree access ──────────────────────────────────────────
    Octree& octree() { return *octree_; }
    const Octree& octree() const { return *octree_; }
    // Shared owner only for the self-owned octree; empty for a non-owning
    // scene-layer wrapper.
    std::shared_ptr<Octree> octreeRef() const { return ownedOctree_; }
    bool ownsOctree() const { return ownedOctree_ != nullptr; }
    const MoonTerrainSdf& terrain() const { return terrain_; }
    const MoonTerrainParameters& parameters() const { return parameters_; }
    const MoonLodSettings& lodSettings() const { return lodSettings_; }
    MoonLodTier currentTier() const { return currentTier_; }
    bool hasRefinedLocalRegion() const { return hasRefinement_; }
    glm::vec3 lastRefinementCenter() const { return lastRefinementCenter_; }

    // ── Physical body / orbital state (separate from terrain) ─────────────
    void setBodyState(const CelestialBodyState& state);
    const CelestialBodyState& bodyState() const { return bodyState_; }
    void setOrbitalPosition(const glm::dvec3& centreAstronomical);
    void setOrientation(const glm::dquat& bodyFixedToAstronomical);
    glm::dvec3 orbitalPosition() const { return bodyState_.centreAstronomical; }
    glm::dquat orientation() const { return bodyState_.bodyFixedToAstronomical; }
    PlanetaryRigidTransform moonFixedToAstronomical() const;
    PlanetaryRigidTransform astronomicalToMoonFixed() const;
    glm::dvec3 astronomicalPointFromMoonLocal(const glm::dvec3& local) const;
    glm::dvec3 moonLocalPointFromAstronomical(const glm::dvec3& astro) const;
    glm::dquat astronomicalOrientationFromMoonFixed(const glm::dquat& local) const;

    // ── Moon-local queries ────────────────────────────────────────────────
    float terrainDistanceAt(const glm::vec3& moonLocal) const;
    float storedSdfAt(const glm::vec3& moonLocal) const;
    bool storedSdfAndGradient(const glm::vec3& moonLocal, float& value,
                              glm::vec3& gradient) const;
    float altitudeAboveSurface(const glm::vec3& moonLocal) const;
    glm::vec3 surfacePointForDirection(const glm::vec3& direction) const;
    glm::vec3 surfacePointForGeodetic(
        const PlanetaryGeodeticCoordinate& coordinate) const;
    PlanetaryGeodeticCoordinate geodeticForDirection(
        const glm::vec3& direction, double elevation = 0.0) const;

    // ── Diagnostics / persistence identity ────────────────────────────────
    std::uint64_t nodeCount() const;
    OctreeMemoryStats memoryStats() const;
    std::uint64_t structureGeneration() const;
    std::string worldId() const;
    std::uint64_t worldIdHash() const;

private:
    MoonTerrainParameters parameters_;
    MoonTerrainSdf terrain_;
    MoonLodSettings lodSettings_;
    std::shared_ptr<Octree> ownedOctree_;
    Octree* octree_ = nullptr;
    CelestialBodyState bodyState_;
    MoonLodTier currentTier_ = MoonLodTier::Global;
    bool initialized_ = false;
    bool hasRefinement_ = false;
    glm::vec3 lastRefinementCenter_{0.0f};
    float lastRefinementRadius_ = 0.0f;
    float lastRefinementCellSize_ = 0.0f;
};
