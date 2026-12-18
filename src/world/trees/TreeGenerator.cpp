#include "src/world/trees/TreeGenerator.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <random>
#include <utility>
#include <vector>

#include <glm/glm.hpp>
#include <stb/stb_perlin.h>

#include "src/world/trees/TreeGenerationConfig.hpp"

namespace tree {
namespace {

constexpr float kTwoPi = 6.28318530717958647692f;

std::uint64_t splitMix64(std::uint64_t x) {
    x += 0x9e3779b97f4a7c15ull;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    return x ^ (x >> 31);
}

float signedUnit(std::uint64_t seed, std::uint32_t salt) {
    const std::uint64_t h = splitMix64(seed ^ (static_cast<std::uint64_t>(salt) << 32u));
    const std::uint32_t bits = static_cast<std::uint32_t>(h >> 40u);
    return (static_cast<float>(bits) / static_cast<float>(0x7FFFFFu)) - 1.0f;
}

float unitHash(std::uint64_t seed, std::uint32_t salt) {
    return 0.5f + 0.5f * signedUnit(seed, salt);
}

float hashVec(const glm::vec3& p, std::uint32_t salt) {
    const std::uint64_t a = std::bit_cast<std::uint32_t>(p.x);
    const std::uint64_t b = std::bit_cast<std::uint32_t>(p.y);
    const std::uint64_t c = std::bit_cast<std::uint32_t>(p.z);
    return unitHash(a ^ (b << 21u) ^ (c << 42u), salt);
}

glm::vec3 normalizeOr(const glm::vec3& v, const glm::vec3& fallback) {
    const float len2 = glm::dot(v, v);
    if (!(len2 > 1.0e-12f) || !std::isfinite(len2)) return fallback;
    return v / std::sqrt(len2);
}

bool finiteVec3(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

glm::vec3 rotateAroundAxis(const glm::vec3& v, const glm::vec3& axis,
                           float angle) {
    const float c = std::cos(angle);
    const float s = std::sin(angle);
    return v * c + glm::cross(axis, v) * s +
           axis * (glm::dot(axis, v) * (1.0f - c));
}

bool legacyFoliage(const TreeParameters& p) {
    const FoliageParameters& f = p.foliage;
    return f.architecture == FoliageArchitecture::Broadleaf &&
           f.distribution == FoliageDistributionMode::Terminal &&
           f.droop == 0.0f && f.seasonalDrop == 0.0f &&
           f.autumnMix == 0.0f && p.foliageVariation <= 0.0f;
}

float architectureLengthFactor(FoliageArchitecture a) {
    switch (a) {
        case FoliageArchitecture::Needles: return 1.50f;
        case FoliageArchitecture::Scale: return 0.72f;
        case FoliageArchitecture::NarrowLeaves: return 1.45f;
        case FoliageArchitecture::Compound: return 0.72f;
        case FoliageArchitecture::Broadleaf:
        default: return 1.0f;
    }
}

float architectureWidthFactor(FoliageArchitecture a) {
    switch (a) {
        case FoliageArchitecture::Needles: return 0.50f;
        case FoliageArchitecture::Scale: return 0.78f;
        case FoliageArchitecture::NarrowLeaves: return 0.65f;
        case FoliageArchitecture::Compound: return 0.72f;
        case FoliageArchitecture::Broadleaf:
        default: return 1.0f;
    }
}

float architectureThicknessFactor(FoliageArchitecture a) {
    switch (a) {
        case FoliageArchitecture::Needles: return 0.55f;
        case FoliageArchitecture::Scale: return 0.62f;
        case FoliageArchitecture::NarrowLeaves: return 0.50f;
        case FoliageArchitecture::Compound: return 0.65f;
        case FoliageArchitecture::Broadleaf:
        default: return 1.0f;
    }
}

} // namespace

bool TreeGenerator::legacyGrowth(const TreeParameters& p) const {
    const BranchingProfile& b = p.branching;
    const TreeGrowthParameters& g = p.growth;
    return g.strategy == TreeGrowthStrategy::SpaceColonization &&
           !p.environment.enabled &&
           g.attractorWeight == 1.0f &&
           g.directionalWeight == 0.0f &&
           g.speciesDirectionWeight == 0.0f &&
           g.gravity == 0.0f &&
           g.phototropism == 0.0f &&
           g.competitionWeight == 0.0f &&
           g.environmentalSensitivity == 0.0f &&
           b.maxBranchOrder == 0 &&
           b.branchingFrequency == 1.0f &&
           b.branchAngleDeg == 45.0f &&
           b.branchAngleVariationDeg == 0.0f &&
           b.branchCurvature == 0.0f &&
           b.branchLengthScale == 1.0f &&
           b.branchLengthVariation == 0.0f &&
           b.apicalDominance == 0.0f &&
           b.lateralBranching == 1.0f &&
           b.orderDistributionBias == 0.0f &&
           b.splitProbability == 0.0f &&
           p.trunkCurvature == 0.10f &&
           p.trunkAsymmetry == 0.0f &&
           p.trunkIrregularity == 1.0f &&
           p.branchVariation == 0.0f &&
           p.crownVariation == 0.0f &&
           p.individualVariation == 0.0f &&
           p.foliageVariation == 0.0f;
}

TreeGenerator::Stats TreeGenerator::generate() {
    const auto start = std::chrono::steady_clock::now();
    const bool wasCapped = false;
    (void)wasCapped;
    nodes.clear();
    foliage.clear();
    childCount_.clear();
    growthOrder_.clear();
    nodePositions_.clear();
    spatialGrid_.clear();
    directions_.clear();
    counts_.clear();
    newNodes_.clear();
    capped_ = false;

    TreeParameters active = params;
    if (active.generationLod != TreeGenerationLod::Full) {
        const TreeGenerationLodSettings lod =
            treeGenerationLodSettings(active.generationLod);
        active.attractorCount = std::max(1, static_cast<int>(std::lround(
            static_cast<float>(active.attractorCount) * lod.attractorScale)));
        active.maxIterations = std::max(1, static_cast<int>(std::lround(
            static_cast<float>(active.maxIterations) * lod.iterationScale)));
        active.segmentLength = std::max(0.005f,
            active.segmentLength * lod.segmentLengthScale);
        active.foliage.maxClusters = std::max(1, static_cast<int>(std::lround(
            static_cast<float>(active.foliage.maxClusters) *
            lod.foliageClusterScale)));
        if (active.branching.maxBranchOrder <= 0) {
            active.branching.maxBranchOrder = lod.maxBranchOrder;
        } else if (lod.maxBranchOrder > 0) {
            active.branching.maxBranchOrder =
                std::min(active.branching.maxBranchOrder, lod.maxBranchOrder);
        }
    }

    if (field.points.empty()) {
        field.populate(active, static_cast<unsigned>(active.seed));
    }
    fieldStats_ = field.lastStats;

    if (needsSpatialGrid(active)) initSpatialGrid(active);
    buildTrunk(active);
    cacheInitialNearest(active);

    int iterations = 0;
    while (iterations < active.maxIterations) {
        if (active.maxNodes > 0 &&
            nodes.size() >= static_cast<size_t>(active.maxNodes)) {
            capped_ = true;
            break;
        }
        if (!iterate(active, iterations)) break;
        ++iterations;
        if (field.aliveCount() == 0) break;
    }

    assignBranchOrders(active);
    pruneToMaxOrder(active);
    assignRadii(active);
    placeFoliage(active);

    Stats stats;
    stats.nodes = static_cast<int>(nodes.size());
    stats.segments = std::max(0, stats.nodes - 1);
    stats.attractors = static_cast<int>(field.size());
    stats.acceptedAttractors = fieldStats_.accepted > 0
                                   ? fieldStats_.accepted
                                   : static_cast<int>(field.size());
    stats.aliveAttractors = static_cast<int>(field.aliveCount());
    stats.consumedAttractors = std::max(
        0, static_cast<int>(field.size()) - stats.aliveAttractors);
    stats.iterations = iterations;
    stats.foliageClusters = static_cast<int>(foliage.size());
    stats.capped = capped_;
    stats.generationMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - start).count();
    stats.geometryMemoryBytes =
        nodes.size() * sizeof(TreeNode) +
        foliage.size() * sizeof(FoliageCluster) +
        field.size() * sizeof(Attractor);
    for (const TreeNode& n : nodes) {
        stats.maxDepth = std::max(stats.maxDepth, n.depth);
        stats.maxBranchOrder = std::max(stats.maxBranchOrder, n.branchOrder);
    }
    return stats;
}

void TreeGenerator::buildTrunk(const TreeParameters& active) {
    float trunkHeight = active.trunkInitialHeight > 0.0f
        ? std::max(active.segmentLength, active.trunkInitialHeight)
        : std::max(active.segmentLength,
                   active.crownCenterY - active.crownRadiusY * 0.9f);
    if (active.trunkBranchingHeight > 0.0f) {
        trunkHeight = std::max(trunkHeight, active.trunkBranchingHeight);
    }
    const float step = std::max(active.segmentLength, 1.0e-4f);
    const int steps = std::max(1, static_cast<int>(std::ceil(trunkHeight / step)));

    appendNode(active, glm::vec3(0.0f), active.rootRadius, -1, 0, 0, 0);
    const float phase = static_cast<float>(active.seed) * 0.017f;
    const bool legacyTrunk = active.trunkCurvature == 0.10f &&
                             active.trunkAsymmetry == 0.0f &&
                             active.trunkIrregularity == 1.0f &&
                             active.individualVariation <= 0.0f &&
                             active.branchVariation <= 0.0f;
    glm::vec3 pos(0.0f);
    for (int i = 1; i <= steps; ++i) {
        const float fi = static_cast<float>(i);
        float wobbleX;
        float wobbleZ;
        if (legacyTrunk) {
            wobbleX = 0.10f * std::sin(fi * 0.55f + phase);
            wobbleZ = 0.10f * std::cos(fi * 0.43f + phase * 1.7f);
        } else {
            const float irr = std::max(active.trunkIrregularity, 0.05f);
            const float lean = active.trunkAsymmetry * (fi / static_cast<float>(steps));
            const float variation = active.individualVariation + active.branchVariation;
            const float vx = variation > 0.0f
                ? 0.10f * variation * signedUnit(
                      static_cast<std::uint64_t>(static_cast<std::uint32_t>(active.seed)) +
                          0x7711ull,
                      static_cast<std::uint32_t>(i) * 197u + 11u)
                : 0.0f;
            const float vz = variation > 0.0f
                ? 0.10f * variation * signedUnit(
                      static_cast<std::uint64_t>(static_cast<std::uint32_t>(active.seed)) +
                          0x9922ull,
                      static_cast<std::uint32_t>(i) * 211u + 29u)
                : 0.0f;
            wobbleX = active.trunkCurvature * std::sin(fi * 0.55f * irr + phase) +
                      lean + vx;
            wobbleZ = active.trunkCurvature * std::cos(fi * 0.43f * irr + phase * 1.7f) -
                      0.35f * lean + vz;
        }
        const glm::vec3 dir = normalizeOr(glm::vec3(wobbleX, 1.0f, wobbleZ),
                                          glm::vec3(0.0f, 1.0f, 0.0f));
        pos += dir * active.segmentLength;
        const int parent = static_cast<int>(nodes.size()) - 1;
        if (appendNode(active, pos, active.rootRadius, parent, i, 0, 0) < 0) break;
    }
}

void TreeGenerator::cacheInitialNearest(const TreeParameters&) {
    for (Attractor& a : field.points) {
        float best = std::numeric_limits<float>::max();
        int bestIndex = 0;
        for (size_t i = 0; i < nodes.size(); ++i) {
            const glm::vec3 d = a.position - nodes[i].position;
            const float d2 = glm::dot(d, d);
            if (d2 < best) {
                best = d2;
                bestIndex = static_cast<int>(i);
            }
        }
        a.nearest = bestIndex;
    }
}

bool TreeGenerator::needsSpatialGrid(const TreeParameters& active) const {
    if (active.environment.enabled) return true;
    switch (active.growth.strategy) {
        case TreeGrowthStrategy::Competition:
        case TreeGrowthStrategy::Phototropic:
            return true;
        case TreeGrowthStrategy::Hybrid:
            return active.growth.competitionWeight != 0.0f ||
                   active.growth.phototropism != 0.0f ||
                   active.growth.environmentalSensitivity != 0.0f;
        default:
            return false;
    }
}

void TreeGenerator::initSpatialGrid(const TreeParameters& active) {
    const glm::vec3 c = AttractorField::crownCenter(active);
    const float rxz = std::max(active.crownRadiusXZ, 0.5f);
    const float ry = std::max(active.crownRadiusY, 0.5f);
    glm::vec3 lo = c - glm::vec3(rxz * 2.0f, ry * 2.0f, rxz * 2.0f);
    glm::vec3 hi = c + glm::vec3(rxz * 2.0f, ry * 2.0f, rxz * 2.0f);
    lo.y = std::min(lo.y, -0.25f);
    hi.y = std::max(hi.y, c.y + ry * 1.5f);
    const float cell = std::max(0.03f,
        std::min(active.influenceRadius * 0.5f,
                 std::max(std::min(rxz, ry) * 0.5f, 0.05f)));
    spatialGrid_.reset(lo, hi, cell);
}

int TreeGenerator::appendNode(const TreeParameters& active,
                              const glm::vec3& position, float radius,
                              int parent, int depth, int branchOrder,
                              int provisionalOrder) {
    if (active.maxNodes > 0 &&
        nodes.size() >= static_cast<size_t>(active.maxNodes)) {
        capped_ = true;
        return -1;
    }
    if (!finiteVec3(position) || !std::isfinite(radius)) return -1;
    const int index = static_cast<int>(nodes.size());
    nodes.emplace_back(position, std::max(radius, 1.0e-5f), parent, depth,
                       branchOrder);
    childCount_.push_back(0);
    growthOrder_.push_back(provisionalOrder);
    nodePositions_.push_back(position);
    if (parent >= 0 && static_cast<size_t>(parent) < childCount_.size()) {
        ++childCount_[static_cast<size_t>(parent)];
    }
    if (spatialGrid_.valid()) {
        spatialGrid_.insert(static_cast<std::uint32_t>(index), position);
    }
    return index;
}

void TreeGenerator::rebuildChildCount() {
    childCount_.assign(nodes.size(), 0);
    for (size_t i = 1; i < nodes.size(); ++i) {
        const int parent = nodes[i].parent;
        if (parent >= 0 && static_cast<size_t>(parent) < childCount_.size()) {
            ++childCount_[static_cast<size_t>(parent)];
        }
    }
}

float TreeGenerator::localDensityAt(const glm::vec3& p, float radius,
                                    int exclude) const {
    if (!spatialGrid_.valid() || !(radius > 0.0f)) return 0.0f;
    float sum = 0.0f;
    spatialGrid_.forEachNear(p, radius, [&](std::uint32_t index) {
        if (static_cast<int>(index) == exclude ||
            index >= nodePositions_.size()) {
            return;
        }
        const float d = glm::length(nodePositions_[index] - p);
        if (d < radius) sum += 1.0f - d / radius;
    });
    return sum;
}

glm::vec3 TreeGenerator::competitionDirection(const TreeParameters& active,
                                              int nodeIndex,
                                              const glm::vec3& p) const {
    glm::vec3 repulsion(0.0f);
    if (spatialGrid_.valid()) {
        const float radius = std::max(active.influenceRadius, 0.05f);
        const float r2 = radius * radius;
        spatialGrid_.forEachNear(p, radius, [&](std::uint32_t index) {
            if (static_cast<int>(index) == nodeIndex ||
                index >= nodePositions_.size()) {
                return;
            }
            const glm::vec3 d = p - nodePositions_[index];
            const float d2 = glm::dot(d, d);
            if (d2 > 1.0e-8f && d2 < r2) {
                const float len = std::sqrt(d2);
                repulsion += (d / len) * (1.0f - len / radius);
            }
        });
    }
    const float metric = AttractorField::crownSurfaceMetric(active, p);
    if (metric > 0.92f) {
        const glm::vec3 center = AttractorField::crownCenter(active);
        repulsion += normalizeOr(center - p, glm::vec3(0.0f, -1.0f, 0.0f)) *
                     ((metric - 0.92f) * 2.5f);
    }
    if (active.environment.enabled) {
        const float space = std::clamp(active.environment.availableSpace,
                                       0.0f, 4.0f);
        if (space < 1.0f) {
            const glm::vec3 center = AttractorField::crownCenter(active);
            repulsion += normalizeOr(center - p, glm::vec3(0.0f, -1.0f, 0.0f)) *
                         (1.0f - space) * 0.8f;
        }
    }
    return normalizeOr(repulsion, glm::vec3(0.0f));
}

glm::vec3 TreeGenerator::growthDirection(const TreeParameters& active,
                                         int nodeIndex, int iteration,
                                         const glm::vec3& attractorDir) {
    (void)iteration;
    const TreeGrowthParameters& g = active.growth;
    const glm::vec3 p = nodes[static_cast<size_t>(nodeIndex)].position;
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 parentDir = [&]() {
        const int parent = nodes[static_cast<size_t>(nodeIndex)].parent;
        if (parent >= 0 && static_cast<size_t>(parent) < nodes.size()) {
            return normalizeOr(p - nodes[static_cast<size_t>(parent)].position, up);
        }
        return up;
    }();

    float attractorW = 0.0f;
    float directionalW = 0.0f;
    float speciesW = 0.0f;
    float gravityW = 0.0f;
    float photoW = 0.0f;
    float competitionW = 0.0f;
    switch (g.strategy) {
        case TreeGrowthStrategy::SpaceColonization:
            attractorW = 1.0f;
            break;
        case TreeGrowthStrategy::Directional:
            attractorW = std::max(g.attractorWeight, 0.0f) * 0.6f;
            directionalW = g.directionalWeight != 0.0f ? g.directionalWeight : 1.0f;
            speciesW = g.speciesDirectionWeight;
            break;
        case TreeGrowthStrategy::Gravitropic:
            attractorW = std::max(g.attractorWeight, 0.0f);
            gravityW = g.gravity != 0.0f ? g.gravity : 0.30f;
            break;
        case TreeGrowthStrategy::Phototropic:
            attractorW = std::max(g.attractorWeight, 0.0f);
            photoW = g.phototropism != 0.0f ? g.phototropism : 0.60f;
            break;
        case TreeGrowthStrategy::Competition:
            attractorW = std::max(g.attractorWeight, 0.0f);
            competitionW = g.competitionWeight != 0.0f
                               ? g.competitionWeight : 0.60f;
            break;
        case TreeGrowthStrategy::Hybrid:
            attractorW = g.attractorWeight;
            directionalW = g.directionalWeight;
            speciesW = g.speciesDirectionWeight;
            gravityW = g.gravity;
            photoW = g.phototropism;
            competitionW = g.competitionWeight;
            break;
        default:
            break;
    }

    float envScale = 1.0f;
    if (active.environment.enabled && g.environmentalSensitivity > 0.0f) {
        const float vigor = active.environment.sampleVigor(p);
        envScale = std::clamp(1.0f + g.environmentalSensitivity *
                                         (vigor - 0.5f), 0.25f, 2.25f);
    }

    glm::vec3 sum = attractorDir * std::max(attractorW, 0.0f);
    const glm::vec3 direction = normalizeOr(g.direction, up);
    sum += direction * (directionalW * envScale);
    if (speciesW != 0.0f) {
        sum += normalizeOr(g.speciesDirection, up) * (speciesW * envScale);
    }
    if (gravityW != 0.0f) {
        sum += glm::vec3(0.0f, -1.0f, 0.0f) * (gravityW * envScale);
    }
    if (photoW != 0.0f) {
        TreeGrowthEnvironment fallback;
        fallback.enabled = true;
        fallback.lightSeed = static_cast<float>(active.seed % 1009) * 0.1f;
        const TreeGrowthEnvironment& env = active.environment.enabled
            ? active.environment : fallback;
        const glm::vec3 light = env.sampleLight(p);
        if (glm::dot(light, light) > 1.0e-12f) {
            const float density = localDensityAt(p,
                std::max(active.influenceRadius, 0.05f), nodeIndex);
            const float exposure = 1.0f / (1.0f + 0.35f * density);
            sum += normalizeOr(light, up) * (photoW * envScale * exposure);
        }
    }
    if (competitionW != 0.0f) {
        sum += competitionDirection(active, nodeIndex, p) *
               (competitionW * envScale);
    }
    if (active.environment.enabled && active.environment.windIntensity > 0.0f) {
        const glm::vec3 wind = active.environment.sampleWind(p);
        sum += wind * (g.environmentalSensitivity * 0.25f);
    }
    sum += up * active.upwardBias;

    if (glm::dot(sum, sum) <= 1.0e-12f || !finiteVec3(sum)) {
        sum = attractorDir * 0.5f + up * active.upwardBias;
    }
    if (glm::dot(sum, sum) <= 1.0e-12f || !finiteVec3(sum)) {
        sum = parentDir;
    }
    return normalizeOr(sum, up);
}

bool TreeGenerator::allowLateralGrowth(const TreeParameters& active,
                                       int nodeIndex, int iteration) const {
    if (childCount_[static_cast<size_t>(nodeIndex)] == 0) return true;
    const float frequency = std::clamp(active.branching.branchingFrequency,
                                       0.0f, 1.0f);
    if (frequency >= 1.0f) return true;
    if (frequency <= 0.0f) return false;
    const float u = unitHash(static_cast<std::uint64_t>(active.seed) + 0x51ed270bull,
                             static_cast<std::uint32_t>(nodeIndex) * 977u +
                                 static_cast<std::uint32_t>(iteration) * 131u);
    return u <= frequency;
}

bool TreeGenerator::applyBranching(const TreeParameters& active,
                                   int nodeIndex, int iteration, bool lateral,
                                   glm::vec3& dir, float& length) const {
    const BranchingProfile& b = active.branching;
    const TreeNode& node = nodes[static_cast<size_t>(nodeIndex)];
    const int parent = node.parent;
    glm::vec3 parentDir = dir;
    if (parent >= 0 && static_cast<size_t>(parent) < nodes.size()) {
        parentDir = normalizeOr(node.position -
                                nodes[static_cast<size_t>(parent)].position, dir);
    }
    const std::uint32_t salt = static_cast<std::uint32_t>(nodeIndex) * 977u +
                               static_cast<std::uint32_t>(iteration) * 131u + 17u;
    const std::uint64_t seed = static_cast<std::uint64_t>(
        static_cast<std::uint32_t>(active.seed));

    if (lateral && (b.branchAngleDeg != 45.0f ||
                    b.branchAngleVariationDeg > 0.0f)) {
        const float targetDeg = std::clamp(
            b.branchAngleDeg + b.branchAngleVariationDeg *
                                   signedUnit(seed, salt + 1u), 5.0f, 88.0f);
        const float target = targetDeg * (3.14159265359f / 180.0f);
        const float cur = std::acos(std::clamp(glm::dot(parentDir, dir),
                                               -1.0f, 1.0f));
        glm::vec3 axis = glm::cross(parentDir, dir);
        float axisLen2 = glm::dot(axis, axis);
        if (axisLen2 > 1.0e-8f) {
            axis /= std::sqrt(axisLen2);
            dir = rotateAroundAxis(dir, axis, target - cur);
        } else {
            const glm::vec3 ref = std::abs(parentDir.y) > 0.9f
                                      ? glm::vec3(1.0f, 0.0f, 0.0f)
                                      : glm::vec3(0.0f, 1.0f, 0.0f);
            axis = normalizeOr(glm::cross(parentDir, ref), glm::vec3(1.0f, 0.0f, 0.0f));
            dir = rotateAroundAxis(parentDir, axis, target);
        }
    }
    if (b.branchCurvature != 0.0f) {
        const float angle = b.branchCurvature *
                            signedUnit(seed, salt + 2u) * 0.45f;
        const glm::vec3 ref = std::abs(dir.y) > 0.9f
                                  ? glm::vec3(1.0f, 0.0f, 0.0f)
                                  : glm::vec3(0.0f, 1.0f, 0.0f);
        glm::vec3 axis = glm::cross(dir, ref);
        const float axisLen2 = glm::dot(axis, axis);
        if (axisLen2 > 1.0e-8f) {
            axis /= std::sqrt(axisLen2);
            dir = rotateAroundAxis(dir, axis, angle);
        }
    }
    if (active.branchVariation > 0.0f) {
        const float wobble = signedUnit(seed, salt + 4u) * 0.35f *
                             std::clamp(active.branchVariation, 0.0f, 1.0f);
        const glm::vec3 ref = std::abs(dir.y) > 0.9f
                                  ? glm::vec3(1.0f, 0.0f, 0.0f)
                                  : glm::vec3(0.0f, 1.0f, 0.0f);
        const glm::vec3 axis = normalizeOr(glm::cross(dir, ref),
                                           glm::vec3(1.0f, 0.0f, 0.0f));
        dir = rotateAroundAxis(dir, axis, wobble);
    }
    if (lateral && b.apicalDominance > 0.0f) {
        length *= std::clamp(1.0f - 0.35f * std::clamp(b.apicalDominance,
                                                       0.0f, 1.0f),
                             0.30f, 1.0f);
    }
    if (b.branchLengthScale != 1.0f) {
        length *= std::clamp(b.branchLengthScale, 0.05f, 4.0f);
    }
    if (b.branchLengthVariation > 0.0f) {
        length *= 1.0f + 0.5f * b.branchLengthVariation *
                             signedUnit(seed, salt + 3u);
    }
    if (lateral && b.lateralBranching != 1.0f) {
        length *= std::clamp(b.lateralBranching, 0.2f, 2.0f);
    }
    dir = normalizeOr(dir, parentDir);
    return finiteVec3(dir) && std::isfinite(length) && length > 0.0f;
}

bool TreeGenerator::iterate(const TreeParameters& active, int iteration) {
    const size_t oldCount = nodes.size();
    if (oldCount == 0 || field.aliveCount() == 0) return false;

    directions_.assign(oldCount, glm::vec3(0.0f));
    counts_.assign(oldCount, 0);

    const float influence2 = active.influenceRadius * active.influenceRadius;
    for (const Attractor& a : field.points) {
        if (!a.alive) continue;
        if (a.nearest < 0 || static_cast<size_t>(a.nearest) >= oldCount) continue;
        const glm::vec3 d = a.position - nodes[static_cast<size_t>(a.nearest)].position;
        const float d2 = glm::dot(d, d);
        if (d2 <= influence2) {
            if (d2 > 1e-12f) {
                directions_[static_cast<size_t>(a.nearest)] += d / std::sqrt(d2);
            }
            ++counts_[static_cast<size_t>(a.nearest)];
        }
    }

    const bool legacy = legacyGrowth(active);
    newNodes_.clear();
    for (size_t i = 0; i < oldCount; ++i) {
        if (counts_[i] == 0) continue;
        const float len2 = glm::dot(directions_[i], directions_[i]);
        if (len2 <= 1e-12f) continue;
        glm::vec3 dir = directions_[i] / std::sqrt(len2);
        if (legacy) {
            dir = normalizeOr(dir + glm::vec3(0.0f, active.upwardBias, 0.0f), dir);
        } else {
            dir = growthDirection(active, static_cast<int>(i), iteration, dir);
        }

        const bool lateral = childCount_[i] > 0;
        if (!legacy) {
            if (!allowLateralGrowth(active, static_cast<int>(i), iteration))
                continue;
            const int parentOrder = growthOrder_[i];
            const int nextOrder = parentOrder + (lateral ? 1 : 0);
            if (active.branching.maxBranchOrder > 0 &&
                nextOrder > active.branching.maxBranchOrder) {
                continue;
            }
        }
        float length = active.segmentLength;
        if (!legacy) {
            if (!applyBranching(active, static_cast<int>(i), iteration,
                                lateral, dir, length)) {
                continue;
            }
        }
        const glm::vec3 pos = nodes[i].position + dir * length;
        if (!finiteVec3(pos)) continue;
        const int provisionalOrder = legacy ? 0 : growthOrder_[i] + (lateral ? 1 : 0);
        const int index = appendNode(active, pos, active.rootRadius,
                                     static_cast<int>(i), nodes[i].depth + 1, 0,
                                     provisionalOrder);
        if (index < 0) break;
        newNodes_.push_back(index);

        // Optional explicit split bud (off by default).
        if (!legacy && active.branching.splitProbability > 0.0f) {
            const float u = unitHash(static_cast<std::uint64_t>(active.seed) +
                                         0x9e3779b97f4a7c15ull,
                                     static_cast<std::uint32_t>(i) * 313u +
                                         static_cast<std::uint32_t>(iteration) * 71u);
            const int splitOrder = provisionalOrder + 1;
            if (u < active.branching.splitProbability &&
                (active.branching.maxBranchOrder <= 0 ||
                 splitOrder <= active.branching.maxBranchOrder)) {
                const glm::vec3 ref = std::abs(dir.y) > 0.9f
                                          ? glm::vec3(1.0f, 0.0f, 0.0f)
                                          : glm::vec3(0.0f, 1.0f, 0.0f);
                const glm::vec3 axis = normalizeOr(glm::cross(dir, ref),
                                                   glm::vec3(1.0f, 0.0f, 0.0f));
                const float angle = std::clamp(active.branching.branchAngleDeg,
                                               10.0f, 80.0f) *
                                    (3.14159265359f / 180.0f) * 0.65f;
                glm::vec3 splitDir = rotateAroundAxis(dir, axis, angle);
                splitDir = normalizeOr(splitDir, dir);
                const glm::vec3 splitPos = nodes[i].position + splitDir * length * 0.85f;
                const int splitIndex = appendNode(active, splitPos, active.rootRadius,
                                                  static_cast<int>(i),
                                                  nodes[i].depth + 1, 0, splitOrder);
                if (splitIndex >= 0) newNodes_.push_back(splitIndex);
            }
        }
    }
    if (newNodes_.empty()) return false;

    updateNearest();
    killAttractors(active);
    return true;
}

void TreeGenerator::updateNearest() {
    for (Attractor& a : field.points) {
        if (!a.alive) continue;
        if (a.nearest < 0) {
            a.nearest = newNodes_.front();
            continue;
        }
        const glm::vec3 current = a.position - nodes[static_cast<size_t>(a.nearest)].position;
        float best = glm::dot(current, current);
        for (int index : newNodes_) {
            const glm::vec3 d = a.position - nodes[static_cast<size_t>(index)].position;
            const float d2 = glm::dot(d, d);
            if (d2 < best) {
                best = d2;
                a.nearest = index;
            }
        }
    }
}

void TreeGenerator::killAttractors(const TreeParameters& active) {
    auto distanceToSegment = [](const glm::vec3& p, const glm::vec3& a,
                                const glm::vec3& b) {
        const glm::vec3 ab = b - a;
        const float len2 = glm::dot(ab, ab);
        if (len2 <= 1e-12f) return glm::length(p - a);
        const float t = glm::clamp(glm::dot(p - a, ab) / len2, 0.0f, 1.0f);
        return glm::length(p - (a + ab * t));
    };
    for (Attractor& a : field.points) {
        if (!a.alive) continue;
        for (int index : newNodes_) {
            const TreeNode& child = nodes[static_cast<size_t>(index)];
            const TreeNode& parent = nodes[static_cast<size_t>(child.parent)];
            if (distanceToSegment(a.position, parent.position, child.position) <=
                active.killRadius) {
                a.alive = false;
                break;
            }
        }
    }
}

void TreeGenerator::assignBranchOrders(const TreeParameters&) {
    if (nodes.empty()) return;
    nodes[0].branchOrder = 0;
    for (size_t i = 1; i < nodes.size(); ++i) {
        const int parent = nodes[i].parent;
        if (parent < 0 || static_cast<size_t>(parent) >= i) continue;
        nodes[i].branchOrder = nodes[static_cast<size_t>(parent)].branchOrder +
            (static_cast<size_t>(parent) < childCount_.size() &&
                     childCount_[static_cast<size_t>(parent)] > 1
                 ? 1 : 0);
    }
}

void TreeGenerator::pruneToMaxOrder(const TreeParameters& active) {
    const int maxOrder = active.branching.maxBranchOrder;
    if (maxOrder <= 0 || nodes.empty()) return;
    std::vector<int> remap(nodes.size(), -1);
    std::vector<TreeNode> kept;
    kept.reserve(nodes.size());
    for (size_t i = 0; i < nodes.size(); ++i) {
        const TreeNode& src = nodes[i];
        if (i > 0) {
            if (src.parent < 0 || static_cast<size_t>(src.parent) >= i) continue;
            if (remap[static_cast<size_t>(src.parent)] < 0) continue;
            if (src.branchOrder > maxOrder) continue;
        }
        TreeNode copy = src;
        if (copy.parent >= 0) {
            copy.parent = remap[static_cast<size_t>(copy.parent)];
            if (copy.parent < 0) continue;
        }
        remap[i] = static_cast<int>(kept.size());
        kept.push_back(copy);
    }
    nodes = std::move(kept);
    growthOrder_.assign(nodes.size(), 0);
    rebuildChildCount();
    assignBranchOrders(active);
    // A fork at the last kept generation can push an order past the cap in the
    // recomputation; trim once more if necessary with a deterministic filter.
    bool needsTrim = false;
    for (const TreeNode& n : nodes)
        if (n.branchOrder > maxOrder) needsTrim = true;
    if (needsTrim) {
        std::vector<int> remap2(nodes.size(), -1);
        std::vector<TreeNode> kept2;
        kept2.reserve(nodes.size());
        for (size_t i = 0; i < nodes.size(); ++i) {
            const TreeNode& src = nodes[i];
            if (i > 0) {
                if (src.parent < 0 || static_cast<size_t>(src.parent) >= i) continue;
                if (remap2[static_cast<size_t>(src.parent)] < 0) continue;
                if (src.branchOrder > maxOrder) continue;
            }
            TreeNode copy = src;
            if (copy.parent >= 0) {
                copy.parent = remap2[static_cast<size_t>(copy.parent)];
                if (copy.parent < 0) continue;
            }
            remap2[i] = static_cast<int>(kept2.size());
            kept2.push_back(copy);
        }
        nodes = std::move(kept2);
        growthOrder_.assign(nodes.size(), 0);
        rebuildChildCount();
        assignBranchOrders(active);
    }
    if (spatialGrid_.valid()) {
        nodePositions_.clear();
        nodePositions_.reserve(nodes.size());
        for (const TreeNode& n : nodes) nodePositions_.push_back(n.position);
    }
}

void TreeGenerator::assignRadii(const TreeParameters& active) {
    if (nodes.empty()) return;
    const float minR = std::max(active.minRadius, 1e-4f);
    const float rootR = std::max(active.rootRadius, minR);
    int maxDepth = 0;
    for (const TreeNode& n : nodes) maxDepth = std::max(maxDepth, n.depth);

    switch (active.taperFunction) {
        case TaperFunction::PipeModel:
        case TaperFunction::DaVinci: {
            const float k = active.taperFunction == TaperFunction::DaVinci
                                ? 2.5f
                                : std::max(active.pipeExponent, 1.01f);
            std::vector<float> sum(nodes.size(), 0.0f);
            std::vector<char> hasChild(nodes.size(), 0);
            for (size_t i = nodes.size(); i-- > 0;) {
                TreeNode& n = nodes[i];
                n.radius = hasChild[i] ? std::pow(sum[i], 1.0f / k)
                                       : std::max(minR, rootR * 0.12f);
                if (n.parent >= 0 && static_cast<size_t>(n.parent) < i) {
                    sum[static_cast<size_t>(n.parent)] +=
                        std::pow(std::max(n.radius, 0.0f), k);
                    hasChild[static_cast<size_t>(n.parent)] = 1;
                }
            }
            const float scale = rootR / std::max(nodes[0].radius, 1e-5f);
            for (TreeNode& n : nodes) {
                n.radius = std::max(minR, n.radius * scale);
            }
            break;
        }
        case TaperFunction::Exponential:
            for (TreeNode& n : nodes) {
                n.radius = std::max(minR, rootR * std::pow(
                    std::max(active.taper, 0.001f), static_cast<float>(n.depth)));
            }
            break;
        case TaperFunction::Linear:
            for (TreeNode& n : nodes) {
                const float factor = std::max(
                    0.0f, 1.0f - active.taperRate * static_cast<float>(n.depth));
                n.radius = std::max(minR, rootR * factor);
            }
            break;
        case TaperFunction::Inverse:
            for (TreeNode& n : nodes) {
                n.radius = std::max(
                    minR, rootR / (1.0f + active.taperRate *
                                              static_cast<float>(n.depth)));
            }
            break;
        case TaperFunction::Sigmoid: {
            const float depthSpan = std::max(1.0f, static_cast<float>(maxDepth));
            for (TreeNode& n : nodes) {
                const float t = glm::clamp(
                    (static_cast<float>(n.depth) / depthSpan) *
                        (1.0f + active.taperRate * 2.0f), 0.0f, 1.0f);
                const float s = t * t * (3.0f - 2.0f * t);
                n.radius = rootR + (minR - rootR) * s;
            }
            break;
        }
        case TaperFunction::DiscretePerOrder:
            for (TreeNode& n : nodes) {
                n.radius = std::max(minR, rootR * std::pow(
                    std::max(active.taper, 0.001f),
                    static_cast<float>(n.branchOrder)));
            }
            break;
        default:
            for (TreeNode& n : nodes) n.radius = rootR;
            break;
    }

    for (size_t i = 0; i < nodes.size(); ++i) {
        TreeNode& n = nodes[i];
        const int order = std::clamp(n.branchOrder, 0, 7);
        const float orderScale = active.branchOrderRadiusScale[
            static_cast<size_t>(order)];
        float variation = 1.0f;
        if (active.radiusVariation > 0.0f) {
            variation = 1.0f + 0.25f * active.radiusVariation *
                signedUnit(static_cast<std::uint64_t>(
                               static_cast<std::uint32_t>(active.seed)) +
                               0x1234567ull,
                           static_cast<std::uint32_t>(i) * 409u + 7u);
        }
        const float scale = (orderScale > 0.0f ? orderScale : 1.0f) * variation;
        n.radius = std::max(minR, n.radius * scale);
        if (!std::isfinite(n.radius)) n.radius = minR;
    }
}

void TreeGenerator::placeFoliage(const TreeParameters& active) {
    if (nodes.size() < 2 || !active.foliage.enabled) return;
    if (legacyFoliage(active)) {
        placeLegacyFoliage(active);
        return;
    }
    placeExtendedFoliage(active);
    applySeasonalFoliage(active);
}

void TreeGenerator::placeLegacyFoliage(const TreeParameters& active) {
    const FoliageParameters& f = active.foliage;
    if (!f.enabled || f.maxClusters <= 0 || f.density <= 0.0f ||
        nodes.size() < 2) {
        return;
    }
    int maxDepth = 0;
    int maxOrder = 0;
    for (const TreeNode& n : nodes) {
        maxDepth = std::max(maxDepth, n.depth);
        maxOrder = std::max(maxOrder, n.branchOrder);
    }
    const float minDepth = std::clamp(f.minDepthFraction, 0.0f, 1.0f) *
                           static_cast<float>(maxDepth);
    const float rootRadius = std::max(active.rootRadius, 1e-4f);
    const float minRadius = std::max(active.minRadius, 1e-5f);
    const float radiusSpan = std::max(rootRadius - minRadius, 1e-5f);

    std::mt19937 rng(static_cast<unsigned>(f.seed) * 747796405u ^
                     static_cast<unsigned>(active.seed));
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);

    struct Candidate {
        size_t node = 0;
        float  key = 0.0f;
    };
    std::vector<Candidate> candidates;
    candidates.reserve(nodes.size());
    for (size_t i = 1; i < nodes.size(); ++i) {
        const TreeNode& child = nodes[i];
        if (child.parent < 0) continue;
        if (static_cast<float>(child.depth) < minDepth) continue;
        if (child.branchOrder < f.minBranchOrder) continue;
        const TreeNode& parent = nodes[static_cast<size_t>(child.parent)];
        const glm::vec3 dir = child.position - parent.position;
        if (glm::dot(dir, dir) <= 1e-10f) continue;
        const float radiusT = glm::clamp(
            (child.radius - minRadius) / radiusSpan, 0.0f, 1.0f);
        if (f.minBranchOrder == 0 && child.branchOrder == 0 && radiusT > 0.65f)
            continue;
        if (f.surfaceOnly) {
            const glm::vec3 mid = parent.position + dir * 0.5f;
            if (AttractorField::crownSurfaceMetric(active, mid) <
                f.surfaceThreshold - 0.08f) {
                continue;
            }
        }
        float depthT = maxDepth > 0
                           ? static_cast<float>(child.depth) /
                                 static_cast<float>(maxDepth)
                           : 1.0f;
        depthT = std::clamp(depthT, 0.0f, 1.0f);
        const float orderT = maxOrder > 0
                                 ? static_cast<float>(child.branchOrder) /
                                       static_cast<float>(maxOrder)
                                 : 1.0f;
        const float thin = 1.0f - radiusT;
        const float weight = (0.45f + 0.55f * depthT) *
                             (0.60f + 0.40f * thin) *
                             (0.80f + 0.20f * orderT);
        const float u = std::max(unit(rng), 1e-6f);
        const float key = std::pow(u, 1.0f / std::max(weight, 1e-3f));
        candidates.push_back({i, key});
    }
    if (candidates.empty()) return;

    std::sort(candidates.begin(), candidates.end(),
              [](const Candidate& a, const Candidate& b) {
                  if (a.key != b.key) return a.key > b.key;
                  return a.node < b.node;
              });

    const int target = std::min(
        f.maxClusters,
        std::max(1, static_cast<int>(std::lround(
                        f.density * static_cast<float>(candidates.size())))));
    const float spacing = f.size * 0.5f;
    const float spacing2 = spacing * spacing;
    std::vector<glm::vec3> accepted;
    accepted.reserve(static_cast<size_t>(target));

    for (const Candidate& candidate : candidates) {
        if (static_cast<int>(foliage.size()) >= target) break;
        const TreeNode& child = nodes[candidate.node];
        const TreeNode& parent = nodes[static_cast<size_t>(child.parent)];
        const glm::vec3 dir = child.position - parent.position;
        const float len2 = glm::dot(dir, dir);
        if (len2 <= 1e-10f) continue;
        const glm::vec3 axisX = dir / std::sqrt(len2);
        const float t = 0.15f + 0.8f * unit(rng);
        glm::vec3 center = parent.position + dir * t;
        const glm::vec3 outward = AttractorField::crownOutwardDirection(active, center);
        center += outward * (f.size * f.outwardOffset);
        glm::vec3 faceNormal = outward - axisX * glm::dot(outward, axisX);
        if (glm::dot(faceNormal, faceNormal) <= 1e-6f) {
            const glm::vec3 reference =
                std::abs(axisX.y) > 0.9f ? glm::vec3(1, 0, 0)
                                         : glm::vec3(0, 1, 0);
            faceNormal = reference - axisX * glm::dot(reference, axisX);
        }
        faceNormal = normalizeOr(faceNormal,
                                 glm::vec3(0.0f, 1.0f, 0.0f));
        const glm::vec3 side0 = normalizeOr(glm::cross(faceNormal, axisX),
                                            glm::vec3(1.0f, 0.0f, 0.0f));
        const float spin = (unit(rng) * 2.0f - 1.0f) * 0.65f;
        const glm::vec3 axisY = side0 * std::cos(spin) +
                                faceNormal * std::sin(spin);
        const glm::vec3 axisZ = normalizeOr(glm::cross(axisX, axisY),
                                            glm::vec3(0.0f, 0.0f, 1.0f));
        center += axisY * ((unit(rng) * 2.0f - 1.0f) * f.size * 0.25f);
        center += axisZ * ((unit(rng) * 2.0f - 1.0f) * f.size * 0.25f);
        if (f.surfaceOnly &&
            AttractorField::crownSurfaceMetric(active, center) < f.surfaceThreshold)
            continue;
        bool tooClose = false;
        for (const glm::vec3& other : accepted) {
            if (glm::dot(center - other, center - other) < spacing2) {
                tooClose = true;
                break;
            }
        }
        if (tooClose) continue;
        const float scale = f.size *
            (1.0f + (unit(rng) * 2.0f - 1.0f) * f.sizeJitter);
        FoliageCluster cluster;
        cluster.center = center;
        cluster.axisX = axisX;
        cluster.axisY = axisY;
        cluster.axisZ = axisZ;
        cluster.halfX = scale * f.lengthScale;
        cluster.halfY = scale * f.widthScale;
        cluster.halfZ = std::max(scale * f.thickness,
                                 active.minRadius * 0.5f);
        const float n = stb_perlin_noise3(
            center.x * f.colorNoiseFrequency,
            center.y * f.colorNoiseFrequency,
            center.z * f.colorNoiseFrequency, 0, 0, 0);
        cluster.tint = glm::clamp(0.5f + 0.5f * n, 0.0f, 1.0f);
        accepted.push_back(center);
        foliage.push_back(cluster);
    }
}

void TreeGenerator::adaptClusterForArchitecture(const TreeParameters& active,
                                                FoliageCluster& cluster) const {
    const FoliageParameters& f = active.foliage;
    cluster.halfX *= architectureLengthFactor(f.architecture);
    cluster.halfY *= architectureWidthFactor(f.architecture);
    cluster.halfZ *= architectureThicknessFactor(f.architecture);
    if (f.droop > 0.0f) {
        const glm::vec3 down(0.0f, -std::clamp(f.droop, 0.0f, 1.5f), 0.0f);
        cluster.axisX = normalizeOr(cluster.axisX + down, cluster.axisX);
        glm::vec3 y = cluster.axisY -
                      cluster.axisX * glm::dot(cluster.axisY, cluster.axisX);
        cluster.axisY = normalizeOr(y, glm::vec3(1.0f, 0.0f, 0.0f));
        cluster.axisZ = normalizeOr(glm::cross(cluster.axisX, cluster.axisY),
                                    glm::vec3(0.0f, 0.0f, 1.0f));
        cluster.axisY = normalizeOr(glm::cross(cluster.axisZ, cluster.axisX),
                                    cluster.axisY);
    }
    if (f.autumnMix > 0.0f) {
        cluster.tint = glm::clamp(
            cluster.tint * (1.0f - 0.25f * f.autumnMix) + 0.12f * f.autumnMix,
            0.0f, 1.0f);
    }
    if (active.foliageVariation > 0.0f) {
        const float v = signedUnit(static_cast<std::uint64_t>(
                                       static_cast<std::uint32_t>(active.seed)) +
                                       0x4242ull,
                                   static_cast<std::uint32_t>(
                                       hashVec(cluster.center, 11u) * 100000.0f));
        const float scale = 1.0f + 0.22f * active.foliageVariation * v;
        cluster.halfX *= scale;
        cluster.halfY *= scale;
        cluster.halfZ *= scale;
    }
    cluster.halfX = std::max(cluster.halfX, 1.0e-4f);
    cluster.halfY = std::max(cluster.halfY, 1.0e-4f);
    cluster.halfZ = std::max(cluster.halfZ, 1.0e-4f);
}

bool TreeGenerator::buildCluster(const TreeParameters& active, size_t nodeIndex,
                                 float t, std::mt19937& rng,
                                 std::uniform_real_distribution<float>& unit,
                                 FoliageCluster& out,
                                 glm::vec3& centerOut) const {
    if (nodeIndex == 0 || nodeIndex >= nodes.size()) return false;
    const FoliageParameters& f = active.foliage;
    const TreeNode& child = nodes[nodeIndex];
    if (child.parent < 0 || static_cast<size_t>(child.parent) >= nodes.size())
        return false;
    const TreeNode& parent = nodes[static_cast<size_t>(child.parent)];
    const glm::vec3 dir = child.position - parent.position;
    const float len2 = glm::dot(dir, dir);
    if (len2 <= 1e-10f) return false;
    const glm::vec3 axisX = dir / std::sqrt(len2);
    glm::vec3 center = parent.position + dir * std::clamp(t, 0.0f, 1.0f);
    const glm::vec3 outward = AttractorField::crownOutwardDirection(active, center);
    center += outward * (f.size * f.outwardOffset);
    glm::vec3 faceNormal = outward - axisX * glm::dot(outward, axisX);
    if (glm::dot(faceNormal, faceNormal) <= 1e-6f) {
        const glm::vec3 reference = std::abs(axisX.y) > 0.9f
                                        ? glm::vec3(1, 0, 0)
                                        : glm::vec3(0, 1, 0);
        faceNormal = reference - axisX * glm::dot(reference, axisX);
    }
    faceNormal = normalizeOr(faceNormal, glm::vec3(0.0f, 1.0f, 0.0f));
    const glm::vec3 side0 = normalizeOr(glm::cross(faceNormal, axisX),
                                        glm::vec3(1.0f, 0.0f, 0.0f));
    const float spin = (unit(rng) * 2.0f - 1.0f) *
                       std::clamp(f.orientationVariation, 0.0f, 1.0f) * 1.2f;
    const glm::vec3 axisY = side0 * std::cos(spin) +
                            faceNormal * std::sin(spin);
    const glm::vec3 axisZ = normalizeOr(glm::cross(axisX, axisY),
                                        glm::vec3(0.0f, 0.0f, 1.0f));
    center += axisY * ((unit(rng) * 2.0f - 1.0f) * f.size * 0.25f);
    center += axisZ * ((unit(rng) * 2.0f - 1.0f) * f.size * 0.25f);
    const float scale = f.size *
        (1.0f + (unit(rng) * 2.0f - 1.0f) * f.sizeJitter);
    FoliageCluster cluster;
    cluster.center = center;
    cluster.axisX = axisX;
    cluster.axisY = axisY;
    cluster.axisZ = axisZ;
    cluster.halfX = scale * f.lengthScale;
    cluster.halfY = scale * f.widthScale;
    cluster.halfZ = std::max(scale * f.thickness, active.minRadius * 0.5f);
    const float n = stb_perlin_noise3(
        center.x * f.colorNoiseFrequency,
        center.y * f.colorNoiseFrequency,
        center.z * f.colorNoiseFrequency, 0, 0, 0);
    cluster.tint = glm::clamp(0.5f + 0.5f * n, 0.0f, 1.0f);
    adaptClusterForArchitecture(active, cluster);
    out = cluster;
    centerOut = center;
    return true;
}

void TreeGenerator::placeExtendedFoliage(const TreeParameters& active) {
    const FoliageParameters& f = active.foliage;
    if (!f.enabled || f.maxClusters <= 0 || f.density <= 0.0f ||
        nodes.size() < 2) {
        return;
    }
    if (f.distribution == FoliageDistributionMode::Terminal) {
        placeLegacyFoliage(active);
        for (FoliageCluster& cluster : foliage)
            adaptClusterForArchitecture(active, cluster);
        return;
    }

    int maxDepth = 0;
    int maxOrder = 0;
    for (const TreeNode& n : nodes) {
        maxDepth = std::max(maxDepth, n.depth);
        maxOrder = std::max(maxOrder, n.branchOrder);
    }
    const float minDepth = std::clamp(f.minDepthFraction, 0.0f, 1.0f) *
                           static_cast<float>(maxDepth);
    const float rootRadius = std::max(active.rootRadius, 1e-4f);
    const float minRadius = std::max(active.minRadius, 1e-5f);
    const float radiusSpan = std::max(rootRadius - minRadius, 1e-5f);
    std::mt19937 rng((static_cast<unsigned>(f.seed) * 747796405u) ^
                     (static_cast<unsigned>(active.seed) + 0x9e3779b9u) ^
                     (static_cast<unsigned>(f.distribution) * 2654435761u));
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);

    struct Candidate {
        size_t node = 0;
        float key = 0.0f;
        float surface = 0.0f;
        int order = 0;
    };
    std::vector<Candidate> candidates;
    candidates.reserve(nodes.size());
    for (size_t i = 1; i < nodes.size(); ++i) {
        const TreeNode& child = nodes[i];
        if (child.parent < 0) continue;
        if (static_cast<float>(child.depth) < minDepth) continue;
        if (child.branchOrder < f.minBranchOrder) continue;
        const TreeNode& parent = nodes[static_cast<size_t>(child.parent)];
        const glm::vec3 dir = child.position - parent.position;
        if (glm::dot(dir, dir) <= 1e-10f) continue;
        const float radiusT = glm::clamp(
            (child.radius - minRadius) / radiusSpan, 0.0f, 1.0f);
        if (f.minBranchOrder == 0 && child.branchOrder == 0 && radiusT > 0.65f)
            continue;
        const glm::vec3 mid = parent.position + dir * 0.5f;
        const float surface = AttractorField::crownSurfaceMetric(active, mid);
        if (f.surfaceOnly && surface < f.surfaceThreshold - 0.08f) continue;
        const float depthT = maxDepth > 0
            ? std::clamp(static_cast<float>(child.depth) /
                         static_cast<float>(maxDepth), 0.0f, 1.0f) : 1.0f;
        const float orderT = maxOrder > 0
            ? static_cast<float>(child.branchOrder) /
              static_cast<float>(maxOrder) : 1.0f;
        const float thin = 1.0f - radiusT;
        const float orderBias = std::clamp(active.branching.orderDistributionBias,
                                           -0.5f, 0.5f);
        const float weight = std::max(
            (0.45f + 0.55f * depthT) * (0.60f + 0.40f * thin) *
                (0.80f + 0.20f * orderT + orderBias),
            1.0e-3f);
        const float u = std::max(unit(rng), 1e-6f);
        const float key = std::pow(u, 1.0f / std::max(weight, 1e-3f));
        candidates.push_back({i, key, surface, child.branchOrder});
    }
    if (candidates.empty()) return;
    if (f.distribution == FoliageDistributionMode::BranchOrder) {
        std::sort(candidates.begin(), candidates.end(),
                  [](const Candidate& a, const Candidate& b) {
                      if (a.order != b.order) return a.order > b.order;
                      if (a.key != b.key) return a.key > b.key;
                      return a.node < b.node;
                  });
    } else if (f.distribution == FoliageDistributionMode::CrownSurface) {
        std::sort(candidates.begin(), candidates.end(),
                  [](const Candidate& a, const Candidate& b) {
                      if (a.surface != b.surface) return a.surface > b.surface;
                      if (a.key != b.key) return a.key > b.key;
                      return a.node < b.node;
                  });
    } else {
        std::sort(candidates.begin(), candidates.end(),
                  [](const Candidate& a, const Candidate& b) {
                      if (a.key != b.key) return a.key > b.key;
                      return a.node < b.node;
                  });
    }

    const int target = std::min(
        f.maxClusters,
        std::max(1, static_cast<int>(std::lround(
                        f.density * static_cast<float>(candidates.size())))));
    const float spacing = f.size * 0.5f;
    const float spacing2 = spacing * spacing;
    std::vector<glm::vec3> accepted;
    accepted.reserve(static_cast<size_t>(target));

    auto tryAdd = [&](size_t nodeIndex, float t, const glm::vec3* offset) {
        if (static_cast<int>(foliage.size()) >= target) return;
        FoliageCluster cluster;
        glm::vec3 center;
        if (!buildCluster(active, nodeIndex, t, rng, unit, cluster, center))
            return;
        if (offset) {
            center += *offset;
            cluster.center = center;
        }
        if (f.surfaceOnly &&
            AttractorField::crownSurfaceMetric(active, center) < f.surfaceThreshold)
            return;
        for (const glm::vec3& other : accepted) {
            if (glm::dot(center - other, center - other) < spacing2) return;
        }
        accepted.push_back(center);
        foliage.push_back(cluster);
    };

    switch (f.distribution) {
        case FoliageDistributionMode::BranchOrder:
            for (const Candidate& c : candidates) {
                if (static_cast<int>(foliage.size()) >= target) break;
                tryAdd(c.node, 0.15f + 0.8f * unit(rng), nullptr);
            }
            break;
        case FoliageDistributionMode::AlongBranch:
            for (const Candidate& c : candidates) {
                if (static_cast<int>(foliage.size()) >= target) break;
                const TreeNode& child = nodes[c.node];
                if (child.parent < 0) continue;
                const TreeNode& parent = nodes[static_cast<size_t>(child.parent)];
                const float len = glm::length(child.position - parent.position);
                const float spacingAlong = std::max(f.alongBranchSpacing, 0.01f);
                const int count = std::max(1, static_cast<int>(
                    std::lround(len / spacingAlong)));
                for (int j = 0; j < count; ++j) {
                    if (static_cast<int>(foliage.size()) >= target) break;
                    const float t = (static_cast<float>(j) + 0.5f) /
                                    static_cast<float>(count);
                    tryAdd(c.node, std::clamp(t + (unit(rng) - 0.5f) * 0.08f,
                                              0.05f, 0.95f), nullptr);
                }
            }
            break;
        case FoliageDistributionMode::Whorl:
            for (const Candidate& c : candidates) {
                if (static_cast<int>(foliage.size()) >= target) break;
                const TreeNode& child = nodes[c.node];
                if (child.parent < 0) continue;
                const TreeNode& parent = nodes[static_cast<size_t>(child.parent)];
                const glm::vec3 dir = child.position - parent.position;
                const float len = glm::length(dir);
                const glm::vec3 axis = normalizeOr(dir, glm::vec3(0.0f, 1.0f, 0.0f));
                const glm::vec3 ref = std::abs(axis.y) > 0.9f
                                          ? glm::vec3(1.0f, 0.0f, 0.0f)
                                          : glm::vec3(0.0f, 1.0f, 0.0f);
                const glm::vec3 u = normalizeOr(glm::cross(axis, ref),
                                                glm::vec3(1.0f, 0.0f, 0.0f));
                const glm::vec3 v = normalizeOr(glm::cross(axis, u),
                                                glm::vec3(0.0f, 0.0f, 1.0f));
                const int whorls = std::clamp(f.whorlCount, 1, 16);
                const float whorlSpacing = std::max(f.whorlSpacing, 0.01f);
                const int stations = std::max(1, static_cast<int>(
                    std::lround(len / whorlSpacing)));
                for (int station = 0; station < stations; ++station) {
                    if (static_cast<int>(foliage.size()) >= target) break;
                    const float t = (static_cast<float>(station) + 0.5f) /
                                    static_cast<float>(stations);
                    for (int k = 0; k < whorls; ++k) {
                        if (static_cast<int>(foliage.size()) >= target) break;
                        const float ang = kTwoPi * static_cast<float>(k) /
                                              static_cast<float>(whorls) +
                                          (unit(rng) - 0.5f) * 0.5f;
                        const glm::vec3 offset =
                            (u * std::cos(ang) + v * std::sin(ang)) *
                            (f.size * 0.6f);
                        tryAdd(c.node, std::clamp(t + (unit(rng) - 0.5f) * 0.06f,
                                                  0.05f, 0.95f), &offset);
                    }
                }
            }
            break;
        case FoliageDistributionMode::Cluster:
            for (const Candidate& c : candidates) {
                if (static_cast<int>(foliage.size()) >= target) break;
                const int group = std::clamp(f.clusterGroupCount, 1, 8);
                for (int k = 0; k < group; ++k) {
                    if (static_cast<int>(foliage.size()) >= target) break;
                    const glm::vec3 offset(
                        (unit(rng) * 2.0f - 1.0f) * f.clusterRadius,
                        (unit(rng) * 2.0f - 1.0f) * f.clusterRadius,
                        (unit(rng) * 2.0f - 1.0f) * f.clusterRadius);
                    tryAdd(c.node, 0.15f + 0.8f * unit(rng), &offset);
                }
            }
            break;
        case FoliageDistributionMode::CrownSurface:
            for (const Candidate& c : candidates) {
                if (static_cast<int>(foliage.size()) >= target) break;
                tryAdd(c.node, 0.15f + 0.8f * unit(rng), nullptr);
            }
            break;
        case FoliageDistributionMode::Terminal:
        default:
            break;
    }
}

void TreeGenerator::applySeasonalFoliage(const TreeParameters& active) {
    const FoliageParameters& f = active.foliage;
    if (f.seasonalDrop > 0.0f) {
        const float drop = std::clamp(f.seasonalDrop, 0.0f, 0.95f);
        std::vector<FoliageCluster> kept;
        kept.reserve(foliage.size());
        for (FoliageCluster& c : foliage) {
            const float u = hashVec(c.center,
                static_cast<std::uint32_t>(f.seed) * 31u + 7u);
            if (u >= drop) kept.push_back(c);
        }
        foliage = std::move(kept);
    }
    if (f.autumnMix > 0.0f) {
        for (FoliageCluster& c : foliage) {
            c.tint = glm::clamp(c.tint * (1.0f - 0.25f * f.autumnMix) +
                                0.12f * f.autumnMix, 0.0f, 1.0f);
        }
    }
}

} // namespace tree
