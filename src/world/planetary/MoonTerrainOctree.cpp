#include "src/world/planetary/MoonTerrainOctree.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <mutex>
#include <shared_mutex>
#include <vector>

#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/sdf/operations/SignedDistanceOperation.hpp"
#include "src/geometry/octree/OctreeAllocator.hpp"
#include "src/geometry/octree/OctreeThreadContext.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/geometry/octree/residency/ChunkStoreManifest.hpp"
#include "src/world/planetary/MoonLodPolicy.hpp"
#include "src/world/planetary/MoonTerrainRegionSdf.hpp"

namespace {

// Refinement replaces sampled SDF corners inside the region with the exact
// lunar field while leaving unsampled (INFINITY) corners at their existing
// interpolated values. Solid interior cells are preserved so the regional
// refinement never fills the inert interior with millions of leaf nodes.
class MoonReplaceSampledOperation final : public SignedDistanceOperation {
public:
    float combine(float existing, float shape) const override {
        return std::isfinite(shape) ? shape : existing;
    }
    bool propagatesFromInfinity() const override { return true; }
    bool preservesSolid() const override { return true; }
    bool preservesEmpty() const override { return false; }
};

float safeNormalizedLength(const glm::vec3& v) {
    return glm::length(v);
}

} // namespace

MoonTerrainOctree::MoonTerrainOctree(const MoonTerrainParameters& parameters,
                                     MemoryBudgetController* memoryBudget)
    : MoonTerrainOctree(parameters, MoonLodSettings{}, memoryBudget) {}

MoonTerrainOctree::MoonTerrainOctree(const MoonTerrainParameters& parameters,
                                     const MoonLodSettings& lodSettings,
                                     MemoryBudgetController* memoryBudget)
    : parameters_(parameters),
      terrain_(parameters),
      lodSettings_(lodSettings),
      ownedOctree_(std::make_shared<Octree>(
          BoundingCube(glm::vec3(-kRootHalfExtentMeters),
                       kRootLengthMeters),
          kChunkCellSizeMeters, memoryBudget)),
      octree_(ownedOctree_.get()),
      bodyState_(CelestialBodyState::moon(glm::dvec3(0.0),
                                          glm::dquat(1.0, 0.0, 0.0, 0.0))) {
    if (!lodSettings_.isValid()) lodSettings_ = MoonLodSettings{};
    std::string error;
    if (!parameters_.isValid(&error)) parameters_ = MoonTerrainParameters{};
}

MoonTerrainOctree::MoonTerrainOctree(const MoonTerrainParameters& parameters,
                                     const MoonLodSettings& lodSettings,
                                     MemoryBudgetController* memoryBudget,
                                     Octree* externalOctree)
    : parameters_(parameters),
      terrain_(parameters),
      lodSettings_(lodSettings),
      octree_(externalOctree),
      bodyState_(CelestialBodyState::moon(glm::dvec3(0.0),
                                          glm::dquat(1.0, 0.0, 0.0, 0.0))) {
    (void)memoryBudget;
    if (!lodSettings_.isValid()) lodSettings_ = MoonLodSettings{};
    std::string error;
    if (!parameters_.isValid(&error)) parameters_ = MoonTerrainParameters{};
}

MoonTerrainOctree::~MoonTerrainOctree() = default;

bool MoonTerrainOctree::initialize(std::string* error) {
    if (initialized_) {
        if (error != nullptr) *error = "Moon octree is already initialized";
        return false;
    }
    if (!octree_ || !octree_->allocator) {
        if (error != nullptr) *error = "Moon octree allocator is unavailable";
        return false;
    }
    // Fixed Moon-local root cube and chunk lattice. Root min/len are exact
    // powers of two so every octant split and chunk-lattice key is exact.
    octree_->setMin(glm::vec3(-kRootHalfExtentMeters));
    octree_->setLength(kRootLengthMeters);
    octree_->chunkSize = kChunkCellSizeMeters;
    octree_->reset();

    Octree::OctreeNodeDataHandler noop = [](const OctreeNodeData&) {};
    SimpleBrush brush(8, glm::vec3(0.0f, 0.04f, 0.5f));
    TriplanarMappingPainter painter(glm::vec2(1.0f / 512.0f));
    MoonReplaceSampledOperation operation;
    Simplifier simplifier(0.0f);
    octree_->apply(operation, terrain_, brush, painter,
                   lodSettings_.globalCellSizeMeters, simplifier, noop, noop);
    initialized_ = true;
    currentTier_ = MoonLodTier::Global;
    hasRefinement_ = false;
    if (error != nullptr) error->clear();
    return true;
}

MoonLodPlan MoonTerrainOctree::evaluateLodPlan(
    const glm::vec3& cameraMoonLocal) const {
    const double altitude = altitudeAboveSurface(cameraMoonLocal);
    return MoonLodPolicy::evaluate(cameraMoonLocal, altitude, lodSettings_,
                                   initialized_, currentTier_);
}

MoonRefinementStats MoonTerrainOctree::refineForCamera(
    const glm::vec3& cameraMoonLocal,
    Octree::OctreeNodeDataHandler updateHandler,
    Octree::OctreeNodeDataHandler deleteHandler) {
    MoonRefinementStats stats;
    if (!initialized_) {
        stats.tier = currentTier_;
        return stats;
    }
    MoonLodPlan plan = evaluateLodPlan(cameraMoonLocal);
    stats.tier = plan.tier;
    stats.targetCellSizeMeters = plan.targetCellSizeMeters;
    stats.regionRadiusMeters = plan.regionRadiusMeters;
    stats.projectedErrorPixels = plan.projectedErrorPixels;
    stats.nodesBefore = nodeCount();
    stats.structureGenerationBefore = octree_->structureGeneration();

    if (plan.tier == MoonLodTier::Global || !plan.refine) {
        currentTier_ = MoonLodTier::Global;
        stats.nodesAfter = stats.nodesBefore;
        stats.structureGenerationAfter = stats.structureGenerationBefore;
        stats.reservedBytesAfter = octree_->memoryStats().reservedBytes;
        return stats;
    }

    const float camLength = safeNormalizedLength(cameraMoonLocal);
    const glm::vec3 dir = (std::isfinite(camLength) && camLength > 1.0e-4f)
                              ? cameraMoonLocal / camLength
                              : glm::vec3(0.0f, 0.0f, 1.0f);
    const glm::vec3 surfacePoint = terrain_.surfacePointAtDirection(dir);
    plan.regionCenter = surfacePoint;

    // Skip redundant work when the same tier/region already covers the
    // camera's current sub-surface point. Region centers move with the camera
    // so a large move refreshes the local patch; a stationary camera is a
    // deterministic no-op.
    const float moveThreshold = std::clamp(
        plan.regionRadiusMeters * 0.25f,
        std::max(plan.targetCellSizeMeters * 4.0f, 32.0f),
        std::max(plan.regionRadiusMeters * 50.0f, 32.0f));
    if (hasRefinement_ && currentTier_ == plan.tier &&
        std::fabs(lastRefinementRadius_ - plan.regionRadiusMeters) <=
            plan.regionRadiusMeters * 0.01f &&
        std::fabs(lastRefinementCellSize_ - plan.targetCellSizeMeters) <=
            plan.targetCellSizeMeters * 0.01f &&
        glm::distance(lastRefinementCenter_, surfacePoint) <= moveThreshold) {
        stats.nodesAfter = stats.nodesBefore;
        stats.structureGenerationAfter = stats.structureGenerationBefore;
        stats.reservedBytesAfter = octree_->memoryStats().reservedBytes;
        return stats;
    }

    Octree::OctreeNodeDataHandler noopUpdate = [](const OctreeNodeData&) {};
    Octree::OctreeNodeDataHandler noopDelete = [](const OctreeNodeData&) {};
    Octree::OctreeNodeDataHandler& update =
        updateHandler ? updateHandler : noopUpdate;
    Octree::OctreeNodeDataHandler& remove =
        deleteHandler ? deleteHandler : noopDelete;

    MoonTerrainRegionSdf region(terrain_, plan.regionCenter,
                                plan.regionRadiusMeters);
    SimpleBrush brush(8, glm::vec3(0.0f, 0.04f, 0.5f));
    TriplanarMappingPainter painter(glm::vec2(1.0f / 512.0f));
    MoonReplaceSampledOperation operation;
    Simplifier simplifier(0.0f);
    octree_->apply(operation, region, brush, painter,
                   plan.targetCellSizeMeters, simplifier, update, remove);

    currentTier_ = plan.tier;
    hasRefinement_ = true;
    lastRefinementCenter_ = surfacePoint;
    lastRefinementRadius_ = plan.regionRadiusMeters;
    lastRefinementCellSize_ = plan.targetCellSizeMeters;
    stats.refined = true;
    stats.nodesAfter = nodeCount();
    stats.structureGenerationAfter = octree_->structureGeneration();
    stats.reservedBytesAfter = octree_->memoryStats().reservedBytes;
    return stats;
}

void MoonTerrainOctree::setBodyState(const CelestialBodyState& state) {
    if (!state.isValid()) return;
    if (state.id != PlanetaryBodyId::Moon) return;
    if (std::fabs(state.radiusMeters - kMoonPhysicalRadiusMeters) > 1.0) return;
    bodyState_ = state;
}

void MoonTerrainOctree::setOrbitalPosition(
    const glm::dvec3& centreAstronomical) {
    if (!std::isfinite(centreAstronomical.x) ||
        !std::isfinite(centreAstronomical.y) ||
        !std::isfinite(centreAstronomical.z))
        return;
    bodyState_.centreAstronomical = centreAstronomical;
}

void MoonTerrainOctree::setOrientation(
    const glm::dquat& bodyFixedToAstronomical) {
    const double norm = std::sqrt(bodyFixedToAstronomical.w * bodyFixedToAstronomical.w +
                                  bodyFixedToAstronomical.x * bodyFixedToAstronomical.x +
                                  bodyFixedToAstronomical.y * bodyFixedToAstronomical.y +
                                  bodyFixedToAstronomical.z * bodyFixedToAstronomical.z);
    if (!std::isfinite(norm) || norm < 1.0e-9) return;
    bodyState_.bodyFixedToAstronomical = glm::normalize(bodyFixedToAstronomical);
}

PlanetaryRigidTransform MoonTerrainOctree::moonFixedToAstronomical() const {
    return PlanetaryRigidTransform::fromPositionRotation(
        bodyState_.centreAstronomical, bodyState_.bodyFixedToAstronomical);
}

PlanetaryRigidTransform MoonTerrainOctree::astronomicalToMoonFixed() const {
    return moonFixedToAstronomical().inverse();
}

glm::dvec3 MoonTerrainOctree::astronomicalPointFromMoonLocal(
    const glm::dvec3& local) const {
    return moonFixedToAstronomical().transformPoint(local);
}

glm::dvec3 MoonTerrainOctree::moonLocalPointFromAstronomical(
    const glm::dvec3& astro) const {
    return astronomicalToMoonFixed().transformPoint(astro);
}

glm::dquat MoonTerrainOctree::astronomicalOrientationFromMoonFixed(
    const glm::dquat& local) const {
    return moonFixedToAstronomical().transformOrientation(local);
}

float MoonTerrainOctree::terrainDistanceAt(const glm::vec3& moonLocal) const {
    return terrain_.distance(moonLocal);
}

float MoonTerrainOctree::storedSdfAt(const glm::vec3& moonLocal) const {
    std::shared_lock<std::shared_mutex> lock(octree_->treeMutex);
    return octree_->getSdfAt(moonLocal);
}

bool MoonTerrainOctree::storedSdfAndGradient(
    const glm::vec3& moonLocal, float& value, glm::vec3& gradient) const {
    std::shared_lock<std::shared_mutex> lock(octree_->treeMutex);
    return octree_->getSdfAndGradient(moonLocal, value, gradient);
}

float MoonTerrainOctree::altitudeAboveSurface(
    const glm::vec3& moonLocal) const {
    const float radius = glm::length(moonLocal);
    if (!std::isfinite(radius)) return 0.0f;
    if (radius < 1.0e-3f) return 0.0f;
    const glm::vec3 dir = moonLocal / radius;
    const float surfaceRadius = terrain_.surfaceRadiusAtDirection(dir);
    return std::max(0.0f, radius - surfaceRadius);
}

glm::vec3 MoonTerrainOctree::surfacePointForDirection(
    const glm::vec3& direction) const {
    return terrain_.surfacePointAtDirection(direction);
}

glm::vec3 MoonTerrainOctree::surfacePointForGeodetic(
    const PlanetaryGeodeticCoordinate& coordinate) const {
    PlanetaryGeodeticCoordinate normalized = coordinate;
    if (!normalized.isValid()) normalized.normalize();
    const glm::dvec3 fixed = normalized.toPlanetFixed();
    const double len = glm::length(fixed);
    if (!std::isfinite(len) || len < 1.0e-6)
        return glm::vec3(0.0f, 0.0f, 0.0f);
    const glm::vec3 dir(static_cast<float>(fixed.x / len),
                        static_cast<float>(fixed.y / len),
                        static_cast<float>(fixed.z / len));
    return terrain_.surfacePointAtDirection(dir);
}

PlanetaryGeodeticCoordinate MoonTerrainOctree::geodeticForDirection(
    const glm::vec3& direction, double elevation) const {
    const glm::vec3 dir = glm::normalize(direction);
    const double r = static_cast<double>(terrain_.surfaceRadiusAtDirection(dir));
    PlanetaryGeodeticCoordinate coordinate;
    coordinate.latitudeDeg = glm::degrees(std::asin(std::clamp(
        static_cast<double>(dir.y), -1.0, 1.0)));
    coordinate.longitudeDeg = glm::degrees(std::atan2(
        static_cast<double>(dir.z), static_cast<double>(dir.x)));
    coordinate.planetRadiusMeters = kMoonPhysicalRadiusMeters;
    coordinate.elevationMeters = elevation +
        (r - static_cast<double>(kMoonPhysicalRadiusMeters));
    coordinate.normalize();
    return coordinate;
}

std::uint64_t MoonTerrainOctree::nodeCount() const {
    if (!octree_) return 0;
    std::shared_lock<std::shared_mutex> lock(octree_->treeMutex);
    return octree_->memoryStats().nodeLive;
}

OctreeMemoryStats MoonTerrainOctree::memoryStats() const {
    if (!octree_) return {};
    std::shared_lock<std::shared_mutex> lock(octree_->treeMutex);
    return octree_->memoryStats();
}

std::uint64_t MoonTerrainOctree::structureGeneration() const {
    return octree_ ? octree_->structureGeneration() : 0;
}

std::string MoonTerrainOctree::worldId() const {
    const MoonTerrainParameters& p = terrain_.parameters();
    std::uint64_t hash = 1469598103934665603ull;
    auto mix = [&](std::uint64_t value) {
        for (int i = 0; i < 8; ++i) {
            hash ^= (value >> (i * 8)) & 0xffull;
            hash *= 1099511628211ull;
        }
    };
    mix(p.seed);
    mix(static_cast<std::uint64_t>(p.largeCraterCount));
    mix(static_cast<std::uint64_t>(p.mediumCraterCount));
    mix(static_cast<std::uint64_t>(p.smallCraterCount));
    mix(static_cast<std::uint64_t>(p.baseRadiusMeters * 1000.0f));
    char buffer[160];
    std::snprintf(buffer, sizeof(buffer),
                  "moon-body:%s:terrain-v1:%llu:%016llx",
                  planetaryBodyIdName(PlanetaryBodyId::Moon),
                  static_cast<unsigned long long>(p.seed),
                  static_cast<unsigned long long>(hash));
    return std::string(buffer);
}

std::uint64_t MoonTerrainOctree::worldIdHash() const {
    return ChunkStoreManifest::hashWorldId(worldId());
}
