// CPU regression for the Open World water layer on the aligned 16 m octree
// lattice. The Classic fBM map has a shallow ocean (about -16 m minimum), so
// a zero-bias terrain-difference water clip has no negative lattice corner
// and collapses to an empty transparent root; the shared sea slab must keep a
// real Surface root with the water plane at the selected level.
//
// Build/run: scripts/test_open_world_water.sh

#include <cmath>
#include <cstdio>
#include <vector>

#include <glm/glm.hpp>

#include "src/world/scenes/components/OpenWorldTerrain.hpp"
#include "src/world/scenes/OpenWorldTerrainConfig.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/OctreeNode.hpp"
#include "src/geometry/sdf/core/SDF.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/core/math/geometry/ContainmentType.hpp"
#include "src/core/math/geometry/Transformation.hpp"

namespace {

int failures = 0;
int checks = 0;

void check(bool condition, const char* what) {
    ++checks;
    if (!condition) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s\n", what);
    }
}

struct NodeCounts {
    std::size_t total = 0;
    std::size_t surface = 0;
};

void countNodes(const Octree& tree, OctreeNode* node, NodeCounts& out) {
    if (node == nullptr) return;
    ++out.total;
    if (node->getType() == SpaceType::Surface) ++out.surface;
    OctreeNode* children[8] = {};
    node->getChildren(*tree.allocator, children);
    for (OctreeNode* child : children) countNodes(tree, child, out);
}

} // namespace

int main() {
    const float tileSize = OpenWorldTerrain::kTileSize;
    const glm::vec3 rootMin(-256.0f, OpenWorldTerrainConfig::kMinY, -256.0f);
    const float rootSize = 512.0f;
    const BoundingBox mapBox(
        glm::vec3(-256.0f, OpenWorldTerrainConfig::kMinY, -256.0f),
        glm::vec3(256.0f, OpenWorldTerrainConfig::kMaxY, 256.0f));
    const glm::vec3 rootMinConfig(-OpenWorldTerrain::kHalfExtent,
                                  OpenWorldTerrain::kMinY,
                                  -OpenWorldTerrain::kHalfExtent);
    const BoundingCube mapRootCube(rootMinConfig,
                                   OpenWorldTerrain::kMapRootSize);

    // Box clip containment must follow the box, not its diagonal bounding
    // sphere: otherwise Octree::expand grows the aligned 8,192 m Open World
    // root cube (the water and terrain layers then use different lattices).
    const Transformation mapModel(mapBox.getLength() * 0.5f,
                                  mapBox.getCenter(), 0.0f, 0.0f, 0.0f);
    const BoxDistanceFunction mapBoundary(mapModel, tileSize);
    check(mapBoundary.isContained(mapRootCube),
          "Open World map boundary is contained by the aligned 8,192 m root");
    const BoundingCube insideMap(glm::vec3(0.0f, 64.0f, 0.0f), 128.0f);
    const BoundingCube outsideMap(glm::vec3(2000.0f, 0.0f, 0.0f), 64.0f);
    const BoundingCube straddleMap(glm::vec3(250.0f, 64.0f, 0.0f), 32.0f);
    check(mapBoundary.check(insideMap) == ContainmentType::Contains &&
              mapBoundary.check(outsideMap) == ContainmentType::Disjoint &&
              mapBoundary.check(straddleMap) == ContainmentType::Intersects,
          "box clip check classifies inside, disjoint and crossing cells");

    // Rotated box support: a 45-degree yaw box fits its containing cube and
    // rejects a cube that only contains the axis-aligned half extents.
    const Transformation rotatedModel(
        glm::vec3(100.0f, 50.0f, 100.0f), glm::vec3(0.0f),
        glm::quat(glm::angleAxis(glm::radians(45.0f),
                                 glm::vec3(0.0f, 1.0f, 0.0f))));
    const BoxDistanceFunction rotated(rotatedModel, 0.0f);
    const BoundingCube rotatedContaining(glm::vec3(-150.0f), 300.0f);
    const BoundingCube rotatedTooSmall(glm::vec3(-110.0f), 220.0f);
    check(rotated.isContained(rotatedContaining) &&
              !rotated.isContained(rotatedTooSmall),
          "rotated box containment tests all eight oriented corners");

    // Shallow Classic-scale root: 512 m cube, top water plane at y = 0.
    for (float waterLevel : {0.0f, -20.0f}) {
        Octree transparent(BoundingCube(glm::vec3(0.0f), 1.0f), tileSize);
        transparent.setMin(rootMin);
        transparent.setLength(rootSize);
        transparent.reset();
        Octree::OctreeNodeDataHandler update = [](const OctreeNodeData&) {};
        Octree::OctreeNodeDataHandler remove = [](const OctreeNodeData&) {};

        OpenWorldTerrain::stampWater(transparent, mapBox, waterLevel, tileSize,
                                    update, remove);

        check(std::fabs(transparent.getMin().x - rootMin.x) < 1.0e-5f &&
                  std::fabs(transparent.getMin().y - rootMin.y) < 1.0e-5f &&
                  std::fabs(transparent.getMin().z - rootMin.z) < 1.0e-5f &&
                  std::fabs(transparent.getLengthX() - rootSize) < 1.0e-5f,
              "water stamp keeps the pre-aligned root cube");
        check(transparent.root != nullptr &&
                  transparent.root->getType() == SpaceType::Surface,
              "water stamp yields a Surface root (non-empty raymarch layer)");

        NodeCounts counts;
        if (transparent.root != nullptr) {
            countNodes(transparent, transparent.root, counts);
        }
        check(counts.total > 1 && counts.surface > 1,
              "water stamp creates surface cells (not an empty root)");

        const float below = transparent.getSdfAt(
            glm::vec3(0.0f, waterLevel - 1.0f, 0.0f));
        const float above = transparent.getSdfAt(
            glm::vec3(0.0f, waterLevel + 1.0f, 0.0f));
        check(std::isfinite(below) && below < 0.0f,
              "water field is inside just below the water plane");
        check(std::isfinite(above) && above > 0.0f,
              "water field is outside just above the water plane");
        if (waterLevel == 0.0f) {
            const float outsideInset = transparent.getSdfAt(
                glm::vec3(240.0f, -1.0f, 0.0f));
            check(std::isfinite(outsideInset) && outsideInset > 0.0f,
                  "water slab stays inside the two-tile map inset");
        }
    }

    std::printf("open world water test: %d checks, %d failure(s)\n",
                checks, failures);
    return failures == 0 ? 0 : 1;
}
