// Standalone CPU regression test for material preservation when a Paint apply
// subdivides an octree whose existing surface leaves are coarser than the
// paint's minSize.
//
// Build/run: scripts/test_octree_paint.sh

#include <cmath>
#include <cstdio>

#include <glm/glm.hpp>

#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/sdf/core/SDF.hpp"
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/sdf/operations/PaintSignedDistanceOperation.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/OctreeAllocator.hpp"
#include "src/geometry/octree/OctreeNode.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/core/types/BrushIndex.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"
#include "src/core/math/geometry/ContainmentType.hpp"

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

struct FoundNode {
    OctreeNode* node = nullptr;
    bool isLeaf = false;
    SpaceType type = SpaceType::Empty;
};

// Find the node whose cube has the requested min/size (within float tolerance).
FoundNode findNode(Octree& tree, const glm::vec3& min, float size) {
    struct Entry {
        OctreeNode* node;
        BoundingCube cube;
    };
    std::vector<Entry> stack;
    stack.push_back({tree.root, static_cast<const BoundingCube&>(tree)});
    while (!stack.empty()) {
        Entry entry = stack.back();
        stack.pop_back();
        const glm::vec3 nodeMin = entry.cube.getMin();
        const float nodeSize = entry.cube.getLengthX();
        const float eps = std::max(0.05f, size * 1.0e-4f);
        if (std::abs(nodeSize - size) <= eps &&
            std::abs(nodeMin.x - min.x) <= eps &&
            std::abs(nodeMin.y - min.y) <= eps &&
            std::abs(nodeMin.z - min.z) <= eps) {
            return {entry.node, entry.node->isLeaf(), entry.node->getType()};
        }
        if (!entry.node->isLeaf()) {
            OctreeNode* children[8] = {};
            entry.node->getChildren(*tree.allocator, children);
            for (int i = 0; i < 8; ++i) {
                if (children[i] != nullptr) {
                    stack.push_back({children[i], entry.cube.getChild(i)});
                }
            }
        }
    }
    return {};
}

bool cornerCrossesSurface(const OctreeNode* node) {
    return SDF::eval(node->sdfData()) == SpaceType::Surface;
}


// Synthetic shape for the promoted-surface path: every cell-corner query far
// from the origin returns a huge positive distance while the origin corner is
// negative, and the root centre is far above the half-diagonal. The all-INF
// seed fast path therefore classifies the root Empty from its centre, but the
// stored corner field crosses zero and the cell is promoted back to Surface.
class PromotedSurfaceTestFunction : public SignedDistanceFunction {
public:
    float distance(const glm::vec3& p) const override {
        if (p.x < 1.0f && p.y < 1.0f && p.z < 1.0f) return -1.0f;
        return 10000.0f;
    }
    ContainmentType check(const BoundingCube&) const override {
        return ContainmentType::Intersects;
    }
    bool isContained(const BoundingCube&) const override { return true; }
    glm::vec3 getCenter() const override { return glm::vec3(64.0f); }
    BoundingSphere getSphere(const Transformation&, float) const override {
        return BoundingSphere(glm::vec3(64.0f), 200.0f);
    }
};

} // namespace

int main() {
    // Same root and box coordinates as HeightmapIslandTerrain's coarse test box.
    Octree tree(BoundingCube(glm::vec3(-10230.0f), 15360.0f), 1024.0f);
    const Simplifier simplifier(0.0f);
    const TriplanarMappingPainter painter;
    Octree::OctreeNodeDataHandler update = [](const OctreeNodeData&) {};
    Octree::OctreeNodeDataHandler remove = [](const OctreeNodeData&) {};

    const glm::vec3 boxMin(1500.0f, 0.0f, -1000.0f);
    const glm::vec3 boxLen(512.0f);
    {
        const Transformation model(
            BoundingBox(boxMin, boxMin + boxLen), 0.0f, 0.0f, 0.0f);
        const BoxDistanceFunction function(model, 16.0f);
        tree.apply(AddSignedDistanceOperation(), function, SimpleBrush(0),
                   painter, 64.0f, simplifier, update, remove);
    }

    // Before paint, the box surface is represented by coarse (60 m) leaves.
    const FoundNode coarseBefore =
        findNode(tree, glm::vec3(1590.0f, 510.0f, -930.0f), 60.0f);
    check(coarseBefore.node != nullptr, "coarse box leaf exists");
    if (coarseBefore.node != nullptr) {
        check(coarseBefore.isLeaf, "coarse box node is a leaf");
        check(coarseBefore.type == SpaceType::Surface,
              "coarse box leaf is Surface");
        check(coarseBefore.node->getBrush() == 0,
              "coarse box leaf carries material 0");
    }

    // Paint a sub-region at 4x finer minSize. The paint box intersects the
    // 60 m leaf above only through its conservative bounds; a 30 m terminal
    // child materialized from the existing interpolated surface must inherit
    // material 0 instead of being cleared to DISCARD_BRUSH_INDEX.
    const glm::vec3 paintMin(1500.0f + 128.0f, 256.0f - 128.0f,
                             -1000.0f + 128.0f);
    const glm::vec3 paintLen(256.0f, 512.0f, 512.0f);
    {
        const Transformation model(
            BoundingBox(paintMin, paintMin + paintLen), 0.0f, 0.0f, 0.0f);
        const BoxDistanceFunction function(model, 16.0f);
        tree.apply(PaintSignedDistanceOperation(), function, SimpleBrush(1),
                   painter, 16.0f, simplifier, update, remove);
    }

    const FoundNode interpolated =
        findNode(tree, glm::vec3(1620.0f, 510.0f, -930.0f), 30.0f);
    check(interpolated.node != nullptr,
          "interpolated terminal child was materialized");
    if (interpolated.node != nullptr) {
        check(interpolated.isLeaf, "interpolated terminal child has no children");
        check(interpolated.type == SpaceType::Surface,
              "interpolated terminal child is Surface");
        check(cornerCrossesSurface(interpolated.node),
              "interpolated terminal child's corners cross the surface");
        check(isValidBrush(interpolated.node->getBrush()),
              "interpolated terminal child keeps a valid brush");
        check(interpolated.node->getBrush() == 0,
              "interpolated terminal child inherits material 0");
    }

    // The painted interior leaf is refined to 15 m and carries material 1.
    const FoundNode painted =
        findNode(tree, glm::vec3(1875.0f, 510.0f, -510.0f), 15.0f);
    check(painted.node != nullptr, "painted 15 m leaf exists");
    if (painted.node != nullptr) {
        check(painted.isLeaf, "painted 15 m node is a leaf");
        check(painted.type == SpaceType::Surface,
              "painted 15 m leaf is Surface");
        check(painted.node->getBrush() == 1,
              "painted 15 m leaf carries material 1");
    }


    // A coarse cell promoted from a misclassified Empty/Solid fast path to
    // Surface is a terminal surface node created by the current shape: it
    // must receive the painter's material instead of keeping the invalid
    // all-INF inherited brush (-1).
    {
        Octree promotedTree(BoundingCube(glm::vec3(0.0f), 128.0f), 64.0f);
        const PromotedSurfaceTestFunction function;
        promotedTree.apply(AddSignedDistanceOperation(), function, SimpleBrush(3),
                           painter, 16.0f, simplifier, update, remove);
        OctreeNode* root = promotedTree.root;
        check(root != nullptr, "promoted surface root exists");
        if (root != nullptr) {
            check(root->getType() == SpaceType::Surface,
                  "promoted coarse cell is Surface");
            check(cornerCrossesSurface(root),
                  "promoted coarse cell corners cross the surface");
            check(root->getBrush() == 3,
                  "promoted coarse surface cell takes the painter material");
        }
    }

    if (failures == 0) {
        std::printf("ok: octree paint refinement test (%d checks, 0 failures)\n",
                    checks);
        return 0;
    }
    std::fprintf(stderr, "octree paint refinement test: %d/%d checks failed\n",
                 failures, checks);
    return 1;
}
