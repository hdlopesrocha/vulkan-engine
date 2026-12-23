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

float clamp01(float value) { return std::clamp(value, 0.0f, 1.0f); }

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
    const FoliageParameters defaults;
    return p.season == TreeSeason::Summer &&
           f.architecture == FoliageArchitecture::Broadleaf &&
           f.distribution == FoliageDistributionMode::Terminal &&
           f.droop == 0.0f && f.seasonalDrop == 0.0f &&
           f.autumnMix == 0.0f && p.foliageVariation <= 0.0f &&
           f.marginSerration == defaults.marginSerration &&
           f.tipPointedness == defaults.tipPointedness &&
           f.leafCurvature == defaults.leafCurvature &&
           f.midribDepth == defaults.midribDepth &&
           f.veinDensity == defaults.veinDensity &&
           f.compoundLeaflets == defaults.compoundLeaflets &&
           f.innerDensity == defaults.innerDensity &&
           f.outerDensity == defaults.outerDensity &&
           f.sunDensity == defaults.sunDensity &&
           f.shadowDensity == defaults.shadowDensity &&
           f.orientationTilt == defaults.orientationTilt &&
           f.clusterOverlap == defaults.clusterOverlap &&
           f.leafAttachAngleDeg == defaults.leafAttachAngleDeg &&
           !f.evergreen &&
           f.springDensityScale == defaults.springDensityScale &&
           f.autumnDensityScale == defaults.autumnDensityScale &&
           f.winterDensityScale == defaults.winterDensityScale &&
           f.youngColor == defaults.youngColor &&
           f.oldColor == defaults.oldColor &&
           f.sunColor == defaults.sunColor &&
           f.shadowColor == defaults.shadowColor &&
           f.springColor == defaults.springColor &&
           f.winterColor == defaults.winterColor;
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

float foliageShapeLengthFactor(FoliageShape shape) {
    switch (shape) {
        case FoliageShape::Lanceolate: return 1.16f;
        case FoliageShape::Lobed: return 1.08f;
        case FoliageShape::Compound: return 1.20f;
        case FoliageShape::Serrated: return 1.06f;
        case FoliageShape::Palmate: return 1.05f;
        case FoliageShape::Cordate: return 0.96f;
        case FoliageShape::Paddle: return 1.28f;
        default: return 1.0f;
    }
}

float foliageShapeWidthFactor(FoliageShape shape) {
    switch (shape) {
        case FoliageShape::Lanceolate: return 0.76f;
        case FoliageShape::Lobed: return 1.04f;
        case FoliageShape::Compound: return 0.90f;
        case FoliageShape::Serrated: return 0.96f;
        case FoliageShape::Palmate: return 1.12f;
        case FoliageShape::Cordate: return 1.08f;
        case FoliageShape::Paddle: return 1.30f;
        default: return 1.0f;
    }
}

float foliageShapeThicknessFactor(FoliageShape shape) {
    switch (shape) {
        case FoliageShape::Needle: return 0.82f;
        case FoliageShape::Lanceolate: return 0.88f;
        case FoliageShape::Compound: return 0.86f;
        case FoliageShape::Palmate:
        case FoliageShape::Cordate:
        case FoliageShape::Paddle:
            return 1.02f;
        default: return 1.0f;
    }
}

glm::vec3 evaluateFoliageColor(const TreeParameters& active,
                               const FoliageCluster& cluster) {
    const FoliageParameters& f = active.foliage;
    const float tint = glm::clamp(cluster.tint * f.colorVariation, 0.0f, 1.0f);
    glm::vec3 base = glm::mix(f.primaryColor, f.secondaryColor, tint);
    const float sun = glm::clamp(cluster.sunTint, 0.0f, 1.0f);
    const float age = glm::clamp(cluster.ageTint, 0.0f, 1.0f);
    glm::vec3 col = glm::mix(f.shadowColor, base, 0.55f + 0.45f * sun);
    col = glm::mix(col, f.sunColor, 0.30f * sun);
    col = glm::mix(f.youngColor, col, 0.35f + 0.65f * age);
    col = glm::mix(col, f.oldColor, 0.22f * age);
    switch (active.season) {
        case TreeSeason::Spring:
            col = glm::mix(col, f.springColor, 0.42f);
            break;
        case TreeSeason::Autumn:
            col = glm::mix(col, f.autumnColor,
                           glm::clamp(f.autumnMix, 0.0f, 1.0f) * 0.85f);
            break;
        case TreeSeason::Winter:
            col = glm::mix(col, f.winterColor, 0.38f);
            break;
        case TreeSeason::Summer:
        default:
            break;
    }
    return glm::max(col, glm::vec3(0.0f));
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
    roots.clear();
    features.clear();
    cavities.clear();
    detailSegments.clear();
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
    applyTrunkRadii(active);
    applyAgeDamage(active);
    buildTrunkDetails(active);
    generateRoots(active);
    generateCavities(active);
    placeFoliage(active);
    generateFeatures(active);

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
    stats.rootNodes = static_cast<int>(roots.size());
    stats.rootSegments = std::max(0, stats.rootNodes - 1);
    stats.features = static_cast<int>(features.size());
    stats.cavities = static_cast<int>(cavities.size());
    stats.trunkDetailSegments = static_cast<int>(detailSegments.size());
    for (const TreeNode& n : nodes) {
        if (n.dead) ++stats.deadBranches;
        if (n.broken) ++stats.brokenBranches;
    }
    stats.capped = capped_;
    stats.generationMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - start).count();
    stats.geometryMemoryBytes =
        nodes.size() * sizeof(TreeNode) +
        foliage.size() * sizeof(FoliageCluster) +
        roots.size() * sizeof(RootNode) +
        features.size() * sizeof(BotanicalFeature) +
        cavities.size() * sizeof(TreeCavity) +
        detailSegments.size() * sizeof(TreeSegment) +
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
        if (active.trunkTwist > 0.0f) {
            const float t = clamp01(fi / static_cast<float>(steps));
            const float tw = active.trunkTwist * t;
            const float radius = active.rootRadius * 0.45f * tw;
            wobbleX += radius * std::cos(tw * 6.2831853f + phase);
            wobbleZ += radius * std::sin(tw * 6.2831853f + phase * 1.3f);
        }
        const glm::vec3 dir = normalizeOr(glm::vec3(wobbleX, 1.0f, wobbleZ),
                                          glm::vec3(0.0f, 1.0f, 0.0f));
        pos += dir * active.segmentLength;
        const int parent = static_cast<int>(nodes.size()) - 1;
        const int index = appendNode(active, pos, active.rootRadius, parent, i, 0, 0);
        if (index < 0) break;
        nodes[static_cast<size_t>(index)].trunk = true;
    }

    // Clustered pseudostems / multi-stem shrubs (banana, coppice). Each extra
    // stem is a real parented node chain so connectivity/export remain exact.
    const int stems = std::clamp(active.trunkClusteredStems, 1, 8);
    if (stems > 1 && !nodes.empty()) {
        const uint64_t seed = static_cast<uint64_t>(
            static_cast<uint32_t>(active.seed)) + 0xc1a5u;
        for (int s = 1; s < stems; ++s) {
            const float ang = kTwoPi * static_cast<float>(s) /
                              static_cast<float>(stems) +
                              signedUnit(seed, static_cast<uint32_t>(s)) * 0.45f;
            const float offset = active.rootRadius * (1.7f + 0.5f * unitHash(seed, 90u + s));
            const float heightScale = 0.62f + 0.28f * unitHash(seed, 120u + s);
            const int subSteps = std::max(1, static_cast<int>(std::ceil(
                trunkHeight * heightScale / step)));
            const float subRadius = active.rootRadius * (0.62f + 0.18f * unitHash(seed, 150u + s));
            glm::vec3 p(offset * std::cos(ang), 0.0f, offset * std::sin(ang));
            int parent = 0;
            for (int i = 1; i <= subSteps; ++i) {
                const float t = static_cast<float>(i) /
                                static_cast<float>(subSteps);
                const float bend = (1.0f - t) * (0.22f * offset) +
                                   active.trunkCurvature * std::sin(
                                       static_cast<float>(i) * 0.4f + phase + ang);
                const glm::vec3 prev = parent == 0
                    ? glm::vec3(0.0f)
                    : nodes[static_cast<size_t>(parent)].position;
                glm::vec3 next(
                    std::cos(ang) * (offset + bend * t),
                    prev.y + step * heightScale * (1.0f - 0.25f * t),
                    std::sin(ang) * (offset + bend * t));
                next.x += 0.04f * active.trunkTwist *
                          std::sin(t * 5.0f + ang);
                next.z += 0.04f * active.trunkTwist *
                          std::cos(t * 5.0f + ang);
                const int index = appendNode(active, next,
                    std::max(active.minRadius, subRadius * (1.0f - 0.4f * t)),
                    parent, parent == 0 ? 1 : nodes[static_cast<size_t>(parent)].depth + 1,
                    0, 0);
                if (index < 0) break;
                nodes[static_cast<size_t>(index)].trunk = true;
                parent = index;
            }
        }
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

void TreeGenerator::applyAgeDamage(const TreeParameters& active) {
    const float deadFraction = clamp01(active.deadBranchFraction);
    const float brokenFraction = clamp01(active.brokenBranchFraction);
    if ((deadFraction <= 0.0f && brokenFraction <= 0.0f) || nodes.size() < 4)
        return;
    const std::uint64_t seed = static_cast<std::uint64_t>(
        static_cast<std::uint32_t>(active.seed)) + 0xda3a6eull;
    for (size_t i = 1; i < nodes.size(); ++i) {
        TreeNode& node = nodes[i];
        const bool leaf = i < childCount_.size() && childCount_[i] == 0;
        if (!leaf || node.parent < 0 ||
            static_cast<size_t>(node.parent) >= nodes.size())
            continue;
        const float uBroken = unitHash(seed, static_cast<std::uint32_t>(i) * 131u + 7u);
        if (brokenFraction > 0.0f && uBroken < brokenFraction * 0.65f) {
            const TreeNode& parent = nodes[static_cast<size_t>(node.parent)];
            const glm::vec3 span = node.position - parent.position;
            const float keep = 0.28f + 0.30f *
                unitHash(seed, static_cast<std::uint32_t>(i) * 173u + 11u);
            node.position = parent.position + span * keep;
            node.radius = std::max(active.minRadius, node.radius * 1.20f);
            node.broken = true;
            continue;
        }
        const float uDead = unitHash(seed, static_cast<std::uint32_t>(i) * 197u + 23u);
        if (deadFraction > 0.0f && uDead < deadFraction * 0.70f) {
            node.dead = true;
        }
    }
}

void TreeGenerator::applyTrunkRadii(const TreeParameters& active) {
    if (nodes.empty()) return;
    const BranchingProfile& b = active.branching;
    (void)b;
    float maxTrunkY = 0.0f;
    for (size_t i = 0; i < nodes.size(); ++i) {
        if (nodes[i].trunk || nodes[i].branchOrder == 0 || nodes[i].parent == 0)
            maxTrunkY = std::max(maxTrunkY, nodes[i].position.y);
    }
    if (!(maxTrunkY > 0.01f)) {
        for (const TreeNode& n : nodes) maxTrunkY = std::max(maxTrunkY, n.position.y);
    }
    maxTrunkY = std::max(maxTrunkY, 0.05f);
    const float flareSpan = std::clamp(active.trunkFlareHeight, 0.02f, 0.8f);
    const float flareAmount = std::clamp(active.trunkBaseFlare, 0.0f, 2.0f);
    if (flareAmount <= 0.0f) return;
    for (size_t i = 0; i < nodes.size(); ++i) {
        TreeNode& n = nodes[i];
        if (!(n.trunk || n.branchOrder == 0 || n.parent == 0)) continue;
        const float yT = clamp01(n.position.y / maxTrunkY);
        if (yT >= flareSpan) continue;
        const float falloff = 1.0f - yT / flareSpan;
        const float factor = 1.0f + flareAmount * falloff * falloff;
        n.radius = std::max(active.minRadius, n.radius * factor);
        if (!std::isfinite(n.radius)) n.radius = std::max(active.minRadius, 1.0e-4f);
    }
}

void TreeGenerator::buildTrunkDetails(const TreeParameters& active) {
    if (nodes.size() < 2) return;
    const std::uint64_t seed = static_cast<std::uint64_t>(
        static_cast<std::uint32_t>(active.seed)) + 0xb0772e55ull;
    std::vector<size_t> trunkNodes;
    for (size_t i = 1; i < nodes.size(); ++i) {
        if (nodes[i].trunk || nodes[i].branchOrder == 0) trunkNodes.push_back(i);
    }
    if (trunkNodes.empty()) return;
    float maxY = 0.01f;
    for (size_t idx : trunkNodes) maxY = std::max(maxY, nodes[idx].position.y);

    auto pushDetail = [&](const glm::vec3& a, const glm::vec3& b, float r1,
                          float r2, TreeSegmentKind kind) {
        if (!finiteVec3(a) || !finiteVec3(b)) return;
        if (glm::dot(b - a, b - a) <= 1.0e-9f) return;
        TreeSegment segment;
        segment.start = a;
        segment.end = b;
        segment.r1 = std::max(r1, active.minRadius * 0.5f);
        segment.r2 = std::max(r2, active.minRadius * 0.5f);
        segment.kind = kind;
        detailSegments.push_back(segment);
    };

    const int buttressCount = std::clamp(active.trunkButtressCount, 0, 16);
    if (buttressCount > 0) {
        const float baseR = std::max(active.rootRadius, 1.0e-3f);
        const float reach = baseR * (2.1f + 1.3f * clamp01(active.trunkBaseFlare)) +
                            baseR * 1.4f * clamp01(active.rootButtressFlare);
        const float height = std::max(maxY * std::clamp(active.rootButtressHeight, 0.02f, 0.8f),
                                      baseR * 1.5f);
        for (int i = 0; i < buttressCount; ++i) {
            const float ang = kTwoPi * static_cast<float>(i) /
                              static_cast<float>(buttressCount) +
                              signedUnit(seed, 400u + static_cast<uint32_t>(i)) * 0.22f;
            const float len = reach * (0.78f + 0.35f *
                unitHash(seed, 430u + static_cast<uint32_t>(i)));
            const glm::vec3 dir(std::cos(ang), 0.0f, std::sin(ang));
            const glm::vec3 a = dir * (baseR * 0.42f) + glm::vec3(0.0f, 0.01f, 0.0f);
            const glm::vec3 b = dir * len + glm::vec3(0.0f, height * 0.55f, 0.0f);
            pushDetail(a, b, baseR * 0.62f, std::max(active.minRadius * 0.6f, baseR * 0.16f),
                       TreeSegmentKind::Buttress);
        }
    }
    const float ribbing = clamp01(active.trunkCrossSectionIrregularity);
    if (ribbing > 0.0f) {
        const float frequency = 0.18f + 0.55f * ribbing;
        const int count = std::clamp(static_cast<int>(std::lround(3.0f + 5.0f * ribbing)), 2, 8);
        for (int i = 0; i < count; ++i) {
            const float t = clamp01((static_cast<float>(i) + 0.35f) /
                                    static_cast<float>(count));
            const size_t trunkIdx = trunkNodes[std::min(
                trunkNodes.size() - 1,
                static_cast<size_t>(t * static_cast<float>(trunkNodes.size() - 1)))];
            const TreeNode& n = nodes[trunkIdx];
            const float ang = kTwoPi * static_cast<float>(i) /
                              static_cast<float>(count) + t * frequency * 4.0f +
                              signedUnit(seed, 500u + static_cast<uint32_t>(i)) * 0.3f;
            const glm::vec3 radial(std::cos(ang), 0.0f, std::sin(ang));
            const float len = n.radius * (0.45f + 0.3f * ribbing);
            const glm::vec3 a = n.position + radial * (n.radius * 0.35f) -
                                glm::vec3(0.0f, len, 0.0f);
            const glm::vec3 b = n.position + radial * (n.radius * (0.65f + 0.35f * ribbing)) +
                                glm::vec3(0.0f, len, 0.0f);
            pushDetail(a, b, std::max(active.minRadius * 0.7f, n.radius * 0.28f),
                       std::max(active.minRadius * 0.5f, n.radius * 0.16f),
                       TreeSegmentKind::Buttress);
        }
    }
    const float knots = clamp01(active.trunkKnotTendency);
    if (knots > 0.0f) {
        const int count = std::clamp(static_cast<int>(std::lround(1.0f + 4.0f * knots)), 1, 6);
        for (int i = 0; i < count; ++i) {
            const float u = unitHash(seed, 600u + static_cast<uint32_t>(i));
            const float t = 0.22f + 0.62f * unitHash(seed, 630u + static_cast<uint32_t>(i));
            const size_t trunkIdx = trunkNodes[std::min(
                trunkNodes.size() - 1,
                static_cast<size_t>(t * static_cast<float>(trunkNodes.size() - 1)))];
            const TreeNode& n = nodes[trunkIdx];
            const float ang = kTwoPi * u;
            const glm::vec3 radial(std::cos(ang), 0.0f, std::sin(ang));
            const float r = n.radius * (0.28f + 0.22f * knots);
            const glm::vec3 center = n.position + radial * (n.radius * 0.72f);
            const glm::vec3 axis = normalizeOr(glm::cross(radial, glm::vec3(0.0f, 0.35f, 0.0f)),
                                               glm::vec3(0.0f, 1.0f, 0.0f));
            pushDetail(center - axis * r, center + axis * r, r * 0.9f, r * 0.55f,
                       TreeSegmentKind::Knot);
        }
    }
}

void TreeGenerator::generateRoots(const TreeParameters& active) {
    if (!active.rootsEnabled) return;
    const int primaryCount = std::clamp(active.rootPrimaryCount, 0, 24);
    if (primaryCount <= 0) return;
    const RootMode mode = active.rootMode;
    const bool allowUnderground = mode != RootMode::VisibleOnly;
    const bool allowExposed = mode != RootMode::UndergroundOnly;
    const float spread = std::clamp(active.rootSpread, 0.02f, 4.0f);
    const float depth = std::clamp(active.rootDepth, 0.01f, 4.0f);
    const float density = clamp01(active.rootDensity);
    const float rScale = std::clamp(active.rootRadiusScale, 0.1f, 2.0f);
    const float baseRadius = std::max(active.minRadius * 0.6f,
                                      active.rootRadius * rScale * 0.72f);
    const float exposure = clamp01(active.rootSurfaceExposure);
    const float downward = clamp01(active.rootDownwardBias);
    const float twist = clamp01(active.rootTwist);
    const float secondaryDensity = std::max(active.rootSecondaryDensity, 0.0f);
    const float fineDensity = std::max(active.rootFineDensity, 0.0f);
    const std::uint64_t seed = static_cast<std::uint64_t>(
        static_cast<std::uint32_t>(active.seed)) + 0x40075ull;
    constexpr size_t kMaxRootNodes = 512;

    auto pushRoot = [&](const glm::vec3& pos, float radius, int parent, int depthVal,
                        int order, bool exposed) -> int {
        if (roots.size() >= kMaxRootNodes) return -1;
        if (!finiteVec3(pos) || !std::isfinite(radius)) return -1;
        const int index = static_cast<int>(roots.size());
        roots.emplace_back(pos, std::max(radius, active.minRadius * 0.25f),
                           parent, depthVal, order, exposed);
        return index;
    };
    const int baseIndex = pushRoot(glm::vec3(0.0f), baseRadius, -1, 0, 0,
                                   mode == RootMode::VisibleOnly);
    if (baseIndex < 0) return;

    auto spawnFine = [&](const glm::vec3& pos, int parent, int depthVal, int order,
                         float radius, float scale, float angle, bool exposed,
                         int salt, int subSalt) {
        if (fineDensity <= 0.0f) return;
        const float chance = clamp01(fineDensity * density * 0.42f);
        if (unitHash(seed, 1300u + static_cast<uint32_t>(salt) * 163u +
                         static_cast<uint32_t>(subSalt) * 29u) >= chance)
            return;
        const float fa = angle + (unitHash(seed, 1400u + static_cast<uint32_t>(
            salt * 31 + subSalt)) - 0.5f) * 2.4f;
        const glm::vec3 fdir(std::cos(fa), exposed ? 0.005f : -0.10f * depth,
                             std::sin(fa));
        const glm::vec3 fp = pos + fdir * (scale * 0.35f);
        pushRoot(fp, std::max(active.minRadius * 0.25f, radius * 0.34f),
                 parent, depthVal, std::min(3, order + 1), exposed);
    };

    auto addRootChain = [&](int salt, bool exposed, float startAngle,
                            float length, float depthUse, float startRadius,
                            int steps, bool radial) {
        glm::vec3 p(0.0f);
        int parent = baseIndex;
        int depthVal = 1;
        float heading = startAngle;
        const float phase = unitHash(seed, 700u + static_cast<uint32_t>(salt)) * 6.2831853f;
        for (int step = 0; step < steps; ++step) {
            const float t0 = static_cast<float>(step) / static_cast<float>(steps);
            const float t1 = static_cast<float>(step + 1) / static_cast<float>(steps);
            const float wobble = (unitHash(seed, 800u + static_cast<uint32_t>(salt) * 97u +
                                           static_cast<uint32_t>(step) * 13u) - 0.5f) *
                                 (0.35f + 0.85f * twist);
            heading = startAngle + wobble * (0.4f + 0.6f * t1);
            const glm::vec3 horiz(std::cos(heading), 0.0f, std::sin(heading));
            glm::vec3 next;
            if (radial) {
                const float dist = length * t1;
                const float lateralWobble = twist * 0.035f *
                    std::sin(phase + t1 * 4.2f);
                const glm::vec3 side(-std::sin(heading), 0.0f, std::cos(heading));
                next = horiz * dist + side * lateralWobble;
                if (exposed) {
                    next.y = 0.010f + 0.020f * std::sin(t1 * 3.14159265f) +
                             0.004f * std::sin((t1 * 2.0f + phase) * 3.14159f);
                } else {
                    next.y = p.y - depthUse * (t1 - t0) *
                        (0.35f + 0.65f * (downward * 0.75f + 0.25f));
                }
            } else {
                next = p + glm::vec3(horiz.x, 0.0f, horiz.z) * (length * 0.12f * t1);
                next.y = p.y - depthUse * (t1 - t0) *
                    (0.55f + 0.45f * downward);
                next.x += 0.02f * twist * std::sin(phase + t1 * 5.0f);
                next.z += 0.02f * twist * std::cos(phase + t1 * 4.3f);
            }
            const float radius = startRadius * (1.0f - 0.72f * t1);
            const int node = pushRoot(next, radius, parent, depthVal, 1, exposed);
            if (node < 0) break;

            if (radial && secondaryDensity > 0.0f && step > 0 && step + 1 < steps) {
                const float chance = clamp01(secondaryDensity * density * 0.30f);
                if (unitHash(seed, 900u + static_cast<uint32_t>(salt) * 131u +
                                 static_cast<uint32_t>(step) * 17u) < chance) {
                    const float sideSign = unitHash(seed,
                        930u + static_cast<uint32_t>(salt) * 71u +
                         static_cast<uint32_t>(step) * 19u) > 0.5f ? 1.0f : -1.0f;
                    const float sideAngle = heading + sideSign *
                        (0.55f + 0.45f * unitHash(seed,
                            950u + static_cast<uint32_t>(salt)));
                    const float secLen = length * (0.34f + 0.22f * unitHash(
                        seed, 970u + static_cast<uint32_t>(salt)));
                    const float secR = radius * (0.50f + 0.16f * clamp01(density));
                    glm::vec3 sp = next;
                    int spParent = node;
                    int sdepth = depthVal + 1;
                    for (int k = 0; k < 2; ++k) {
                        const float u = static_cast<float>(k + 1) * 0.5f;
                        sp += glm::vec3(std::cos(sideAngle), 0.0f,
                                        std::sin(sideAngle)) * (secLen * 0.5f) +
                              glm::vec3(0.0f, exposed ? 0.004f :
                                  -depthUse * 0.12f * (0.5f + 0.5f * u), 0.0f);
                        const int sn = pushRoot(sp, secR * (1.0f - 0.35f * u),
                                                spParent, sdepth, 2, exposed);
                        if (sn < 0) break;
                        spawnFine(sp, sn, sdepth + 1, 2, secR * 0.7f,
                                  secLen * 0.6f, sideAngle, exposed, salt,
                                  step * 4 + k);
                        spParent = sn;
                        ++sdepth;
                    }
                }
            }
            if (radial)
                spawnFine(next, node, depthVal + 1, 1, radius, length,
                          heading, exposed, salt, step);
            parent = node;
            p = next;
            ++depthVal;
        }
    };

    RootArchitecture arch = active.rootArchitecture;
    int surfaceCount = 0;
    if (allowExposed) {
        if (arch == RootArchitecture::Surface) {
            surfaceCount = primaryCount;
        } else if (arch == RootArchitecture::Buttress) {
            surfaceCount = std::max(2, static_cast<int>(std::lround(
                static_cast<float>(primaryCount) * std::max(exposure, 0.45f))));
        } else {
            surfaceCount = static_cast<int>(std::lround(
                static_cast<float>(primaryCount) * exposure));
        }
        surfaceCount = std::clamp(surfaceCount, 0, primaryCount);
        if (mode == RootMode::VisibleOnly)
            surfaceCount = std::max(1, primaryCount);
    }
    int undergroundCount = 0;
    if (allowUnderground) {
        switch (arch) {
            case RootArchitecture::Taproot:
                undergroundCount = std::max(1, primaryCount / 2);
                break;
            case RootArchitecture::Fibrous:
                undergroundCount = std::min(24, primaryCount * 2);
                break;
            default:
                undergroundCount = primaryCount;
                break;
        }
    }

    // Taproot / heart central anchor descending vertically.
    if (allowUnderground && (arch == RootArchitecture::Taproot ||
                             arch == RootArchitecture::Heart)) {
        const int tapSteps = arch == RootArchitecture::Taproot ? 5 : 3;
        const float tapDepth = depth * (arch == RootArchitecture::Taproot ? 1.75f : 0.95f);
        const float tapRadius = baseRadius * (arch == RootArchitecture::Taproot ? 0.90f : 0.62f);
        addRootChain(100, false, 0.0f, tapDepth, tapDepth, tapRadius, tapSteps, false);
    }

    const float surfaceLength = spread * (arch == RootArchitecture::Surface ? 1.25f : 1.0f);
    const float surfaceRadiusMul = arch == RootArchitecture::Buttress ? 1.55f : 1.0f;
    for (int i = 0; i < surfaceCount && roots.size() < kMaxRootNodes; ++i) {
        const float angle = kTwoPi * static_cast<float>(i) /
            static_cast<float>(std::max(1, surfaceCount)) +
            signedUnit(seed, 1000u + static_cast<uint32_t>(i)) * 0.38f;
        const float len = surfaceLength * (0.78f + 0.35f *
            unitHash(seed, 1030u + static_cast<uint32_t>(i)));
        const float rad = baseRadius * surfaceRadiusMul *
            (0.70f + 0.28f * unitHash(seed, 1060u + static_cast<uint32_t>(i)));
        addRootChain(200 + i, true, angle, len, depth * 0.4f, rad, 4, true);
    }

    float radialSpread = spread;
    float radialDepth = depth * 0.85f;
    float radialRadiusMul = 0.85f;
    int radialSteps = 4;
    switch (arch) {
        case RootArchitecture::Taproot:
            radialSpread = spread * 0.55f; radialDepth = depth * 0.55f;
            radialRadiusMul = 0.70f; radialSteps = 3; break;
        case RootArchitecture::Heart:
            radialSpread = spread * 0.78f; radialDepth = depth * 1.20f;
            radialRadiusMul = 0.90f; radialSteps = 4; break;
        case RootArchitecture::Lateral:
            radialSpread = spread; radialDepth = depth * 0.85f;
            radialRadiusMul = 0.85f; radialSteps = 4; break;
        case RootArchitecture::Surface:
            radialSpread = spread * 0.90f; radialDepth = depth * 0.35f;
            radialRadiusMul = 0.65f; radialSteps = 3; break;
        case RootArchitecture::Buttress:
            radialSpread = spread * 0.82f; radialDepth = depth * 0.45f;
            radialRadiusMul = 1.10f; radialSteps = 3; break;
        case RootArchitecture::Fibrous:
            radialSpread = spread * 0.72f; radialDepth = depth * 0.48f;
            radialRadiusMul = 0.48f; radialSteps = 3; break;
        default: break;
    }
    for (int i = 0; i < undergroundCount && roots.size() < kMaxRootNodes; ++i) {
        const float angle = kTwoPi * static_cast<float>(i) /
            static_cast<float>(std::max(1, undergroundCount)) + 0.35f +
            signedUnit(seed, 1100u + static_cast<uint32_t>(i)) * 0.42f;
        const float len = radialSpread * (0.74f + 0.36f *
            unitHash(seed, 1130u + static_cast<uint32_t>(i)));
        const float rad = baseRadius * radialRadiusMul *
            (0.72f + 0.26f * unitHash(seed, 1160u + static_cast<uint32_t>(i)));
        addRootChain(300 + i, false, angle, len, radialDepth, rad,
                     radialSteps, true);
    }
}

void TreeGenerator::generateCavities(const TreeParameters& active) {
    const float hollow = clamp01(active.trunkHollowFraction);
    const float cavity = clamp01(active.trunkCavityFraction);
    if ((hollow <= 0.0f && cavity <= 0.0f) || nodes.size() < 2) return;
    const std::uint64_t seed = static_cast<std::uint64_t>(
        static_cast<std::uint32_t>(active.seed)) + 0xca7127ull;
    std::vector<size_t> trunkIdx;
    for (size_t i = 1; i < nodes.size(); ++i) {
        if (nodes[i].trunk || nodes[i].branchOrder == 0) trunkIdx.push_back(i);
    }
    if (trunkIdx.empty()) {
        for (size_t i = 1; i < nodes.size(); ++i) trunkIdx.push_back(i);
    }
    auto pickNode = [&](std::uint32_t salt, float lo, float hi) -> const TreeNode& {
        const float t = lo + (hi - lo) * unitHash(seed, salt);
        const size_t pos = std::min(trunkIdx.size() - 1,
            static_cast<size_t>(t * static_cast<float>(trunkIdx.size() - 1)));
        return nodes[trunkIdx[pos]];
    };
    if (hollow > 0.0f) {
        const int count = hollow > 0.55f ? 2 : 1;
        for (int i = 0; i < count && cavities.size() < 6; ++i) {
            const TreeNode& n = pickNode(1500u + static_cast<uint32_t>(i), 0.18f, 0.62f);
            const float ang = kTwoPi * unitHash(seed, 1520u + static_cast<uint32_t>(i));
            const float r = std::min(n.radius * 0.78f,
                std::max(n.radius * 0.30f, n.radius * (0.30f + 0.35f * hollow)));
            TreeCavity c;
            c.center = n.position + glm::vec3(std::cos(ang), 0.0f, std::sin(ang)) *
                       (n.radius * 0.22f);
            c.radii = glm::vec3(r, r * 1.75f, r);
            c.hollow = true;
            c.trunkNode = static_cast<int>(trunkIdx[0]);
            cavities.push_back(c);
        }
    }
    if (cavity > 0.0f) {
        const int count = std::clamp(static_cast<int>(std::lround(1.0f + 3.0f * cavity)), 1, 4);
        for (int i = 0; i < count && cavities.size() < 8; ++i) {
            const float u = unitHash(seed, 1600u + static_cast<uint32_t>(i));
            const size_t idx = std::min(nodes.size() - 1,
                static_cast<size_t>(u * static_cast<float>(nodes.size() - 1)) + 1);
            const TreeNode& n = nodes[idx];
            const float ang = kTwoPi * unitHash(seed, 1630u + static_cast<uint32_t>(i));
            const glm::vec3 radial(std::cos(ang), 0.0f, std::sin(ang));
            const float r = std::max(active.minRadius * 0.35f,
                std::min(n.radius * 0.48f, n.radius * (0.22f + 0.22f * cavity)));
            TreeCavity c;
            c.center = n.position + radial * (n.radius * 0.55f);
            c.radii = glm::vec3(r, r * 1.25f, r * 0.85f);
            c.hollow = false;
            c.trunkNode = static_cast<int>(idx);
            cavities.push_back(c);
        }
    }
}

void TreeGenerator::generateFeatures(const TreeParameters& active) {
    if (features.size() > 0) return;
    if ((!active.flowersEnabled && !active.fruitsEnabled) || active.maxFeatures <= 0 ||
        nodes.size() < 4)
        return;
    const int ageIndex = static_cast<int>(active.ageStage);
    const int matureStage = std::max(2, active.featureMatureStage);
    if (ageIndex < matureStage) return;

    const TreeSeason season = active.season;
    auto seasonOrder = [](TreeSeason s) {
        switch (s) {
            case TreeSeason::Spring: return 0;
            case TreeSeason::Summer: return 1;
            case TreeSeason::Autumn: return 2;
            case TreeSeason::Winter: default: return 3;
        }
    };
    const bool flowersActive = active.flowersEnabled && active.flowerDensity > 0.0f &&
        season == active.flowerSeason;
    bool fruitsActive = false;
    bool fruitMature = true;
    float fruitDensityScale = 1.0f;
    if (active.fruitsEnabled && active.fruitDensity > 0.0f) {
        if (season == active.fruitSeason) {
            fruitsActive = true;
        } else if (season == TreeSeason::Summer && active.fruitSeason == TreeSeason::Autumn) {
            fruitsActive = true;
            fruitMature = false;
            fruitDensityScale = 0.55f;
        } else if (season == TreeSeason::Winter &&
                   (active.fruitPersists || active.fruitType == BotanicalFeatureType::PineCone)) {
            fruitsActive = true;
            fruitDensityScale = 0.78f;
        } else if (active.fruitPersists &&
                   seasonOrder(season) >= seasonOrder(active.fruitSeason) &&
                   seasonOrder(season) < 3) {
            fruitsActive = true;
            fruitDensityScale = 0.7f;
        }
    }
    if (!flowersActive && !fruitsActive) return;

    // Features attach to the upper outer branch network of the actually
    // generated specimen, so capped/smaller trees still carry their cones,
    // acorns or blossom instead of depending on the nominal crown height.
    float maxTreeY = 0.01f;
    for (const TreeNode& n : nodes) maxTreeY = std::max(maxTreeY, n.position.y);
    const float minFeatureHeight = maxTreeY * std::clamp(
        1.0f - 0.55f * clamp01(active.featureHeightFraction), 0.15f, 0.85f);
    struct Candidate { size_t index = 0; float key = 0.0f; };
    std::vector<Candidate> candidates;
    candidates.reserve(nodes.size());
    const std::uint64_t seed = static_cast<std::uint64_t>(
        static_cast<std::uint32_t>(active.seed)) +
        static_cast<std::uint64_t>(static_cast<int>(active.species)) * 977ull + 0xf0a5ull;
    for (size_t i = 1; i < nodes.size(); ++i) {
        const TreeNode& n = nodes[i];
        if (n.dead || n.broken) continue;
        if (n.branchOrder < 1) continue;
        if (n.parent < 0 || static_cast<size_t>(n.parent) >= nodes.size()) continue;
        if (active.featureHeightFraction > 0.0f &&
            n.position.y < minFeatureHeight)
            continue;
        const float key = unitHash(seed, static_cast<std::uint32_t>(i) * 113u + 31u);
        candidates.push_back({i, key});
    }
    if (candidates.empty()) return;
    std::sort(candidates.begin(), candidates.end(),
              [](const Candidate& a, const Candidate& b) {
                  if (a.key != b.key) return a.key > b.key;
                  return a.index < b.index;
              });

    const int maxFeatures = std::clamp(active.maxFeatures, 0, 256);
    auto emitCategory = [&](bool flower, int budget, float density, bool mature) {
        if (budget <= 0 || density <= 0.0f) return;
        const int target = std::clamp(static_cast<int>(std::lround(
            static_cast<float>(budget) * clamp01(density))), 1, budget);
        const BotanicalFeatureType type = flower ? active.flowerType : active.fruitType;
        const glm::vec3 baseColor = flower ? active.flowerColor : active.fruitColor;
        const float size = flower ? active.flowerSize : active.fruitSize;
        float length = 1.0f, width = 1.0f, depthF = 1.0f;
        switch (type) {
            case BotanicalFeatureType::CarobPod: length = 2.8f; width = 0.42f; depthF = 0.35f; break;
            case BotanicalFeatureType::Catkin: length = 2.2f; width = 0.38f; depthF = 0.32f; break;
            case BotanicalFeatureType::PineCone: length = 1.15f; width = 0.78f; depthF = 0.72f; break;
            case BotanicalFeatureType::Acorn: length = 1.15f; width = 0.72f; depthF = 0.68f; break;
            case BotanicalFeatureType::ChestnutHusk: length = 1.0f; width = 0.95f; depthF = 0.9f; break;
            case BotanicalFeatureType::Fig: length = 0.95f; width = 0.9f; depthF = 0.9f; break;
            case BotanicalFeatureType::EucalyptusCapsule: length = 0.9f; width = 0.8f; depthF = 0.8f; break;
            case BotanicalFeatureType::EucalyptusFlower: length = 0.9f; width = 0.85f; depthF = 0.8f; break;
            case BotanicalFeatureType::OliveFruit: length = 1.05f; width = 0.72f; depthF = 0.7f; break;
            case BotanicalFeatureType::Almond: length = 1.15f; width = 0.68f; depthF = 0.52f; break;
            case BotanicalFeatureType::Samara: length = 1.45f; width = 0.62f; depthF = 0.22f; break;
            case BotanicalFeatureType::BeechNut: length = 0.95f; width = 0.75f; depthF = 0.72f; break;
            case BotanicalFeatureType::LindenFlower: length = 0.9f; width = 0.8f; depthF = 0.75f; break;
            case BotanicalFeatureType::StrawberryFruit: length = 0.95f; width = 0.9f; depthF = 0.9f; break;
            case BotanicalFeatureType::Banana: length = 2.2f; width = 0.52f; depthF = 0.52f; break;
            case BotanicalFeatureType::Blossom: length = 0.85f; width = 0.85f; depthF = 0.7f; break;
            default: break;
        }
        const float halfBase = std::max(0.006f, 0.038f * std::max(size, 0.05f));
        int emitted = 0;
        for (size_t c = 0; c < candidates.size() && emitted < target &&
                           static_cast<int>(features.size()) < maxFeatures; ++c) {
            const TreeNode& node = nodes[candidates[c].index];
            const TreeNode& parent = nodes[static_cast<size_t>(node.parent)];
            glm::vec3 dir = node.position - parent.position;
            if (glm::dot(dir, dir) <= 1.0e-10f) continue;
            dir = normalizeOr(dir, glm::vec3(0.0f, 1.0f, 0.0f));
            glm::vec3 outward = normalizeOr(
                glm::vec3(node.position.x, 0.25f, node.position.z),
                glm::vec3(0.0f, 1.0f, 0.0f));
            const float cHash = unitHash(seed,
                static_cast<uint32_t>(candidates[c].index) * 199u + (flower ? 3u : 5u));
            const float clusterReach = std::max(active.featureClusterRadius, 0.0f) *
                                       halfBase * 0.55f;
            const float offset = halfBase * (0.8f + 1.6f * cHash) +
                                 clusterReach * unitHash(seed,
                                     static_cast<uint32_t>(candidates[c].index) * 223u + 17u);
            const glm::vec3 center = node.position + outward * offset +
                dir * (offset * 0.4f) - glm::vec3(0.0f, offset * 0.35f, 0.0f);
            BotanicalFeature feature;
            feature.type = type;
            feature.center = center;
            feature.axisX = dir;
            feature.axisY = normalizeOr(glm::cross(
                std::abs(dir.y) > 0.9f ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f),
                dir), glm::vec3(0.0f, 0.0f, 1.0f));
            feature.axisZ = normalizeOr(glm::cross(feature.axisX, feature.axisY),
                                        glm::vec3(0.0f, 0.0f, 1.0f));
            const float jitter = 0.82f + 0.36f * cHash;
            feature.halfX = halfBase * length * jitter;
            feature.halfY = halfBase * width * jitter;
            feature.halfZ = halfBase * depthF * jitter;
            feature.color = baseColor;
            if (!flower && !mature)
                feature.color = glm::mix(baseColor, glm::vec3(0.30f, 0.42f, 0.14f), 0.55f);
            if (!flower && mature)
                feature.color = baseColor * (0.86f + 0.28f * unitHash(seed,
                    static_cast<uint32_t>(candidates[c].index) * 211u + 9u));
            feature.color = glm::clamp(feature.color, glm::vec3(0.0f), glm::vec3(1.0f));
            feature.season = season;
            feature.mature = mature;
            feature.isFlower = flower;
            features.push_back(feature);
            ++emitted;
        }
    };

    const int flowerBudget = (flowersActive && fruitsActive)
        ? std::max(1, maxFeatures / 2) : (flowersActive ? maxFeatures : 0);
    const int fruitBudget = (flowersActive && fruitsActive)
        ? std::max(1, maxFeatures - maxFeatures / 2) : (fruitsActive ? maxFeatures : 0);
    if (flowersActive) emitCategory(true, flowerBudget, active.flowerDensity, true);
    if (fruitsActive)
        emitCategory(false, fruitBudget, active.fruitDensity * fruitDensityScale, fruitMature);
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
        if (child.dead || child.broken) continue;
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
    const float spacing = f.size * 0.5f *
        (1.0f - 0.6f * clamp01(f.clusterOverlap));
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
    cluster.halfX *= architectureLengthFactor(f.architecture) *
                     foliageShapeLengthFactor(f.shape);
    cluster.halfY *= architectureWidthFactor(f.architecture) *
                     foliageShapeWidthFactor(f.shape);
    cluster.halfZ *= architectureThicknessFactor(f.architecture) *
                     foliageShapeThicknessFactor(f.shape);
    if (f.orientationTilt != 0.0f) {
        const float tilt = std::clamp(f.orientationTilt, -1.5f, 1.5f);
        cluster.axisY = normalizeOr(
            rotateAroundAxis(cluster.axisY, cluster.axisX, tilt), cluster.axisY);
        cluster.axisZ = normalizeOr(
            rotateAroundAxis(cluster.axisZ, cluster.axisX, tilt), cluster.axisZ);
        cluster.axisY = normalizeOr(
            cluster.axisY - cluster.axisX * glm::dot(cluster.axisY, cluster.axisX),
            cluster.axisY);
        cluster.axisZ = normalizeOr(glm::cross(cluster.axisX, cluster.axisY),
                                    cluster.axisZ);
    }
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
    cluster.leafShape = static_cast<int>(f.shape);
    cluster.season = static_cast<int>(active.season);
    const float surface = clamp01(
        AttractorField::crownSurfaceMetric(active, cluster.center));
    const float ageBase = clamp01(
        static_cast<float>(active.ageStage) /
        static_cast<float>(std::max<size_t>(1, kTreeAgeStageCount - 1)));
    const float h = unitHash(static_cast<std::uint64_t>(
        static_cast<std::uint32_t>(active.seed)) + 0x7a1eull,
        static_cast<std::uint32_t>(
            hashVec(cluster.center, 23u) * 100000.0f));
    cluster.ageTint = clamp01(ageBase + (h - 0.5f) * 0.18f);
    cluster.sunTint = clamp01((surface - 0.42f) / 0.58f * 0.75f + 0.25f * h);
    cluster.color = glm::clamp(evaluateFoliageColor(active, cluster),
                               glm::vec3(0.0f), glm::vec3(1.0f));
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
        if (child.dead || child.broken) continue;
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
        const float outer = clamp01((surface - 0.50f) / 0.50f);
        const float toneWeight = glm::mix(
            std::max(f.innerDensity, 0.0f) * std::max(f.shadowDensity, 0.0f),
            std::max(f.outerDensity, 0.0f) * std::max(f.sunDensity, 0.0f), outer);
        const float weight = std::max(
            (0.45f + 0.55f * depthT) * (0.60f + 0.40f * thin) *
                (0.80f + 0.20f * orderT + orderBias) * toneWeight,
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
    const float spacing = f.size * 0.5f *
        (1.0f - 0.6f * clamp01(f.clusterOverlap));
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
    if (active.season == TreeSeason::Summer && legacyFoliage(active)) return;
    float keep = 1.0f;
    switch (active.season) {
        case TreeSeason::Spring:
            keep = std::clamp(f.springDensityScale, 0.0f, 1.0f);
            break;
        case TreeSeason::Autumn:
            keep = std::clamp(f.autumnDensityScale, 0.0f, 1.0f);
            break;
        case TreeSeason::Winter:
            if (f.evergreen)
                keep = std::clamp(std::max(f.winterDensityScale, 0.72f), 0.0f, 1.0f);
            else
                keep = std::clamp(f.winterDensityScale, 0.0f, 1.0f);
            break;
        case TreeSeason::Summer:
        default:
            keep = 1.0f;
            break;
    }
    if (keep < 0.999f) {
        const float drop = clamp01(1.0f - keep);
        std::vector<FoliageCluster> kept;
        kept.reserve(foliage.size());
        for (FoliageCluster& c : foliage) {
            const float u = hashVec(c.center,
                static_cast<std::uint32_t>(f.seed) * 47u +
                static_cast<uint32_t>(active.season) * 101u + 13u);
            if (u >= drop) kept.push_back(c);
        }
        foliage = std::move(kept);
    }
    for (FoliageCluster& c : foliage) {
        c.season = static_cast<int>(active.season);
        if (c.color == glm::vec3(0.0f)) {
            glm::vec3 base = glm::mix(f.primaryColor, f.secondaryColor,
                                      clamp01(c.tint));
            switch (active.season) {
                case TreeSeason::Spring:
                    base = glm::mix(base, f.springColor, 0.35f); break;
                case TreeSeason::Autumn:
                    base = glm::mix(base, f.autumnColor,
                                    std::max(std::clamp(f.autumnMix, 0.0f, 1.0f), 0.5f));
                    break;
                case TreeSeason::Winter:
                    base = glm::mix(base, f.winterColor, 0.4f); break;
                default: break;
            }
            c.color = glm::clamp(base, glm::vec3(0.0f), glm::vec3(1.0f));
        }
    }
}

} // namespace tree
