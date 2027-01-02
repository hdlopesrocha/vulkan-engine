#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/planetary/CelestialBodyState.hpp"
#include "src/core/planetary/PlanetaryGeodeticCoordinate.hpp"
#include "src/core/planetary/PlanetaryRigidTransform.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/world/planetary/EarthLodPlan.hpp"
#include "src/world/planetary/EarthLodSettings.hpp"
#include "src/world/planetary/EarthLodTier.hpp"
#include "src/world/planetary/EarthRefinementPlanner.hpp"
#include "src/world/planetary/EarthRefinementRegion.hpp"
#include "src/world/planetary/EarthRefinementStats.hpp"
#include "src/world/planetary/EarthTerrainParameters.hpp"
#include "src/world/planetary/EarthTerrainSdf.hpp"

class MemoryBudgetController;

// Persistent Earth-owned octree in planet-fixed coordinates. The complete
// Earth volume is one root cube centred at the Earth centre (16,777,216 m
// across, 2^23 m half extent) subdivided by the existing
// Octree/OctreeNode representation and SDF corner conventions. The root is
// seeded as an empty positive field: no Earth surface octree is generated at
// initialization, so the Level-A global representation is the complete planet
// while zero detailed terrain chunks exist. Camera-driven regional/local
// refinement creates only bounded regional patches around prioritized
// directions (current vicinity, predicted trajectory, visible region, seam
// neighborhoods) through the existing local octree/SDF path. Identity and
// content belong to the stable Earth body, not the camera or Earth's
// astronomical transform: moving/rotating Earth updates only the separate
// body state and never resets, rebuilds, pages or re-evaluates the octree.
class EarthTerrainOctree {
public:
    static constexpr float kRootHalfExtentMeters = 8388608.0f;  // 2^23 m
    static constexpr float kRootLengthMeters = kRootHalfExtentMeters * 2.0f;
    static constexpr float kChunkCellSizeMeters = 524288.0f;    // 512 km
    static constexpr int kMaxChunkLevel = 16;

    explicit EarthTerrainOctree(
        const EarthTerrainParameters& parameters = {},
        MemoryBudgetController* memoryBudget = nullptr);
    EarthTerrainOctree(const EarthTerrainParameters& parameters,
                       const EarthLodSettings& lodSettings,
                       MemoryBudgetController* memoryBudget = nullptr);
    EarthTerrainOctree(const EarthTerrainParameters& parameters,
                       const EarthLodSettings& lodSettings,
                       MemoryBudgetController* memoryBudget,
                       Octree* externalOctree);
    ~EarthTerrainOctree();

    EarthTerrainOctree(const EarthTerrainOctree&) = delete;
    EarthTerrainOctree& operator=(const EarthTerrainOctree&) = delete;

    // Configures the Earth-fixed root cube and seeds the empty positive root
    // field (no surface chunks generated). Idempotent failure if re-initialized.
    bool initialize(std::string* error = nullptr);
    bool isInitialized() const { return initialized_; }

    // Pure LOD/refinement planning without mutating the octree.
    EarthLodPlan evaluateLodPlan(const glm::vec3& cameraEarthLocal) const;
    std::vector<EarthRefinementRegion> planRefinement(
        const EarthRefinementPlanner::Request& request) const;

    // Applies the prioritized camera-driven LOD policy. Only bounded regions
    // around the current camera / predicted trajectory / visible region /
    // seam neighborhoods are refined; the Level-A global representation stays
    // the fallback everywhere else. A stationary camera/unchanged region is a
    // deterministic no-op.
    EarthRefinementStats refineForCamera(
        const glm::vec3& cameraEarthLocal,
        Octree::OctreeNodeDataHandler updateHandler = {},
        Octree::OctreeNodeDataHandler deleteHandler = {},
        std::span<const glm::vec3> predictedCameraEarthLocal = {});

    // Applies one explicit refinement region (used by planner tests and
    // residency prefetch). Returns false if not initialized or invalid.
    bool refineRegion(const EarthRefinementRegion& region,
                      Octree::OctreeNodeDataHandler updateHandler = {},
                      Octree::OctreeNodeDataHandler deleteHandler = {});

    // ── Persistent octree access ──────────────────────────────────────────
    Octree& octree() { return *octree_; }
    const Octree& octree() const { return *octree_; }
    std::shared_ptr<Octree> octreeRef() const { return ownedOctree_; }
    bool ownsOctree() const { return ownedOctree_ != nullptr; }
    const EarthTerrainSdf& terrain() const { return terrain_; }
    const EarthTerrainParameters& parameters() const { return parameters_; }
    const EarthLodSettings& lodSettings() const { return lodSettings_; }
    EarthLodTier currentTier() const { return currentTier_; }
    const EarthRefinementStats& lastRefinementStats() const {
        return lastStats_;
    }
    bool hasRefinedTerrain() const { return hasRefinement_; }
    // Most recently applied refinement regions (bounded, newest last) for
    // renderer compositing and diagnostics.
    std::vector<EarthRefinementRegion> activeRefinedRegions() const;

    // ── Physical body / astronomical transform (separate from terrain) ────
    void setBodyState(const CelestialBodyState& state);
    const CelestialBodyState& bodyState() const { return bodyState_; }
    void setOrbitalPosition(const glm::dvec3& centreAstronomical);
    void setOrientation(const glm::dquat& bodyFixedToAstronomical);
    glm::dvec3 orbitalPosition() const { return bodyState_.centreAstronomical; }
    glm::dquat orientation() const { return bodyState_.bodyFixedToAstronomical; }
    PlanetaryRigidTransform planetFixedToAstronomical() const;
    PlanetaryRigidTransform astronomicalToPlanetFixed() const;
    glm::dvec3 astronomicalPointFromPlanetFixed(const glm::dvec3& local) const;
    glm::dvec3 planetFixedPointFromAstronomical(const glm::dvec3& astro) const;
    glm::dquat astronomicalOrientationFromPlanetFixed(const glm::dquat& local) const;

    // ── Earth-local/planet-fixed queries ──────────────────────────────────
    float terrainDistanceAt(const glm::vec3& planetFixed) const;
    float storedSdfAt(const glm::vec3& planetFixed) const;
    bool storedSdfAndGradient(const glm::vec3& planetFixed, float& value,
                              glm::vec3& gradient) const;
    float altitudeAboveSurface(const glm::vec3& planetFixed) const;
    glm::vec3 surfacePointForDirection(const glm::vec3& direction) const;
    glm::vec3 surfacePointForGeodetic(
        const PlanetaryGeodeticCoordinate& coordinate) const;
    PlanetaryGeodeticCoordinate geodeticForDirection(
        const glm::vec3& direction, double elevation = 0.0) const;

    // ── Diagnostics / persistence identity ────────────────────────────────
    std::uint64_t nodeCount() const;
    std::uint64_t surfaceNodeCount() const;
    std::uint64_t chunkNodeCount() const;
    OctreeMemoryStats memoryStats() const;
    std::uint64_t structureGeneration() const;
    std::string worldId() const;
    std::uint64_t worldIdHash() const;

private:
    struct AppliedRegionCache {
        glm::vec3 center{0.0f};
        float radiusMeters = 0.0f;
        float cellSizeMeters = 0.0f;
        EarthLodTier tier = EarthLodTier::Global;
    };
    bool regionAlreadyApplied(const EarthRefinementRegion& region) const;
    void rememberRegion(const EarthRefinementRegion& region);
    void sanitizeAncestorFields();

    EarthTerrainParameters parameters_;
    EarthTerrainSdf terrain_;
    EarthLodSettings lodSettings_;
    std::shared_ptr<Octree> ownedOctree_;
    Octree* octree_ = nullptr;
    CelestialBodyState bodyState_;
    EarthLodTier currentTier_ = EarthLodTier::Global;
    bool initialized_ = false;
    bool hasRefinement_ = false;
    EarthRefinementStats lastStats_{};
    std::vector<AppliedRegionCache> appliedRegions_;
};
