#include "src/world/planetary/EarthTerrainOctree.hpp"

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
#include "src/geometry/sdf/core/SDF.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/octree/OctreeAllocator.hpp"
#include "src/geometry/octree/OctreeThreadContext.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/geometry/octree/residency/ChunkStoreManifest.hpp"
#include "src/geometry/sdf/operations/SignedDistanceOperation.hpp"
#include "src/world/planetary/EarthTerrainRegionSdf.hpp"
#include "src/world/planetary/EarthGlobalRepresentation.hpp"

namespace {

constexpr float kEmptyRootSentinel = 1.0e8f;

// Regional refinement replaces sampled SDF corners inside the region with the
// exact Earth field while leaving unsampled corners at their existing
// (positive empty-root sentinel) values. Solid interior cells are preserved so
// regional refinement never fills the inert interior with leaf nodes.
class EarthReplaceSampledOperation final : public SignedDistanceOperation {
public:
    float combine(float existing, float shape) const override {
        return std::isfinite(shape) ? shape : existing;
    }
    bool propagatesFromInfinity() const override { return true; }
    bool preservesSolid() const override { return true; }
    bool preservesEmpty() const override { return false; }
};

// Seeds the Earth root leaf with a finite positive empty field so a clipped
// regional shape can descend through the huge root cube without generating a
// whole-Earth surface octree.
class EarthEmptyRootField final : public SignedDistanceFunction {
public:
    float distance(const glm::vec3&) const override { return kEmptyRootSentinel; }
    ContainmentType check(const BoundingCube&) const override {
        return ContainmentType::Contains;
    }
    bool isContained(const BoundingCube&) const override { return true; }
};

class EarthReplaceAllOperation final : public SignedDistanceOperation {
public:
    float combine(float, float shape) const override { return shape; }
    bool propagatesFromInfinity() const override { return false; }
    bool preservesSolid() const override { return false; }
    bool preservesEmpty() const override { return false; }
};


// Local refined Earth leaves reuse the existing scene terrain material table
// (SceneMaterialTable source indices, same ids LandBrush uses) so the detailed
// local surface keeps the same land/ocean biome colour language as the
// compact global map instead of a single default rock material.
int earthLeafMaterialForDirection(const EarthTerrainSdf& terrain,
                                  const glm::vec3& direction) {
    switch (terrain.classifyDirection(direction)) {
        case EarthSurfaceClass::Beach: return 8;         // Sand_007
        case EarthSurfaceClass::Grassland: return 3;     // Grass_001
        case EarthSurfaceClass::Forest: return 68;       // Ground_Forest_002
        case EarthSurfaceClass::Desert: return 10;       // Sand_002
        case EarthSurfaceClass::MountainRock: return 7;  // Rough_rock_021
        case EarthSurfaceClass::SnowIce: return 9;       // Snow_001
        case EarthSurfaceClass::Plateau: return 15;      // Canyon_Rock_001
        case EarthSurfaceClass::Ocean:
        case EarthSurfaceClass::ShallowWater:
        case EarthSurfaceClass::River:
        case EarthSurfaceClass::Lake:
        default: return 7;                               // submerged rock base
    }
}

bool nodeIntersectsTerrain(const OctreeNode* node) {
    if (node == nullptr || node->getType() != SpaceType::Surface) return false;
    float sdf[8];
    node->copySdf(sdf);
    for (int i = 0; i < 8; ++i) {
        if (!std::isfinite(sdf[i])) continue;
        if (std::fabs(sdf[i]) < kEmptyRootSentinel * 0.25f) return true;
    }
    return false;
}

} // namespace

EarthTerrainOctree::EarthTerrainOctree(const EarthTerrainParameters& parameters,
                                       MemoryBudgetController* memoryBudget)
    : EarthTerrainOctree(parameters, EarthLodSettings{}, memoryBudget) {}

EarthTerrainOctree::EarthTerrainOctree(const EarthTerrainParameters& parameters,
                                       const EarthLodSettings& lodSettings,
                                       MemoryBudgetController* memoryBudget)
    : parameters_(parameters),
      terrain_(parameters),
      lodSettings_(lodSettings),
      ownedOctree_(std::make_shared<Octree>(
          BoundingCube(glm::vec3(-kRootHalfExtentMeters),
                       kRootLengthMeters),
          kChunkCellSizeMeters, memoryBudget)),
      octree_(ownedOctree_.get()),
      bodyState_(CelestialBodyState::earth(glm::dvec3(0.0),
                                           glm::dquat(1.0, 0.0, 0.0, 0.0))) {
    if (!lodSettings_.isValid()) lodSettings_ = EarthLodSettings{};
    std::string error;
    if (!parameters_.isValid(&error)) parameters_ = EarthTerrainParameters{};
}

EarthTerrainOctree::EarthTerrainOctree(const EarthTerrainParameters& parameters,
                                       const EarthLodSettings& lodSettings,
                                       MemoryBudgetController* memoryBudget,
                                       Octree* externalOctree)
    : parameters_(parameters),
      terrain_(parameters),
      lodSettings_(lodSettings),
      octree_(externalOctree),
      bodyState_(CelestialBodyState::earth(glm::dvec3(0.0),
                                           glm::dquat(1.0, 0.0, 0.0, 0.0))) {
    (void)memoryBudget;
    if (!lodSettings_.isValid()) lodSettings_ = EarthLodSettings{};
    std::string error;
    if (!parameters_.isValid(&error)) parameters_ = EarthTerrainParameters{};
}

EarthTerrainOctree::~EarthTerrainOctree() = default;

bool EarthTerrainOctree::initialize(std::string* error) {
    if (initialized_) {
        if (error != nullptr) *error = "Earth octree is already initialized";
        return false;
    }
    if (!octree_ || !octree_->allocator) {
        if (error != nullptr) *error = "Earth octree allocator is unavailable";
        return false;
    }
    octree_->setMin(glm::vec3(-kRootHalfExtentMeters));
    octree_->setLength(kRootLengthMeters);
    octree_->chunkSize = kChunkCellSizeMeters;
    octree_->reset();

    Octree::OctreeNodeDataHandler noop = [](const OctreeNodeData&) {};
    SimpleBrush brush(8, glm::vec3(0.0f, 0.04f, 0.5f));
    TriplanarMappingPainter painter(glm::vec2(1.0f / 512.0f));
    EarthEmptyRootField emptyRoot;
    EarthReplaceAllOperation replaceAll;
    Simplifier simplifier(0.0f);
    octree_->apply(replaceAll, emptyRoot, brush, painter,
                   kRootLengthMeters + 1.0f, simplifier, noop, noop);
    initialized_ = true;
    currentTier_ = EarthLodTier::Global;
    hasRefinement_ = false;
    appliedRegions_.clear();
    lastStats_ = EarthRefinementStats{};
    if (error != nullptr) error->clear();
    return true;
}

EarthLodPlan EarthTerrainOctree::evaluateLodPlan(
    const glm::vec3& cameraEarthLocal) const {
    const glm::dvec3 camera(cameraEarthLocal);
    return EarthRefinementPlanner::evaluateCameraPlan(
        camera, terrain_, lodSettings_, initialized_, currentTier_);
}

std::vector<EarthRefinementRegion> EarthTerrainOctree::planRefinement(
    const EarthRefinementPlanner::Request& request) const {
    return EarthRefinementPlanner::buildRegions(
        request, terrain_, lodSettings_, initialized_, currentTier_);
}

bool EarthTerrainOctree::regionAlreadyApplied(
    const EarthRefinementRegion& region) const {
    for (const AppliedRegionCache& cached : appliedRegions_) {
        if (cached.tier != region.tier) continue;
        if (std::fabs(cached.radiusMeters - region.regionRadiusMeters) >
            region.regionRadiusMeters * 0.01f)
            continue;
        if (std::fabs(cached.cellSizeMeters - region.targetCellSizeMeters) >
            region.targetCellSizeMeters * 0.01f)
            continue;
        const float moveThreshold = std::clamp(
            region.regionRadiusMeters * 0.25f,
            std::max(region.targetCellSizeMeters * 4.0f, 32.0f),
            std::max(region.regionRadiusMeters * 50.0f, 32.0f));
        if (glm::distance(cached.center, region.centerPlanetFixed) <=
            moveThreshold)
            return true;
    }
    return false;
}

void EarthTerrainOctree::rememberRegion(
    const EarthRefinementRegion& region) {
    AppliedRegionCache cache;
    cache.center = region.centerPlanetFixed;
    cache.radiusMeters = region.regionRadiusMeters;
    cache.cellSizeMeters = region.targetCellSizeMeters;
    cache.tier = region.tier;
    appliedRegions_.push_back(cache);
    constexpr std::size_t kMaxCachedRegions = 128;
    if (appliedRegions_.size() > kMaxCachedRegions)
        appliedRegions_.erase(appliedRegions_.begin());
}

bool EarthTerrainOctree::refineRegion(
    const EarthRefinementRegion& region,
    Octree::OctreeNodeDataHandler updateHandler,
    Octree::OctreeNodeDataHandler deleteHandler) {
    if (!initialized_ || !octree_) return false;
    if (!(region.targetCellSizeMeters > 0.0f) ||
        !(region.regionRadiusMeters > 0.0f) ||
        !std::isfinite(region.targetCellSizeMeters) ||
        !std::isfinite(region.regionRadiusMeters))
        return false;
    if (!std::isfinite(region.centerPlanetFixed.x) ||
        !std::isfinite(region.centerPlanetFixed.y) ||
        !std::isfinite(region.centerPlanetFixed.z))
        return false;

    Octree::OctreeNodeDataHandler noopUpdate = [](const OctreeNodeData&) {};
    Octree::OctreeNodeDataHandler noopDelete = [](const OctreeNodeData&) {};
    Octree::OctreeNodeDataHandler& update =
        updateHandler ? updateHandler : noopUpdate;
    Octree::OctreeNodeDataHandler& remove =
        deleteHandler ? deleteHandler : noopDelete;

    EarthTerrainRegionSdf clipped(terrain_, region.centerPlanetFixed,
                                  region.regionRadiusMeters);
    SimpleBrush brush(8, glm::vec3(0.0f, 0.04f, 0.5f));
    TriplanarMappingPainter painter(glm::vec2(1.0f / 512.0f));
    EarthReplaceSampledOperation operation;
    Simplifier simplifier(0.0f);
    octree_->apply(operation, clipped, brush, painter,
                   region.targetCellSizeMeters, simplifier, update, remove);
    // Sparse refinement creates ancestor/path nodes whose corner fields mix
    // the empty sentinel with exact regional samples. Those mixed trilinear
    // fields are not a valid sparse Earth surface for the raymarcher or CPU
    // interpolation; reset every node that has children to a positive
    // sentinel and keep exact sampled fields only on the leaf terrain cells
    // (the hierarchy still descends to those leaves). This eliminates false
    // coarse surfaces and z-fighting outside/inside the refined region.
    sanitizeAncestorFields();
    return true;
}

EarthRefinementStats EarthTerrainOctree::refineForCamera(
    const glm::vec3& cameraEarthLocal,
    Octree::OctreeNodeDataHandler updateHandler,
    Octree::OctreeNodeDataHandler deleteHandler,
    std::span<const glm::vec3> predictedCameraEarthLocal) {
    EarthRefinementStats stats;
    if (!initialized_) {
        stats.tier = currentTier_;
        return stats;
    }
    EarthRefinementPlanner::Request request;
    request.cameraPlanetFixed = glm::dvec3(cameraEarthLocal);
    const glm::dvec3 camDir = glm::length(request.cameraPlanetFixed) > 1.0e-6
        ? glm::normalize(request.cameraPlanetFixed)
        : glm::dvec3(0.0, 0.0, 1.0);
    request.cameraLookDirectionPlanetFixed = -camDir;
    request.predictedCameraPlanetFixed.reserve(predictedCameraEarthLocal.size());
    for (const glm::vec3& p : predictedCameraEarthLocal)
        request.predictedCameraPlanetFixed.push_back(glm::dvec3(p));
    const std::vector<EarthRefinementRegion> regions = planRefinement(request);

    const EarthLodPlan plan = evaluateLodPlan(cameraEarthLocal);
    stats.tier = plan.tier;
    stats.targetCellSizeMeters = plan.targetCellSizeMeters;
    stats.regionRadiusMeters = plan.regionRadiusMeters;
    stats.projectedErrorPixels = plan.projectedErrorPixels;
    stats.regionsRequested = static_cast<int>(regions.size());
    if (!regions.empty()) stats.highestPriority = regions.front().priority;
    stats.nodesBefore = nodeCount();
    stats.surfaceNodesBefore = surfaceNodeCount();
    stats.structureGenerationBefore = structureGeneration();

    if (regions.empty()) {
        currentTier_ = EarthLodTier::Global;
        stats.nodesAfter = stats.nodesBefore;
        stats.surfaceNodesAfter = stats.surfaceNodesBefore;
        stats.structureGenerationAfter = stats.structureGenerationBefore;
        stats.reservedBytesAfter = octree_->memoryStats().reservedBytes;
        lastStats_ = stats;
        return stats;
    }

    for (const EarthRefinementRegion& region : regions) {
        if (regionAlreadyApplied(region)) continue;
        if (refineRegion(region, updateHandler, deleteHandler)) {
            rememberRegion(region);
            ++stats.regionsRefined;
        }
    }
    if (stats.regionsRefined > 0) {
        currentTier_ = plan.refine ? plan.tier : regions.front().tier;
        hasRefinement_ = true;
        stats.refined = true;
    }
    stats.nodesAfter = nodeCount();
    stats.surfaceNodesAfter = surfaceNodeCount();
    stats.structureGenerationAfter = structureGeneration();
    stats.reservedBytesAfter = octree_->memoryStats().reservedBytes;
    lastStats_ = stats;
    return stats;
}

void EarthTerrainOctree::setBodyState(const CelestialBodyState& state) {
    if (!state.isValid()) return;
    if (state.id != PlanetaryBodyId::Earth) return;
    if (std::fabs(state.radiusMeters - kEarthPhysicalRadiusMeters) > 1.0)
        return;
    bodyState_ = state;
}

void EarthTerrainOctree::setOrbitalPosition(
    const glm::dvec3& centreAstronomical) {
    if (!std::isfinite(centreAstronomical.x) ||
        !std::isfinite(centreAstronomical.y) ||
        !std::isfinite(centreAstronomical.z))
        return;
    bodyState_.centreAstronomical = centreAstronomical;
}

void EarthTerrainOctree::setOrientation(
    const glm::dquat& bodyFixedToAstronomical) {
    const double norm = std::sqrt(bodyFixedToAstronomical.w * bodyFixedToAstronomical.w +
                                  bodyFixedToAstronomical.x * bodyFixedToAstronomical.x +
                                  bodyFixedToAstronomical.y * bodyFixedToAstronomical.y +
                                  bodyFixedToAstronomical.z * bodyFixedToAstronomical.z);
    if (!std::isfinite(norm) || norm < 1.0e-9) return;
    bodyState_.bodyFixedToAstronomical = glm::normalize(bodyFixedToAstronomical);
}

PlanetaryRigidTransform EarthTerrainOctree::planetFixedToAstronomical() const {
    return PlanetaryRigidTransform::fromPositionRotation(
        bodyState_.centreAstronomical, bodyState_.bodyFixedToAstronomical);
}

PlanetaryRigidTransform EarthTerrainOctree::astronomicalToPlanetFixed() const {
    return planetFixedToAstronomical().inverse();
}

glm::dvec3 EarthTerrainOctree::astronomicalPointFromPlanetFixed(
    const glm::dvec3& local) const {
    return planetFixedToAstronomical().transformPoint(local);
}

glm::dvec3 EarthTerrainOctree::planetFixedPointFromAstronomical(
    const glm::dvec3& astro) const {
    return astronomicalToPlanetFixed().transformPoint(astro);
}

glm::dquat EarthTerrainOctree::astronomicalOrientationFromPlanetFixed(
    const glm::dquat& local) const {
    return planetFixedToAstronomical().transformOrientation(local);
}

float EarthTerrainOctree::terrainDistanceAt(
    const glm::vec3& planetFixed) const {
    return terrain_.distance(planetFixed);
}

float EarthTerrainOctree::storedSdfAt(
    const glm::vec3& planetFixed) const {
    std::shared_lock<std::shared_mutex> lock(octree_->treeMutex);
    return octree_->getSdfAt(planetFixed);
}

bool EarthTerrainOctree::storedSdfAndGradient(
    const glm::vec3& planetFixed, float& value, glm::vec3& gradient) const {
    std::shared_lock<std::shared_mutex> lock(octree_->treeMutex);
    return octree_->getSdfAndGradient(planetFixed, value, gradient);
}

float EarthTerrainOctree::altitudeAboveSurface(
    const glm::vec3& planetFixed) const {
    const float radius = glm::length(planetFixed);
    if (!std::isfinite(radius)) return 0.0f;
    if (radius < 1.0e-3f) return 0.0f;
    const glm::vec3 dir = planetFixed / radius;
    const float surfaceRadius = terrain_.surfaceRadiusAtDirection(dir);
    return std::max(0.0f, radius - surfaceRadius);
}

glm::vec3 EarthTerrainOctree::surfacePointForDirection(
    const glm::vec3& direction) const {
    return terrain_.surfacePointAtDirection(direction);
}

glm::vec3 EarthTerrainOctree::surfacePointForGeodetic(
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

PlanetaryGeodeticCoordinate EarthTerrainOctree::geodeticForDirection(
    const glm::vec3& direction, double elevation) const {
    const glm::vec3 dir = glm::normalize(direction);
    const double r = static_cast<double>(terrain_.surfaceRadiusAtDirection(dir));
    PlanetaryGeodeticCoordinate coordinate;
    coordinate.latitudeDeg = glm::degrees(std::asin(std::clamp(
        static_cast<double>(dir.y), -1.0, 1.0)));
    coordinate.longitudeDeg = glm::degrees(std::atan2(
        static_cast<double>(dir.z), static_cast<double>(dir.x)));
    coordinate.planetRadiusMeters = kEarthPhysicalRadiusMeters;
    coordinate.elevationMeters = elevation +
        (r - static_cast<double>(kEarthPhysicalRadiusMeters));
    coordinate.normalize();
    return coordinate;
}

std::uint64_t EarthTerrainOctree::nodeCount() const {
    if (!octree_) return 0;
    std::shared_lock<std::shared_mutex> lock(octree_->treeMutex);
    return octree_->memoryStats().nodeLive;
}

std::uint64_t EarthTerrainOctree::surfaceNodeCount() const {
    if (!octree_ || !octree_->root) return 0;
    std::shared_lock<std::shared_mutex> lock(octree_->treeMutex);
    struct Entry {
        OctreeNode* node = nullptr;
        BoundingCube cube{glm::vec3(0.0f), 1.0f};
    };
    std::vector<Entry> stack;
    stack.push_back({octree_->root,
                     BoundingCube(octree_->getMin(), octree_->getLengthX())});
    std::uint64_t count = 0;
    while (!stack.empty()) {
        Entry entry = stack.back();
        stack.pop_back();
        if (!entry.node) continue;
        if (entry.node->getType() == SpaceType::Surface &&
            entry.cube.getLengthX() <= kChunkCellSizeMeters * 1.001f &&
            nodeIntersectsTerrain(entry.node))
            ++count;
        OctreeNode* children[8] = {nullptr, nullptr, nullptr, nullptr,
                                   nullptr, nullptr, nullptr, nullptr};
        entry.node->getChildren(*octree_->allocator, children);
        for (int i = 0; i < 8; ++i) {
            if (children[i] != nullptr)
                stack.push_back({children[i], entry.cube.getChild(i)});
        }
    }
    return count;
}

std::uint64_t EarthTerrainOctree::chunkNodeCount() const {
    if (!octree_ || !octree_->root) return 0;
    std::shared_lock<std::shared_mutex> lock(octree_->treeMutex);
    struct Entry {
        OctreeNode* node = nullptr;
        BoundingCube cube{glm::vec3(0.0f), 1.0f};
    };
    std::vector<Entry> stack;
    stack.push_back({octree_->root,
                     BoundingCube(octree_->getMin(), octree_->getLengthX())});
    std::uint64_t count = 0;
    while (!stack.empty()) {
        Entry entry = stack.back();
        stack.pop_back();
        if (!entry.node) continue;
        if (entry.node->getType() == SpaceType::Surface &&
            entry.cube.getLengthX() <= kChunkCellSizeMeters * 1.001f &&
            nodeIntersectsTerrain(entry.node))
            ++count;
        OctreeNode* children[8] = {nullptr, nullptr, nullptr, nullptr,
                                   nullptr, nullptr, nullptr, nullptr};
        entry.node->getChildren(*octree_->allocator, children);
        for (int i = 0; i < 8; ++i) {
            if (children[i] != nullptr)
                stack.push_back({children[i], entry.cube.getChild(i)});
        }
    }
    return count;
}

OctreeMemoryStats EarthTerrainOctree::memoryStats() const {
    if (!octree_) return {};
    std::shared_lock<std::shared_mutex> lock(octree_->treeMutex);
    return octree_->memoryStats();
}

std::uint64_t EarthTerrainOctree::structureGeneration() const {
    return octree_ ? octree_->structureGeneration() : 0;
}


void EarthTerrainOctree::sanitizeAncestorFields() {
    if (!octree_ || !octree_->root) return;
    std::unique_lock<std::shared_mutex> lock(octree_->treeMutex);
    struct Entry {
        OctreeNode* node = nullptr;
        BoundingCube cube{glm::vec3(0.0f), 1.0f};
    };
    std::vector<Entry> stack;
    stack.push_back({octree_->root,
                     BoundingCube(octree_->getMin(), octree_->getLengthX())});
    while (!stack.empty()) {
        Entry entry = stack.back();
        stack.pop_back();
        if (!entry.node) continue;
        OctreeNode* children[8] = {nullptr, nullptr, nullptr, nullptr,
                                   nullptr, nullptr, nullptr, nullptr};
        bool hasChild = false;
        if (!entry.node->isLeaf())
            entry.node->getChildren(*octree_->allocator, children);
        for (int i = 0; i < 8; ++i) {
            if (children[i] != nullptr) {
                hasChild = true;
                stack.push_back({children[i], entry.cube.getChild(i)});
            }
        }
        if (hasChild) {
            float sentinel[8] = {kEmptyRootSentinel, kEmptyRootSentinel,
                                 kEmptyRootSentinel, kEmptyRootSentinel,
                                 kEmptyRootSentinel, kEmptyRootSentinel,
                                 kEmptyRootSentinel, kEmptyRootSentinel};
            entry.node->setSDF(sentinel);
            entry.node->setType(SpaceType::Surface);
            // Ancestors participate in the raymarcher's hit-time ring/brush
            // blend fallback; give them the same Earth biome material as the
            // leaves below instead of the initial default material.
            const glm::vec3 center = entry.cube.getCenter();
            const float radius = glm::length(center);
            const glm::vec3 direction = radius > 1.0e-6f
                ? center / radius : glm::vec3(0.0f, 0.0f, 1.0f);
            entry.node->setBrush(
                earthLeafMaterialForDirection(terrain_, direction));
            // Neutral HSV pigment (0,0.5,0.5): keep the loaded terrain texture
            // colours instead of the initial simple-brush grey tint.
            entry.node->setHSV(glm::vec3(0.0f, 0.5f, 0.5f));
        } else {
            // A child block with no live children is semantically a leaf; the
            // raymarch table treats non-leaf nodes as hierarchy and would skip
            // its field. Release the empty block so the node is a true leaf.
            if (!entry.node->isLeaf())
                entry.node->clear(*octree_->allocator, nullptr);
            // Leaf cells: either a real refined terrain leaf (exact sampled
            // field, possibly with sentinel corners on the region boundary) or
            // an untouched empty sentinel sibling. Drop the latter from the
            // surface hierarchy (mark Empty) and complete boundary leaves with
            // the exact Earth SDF so every stored leaf is a valid trilinear
            // terrain cell with no sentinel/mixed artefact.
            float sdf[8];
            entry.node->copySdf(sdf);
            bool allSentinel = true;
            bool anySentinel = false;
            for (int i = 0; i < 8; ++i) {
                const bool isSentinel =
                    !std::isfinite(sdf[i]) ||
                    std::fabs(sdf[i] - kEmptyRootSentinel) < 1.0e6f;
                if (!isSentinel) allSentinel = false;
                else anySentinel = true;
            }
            if (allSentinel) {
                entry.node->setType(SpaceType::Empty);
            } else if (anySentinel) {
                // Exact Earth SDF at the 8 cell corners (same convention as
                // Octree::buildShapeSDF corners).
                float exact[8];
                const float len = entry.cube.getLengthX();
                const glm::vec3 cubeMin = entry.cube.getMin();
                for (int i = 0; i < 8; ++i) {
                    const glm::vec3 corner = cubeMin + glm::vec3(
                        (i & 4) ? len : 0.0f, (i & 2) ? len : 0.0f,
                        (i & 1) ? len : 0.0f);
                    exact[i] = terrain_.distance(corner);
                }
                entry.node->setSDF(exact);
                entry.node->setType(SDF::eval(exact));
            }
            if (entry.node->getType() == SpaceType::Surface) {
                const glm::vec3 center = entry.cube.getCenter();
                const float radius = glm::length(center);
                const glm::vec3 direction = radius > 1.0e-6f
                    ? center / radius : glm::vec3(0.0f, 0.0f, 1.0f);
                entry.node->setBrush(
                    earthLeafMaterialForDirection(terrain_, direction));
                entry.node->setHSV(glm::vec3(0.0f, 0.5f, 0.5f));
            }
        }
    }
}

std::vector<EarthRefinementRegion>
EarthTerrainOctree::activeRefinedRegions() const {
    std::vector<EarthRefinementRegion> out;
    const std::size_t take = std::min<std::size_t>(appliedRegions_.size(), 8u);
    const std::size_t start = appliedRegions_.size() - take;
    out.reserve(take);
    for (std::size_t i = start; i < appliedRegions_.size(); ++i) {
        const AppliedRegionCache& c = appliedRegions_[i];
        EarthRefinementRegion region;
        region.tier = c.tier;
        region.centerPlanetFixed = c.center;
        const float len = glm::length(c.center);
        region.direction = len > 1.0e-6f ? c.center / len
                                        : glm::vec3(0.0f, 0.0f, 1.0f);
        region.regionRadiusMeters = c.radiusMeters;
        region.targetCellSizeMeters = c.cellSizeMeters;
        out.push_back(region);
    }
    return out;
}

std::string EarthTerrainOctree::worldId() const {
    EarthGlobalRepresentation global(parameters_);
    return global.worldId();
}

std::uint64_t EarthTerrainOctree::worldIdHash() const {
    EarthGlobalRepresentation global(parameters_);
    return global.worldIdHash();
}
