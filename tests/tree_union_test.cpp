// Multi-input SDF union, whole-tree packing and the single-apply stamp.
//
// Checks the generic N-input union against a direct min() reference, then
// verifies that every procedural tree preset is packed into one union whose
// single AABB encloses every branch and whose field matches per-branch
// capsules. Finally stamps one tree into an octree through the single-apply
// path and compares it with the legacy per-segment stamp (root, occupancy and
// near-surface field).
//
// Build/run: scripts/test_tree_union.sh
// Set TREE_UNION_BENCH=1 to print the legacy/union stamp timing.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <random>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/world/trees/TreeGeometry.hpp"
#include "src/world/trees/TreeHandler.hpp"
#include "src/world/trees/TreePresets.hpp"
#include "src/world/trees/TreeSegment.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/sdf/operations/MultiUnionDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/SphereDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/TaperedCapsuleDistanceFunction.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/Simplifier.hpp"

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

void near(float a, float b, float tolerance, const char* what) {
    check(std::fabs(a - b) <= tolerance, what);
}

class InfiniteField : public SignedDistanceFunction {
public:
    float distance(const glm::vec3&) const override { return -1000.0f; }
    bool isInfinite() const override { return true; }
};

std::vector<const SignedDistanceFunction*> pointers(
    const std::vector<SphereDistanceFunction>& shapes) {
    std::vector<const SignedDistanceFunction*> out;
    out.reserve(shapes.size());
    for (const SphereDistanceFunction& shape : shapes) out.push_back(&shape);
    return out;
}

bool insideWithTolerance(const BoundingBox& box, const glm::vec3& p) {
    const glm::vec3 lo = box.getMin();
    const glm::vec3 hi = box.getMax();
    const float eps = 1.0e-3f * std::max(1.0f, box.getLengthX());
    return p.x >= lo.x - eps && p.x <= hi.x + eps &&
           p.y >= lo.y - eps && p.y <= hi.y + eps &&
           p.z >= lo.z - eps && p.z <= hi.z + eps;
}

void testSyntheticUnion() {
    std::vector<SphereDistanceFunction> shapes;
    shapes.emplace_back(Transformation(glm::vec3(2.0f), glm::vec3(0.0f), 0.0f, 0.0f, 0.0f),
                        0.0f);
    shapes.emplace_back(Transformation(glm::vec3(3.0f), glm::vec3(12.0f, 0.0f, 0.0f),
                                       0.0f, 0.0f, 0.0f), 0.0f);
    shapes.emplace_back(Transformation(glm::vec3(1.5f), glm::vec3(0.0f, 10.0f, 0.0f),
                                       0.0f, 0.0f, 0.0f), 0.0f);

    MultiUnionDistanceFunction united(pointers(shapes));
    check(united.shapeCount() == shapes.size(), "union: keeps every operand");

    std::mt19937 rng(7u);
    std::uniform_real_distribution<float> coordinate(-20.0f, 30.0f);
    for (int i = 0; i < 500; ++i) {
        const glm::vec3 p(coordinate(rng), coordinate(rng), coordinate(rng));
        float reference = shapes[0].distance(p);
        for (std::size_t s = 1; s < shapes.size(); ++s) {
            reference = glm::min(reference, shapes[s].distance(p));
        }
        near(united.distance(p), reference, 1.0e-5f,
             "union: distance is the min of every operand");
    }

    // The one AABB encloses every operand bound.
    const BoundingBox& bounds = united.bounds();
    for (const SphereDistanceFunction& shape : shapes) {
        const BoundingSphere& sphere = shape.getBoundingSphere();
        check(bounds.contains(sphere.center - glm::vec3(sphere.radius)) &&
                  bounds.contains(sphere.center + glm::vec3(sphere.radius)),
              "union: AABB encloses every operand");
    }
    check(bounds.contains(united.getCenter()), "union: centre lies inside the AABB");

    check(united.check(BoundingCube(glm::vec3(-1.0f), 1.0f)) ==
              ContainmentType::Contains,
          "union: a cube inside one operand is contained");
    check(united.check(BoundingCube(glm::vec3(80.0f), 1.0f)) ==
              ContainmentType::Disjoint,
          "union: a cube outside every operand is disjoint");
    check(united.check(BoundingCube(glm::vec3(1.8f, 0.0f, 0.0f), 1.0f)) ==
              ContainmentType::Intersects,
          "union: a cube straddling a surface intersects");
    check(united.isContained(BoundingCube(bounds.getMin() - glm::vec3(1.0f),
                                          bounds.getLengthX() + 2.0f)),
          "union: an enclosing cube contains the union");
    const float extent = std::max({bounds.getLengthX(), bounds.getLengthY(),
                                   bounds.getLengthZ()});
    check(!united.isContained(BoundingCube(bounds.getCenter(), extent)),
          "union: a cube clipped to one half does not contain the union");

    // Empty union: an empty field, disjoint from every cube and vacuously
    // contained, with a degenerate AABB.
    MultiUnionDistanceFunction empty(std::vector<const SignedDistanceFunction*>{});
    check(empty.shapeCount() == 0, "empty union: no operands");
    check(std::isinf(empty.distance(glm::vec3(0.0f))),
          "empty union: distance is infinite");
    check(empty.check(BoundingCube(glm::vec3(0.0f), 1.0f)) ==
              ContainmentType::Disjoint,
          "empty union: every cube is disjoint");
    check(empty.isContained(BoundingCube(glm::vec3(0.0f), 1.0f)),
          "empty union: vacuously contained");
    check(!empty.isInfinite(), "empty union: not infinite");

    // Null operands are dropped rather than dereferenced.
    const glm::vec3 probe(3.0f, -2.0f, 1.0f);
    std::vector<const SignedDistanceFunction*> withNull{nullptr, &shapes[0]};
    MultiUnionDistanceFunction filtered(withNull);
    check(filtered.shapeCount() == 1, "union: null operand is dropped");
    near(filtered.distance(probe), shapes[0].distance(probe), 1.0e-5f,
         "union: dropped null leaves the remaining operand");

    InfiniteField infinite;
    std::vector<const SignedDistanceFunction*> mixed{&infinite, &shapes[0]};
    MultiUnionDistanceFunction withInfinite(mixed);
    check(withInfinite.isInfinite(), "union: an infinite operand makes it infinite");
    near(withInfinite.distance(probe),
         glm::min(infinite.distance(probe), shapes[0].distance(probe)), 1.0e-5f,
         "union: infinite operand participates in the min");
    check(withInfinite.check(BoundingCube(glm::vec3(80.0f), 1.0f)) ==
              ContainmentType::Intersects,
          "union: an infinite operand never proves a cube disjoint");
    check(!withInfinite.isContained(BoundingCube(glm::vec3(0.0f), 1000.0f)),
          "union: an infinite operand is never contained");
}

float radiusFloorFor(const Transformation& model, float meshMinSize) {
    const float minSize = std::max(0.01f, meshMinSize);
    const float maxScale = std::max(
        {std::abs(model.scale.x), std::abs(model.scale.y),
         std::abs(model.scale.z), 1e-4f});
    return (minSize * 0.5f) / maxScale;
}

// Legacy reference: one apply per branch capsule (the pre-union stamp).
void stampLegacy(const std::vector<tree::TreeSegment>& segments,
                 const Transformation& model, float radiusFloor,
                 float minSize, Octree& octree) {
    Octree::OctreeNodeDataHandler noop = [](const OctreeNodeData&) {};
    const Simplifier simplifier(0.05f);
    for (const tree::TreeSegment& segment : segments) {
        TaperedCapsuleDistanceFunction function(
            segment.start, segment.end, std::max(segment.r1, radiusFloor),
            std::max(segment.r2, radiusFloor), model, 0.0f);
        octree.apply(AddSignedDistanceOperation(), function, SimpleBrush(7),
                     TriplanarMappingPainter(), minSize, simplifier, noop, noop);
    }
}

// Every capsule surface point transformed to world space. With a uniform
// model scale these are exact surface points, so the bounds check is not just
// re-testing the sphere the AABB was built from.
void checkCapsuleSurfacesInside(const BoundingBox& bounds,
                                const std::vector<TaperedCapsuleDistanceFunction>& capsules,
                                const Transformation& model) {
    static const glm::vec3 kAxes[6] = {
        {1.0f, 0.0f, 0.0f}, {-1.0f, 0.0f, 0.0f},
        {0.0f, 1.0f, 0.0f}, {0.0f, -1.0f, 0.0f},
        {0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, -1.0f}};
    for (const TaperedCapsuleDistanceFunction& capsule : capsules) {
        const glm::vec3 centers[2] = {capsule.a, capsule.b};
        const float radii[2] = {capsule.r1, capsule.r2};
        for (int end = 0; end < 2; ++end) {
            for (const glm::vec3& axis : kAxes) {
                const glm::vec3 local = centers[end] + axis * radii[end];
                const glm::vec3 world =
                    model.translate + model.quaternion * (model.scale * local);
                check(insideWithTolerance(bounds, world),
                      "tree: AABB encloses every capsule surface point");
            }
        }
    }
}

void testTreeUnion(tree::TreePreset preset, const Transformation& model,
                   double& unionSeconds) {
    tree::TreeHandler handler;
    handler.params = tree::treePresetParameters(preset);
    handler.params.meshMinSize = 2.0f;
    handler.generate();
    check(handler.stats.nodes > 1, "tree: generator produced a skeleton");

    const std::vector<tree::TreeSegment> segments = handler.segments();
    const float floor = radiusFloorFor(model, handler.params.meshMinSize);
    const auto geometryStart = std::chrono::steady_clock::now();
    const tree::TreeGeometry geometry =
        tree::TreeGeometry(segments, model, floor);
    const auto geometryEnd = std::chrono::steady_clock::now();
    unionSeconds += std::chrono::duration<double>(geometryEnd - geometryStart).count();

    std::size_t expected = 0;
    std::vector<TaperedCapsuleDistanceFunction> capsules;
    capsules.reserve(segments.size());
    for (const tree::TreeSegment& segment : segments) {
        const glm::vec3 span = segment.end - segment.start;
        if (glm::dot(span, span) <= 1.0e-10f) continue;
        ++expected;
        capsules.emplace_back(segment.start, segment.end,
                              std::max(segment.r1, floor),
                              std::max(segment.r2, floor), model, 0.0f);
    }
    check(geometry.shapeCount() == expected,
          "tree: one capsule per non-degenerate branch segment");
    check(geometry.sdf().shapeCount() == expected,
          "tree: the union references every capsule");
    check(expected > 100, "tree: preset has the expected branch count");

    const BoundingBox& bounds = geometry.bounds();
    check(std::isfinite(bounds.getMinX()) && std::isfinite(bounds.getMinY()) &&
              std::isfinite(bounds.getMinZ()) && std::isfinite(bounds.getMaxX()) &&
              std::isfinite(bounds.getMaxY()) && std::isfinite(bounds.getMaxZ()),
          "tree: AABB is finite");
    check(bounds.getMaxX() > bounds.getMinX() &&
              bounds.getMaxY() > bounds.getMinY() &&
              bounds.getMaxZ() > bounds.getMinZ(),
          "tree: AABB has extent");
    for (const TaperedCapsuleDistanceFunction& capsule : capsules) {
        const BoundingSphere& sphere = capsule.getBoundingSphere();
        check(bounds.contains(sphere.center - glm::vec3(sphere.radius)) &&
                  bounds.contains(sphere.center + glm::vec3(sphere.radius)),
              "tree: AABB encloses every branch capsule");
    }
    checkCapsuleSurfacesInside(bounds, capsules, model);

    // The whole union must fit an AABB-enclosing cube.
    const glm::vec3 min = bounds.getMin();
    const glm::vec3 max = bounds.getMax();
    const float length = std::max({max.x - min.x, max.y - min.y, max.z - min.z});
    const float padding = 0.01f * std::max(1.0f, length);
    check(geometry.sdf().isContained(
              BoundingCube(min - glm::vec3(padding), length + 2.0f * padding)),
          "tree: the AABB-enclosing cube contains the complete union");

    // Field equivalence: the composite must be the pointwise min of the
    // capsules (the hard union the old per-branch apply produced).
    std::mt19937 rng(static_cast<uint32_t>(handler.params.seed) + 11u);
    std::uniform_real_distribution<float> ux(bounds.getMinX(), bounds.getMaxX());
    std::uniform_real_distribution<float> uy(bounds.getMinY(), bounds.getMaxY());
    std::uniform_real_distribution<float> uz(bounds.getMinZ(), bounds.getMaxZ());
    float worst = 0.0f;
    for (int i = 0; i < 400; ++i) {
        const glm::vec3 p(ux(rng), uy(rng), uz(rng));
        float reference = std::numeric_limits<float>::infinity();
        for (const TaperedCapsuleDistanceFunction& capsule : capsules) {
            reference = glm::min(reference, capsule.distance(p));
        }
        worst = std::max(worst, std::fabs(geometry.sdf().distance(p) - reference));
    }
    check(worst <= 1.0e-4f, "tree: union distance equals the per-branch min");
}

std::size_t countSubtree(Octree& tree, OctreeNode* node) {
    if (node == nullptr) return 0;
    std::size_t count = 1;
    OctreeNode* children[8] = {nullptr, nullptr, nullptr, nullptr,
                               nullptr, nullptr, nullptr, nullptr};
    node->getChildren(*tree.allocator, children);
    for (OctreeNode* child : children) count += countSubtree(tree, child);
    return count;
}

void testOctreeApply(const Transformation& model) {
    tree::TreeHandler handler;
    handler.params = tree::treePresetParameters(tree::TreePreset::Paper3a);
    handler.params.meshMinSize = 2.0f;
    handler.generate();

    Octree octree(BoundingCube(glm::vec3(0.0f), 128.0f), 32.0f);
    Octree::OctreeNodeDataHandler noop = [](const OctreeNodeData&) {};
    const Simplifier simplifier(0.05f);
    handler.applyToOctree(octree, noop, noop, model, 7, simplifier);
    check(octree.root != nullptr, "octree: the single tree apply built a root");
    check(octree.root->getType() != SpaceType::Empty,
          "octree: the tree apply materialized geometry");

    std::size_t branchCount = 0;
    for (const tree::TreeSegment& segment : handler.segments()) {
        const glm::vec3 span = segment.end - segment.start;
        if (glm::dot(span, span) > 1.0e-10f) ++branchCount;
    }
    const tree::TreeGeometry geometry = handler.buildGeometry(model);
    check(geometry.shapeCount() == branchCount,
          "octree: the applied union covers every segment");

    const BoundingBox& bounds = geometry.bounds();
    std::mt19937 rng(19u);
    std::uniform_real_distribution<float> ux(bounds.getMinX(), bounds.getMaxX());
    std::uniform_real_distribution<float> uy(bounds.getMinY(), bounds.getMaxY());
    std::uniform_real_distribution<float> uz(bounds.getMinZ(), bounds.getMaxZ());
    const float margin = handler.params.meshMinSize;
    int compared = 0;
    int mismatches = 0;
    for (int i = 0; i < 2000; ++i) {
        const glm::vec3 p(ux(rng), uy(rng), uz(rng));
        const float field = geometry.sdf().distance(p);
        if (std::fabs(field) < margin) continue;  // coarse-cell interpolation band
        const float stored = octree.getSdfAt(p);
        if (!std::isfinite(stored)) continue;
        ++compared;
        if ((stored < 0.0f) != (field < 0.0f)) ++mismatches;
    }
    check(compared > 500, "octree: enough far-from-surface samples were compared");
    check(mismatches == 0, "octree: stored field matches the union occupancy");
}

void testLegacyEquivalence(const Transformation& model) {
    tree::TreeHandler handler;
    handler.params = tree::treePresetParameters(tree::TreePreset::Paper3a);
    handler.params.meshMinSize = 2.0f;
    handler.generate();
    const std::vector<tree::TreeSegment> segments = handler.segments();
    const float floor = radiusFloorFor(model, handler.params.meshMinSize);
    const float minSize = std::max(0.01f, handler.params.meshMinSize);

    Octree legacy(BoundingCube(glm::vec3(0.0f), 128.0f), 32.0f);
    stampLegacy(segments, model, floor, minSize, legacy);

    Octree united(BoundingCube(glm::vec3(0.0f), 128.0f), 32.0f);
    Octree::OctreeNodeDataHandler noop = [](const OctreeNodeData&) {};
    const Simplifier simplifier(0.05f);
    handler.applyToOctree(united, noop, noop, model, 7, simplifier);

    // A start cube that already contains the tree keeps the legacy root: both
    // paths expand along the same ancestor chain.
    const glm::vec3 legacyMin = legacy.getMin();
    const glm::vec3 unitedMin = united.getMin();
    const float rootTolerance = 1.0e-3f * std::max(1.0f, legacy.getLengthX());
    check(std::fabs(legacyMin.x - unitedMin.x) <= rootTolerance &&
              std::fabs(legacyMin.y - unitedMin.y) <= rootTolerance &&
              std::fabs(legacyMin.z - unitedMin.z) <= rootTolerance,
          "legacy: the single apply keeps the same root minimum");
    near(legacy.getLengthX(), united.getLengthX(), rootTolerance,
         "legacy: the single apply keeps the same root length");

    const std::size_t legacyNodes = countSubtree(legacy, legacy.root);
    const std::size_t unitedNodes = countSubtree(united, united.root);
    check(legacyNodes > 1000 && unitedNodes > 1000, "legacy: both trees built nodes");
    check(std::abs(static_cast<long>(legacyNodes) - static_cast<long>(unitedNodes)) <=
              128,
          "legacy: the node count stays within one percent");

    // Stored-field occupancy away from the surface must match the legacy tree.
    const tree::TreeGeometry geometry = handler.buildGeometry(model);
    const BoundingBox& bounds = geometry.bounds();
    const float margin = 2.0f * minSize;
    int compared = 0;
    int mismatches = 0;
    constexpr int kGrid = 24;
    for (int ix = 0; ix < kGrid; ++ix) {
        for (int iy = 0; iy < kGrid; ++iy) {
            for (int iz = 0; iz < kGrid; ++iz) {
                const glm::vec3 t(
                    (static_cast<float>(ix) + 0.5f) / static_cast<float>(kGrid),
                    (static_cast<float>(iy) + 0.5f) / static_cast<float>(kGrid),
                    (static_cast<float>(iz) + 0.5f) / static_cast<float>(kGrid));
                const glm::vec3 p = glm::mix(bounds.getMin(), bounds.getMax(), t);
                if (std::fabs(geometry.sdf().distance(p)) < margin) continue;
                const float a = legacy.getSdfAt(p);
                const float b = united.getSdfAt(p);
                if (!std::isfinite(a) || !std::isfinite(b)) continue;
                ++compared;
                if ((a < 0.0f) != (b < 0.0f)) {
                    ++mismatches;
                    std::printf("    legacy mismatch at (%.2f %.2f %.2f): "
                                "%.4f vs %.4f\n", p.x, p.y, p.z, a, b);
                }
            }
        }
    }
    check(compared > 2000, "legacy: enough stored-field samples were compared");
    check(mismatches == 0, "legacy: stored occupancy matches the per-segment stamp");
}

void benchmarkStamp(const Transformation& model) {
    tree::TreeHandler handler;
    handler.params = tree::treePresetParameters(tree::TreePreset::Paper3a);
    handler.params.meshMinSize = 2.0f;
    handler.generate();
    const std::vector<tree::TreeSegment> segments = handler.segments();
    const float floor = radiusFloorFor(model, handler.params.meshMinSize);
    const float minSize = std::max(0.01f, handler.params.meshMinSize);
    Octree::OctreeNodeDataHandler noop = [](const OctreeNodeData&) {};
    const Simplifier simplifier(0.05f);

    Octree legacy(BoundingCube(glm::vec3(0.0f), 128.0f), 32.0f);
    const auto legacyStart = std::chrono::steady_clock::now();
    stampLegacy(segments, model, floor, minSize, legacy);
    const auto legacyEnd = std::chrono::steady_clock::now();

    Octree united(BoundingCube(glm::vec3(0.0f), 128.0f), 32.0f);
    const auto unionStart = std::chrono::steady_clock::now();
    handler.applyToOctree(united, noop, noop, model, 7, simplifier);
    const auto unionEnd = std::chrono::steady_clock::now();

    const double legacyMs =
        std::chrono::duration<double>(legacyEnd - legacyStart).count() * 1000.0;
    const double unionMs =
        std::chrono::duration<double>(unionEnd - unionStart).count() * 1000.0;
    std::printf("bench Paper 3a (%zu branches): legacy %zu applies %.1f ms, "
                "union 1 apply %.1f ms (%.2fx)\n",
                segments.size(), segments.size(), legacyMs, unionMs,
                unionMs > 0.0 ? legacyMs / unionMs : 0.0);
}

} // namespace

int main() {
    const Transformation model(glm::vec3(64.0f), glm::vec3(0.0f, -64.0f, 0.0f),
                               0.0f, 0.0f, 0.0f);
    if (std::getenv("TREE_UNION_BENCH") != nullptr) {
        benchmarkStamp(model);
    }

    testSyntheticUnion();

    double unionSeconds = 0.0;
    for (tree::TreePreset preset : {tree::TreePreset::Paper3a,
                                    tree::TreePreset::Paper6b,
                                    tree::TreePreset::CorkYoung,
                                    tree::TreePreset::CorkOld}) {
        testTreeUnion(preset, model, unionSeconds);
    }
    testOctreeApply(model);
    testLegacyEquivalence(model);

    std::printf("tree union test: %d checks, %d failure(s); union build %.3f ms\n",
                checks, failures, unionSeconds * 1000.0);
    return failures == 0 ? 0 : 1;
}
