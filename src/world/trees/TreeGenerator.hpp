#pragma once

#include <glm/glm.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <random>
#include <vector>

#include "src/world/trees/Attractor.hpp"
#include "src/world/trees/AttractorField.hpp"
#include "src/world/trees/BotanicalFeature.hpp"
#include "src/world/trees/FoliageCluster.hpp"
#include "src/world/trees/RootNode.hpp"
#include "src/world/trees/TreeCavity.hpp"
#include "src/world/trees/TreeGenerationLodSettings.hpp"
#include "src/world/trees/TreeGrowthEnvironment.hpp"
#include "src/world/trees/TreeParameters.hpp"
#include "src/world/trees/TreeSegment.hpp"
#include "src/world/trees/TreeSpatialGrid.hpp"
#include "src/world/trees/TreeNode.hpp"

namespace tree {

// Species-driven procedural tree generator.
//
// The legacy path is Runions et al. space colonization: a pre-grown trunk,
// cached nearest-node attractor association, per-iteration growth toward the
// average attractor direction, attractor killing by segment distance and
// bottom-up branch radii/foliage. The framework adds opt-in distribution
// masks/density, growth strategies, environmental fields, branching controls,
// generation LOD and foliage architectures while preserving that legacy path
// for default parameters. Botanical additions (root systems, trunk
// buttress/knot detail, dead/broken branches, flowers/fruits, cavities and
// seasonal foliage) are driven by explicit profile fields and are neutral for
// legacy presets.
class TreeGenerator {
public:
    struct Stats {
        int nodes = 0;
        int segments = 0;
        int attractors = 0;
        int acceptedAttractors = 0;
        int consumedAttractors = 0;
        int aliveAttractors = 0;
        int iterations = 0;
        int maxDepth = 0;
        int maxBranchOrder = 0;
        int foliageClusters = 0;
        double generationMs = 0.0;
        std::size_t geometryMemoryBytes = 0;
        bool capped = false;
        int rootNodes = 0;
        int rootSegments = 0;
        int features = 0;
        int deadBranches = 0;
        int brokenBranches = 0;
        int cavities = 0;
        int trunkDetailSegments = 0;
    };

    std::vector<TreeNode>       nodes;
    std::vector<FoliageCluster> foliage;
    std::vector<RootNode>       roots;
    std::vector<BotanicalFeature> features;
    std::vector<TreeCavity>     cavities;
    std::vector<TreeSegment>    detailSegments;
    AttractorField              field;
    TreeParameters              params;

    Stats generate();

private:
    // Core generation stages.
    void buildTrunk(const TreeParameters& active);
    void cacheInitialNearest(const TreeParameters& active);
    bool iterate(const TreeParameters& active, int iteration);
    void updateNearest();
    void killAttractors(const TreeParameters& active);
    void assignBranchOrders(const TreeParameters& active);
    void pruneToMaxOrder(const TreeParameters& active);
    void applyAgeDamage(const TreeParameters& active);
    void assignRadii(const TreeParameters& active);
    void applyTrunkRadii(const TreeParameters& active);
    void buildTrunkDetails(const TreeParameters& active);
    void generateRoots(const TreeParameters& active);
    void generateFeatures(const TreeParameters& active);
    void generateCavities(const TreeParameters& active);
    void placeFoliage(const TreeParameters& active);

    // Growth helpers.
    bool legacyGrowth(const TreeParameters& active) const;
    bool needsSpatialGrid(const TreeParameters& active) const;
    void initSpatialGrid(const TreeParameters& active);
    int appendNode(const TreeParameters& active, const glm::vec3& position,
                   float radius, int parent, int depth, int branchOrder,
                   int provisionalOrder);
    void rebuildChildCount();
    glm::vec3 growthDirection(const TreeParameters& active, int nodeIndex,
                              int iteration, const glm::vec3& attractorDir);
    glm::vec3 competitionDirection(const TreeParameters& active,
                                   int nodeIndex, const glm::vec3& p) const;
    float localDensityAt(const glm::vec3& p, float radius,
                         int exclude = -1) const;
    bool applyBranching(const TreeParameters& active, int nodeIndex,
                        int iteration, bool lateral, glm::vec3& dir,
                        float& length) const;
    bool allowLateralGrowth(const TreeParameters& active, int nodeIndex,
                            int iteration) const;

    // Foliage helpers.
    void placeLegacyFoliage(const TreeParameters& active);
    void placeExtendedFoliage(const TreeParameters& active);
    bool buildCluster(const TreeParameters& active, size_t nodeIndex, float t,
                      std::mt19937& rng,
                      std::uniform_real_distribution<float>& unit,
                      FoliageCluster& out, glm::vec3& centerOut) const;
    void adaptClusterForArchitecture(const TreeParameters& active,
                                     FoliageCluster& cluster) const;
    void applySeasonalFoliage(const TreeParameters& active);

    AttractorField::Stats fieldStats_{};
    TreeSpatialGrid spatialGrid_;
    std::vector<glm::vec3> nodePositions_;
    std::vector<int> growthOrder_;
    std::vector<glm::vec3> directions_;
    std::vector<int>       counts_;
    std::vector<int>       newNodes_;
    std::vector<int>       childCount_;
    bool capped_ = false;
};

} // namespace tree
