// CPU contract test for botanical multi-material tree stamping:
// typed material domain migration, TreeMaterialSlot exhaustive mapping,
// immutable TreeMaterialBrush capsule parity, deterministic triangle/tie
// ordering, conservative scaled local AABB BVH, BVH/brute-force stress,
// semantic preflight failure before octree mutation, single-brush fast path,
// multi-material one-geometry/one-union/one-AABB/one-apply stamping, legacy
// compatibility, procedural/legacy MSB correctness and determinism.
//
// No Vulkan device, window, GPU or app is required.
// Build/run: scripts/test_tree_material_stamp.sh

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <optional>
#include <random>
#include <set>
#include <span>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/core/types/BrushIndex.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/OctreeNode.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/sdf/primitives/TaperedCapsuleDistanceFunction.hpp"
#include "src/world/botanical/BotanicalMaterialBinding.hpp"
#include "src/world/botanical/BotanicalMaterialCatalog.hpp"
#include "src/world/botanical/BotanicalMaterialResolution.hpp"
#include "src/world/trees/TreeGeometry.hpp"
#include "src/world/trees/TreeHandler.hpp"
#include "src/world/trees/TreeMaterialBrush.hpp"
#include "src/world/trees/TreeMaterialLookupStats.hpp"
#include "src/world/trees/TreeMaterialSelection.hpp"
#include "src/world/trees/TreeMaterialSlot.hpp"
#include "src/world/trees/TreeMaterialStampPlan.hpp"
#include "src/world/trees/TreePresets.hpp"
#include "src/world/trees/TreeSegment.hpp"

namespace {

int g_checks = 0;
int g_failures = 0;

void check(bool condition, const std::string& what) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::fprintf(stderr, "FAIL: %s\n", what.c_str());
    }
}

const std::array<int, tree::kTreeMaterialSlotCount> kDistinctBrushes = {
    11, 26, 28, 29, 30, 32};

float radiusFloorFor(const Transformation& model, float meshMinSize) {
    const float minSize = std::max(0.01f, meshMinSize);
    const float maxScale = std::max(
        {std::abs(model.scale.x), std::abs(model.scale.y),
         std::abs(model.scale.z), 1e-4f});
    return (minSize * 0.5f) / maxScale;
}

int priorityFor(tree::TreeMaterialSlot slot) {
    switch (slot) {
        case tree::TreeMaterialSlot::Deadwood: return 1;
        case tree::TreeMaterialSlot::DetailWood: return 2;
        case tree::TreeMaterialSlot::TrunkBark: return 3;
        case tree::TreeMaterialSlot::RootBark: return 4;
        case tree::TreeMaterialSlot::ExposedRoot: return 5;
        case tree::TreeMaterialSlot::BranchBark: return 6;
        default: return 7;
    }
}

tree::TreeSegment segment(tree::TreeSegmentKind kind, glm::vec3 start,
                          glm::vec3 end, float r1, float r2) {
    tree::TreeSegment s;
    s.start = start;
    s.end = end;
    s.r1 = r1;
    s.r2 = r2;
    s.kind = kind;
    return s;
}

struct ReferenceCapsule {
    glm::vec3 a{0.0f};
    glm::vec3 b{0.0f};
    glm::vec3 axis{0.0f};
    float r1 = 0.0f;
    float r2 = 0.0f;
    float axisLengthSquared = 0.0f;
    tree::TreeMaterialSlot slot = tree::TreeMaterialSlot::Count;
    std::size_t segmentIndex = 0;
};

std::vector<ReferenceCapsule> buildReferenceCapsules(
    std::span<const tree::TreeSegment> segments, float radiusFloor) {
    std::vector<ReferenceCapsule> out;
    for (std::size_t i = 0; i < segments.size(); ++i) {
        const tree::TreeSegment& s = segments[i];
        const glm::vec3 span = s.end - s.start;
        if (glm::dot(span, span) <= 1.0e-10f) continue;
        ReferenceCapsule c;
        c.a = s.start;
        c.b = s.end;
        c.axis = span;
        c.axisLengthSquared = glm::dot(span, span);
        c.r1 = std::max(s.r1, radiusFloor);
        c.r2 = std::max(s.r2, radiusFloor);
        c.slot = tree::treeMaterialSlotFor(s.kind);
        c.segmentIndex = i;
        out.push_back(c);
    }
    return out;
}

glm::vec3 localQueryPoint(const Transformation& model,
                          const glm::vec3& worldPoint) {
    glm::vec3 pos = worldPoint - model.translate;
    pos = glm::inverse(model.quaternion) * pos;
    return pos / model.scale;
}

glm::vec3 worldPointFromLocal(const Transformation& model,
                              const glm::vec3& localPoint) {
    return model.translate + model.quaternion * (model.scale * localPoint);
}

float referenceDistance(const ReferenceCapsule& c, const glm::vec3& q,
                        float minScale) {
    const glm::vec3 pa = q - c.a;
    const float h = glm::clamp(glm::dot(pa, c.axis) / c.axisLengthSquared,
                               0.0f, 1.0f);
    const float r = glm::mix(c.r1, c.r2, h);
    return (glm::length(pa - c.axis * h) - r) * minScale;
}

tree::TreeMaterialSelection bruteForceSelection(
    const std::vector<ReferenceCapsule>& capsules, const Transformation& model,
    const glm::vec3& worldPoint,
    const std::array<int, tree::kTreeMaterialSlotCount>& brushes) {
    tree::TreeMaterialSelection out;
    if (capsules.empty()) return out;
    const glm::vec3 q = localQueryPoint(model, worldPoint);
    const float minScale =
        glm::min(glm::min(model.scale.x, model.scale.y), model.scale.z);
    bool found = false;
    float bestDistance = std::numeric_limits<float>::infinity();
    int bestPriority = std::numeric_limits<int>::max();
    std::size_t bestIndex = static_cast<std::size_t>(-1);
    tree::TreeMaterialSlot bestSlot = tree::TreeMaterialSlot::Count;
    for (const ReferenceCapsule& c : capsules) {
        const float d = referenceDistance(c, q, minScale);
        const int priority = priorityFor(c.slot);
        const bool better =
            !found || d < bestDistance ||
            (d == bestDistance &&
             (priority < bestPriority ||
              (priority == bestPriority && c.segmentIndex < bestIndex)));
        if (better) {
            found = true;
            bestDistance = d;
            bestPriority = priority;
            bestIndex = c.segmentIndex;
            bestSlot = c.slot;
        }
    }
    if (!found) return out;
    out.slot = bestSlot;
    out.segmentIndex = bestIndex;
    out.distance = bestDistance;
    out.brush = brushes[static_cast<std::size_t>(bestSlot)];
    return out;
}

struct NodeSnapshot {
    std::array<float, 3> center{};
    int brush = 0;
    int type = 0;
    std::array<float, 8> sdf{};
    std::array<float, 3> hsv{};
    std::array<float, 2> data{};

    bool operator==(const NodeSnapshot& other) const {
        return center == other.center && brush == other.brush &&
               type == other.type && sdf == other.sdf &&
               hsv == other.hsv && data == other.data;
    }
};

template <typename Fn>
void visitOctreeNodes(Octree& tree, OctreeNode* node,
                      const BoundingCube& cube, Fn&& fn) {
    if (!node) return;
    fn(*node, cube);
    OctreeNode* children[8] = {nullptr, nullptr, nullptr, nullptr,
                               nullptr, nullptr, nullptr, nullptr};
    node->getChildren(*tree.allocator, children);
    for (int i = 0; i < 8; ++i) {
        if (!children[i]) continue;
        visitOctreeNodes(tree, children[i], cube.getChild(i), fn);
    }
}

BoundingCube octreeRootCube(const Octree& tree) {
    return BoundingCube(tree.getMin(), tree.getLengthX());
}

std::vector<NodeSnapshot> snapshotOctree(Octree& tree) {
    std::vector<NodeSnapshot> out;
    if (!tree.root) return out;
    const BoundingCube rootCube = octreeRootCube(tree);
    visitOctreeNodes(tree, tree.root, rootCube,
                     [&](OctreeNode& node, const BoundingCube& cube) {
                         NodeSnapshot snapshot;
                         const glm::vec3 center = cube.getCenter();
                         snapshot.center = {center.x, center.y, center.z};
                         snapshot.brush = node.getBrush();
                         snapshot.type = static_cast<int>(node.getType());
                         float sdf[8] = {};
                         node.copySdf(sdf);
                         for (int i = 0; i < 8; ++i) {
                             snapshot.sdf[static_cast<std::size_t>(i)] = sdf[i];
                         }
                         const glm::vec3 hsv = node.getHSV();
                         snapshot.hsv = {hsv.x, hsv.y, hsv.z};
                         const glm::vec2 data = node.getData();
                         snapshot.data = {data.x, data.y};
                         out.push_back(snapshot);
                     });
    return out;
}

std::set<int> nodeBrushes(const std::vector<NodeSnapshot>& snapshot) {
    std::set<int> out;
    for (const NodeSnapshot& node : snapshot) {
        if (node.brush != DISCARD_BRUSH_INDEX) out.insert(node.brush);
    }
    return out;
}

Octree makeOctree() {
    return Octree(BoundingCube(glm::vec3(-64.0f), 128.0f), 32.0f);
}

const Simplifier kSimplifier(0.05f);

void stampLegacyTree(const tree::TreeHandler& handler, Octree& octree,
                     const Transformation& model, int brush) {
    Octree::OctreeNodeDataHandler noop = [](const OctreeNodeData&) {};
    handler.applyToOctree(octree, noop, noop, model, brush, kSimplifier);
}

void testSlotMapping() {
    using tree::TreeMaterialSlot;
    using tree::TreeSegmentKind;
    check(tree::kTreeMaterialSlotCount == 6,
          "six material slots are counted");
    struct Mapping {
        TreeSegmentKind kind;
        TreeMaterialSlot slot;
        const char* name;
    };
    const std::array<Mapping, 8> mappings = {{
        {TreeSegmentKind::Trunk, TreeMaterialSlot::TrunkBark, "trunkBark"},
        {TreeSegmentKind::Branch, TreeMaterialSlot::BranchBark, "branchBark"},
        {TreeSegmentKind::Root, TreeMaterialSlot::RootBark, "rootBark"},
        {TreeSegmentKind::ExposedRoot, TreeMaterialSlot::ExposedRoot,
         "exposedRoot"},
        {TreeSegmentKind::DeadBranch, TreeMaterialSlot::Deadwood, "deadwood"},
        {TreeSegmentKind::BrokenStub, TreeMaterialSlot::Deadwood, "deadwood"},
        {TreeSegmentKind::Buttress, TreeMaterialSlot::DetailWood,
         "detailWood"},
        {TreeSegmentKind::Knot, TreeMaterialSlot::DetailWood, "detailWood"},
    }};
    for (const Mapping& mapping : mappings) {
        check(tree::treeMaterialSlotFor(mapping.kind) == mapping.slot,
              std::string("segment kind maps to slot: ") +
                  tree::treeSegmentKindName(mapping.kind));
        check(std::string_view(tree::treeMaterialSlotName(mapping.slot)) ==
                  mapping.name,
              std::string("slot stable name: ") + mapping.name);
    }
    check(tree::treeMaterialSlotFor(static_cast<TreeSegmentKind>(99)) ==
              TreeMaterialSlot::Count,
          "invalid segment kind maps to Count, not BranchBark");
    check(std::string_view(tree::treeMaterialSlotName(
              TreeMaterialSlot::Count)) == "unknown",
          "invalid slot name is unknown");
}

void testTrunkVersusBranch() {
    const std::vector<tree::TreeSegment> segments = {
        segment(tree::TreeSegmentKind::Trunk, {0.0f, 0.0f, 0.0f},
                {0.0f, 4.0f, 0.0f}, 0.4f, 0.3f),
        segment(tree::TreeSegmentKind::Branch, {0.0f, 3.0f, 0.0f},
                {2.0f, 3.0f, 0.0f}, 0.2f, 0.15f),
    };
    const Transformation model;
    tree::TreeMaterialBrush brush(segments, model, 0.0f, kDistinctBrushes, 1.0f);
    check(brush.valid(), "trunk/branch brush constructs");
    check(brush.capsuleCount() == 2, "trunk/branch keeps two capsules");
    tree::TreeMaterialSelection trunkSelection;
    check(brush.query({0.0f, 1.5f, 0.0f}, trunkSelection),
          "trunk probe resolves");
    check(trunkSelection.slot == tree::TreeMaterialSlot::TrunkBark &&
              trunkSelection.brush == kDistinctBrushes[0],
          "probe near trunk returns TrunkBark brush");
    tree::TreeMaterialSelection branchSelection;
    check(brush.query({2.0f, 3.0f, 0.0f}, branchSelection),
          "branch probe resolves");
    check(branchSelection.slot == tree::TreeMaterialSlot::BranchBark &&
              branchSelection.brush == kDistinctBrushes[1],
          "probe near distal branch returns BranchBark brush");
}

void testSixDistinctSlots() {
    std::vector<tree::TreeSegment> segments;
    const std::array<tree::TreeSegmentKind, 8> kinds = {
        tree::TreeSegmentKind::Trunk, tree::TreeSegmentKind::Branch,
        tree::TreeSegmentKind::Root, tree::TreeSegmentKind::ExposedRoot,
        tree::TreeSegmentKind::DeadBranch, tree::TreeSegmentKind::BrokenStub,
        tree::TreeSegmentKind::Buttress, tree::TreeSegmentKind::Knot};
    for (std::size_t i = 0; i < kinds.size(); ++i) {
        const float x = static_cast<float>(i) * 10.0f;
        segments.push_back(segment(kinds[i], {x, 0.0f, 0.0f},
                                   {x, 2.0f, 0.0f}, 0.3f, 0.3f));
    }
    tree::TreeMaterialBrush brush(segments, Transformation(), 0.1f,
                                  kDistinctBrushes, 1.0f);
    check(brush.capsuleCount() == 8, "all eight kinds become capsules");
    for (std::size_t i = 0; i < kinds.size(); ++i) {
        const tree::TreeMaterialSlot expected =
            tree::treeMaterialSlotFor(kinds[i]);
        const float x = static_cast<float>(i) * 10.0f;
        tree::TreeMaterialSelection selection;
        check(brush.query({x, 1.0f, 0.0f}, selection),
              "six-slot fixture probe resolves");
        check(selection.slot == expected &&
                  selection.brush ==
                      kDistinctBrushes[static_cast<std::size_t>(expected)],
              std::string("six-slot probe returns expected slot/brush: ") +
                  tree::treeMaterialSlotName(expected));
    }
}

void testKnownProbesAndTransforms() {
    const std::vector<tree::TreeSegment> segments = {
        segment(tree::TreeSegmentKind::Trunk, {0.0f, 0.0f, 0.0f},
                {0.0f, 3.0f, 0.0f}, 0.35f, 0.28f),
        segment(tree::TreeSegmentKind::Branch, {0.0f, 2.0f, 0.0f},
                {2.5f, 2.5f, 1.0f}, 0.18f, 0.08f),
        segment(tree::TreeSegmentKind::Root, {0.0f, 0.0f, 0.0f},
                {1.0f, -1.2f, 0.4f}, 0.16f, 0.05f),
    };
    const Transformation model(glm::vec3(2.0f), glm::vec3(5.0f, -2.0f, 3.0f),
                               31.0f, 11.0f, 7.0f);
    const float floor = radiusFloorFor(model, 2.0f);
    tree::TreeMaterialBrush brush(segments, model, floor, kDistinctBrushes,
                                  2.0f);
    const auto reference = buildReferenceCapsules(segments, floor);
    const std::array<glm::vec3, 6> localProbes = {{
        {0.0f, 1.5f, 0.0f},   {0.0f, 0.0f, 0.0f},
        {0.0f, 3.0f, 0.0f},   {2.5f, 2.5f, 1.0f},
        {1.0f, -1.2f, 0.4f},  {0.35f, 1.5f, 0.0f},
    }};
    for (const glm::vec3& local : localProbes) {
        const glm::vec3 world = worldPointFromLocal(model, local);
        tree::TreeMaterialSelection got;
        check(brush.query(world, got), "known probe resolves");
        const tree::TreeMaterialSelection expected =
            bruteForceSelection(reference, model, world, kDistinctBrushes);
        check(got == expected,
              "known probe midpoint/endpoint/offset matches exact reference");
    }
    const tree::TreeGeometry geometry = tree::TreeGeometry(
        segments, model, floor);
    const BoundingBox& bounds = geometry.bounds();
    for (const ReferenceCapsule& c : reference) {
        for (int end = 0; end < 2; ++end) {
            const glm::vec3 center = end == 0 ? c.a : c.b;
            const float r = end == 0 ? c.r1 : c.r2;
            const std::array<glm::vec3, 6> axes = {
                glm::vec3(1, 0, 0), glm::vec3(-1, 0, 0),
                glm::vec3(0, 1, 0), glm::vec3(0, -1, 0),
                glm::vec3(0, 0, 1), glm::vec3(0, 0, -1)};
            for (const glm::vec3& axis : axes) {
                const glm::vec3 local = center + axis * r;
                const glm::vec3 world = worldPointFromLocal(model, local);
                check(bounds.contains(world),
                      "geometry AABB encloses world capsule surface point");
            }
        }
    }
}

void testOverlapTieBreak() {
    const glm::vec3 a{0.0f, 0.0f, 0.0f};
    const glm::vec3 b{0.0f, 2.0f, 0.0f};
    auto build = [&](std::initializer_list<tree::TreeSegmentKind> kinds) {
        std::vector<tree::TreeSegment> out;
        for (auto kind : kinds) out.push_back(segment(kind, a, b, 0.4f, 0.4f));
        return out;
    };
    // Coincident capsules at the same distance: priority order must select
    // Deadwood regardless of insertion order/traversal order.
    const auto mixed = build({tree::TreeSegmentKind::Branch,
                              tree::TreeSegmentKind::Trunk,
                              tree::TreeSegmentKind::DeadBranch,
                              tree::TreeSegmentKind::Buttress});
    tree::TreeMaterialBrush mixedBrush(mixed, Transformation(), 0.0f,
                                       kDistinctBrushes, 1.0f);
    tree::TreeMaterialSelection selection;
    check(mixedBrush.query({0.0f, 1.0f, 0.0f}, selection),
          "coincident tie probe resolves");
    check(selection.slot == tree::TreeMaterialSlot::Deadwood &&
              selection.segmentIndex == 2 &&
              selection.brush == kDistinctBrushes[4],
          "coincident tie selects Deadwood priority and original index");
    const auto reversed = build({tree::TreeSegmentKind::Buttress,
                                 tree::TreeSegmentKind::DeadBranch,
                                 tree::TreeSegmentKind::Trunk,
                                 tree::TreeSegmentKind::Branch});
    tree::TreeMaterialBrush reversedBrush(reversed, Transformation(), 0.0f,
                                          kDistinctBrushes, 1.0f);
    check(reversedBrush.query({0.0f, 1.0f, 0.0f}, selection),
          "reversed coincident tie probe resolves");
    check(selection.slot == tree::TreeMaterialSlot::Deadwood &&
              selection.segmentIndex == 1,
          "reversed insertion order still selects Deadwood by priority");
    // Same slot equal-distance capsules use original segment index tie-break.
    const auto sameSlot = build({tree::TreeSegmentKind::Branch,
                                 tree::TreeSegmentKind::DeadBranch,
                                 tree::TreeSegmentKind::BrokenStub});
    tree::TreeMaterialBrush sameSlotBrush(sameSlot, Transformation(), 0.0f,
                                          kDistinctBrushes, 1.0f);
    check(sameSlotBrush.query({0.0f, 1.0f, 0.0f}, selection),
          "same-slot tie probe resolves");
    check(selection.slot == tree::TreeMaterialSlot::Deadwood &&
              selection.segmentIndex == 1,
          "same-slot equal distance uses smaller original segment index");
    tree::TreeMaterialBrush noIndex(sameSlot, Transformation(), 0.0f,
                                    kDistinctBrushes, 1.0f, false);
    tree::TreeMaterialSelection noIndexSelection;
    check(noIndex.query({0.0f, 1.0f, 0.0f}, noIndexSelection) &&
              noIndexSelection == selection,
          "tie-break is independent of spatial index traversal");
}

void testTransformsAndNonUniformScale() {
    std::vector<tree::TreeSegment> segments;
    const std::array<tree::TreeSegmentKind, 6> kinds = {
        tree::TreeSegmentKind::Trunk, tree::TreeSegmentKind::Branch,
        tree::TreeSegmentKind::Root, tree::TreeSegmentKind::ExposedRoot,
        tree::TreeSegmentKind::DeadBranch, tree::TreeSegmentKind::Knot};
    for (std::size_t i = 0; i < kinds.size(); ++i) {
        const float t = static_cast<float>(i);
        segments.push_back(segment(kinds[i], {t * 0.7f, i * 0.4f, -t * 0.2f},
                                   {t * 0.7f + 1.1f, i * 0.4f + 1.3f,
                                    -t * 0.2f + 0.6f},
                                   0.22f, 0.11f));
    }
    struct ModelCase {
        Transformation model;
        float minSize;
    };
    const std::vector<ModelCase> cases = {
        {Transformation(), 1.0f},
        {Transformation(glm::vec3(1.0f), glm::vec3(4.0f, -1.0f, 2.0f), 0.0f,
                        0.0f, 0.0f), 1.0f},
        {Transformation(glm::vec3(2.0f), glm::vec3(-2.0f, 3.0f, 1.0f), 37.0f,
                        0.0f, 0.0f), 2.0f},
        {Transformation(glm::vec3(1.7f, 0.8f, 2.3f),
                        glm::vec3(3.0f, 1.0f, -4.0f), 23.0f, 5.0f, -9.0f),
         1.5f},
        {Transformation(glm::vec3(0.6f, 2.7f, 1.2f),
                        glm::vec3(-3.0f, 2.0f, 5.0f), -41.0f, 13.0f, 6.0f),
         2.5f},
    };
    for (const ModelCase& c : cases) {
        const float floor = radiusFloorFor(c.model, c.minSize);
        tree::TreeMaterialBrush brush(segments, c.model, floor,
                                      kDistinctBrushes, c.minSize);
        const auto reference = buildReferenceCapsules(segments, floor);
        for (int i = 0; i < 80; ++i) {
            const float t = static_cast<float>(i) / 79.0f;
            const glm::vec3 local(-1.0f + 5.0f * t, -0.5f + 4.0f * t,
                                  -1.0f + 3.0f * t);
            const glm::vec3 world = worldPointFromLocal(c.model, local);
            tree::TreeMaterialSelection got;
            check(brush.query(world, got),
                  "transformed probe resolves");
            const tree::TreeMaterialSelection expected = bruteForceSelection(
                reference, c.model, world, kDistinctBrushes);
            check(got == expected,
                  "transformed probe matches brute force under rotation/translation/scale");
        }
    }
}

void testRadiusFloorConsistency() {
    const Transformation model(glm::vec3(2.5f), glm::vec3(1.0f, -2.0f, 0.5f),
                               15.0f, 0.0f, 0.0f);
    const float minSize = 4.0f;
    const float floor = radiusFloorFor(model, minSize);
    check(floor > 0.0f, "radius floor is positive");
    const std::vector<tree::TreeSegment> segments = {
        segment(tree::TreeSegmentKind::Trunk, {0.0f, 0.0f, 0.0f},
                {0.0f, 3.0f, 0.0f}, 0.001f, 0.002f),
        segment(tree::TreeSegmentKind::Branch, {0.0f, 2.0f, 0.0f},
                {2.0f, 2.0f, 0.0f}, 5.0f, 5.0f),
    };
    tree::TreeMaterialBrush brush(segments, model, floor, kDistinctBrushes,
                                  minSize);
    const auto reference = buildReferenceCapsules(segments, floor);
    check(reference.size() == 2, "radius floor fixture keeps two capsules");
    check(reference[0].r1 == floor && reference[0].r2 == floor,
          "thin capsule radii are raised to radius floor");
    check(reference[1].r1 == 5.0f && reference[1].r2 == 5.0f,
          "radius floor never lowers a thicker radius");
    const glm::vec3 localNearThin{0.02f, 1.5f, 0.0f};
    const glm::vec3 worldNearThin = worldPointFromLocal(model, localNearThin);
    tree::TreeMaterialSelection got;
    check(brush.query(worldNearThin, got), "floored probe resolves");
    const tree::TreeMaterialSelection expected =
        bruteForceSelection(reference, model, worldNearThin, kDistinctBrushes);
    check(got == expected, "floored capsule distance matches reference");
    const float d = got.distance;
    check(d < 0.0f,
          "floored thin capsule covers probe that unfloored radius would miss");
    // Geometry uses the same radius floor and capsule count.
    tree::TreeGeometry geometry(segments, model, floor);
    check(geometry.shapeCount() == reference.size(),
          "TreeGeometry and TreeMaterialBrush capsule count agree");
    const float otherFloor = radiusFloorFor(
        Transformation(glm::vec3(5.0f), glm::vec3(0.0f), 0.0f, 0.0f, 0.0f),
        minSize);
    check(otherFloor < floor, "larger model scale lowers radius floor");
}

void testBvhParityStructuredAndRandom() {
    std::mt19937 rng(0xB07A11u);
    std::uniform_real_distribution<float> coord(-4.0f, 4.0f);
    std::uniform_real_distribution<float> len(0.2f, 2.5f);
    std::uniform_real_distribution<float> radius(0.02f, 0.45f);
    std::vector<tree::TreeSegment> segments;
    const std::array<tree::TreeSegmentKind, 8> kinds = {
        tree::TreeSegmentKind::Trunk, tree::TreeSegmentKind::Branch,
        tree::TreeSegmentKind::Root, tree::TreeSegmentKind::ExposedRoot,
        tree::TreeSegmentKind::DeadBranch, tree::TreeSegmentKind::BrokenStub,
        tree::TreeSegmentKind::Buttress, tree::TreeSegmentKind::Knot};
    for (int i = 0; i < 130; ++i) {
        const glm::vec3 start(coord(rng), coord(rng) * 0.5f, coord(rng));
        const glm::vec3 dir = glm::normalize(
            glm::vec3(coord(rng), coord(rng) * 0.5f + 0.2f, coord(rng)));
        const tree::TreeSegmentKind kind = kinds[static_cast<std::size_t>(i) % 8];
        segments.push_back(segment(kind, start, start + dir * len(rng),
                                   radius(rng), radius(rng) * 0.6f));
    }
    // Near-degenerate filtered segments.
    segments.push_back(segment(tree::TreeSegmentKind::Branch, {1, 1, 1},
                               {1, 1, 1}, 0.3f, 0.3f));
    segments.push_back(segment(tree::TreeSegmentKind::Root, {2, 2, 2},
                               {2.0001f, 2, 2}, 0.3f, 0.3f));
    // Equal-distance coincident overlapping capsules.
    segments.push_back(segment(tree::TreeSegmentKind::Branch, {-1, 0, 0},
                               {-1, 1, 0}, 0.25f, 0.25f));
    segments.push_back(segment(tree::TreeSegmentKind::DeadBranch, {-1, 0, 0},
                               {-1, 1, 0}, 0.25f, 0.25f));
    segments.push_back(segment(tree::TreeSegmentKind::Branch, {-1, 0, 0},
                               {-1, 1, 0}, 0.25f, 0.25f));
    // Long overlapping capsule.
    segments.push_back(segment(tree::TreeSegmentKind::Trunk, {-3, -1, 0},
                               {3, 1, 0}, 0.1f, 0.1f));

    const Transformation model(glm::vec3(1.4f, 0.7f, 1.9f),
                               glm::vec3(2.0f, -1.0f, 3.0f), 29.0f, 0.0f, 0.0f);
    const float floor = radiusFloorFor(model, 1.5f);
    tree::TreeMaterialBrush indexed(segments, model, floor, kDistinctBrushes,
                                    1.5f, true);
    tree::TreeMaterialBrush brute(segments, model, floor, kDistinctBrushes,
                                  1.5f, false);
    check(indexed.valid() && brute.valid(), "parity brushes construct");
    const auto reference = buildReferenceCapsules(segments, floor);
    check(indexed.capsuleCount() == reference.size() &&
              brute.capsuleCount() == reference.size(),
          "near-degenerate segments are skipped identically");
    check(indexed.hasSpatialIndex() && indexed.bvhNodeCount() > 0 &&
              indexed.bvhLeafCount() > 0,
          "indexed brush builds a BVH with leaves");
    check(!brute.hasSpatialIndex(),
          "brute-reference brush can omit the spatial index");
    check(indexed.bvhLeafCount() >= 1 &&
              indexed.bvhNodeCount() <= 2 * reference.size(),
          "BVH stores each capsule once within O(N) nodes");

    std::vector<glm::vec3> probes;
    probes.reserve(1800);
    for (int i = 0; i < 1400; ++i) {
        const glm::vec3 local(coord(rng) * 1.5f, coord(rng), coord(rng) * 1.5f);
        probes.push_back(worldPointFromLocal(model, local));
    }
    for (const ReferenceCapsule& c : reference) {
        const glm::vec3 dirs[3] = {glm::vec3(1, 0, 0), glm::vec3(0, 1, 0),
                                   glm::vec3(0, 0, 1)};
        for (const glm::vec3& dir : dirs) {
            probes.push_back(worldPointFromLocal(
                model, c.a + dir * c.r1));
            probes.push_back(worldPointFromLocal(
                model, c.b - dir * c.r2));
            probes.push_back(worldPointFromLocal(
                model, 0.5f * (c.a + c.b)));
        }
        // Equal-distance box-face boundary probes around capsule ends.
        probes.push_back(worldPointFromLocal(
            model, (c.a + c.b) * 0.5f + glm::vec3(c.r1, 0.0f, 0.0f)));
        probes.push_back(worldPointFromLocal(
            model, (c.a + c.b) * 0.5f - glm::vec3(c.r1, 0.0f, 0.0f)));
    }
    int bvhMismatches = 0;
    int noIndexMismatches = 0;
    int referenceMismatches = 0;
    for (const glm::vec3& world : probes) {
        tree::TreeMaterialSelection gotIndexed;
        tree::TreeMaterialSelection gotNoIndex;
        tree::TreeMaterialLookupStats stats;
        const bool okIndexed = indexed.query(world, gotIndexed, &stats);
        const bool okNoIndex = brute.query(world, gotNoIndex);
        const tree::TreeMaterialSelection expected =
            bruteForceSelection(reference, model, world, kDistinctBrushes);
        if (!okIndexed || !okNoIndex || !(gotIndexed == gotNoIndex)) {
            ++noIndexMismatches;
        }
        if (!okIndexed || !(gotIndexed == expected)) {
            if (bvhMismatches < 5) {
                std::fprintf(stderr,
                             "  BVH parity mismatch: slot %u/%u index %zu/%zu "
                             "d %.9g/%.9g brush %d/%d\n",
                             static_cast<unsigned>(gotIndexed.slot),
                             static_cast<unsigned>(expected.slot),
                             gotIndexed.segmentIndex, expected.segmentIndex,
                             gotIndexed.distance, expected.distance,
                             gotIndexed.brush, expected.brush);
            }
            ++bvhMismatches;
        }
        if (bvhMismatches == 0 && referenceMismatches == 0 &&
            stats.evaluatedCapsules > reference.size()) {
            ++referenceMismatches;
        }
        if (okIndexed) {
            check(stats.evaluatedCapsules >= 1 &&
                      stats.evaluatedCapsules <= reference.size() &&
                      stats.candidateCapsules == stats.evaluatedCapsules,
                  "query diagnostics count evaluated capsules within bounds");
        }
    }
    check(bvhMismatches == 0,
          "BVH matches brute-force tuple for all structured/random probes");
    check(noIndexMismatches == 0,
          "indexed path matches index-less reference on every probe");
    check(referenceMismatches == 0,
          "diagnostics never report evaluating more capsules than exist");
}

std::vector<tree::TreeSegment> collectAll(const tree::TreeHandler& handler) {
    std::vector<tree::TreeSegment> all = handler.segments();
    const auto roots = handler.rootSegments();
    all.insert(all.end(), roots.begin(), roots.end());
    const auto& details = handler.generator.detailSegments;
    all.insert(all.end(), details.begin(), details.end());
    return all;
}

void testSingleBrushFastPath(const tree::TreeHandler& handler,
                             const Transformation& model) {
#ifdef TREE_MATERIAL_STAMP_TEST_SEAM
    const std::array<int, tree::kTreeMaterialSlotCount> equalBrushes = {
        42, 42, 42, 42, 42, 42};
    Octree legacy = makeOctree();
    stampLegacyTree(handler, legacy, model, 42);
    Octree seam = makeOctree();
    Octree::OctreeNodeDataHandler noop = [](const OctreeNodeData&) {};
    std::string error;
    const bool ok = handler.applyToOctreeWithPrevalidatedBrushesForTest(
        seam, noop, noop, model, equalBrushes, kSimplifier, glm::vec2(0.01f),
        &error);
    check(ok, "all-six-equal test seam succeeds: " + error);
    const auto legacySnapshot = snapshotOctree(legacy);
    const auto seamSnapshot = snapshotOctree(seam);
    check(!legacySnapshot.empty() && seamSnapshot == legacySnapshot,
          "single-brush fast path matches legacy SimpleBrush stamp exactly");
    const std::set<int> brushes = nodeBrushes(seamSnapshot);
    check(brushes.size() == 1 && *brushes.begin() == 42,
          "single-brush fast path stamps only the shared brush");
    const tree::TreeGeometry geometry = handler.buildGeometry(model);
    std::size_t nonDegenerate = 0;
    for (const tree::TreeSegment& s : collectAll(handler)) {
        const glm::vec3 span = s.end - s.start;
        if (glm::dot(span, span) > 1.0e-10f) ++nonDegenerate;
    }
    check(geometry.shapeCount() == nonDegenerate &&
              geometry.sdf().shapeCount() == nonDegenerate &&
              geometry.bounds().getMaxX() > geometry.bounds().getMinX(),
          "single-brush path uses the same geometry shape count and AABB");
    Octree invalid = makeOctree();
    const auto beforeInvalid = snapshotOctree(invalid);
    std::array<int, tree::kTreeMaterialSlotCount> invalidBrushes = equalBrushes;
    invalidBrushes[0] = DISCARD_BRUSH_INDEX;
    check(!handler.applyToOctreeWithPrevalidatedBrushesForTest(
              invalid, noop, noop, model, invalidBrushes, kSimplifier,
              glm::vec2(0.01f), &error) &&
              snapshotOctree(invalid) == beforeInvalid,
          "test seam rejects invalid brush before octree mutation");
    // Same fixture through TreeMaterialBrush constructor still matches.
    const std::vector<tree::TreeSegment> all =
        [&] {
            std::vector<tree::TreeSegment> segments = handler.segments();
            const auto roots = handler.rootSegments();
            segments.insert(segments.end(), roots.begin(), roots.end());
            const auto& details = handler.generator.detailSegments;
            segments.insert(segments.end(), details.begin(), details.end());
            return segments;
        }();
    const float floor = radiusFloorFor(model, handler.params.meshMinSize);
    tree::TreeMaterialBrush materialBrush(all, model, floor, equalBrushes,
                                          handler.params.meshMinSize);
    check(materialBrush.valid() &&
              materialBrush.capsuleCount() > 0,
          "equal-brush material painter constructs for parity check");
#else
    (void)handler;
    (void)model;
    check(false, "TREE_MATERIAL_STAMP_TEST_SEAM must be defined by test runner");
#endif
}

void testMultiMaterialOneGeometryOneApply(const tree::TreeHandler& handler,
                                          const Transformation& model) {
    BotanicalMaterialBinding binding;
    binding.trunkBark = "bark.quercus-suber";
    binding.branchBark = "bark.eucalyptus-globulus";
    binding.rootBark = "root-bark.olea-europaea";
    binding.exposedRoot = "wood.fagus-sylvatica";
    binding.deadwood = "wood.quercus-suber";
    binding.detailWood = "wood.eucalyptus-globulus";
    std::array<BotanicalMaterialResolution,
               tree::kTreeMaterialSlotCount>
        resolutions;
    std::string error;
    check(tree::TreeHandler::resolveMaterialBinding(binding, resolutions,
                                                    &error),
          "multi-material binding preflights: " + error);
    std::array<int, tree::kTreeMaterialSlotCount> brushes{};
    for (std::size_t i = 0; i < brushes.size(); ++i) {
        check(BotanicalMaterialCatalog::toOctreeBrush(
                  resolutions[i], brushes[i], &error),
              "preflight resolution converts through toOctreeBrush: " + error);
    }
    check(brushes[0] == makeProceduralBrush(30) &&
              brushes[1] == 28 &&
              brushes[2] == makeProceduralBrush(27) &&
              brushes[3] == 32 &&
              brushes[4] == makeProceduralBrush(32) &&
              brushes[5] == 32,
          "mixed binding resolves distinct bark and wood brush encodings");
    // The default cork binding still preflights with available bark/wood.
    const BotanicalMaterialBinding corkDefault =
        BotanicalMaterialCatalog::defaultBinding(
            tree::TreeSpeciesId::CorkOak);
    std::array<BotanicalMaterialResolution,
               tree::kTreeMaterialSlotCount>
        corkResolutions;
    check(tree::TreeHandler::resolveMaterialBinding(corkDefault,
                                                    corkResolutions, &error),
          "default cork binding preflights: " + error);
    const std::vector<tree::TreeSegment> all = collectAll(handler);
    const float floor = radiusFloorFor(model, handler.params.meshMinSize);
    const float minSize = std::max(0.01f, handler.params.meshMinSize);
    const tree::TreeGeometry geometry(all, model, floor);
    std::size_t nonDegenerate = 0;
    for (const tree::TreeSegment& s : all) {
        const glm::vec3 span = s.end - s.start;
        if (glm::dot(span, span) > 1.0e-10f) ++nonDegenerate;
    }
    check(geometry.shapeCount() == nonDegenerate &&
              geometry.sdf().shapeCount() == nonDegenerate,
          "one TreeGeometry/union contains every non-degenerate capsule once");

    Octree semantic = makeOctree();
    Octree::OctreeNodeDataHandler noop = [](const OctreeNodeData&) {};
    error.clear();
    check(handler.applyToOctree(semantic, noop, noop, model, binding,
                                kSimplifier, glm::vec2(0.01f), &error) &&
              error.empty(),
          "semantic multi-material stamp succeeds: " + error);
    const auto semanticSnapshot = snapshotOctree(semantic);
    const std::set<int> semanticBrushes = nodeBrushes(semanticSnapshot);
    check(semanticBrushes.size() >= 2 &&
              semanticBrushes.count(makeProceduralBrush(30)) > 0 &&
              semanticBrushes.count(28) > 0,
          "semantic stamp writes more than one expected brush value into nodes");
    const std::set<int> expectedBrushes(brushes.begin(), brushes.end());
    for (int brush : semanticBrushes) {
        check(expectedBrushes.count(brush) > 0,
              "every semantic node brush belongs to the six resolved brushes");
    }
    check(geometry.bounds().contains(geometry.bounds().getCenter()) &&
              geometry.bounds().getMaxX() > geometry.bounds().getMinX(),
          "single tree AABB is valid");

    // Manual reference: same segments/model/floor/brush but one direct
    // Octree::apply; must produce identical node state.
    Octree manual = makeOctree();
    tree::TreeMaterialBrush materialBrush(all, model, floor, brushes, minSize);
    manual.apply(AddSignedDistanceOperation(), geometry.sdf(), materialBrush,
                 TriplanarMappingPainter(glm::vec2(0.01f)), minSize,
                 kSimplifier, noop, noop);
    check(snapshotOctree(manual) == semanticSnapshot,
          "semantic stamp matches one manual geometry/brush/Octree::apply");
}

void testUnavailablePreflightBeforeOctreeMutation(
    const tree::TreeHandler& handler, const Transformation& model) {
    Octree octree = makeOctree();
    Octree::OctreeNodeDataHandler noop = [](const OctreeNodeData&) {};
    const auto corkBinding = BotanicalMaterialCatalog::defaultBinding(
        tree::TreeSpeciesId::CorkOak);
    std::string error;
    check(handler.applyToOctree(octree, noop, noop, model, corkBinding,
                                kSimplifier, glm::vec2(0.01f), &error),
          "pre-populate octree before failed preflight: " + error);
    const auto before = snapshotOctree(octree);
    check(!before.empty(), "pre-populated octree has nodes to preserve");

    const auto beechBinding = BotanicalMaterialCatalog::defaultBinding(
        tree::TreeSpeciesId::Beech);
    error.clear();
    const bool ok = handler.applyToOctree(octree, noop, noop, model,
                                           beechBinding, kSimplifier,
                                           glm::vec2(0.01f), &error);
    check(!ok, "default beech semantic stamp fails preflight");
    const std::string expectedFragment =
        "tree stamp preflight failed: slot 'trunkBark', key "
        "'bark.fagus-sylvatica', species 'fagus-sylvatica': "
        "missing-botanical-profile; no-verified-legacy-bark-fallback";
    check(error.find("tree stamp preflight failed") != std::string::npos,
          "preflight error has stable prefix");
    check(error.find(expectedFragment) != std::string::npos,
          "preflight error identifies slot/key/species/exact reason");
    check(error.find("branchBark") != std::string::npos &&
              error.find("rootBark") != std::string::npos,
          "preflight collects all unavailable beech slots");
    check(snapshotOctree(octree) == before,
          "failed preflight leaves all octree nodes/brushes/SDF unchanged");

    BotanicalMaterialBinding partial = corkBinding;
    partial.deadwood.clear();
    error.clear();
    check(!handler.applyToOctree(octree, noop, noop, model, partial,
                                  kSimplifier, glm::vec2(0.01f), &error) &&
              error.find("deadwood") != std::string::npos &&
              snapshotOctree(octree) == before,
          "partial binding rejected before octree mutation");
    BotanicalMaterialBinding unknown = corkBinding;
    unknown.detailWood = "wood.unknown-species";
    error.clear();
    check(!handler.applyToOctree(octree, noop, noop, model, unknown,
                                  kSimplifier, glm::vec2(0.01f), &error) &&
              error.find("detailWood") != std::string::npos &&
              snapshotOctree(octree) == before,
          "unknown semantic key rejected before octree mutation");
    BotanicalMaterialBinding empty;
    error.clear();
    check(!handler.applyToOctree(octree, noop, noop, model, empty,
                                  kSimplifier, glm::vec2(0.01f), &error) &&
              !error.empty() && snapshotOctree(octree) == before,
          "empty binding rejected before octree mutation");

    // Explicit validated override: beech wood + explicitly chosen cork/olive
    // bark keys resolves and stamps; no implicit substitution.
    BotanicalMaterialBinding overrideBinding = beechBinding;
    overrideBinding.trunkBark = "bark.quercus-suber";
    overrideBinding.branchBark = "bark.quercus-ilex";
    overrideBinding.rootBark = "root-bark.olea-europaea";
    Octree overrideOctree = makeOctree();
    error.clear();
    check(handler.applyToOctree(overrideOctree, noop, noop, model,
                                 overrideBinding, kSimplifier,
                                 glm::vec2(0.01f), &error) &&
              error.empty() && !snapshotOctree(overrideOctree).empty(),
          "explicit validated binding override stamps successfully: " + error);
}

void testLegacyOverload(const tree::TreeHandler& handler,
                        const Transformation& model) {
    Octree::OctreeNodeDataHandler noop = [](const OctreeNodeData&) {};
    const std::array<int, 3> values = {82, 7, makeProceduralBrush(30)};
    for (int value : values) {
        Octree octree = makeOctree();
        handler.applyToOctree(octree, noop, noop, model, value, kSimplifier);
        const auto snapshot = snapshotOctree(octree);
        const std::set<int> brushes = nodeBrushes(snapshot);
        check(!snapshot.empty() && brushes.size() == 1 &&
                  *brushes.begin() == value,
              "legacy overload stamps the supplied brush value unchanged: " +
                  std::to_string(value));
    }
}

void testMixedProceduralLegacyMsb(const tree::TreeHandler& handler,
                                  const Transformation& model) {
    BotanicalMaterialBinding binding;
    binding.trunkBark = "bark.quercus-suber";
    binding.branchBark = "bark.eucalyptus-globulus";
    binding.rootBark = "root-bark.olea-europaea";
    binding.exposedRoot = "wood.fagus-sylvatica";
    binding.deadwood = "wood.quercus-suber";
    binding.detailWood = "wood.eucalyptus-globulus";
    const std::array<int, tree::kTreeMaterialSlotCount> expected = {
        makeProceduralBrush(30), 28, makeProceduralBrush(27), 32,
        makeProceduralBrush(32), 32};
    std::array<BotanicalMaterialResolution,
               tree::kTreeMaterialSlotCount>
        resolutions;
    std::string error;
    check(tree::TreeHandler::resolveMaterialBinding(binding, resolutions,
                                                    &error),
          "mixed binding preflights: " + error);
    for (std::size_t i = 0; i < resolutions.size(); ++i) {
        int brush = -1;
        check(BotanicalMaterialCatalog::toOctreeBrush(
                  resolutions[i], brush, &error) &&
                  brush == expected[i],
              "mixed binding slot converts to expected MSB encoding: " +
                  std::string(tree::treeMaterialSlotName(
                      static_cast<tree::TreeMaterialSlot>(i))));
    }
    check(isProceduralBrush(expected[0]) &&
              !isProceduralBrush(expected[1]) &&
              isProceduralBrush(expected[2]) &&
              !isProceduralBrush(expected[3]) &&
              isProceduralBrush(expected[4]) &&
              !isProceduralBrush(expected[5]),
          "mixed fixture spans procedural MSB-set and legacy MSB-clear");
    Octree octree = makeOctree();
    Octree::OctreeNodeDataHandler noop = [](const OctreeNodeData&) {};
    check(handler.applyToOctree(octree, noop, noop, model, binding,
                                kSimplifier, glm::vec2(0.01f), &error) &&
              error.empty(),
          "mixed binding stamps successfully: " + error);
    const auto snapshot = snapshotOctree(octree);
    const std::set<int> brushes = nodeBrushes(snapshot);
    bool sawProcedural = false;
    bool sawLegacy = false;
    const std::set<int> allowed(expected.begin(), expected.end());
    for (int brush : brushes) {
        check(allowed.count(brush) > 0,
              "mixed stamp node brush is one of expected six brushes");
        if (isProceduralBrush(brush)) {
            sawProcedural = true;
            const int base = brushBaseIndex(brush);
            check(base == 30 || base == 27 || base == 32,
                  "procedural node brush decodes to expected base");
        } else {
            sawLegacy = true;
            check(brush == 28 || brush == 32,
                  "legacy node brush stays raw loaded layer with MSB clear");
        }
    }
    check(sawProcedural && sawLegacy,
          "mixed semantic stamp writes both procedural and legacy brush nodes");
    int refusalBrush = 12345;
    BotanicalMaterialResolution unavailable;
    check(BotanicalMaterialCatalog::resolve("bark.fagus-sylvatica",
                                                  unavailable, &error),
          "known unavailable resolution resolves for refusal test");
    error.clear();
    check(!BotanicalMaterialCatalog::toOctreeBrush(
              unavailable, refusalBrush, &error) &&
              refusalBrush == 12345 && !error.empty(),
          "unavailable resolution is refused by single conversion boundary");
}

void testDeterminismRepeated(const tree::TreeHandler& handler,
                             const Transformation& model) {
    const std::vector<tree::TreeSegment> all = collectAll(handler);
    const float floor = radiusFloorFor(model, handler.params.meshMinSize);
    tree::TreeMaterialBrush first(all, model, floor, kDistinctBrushes, 2.0f);
    tree::TreeMaterialBrush second(all, model, floor, kDistinctBrushes, 2.0f);
    tree::TreeMaterialSelection firstSelection;
    tree::TreeMaterialSelection secondSelection;
    for (int i = 0; i < 60; ++i) {
        const float t = static_cast<float>(i) / 59.0f;
        const glm::vec3 local(-4.0f + 8.0f * t, -2.0f + 6.0f * t,
                              -3.0f + 6.0f * t);
        const glm::vec3 world = worldPointFromLocal(model, local);
        tree::TreeMaterialLookupStats firstStats;
        tree::TreeMaterialLookupStats secondStats;
        check(first.query(world, firstSelection, &firstStats) &&
                  second.query(world, secondSelection, &secondStats) &&
                  firstSelection == secondSelection &&
                  firstStats.visitedNodes == secondStats.visitedNodes &&
                  firstStats.evaluatedCapsules == secondStats.evaluatedCapsules,
              "repeated brush construction/query is deterministic");
    }
    // Repeated semantic stamp produces identical node state.
    const auto binding = BotanicalMaterialCatalog::defaultBinding(
        tree::TreeSpeciesId::CorkOak);
    Octree a = makeOctree();
    Octree b = makeOctree();
    Octree::OctreeNodeDataHandler noop = [](const OctreeNodeData&) {};
    std::string error;
    check(handler.applyToOctree(a, noop, noop, model, binding, kSimplifier,
                                glm::vec2(0.01f), &error) &&
              handler.applyToOctree(b, noop, noop, model, binding, kSimplifier,
                                    glm::vec2(0.01f), &error) &&
              snapshotOctree(a) == snapshotOctree(b),
          "repeated semantic stamp is bit-identical");
    // Equal-centre capsule order permutation: priority winner stable.
    auto makeOrder = [](bool reverse) {
        std::vector<tree::TreeSegment> out;
        const tree::TreeSegmentKind kinds[3] = {
            tree::TreeSegmentKind::Branch, tree::TreeSegmentKind::DeadBranch,
            tree::TreeSegmentKind::Trunk};
        for (int i = 0; i < 3; ++i) {
            const int k = reverse ? 2 - i : i;
            out.push_back(segment(kinds[k], {0, 0, 0}, {0, 2, 0}, 0.3f, 0.3f));
        }
        return out;
    };
    tree::TreeMaterialBrush forward(makeOrder(false), Transformation(), 0.0f,
                                    kDistinctBrushes, 1.0f);
    tree::TreeMaterialBrush backward(makeOrder(true), Transformation(), 0.0f,
                                     kDistinctBrushes, 1.0f);
    tree::TreeMaterialSelection fsel;
    tree::TreeMaterialSelection bsel;
    check(forward.query({0, 1, 0}, fsel) && backward.query({0, 1, 0}, bsel) &&
              fsel.slot == tree::TreeMaterialSlot::Deadwood &&
              bsel.slot == tree::TreeMaterialSlot::Deadwood &&
              fsel.brush == bsel.brush,
          "equal-centre order permutation keeps priority winner and brush");
}

void runStress(const tree::TreeHandler& handler, const Transformation& model) {
    const std::vector<tree::TreeSegment> all = collectAll(handler);
    const float floor = radiusFloorFor(model, handler.params.meshMinSize);
    const float minSize = std::max(0.01f, handler.params.meshMinSize);
    const auto buildStart = std::chrono::steady_clock::now();
    tree::TreeMaterialBrush brush(all, model, floor, kDistinctBrushes,
                                   minSize);
    const auto buildEnd = std::chrono::steady_clock::now();
    const double buildMs =
        std::chrono::duration<double, std::milli>(buildEnd - buildStart).count();
    check(brush.valid(), "stress brush constructs");
    const auto reference = buildReferenceCapsules(all, floor);
    check(brush.capsuleCount() == reference.size(),
          "stress brush capsule count matches reference");
    check(brush.capsuleCount() >= 200,
          "stress fixture covers at least 200 non-degenerate capsules");

    Octree octree = makeOctree();
    stampLegacyTree(handler, octree, model, 7);
    const auto snapshot = snapshotOctree(octree);
    std::vector<glm::vec3> probes;
    for (const NodeSnapshot& node : snapshot) {
        if (node.brush == DISCARD_BRUSH_INDEX) continue;
        probes.emplace_back(node.center[0], node.center[1], node.center[2]);
    }
    check(!probes.empty(), "stress octree stamp provides painted node centres");

    std::vector<std::size_t> candidates;
    candidates.reserve(probes.size());
    std::size_t totalVisited = 0;
    std::size_t totalEvaluated = 0;
    int parityFailures = 0;
    const auto queryStart = std::chrono::steady_clock::now();
    for (const glm::vec3& world : probes) {
        tree::TreeMaterialSelection got;
        tree::TreeMaterialLookupStats stats;
        if (!brush.query(world, got, &stats)) {
            ++parityFailures;
            continue;
        }
        const tree::TreeMaterialSelection expected =
            bruteForceSelection(reference, model, world, kDistinctBrushes);
        if (!(got == expected)) ++parityFailures;
        totalVisited += stats.visitedNodes;
        totalEvaluated += stats.evaluatedCapsules;
        candidates.push_back(stats.evaluatedCapsules);
    }
    const auto queryEnd = std::chrono::steady_clock::now();
    const double queryMs =
        std::chrono::duration<double, std::milli>(queryEnd - queryStart).count();
    check(parityFailures == 0,
          "stress queries all match brute-force reference tuples");
    std::sort(candidates.begin(), candidates.end());
    const double median = candidates.empty()
                              ? 0.0
                              : static_cast<double>(
                                    candidates[candidates.size() / 2]);
    const std::size_t p95Index = candidates.empty()
                                     ? 0
                                     : std::min(candidates.size() - 1,
                                                (candidates.size() * 95) / 100);
    const double p95 = candidates.empty()
                           ? 0.0
                           : static_cast<double>(candidates[p95Index]);
    const double maximum =
        candidates.empty() ? 0.0 : static_cast<double>(candidates.back());
    const double avgProbeMs =
        probes.empty() ? 0.0 : queryMs / static_cast<double>(probes.size());
    std::printf(
        "STRESS: segments=%zu capsules=%zu bvhNodes=%zu bvhLeaves=%zu "
        "probes=%zu visitedTotal=%zu evaluatedTotal=%zu "
        "medianCandidates=%.0f p95Candidates=%.0f maxCandidates=%.0f "
        "buildMs=%.3f queryTotalMs=%.3f queryAvgMs=%.6f\n",
        all.size(), brush.capsuleCount(), brush.bvhNodeCount(),
        brush.bvhLeafCount(), probes.size(), totalVisited, totalEvaluated,
        median, p95, maximum, buildMs, queryMs, avgProbeMs);
    check(median <= 16.0,
          "stress median evaluated capsules meets <=16 target");
    check(p95 <= 64.0,
          "stress 95th-percentile evaluated capsules meets <=64 target");
}


void testMaterialStampPlanAndMinSizeOverride(
    const tree::TreeHandler& handler, const Transformation& model) {
    BotanicalMaterialBinding binding;
    binding.trunkBark = "bark.quercus-suber";
    binding.branchBark = "bark.eucalyptus-globulus";
    binding.rootBark = "root-bark.olea-europaea";
    binding.exposedRoot = "wood.fagus-sylvatica";
    binding.deadwood = "wood.quercus-suber";
    binding.detailWood = "wood.eucalyptus-globulus";

    tree::TreeMaterialStampPlan plan;
    std::string error;
    check(tree::TreeMaterialStampPlan::build(binding, plan, &error) &&
              plan.valid() && error.empty(),
          "stamp plan builds for complete mixed binding: " + error);
    check(plan.binding() == binding, "stamp plan retains exact binding");
    check(plan.resolutions().size() == tree::kTreeMaterialSlotCount &&
              plan.brushes().size() == tree::kTreeMaterialSlotCount,
          "stamp plan exposes all six resolutions and brushes");
    const std::array<int, tree::kTreeMaterialSlotCount> expected = {
        makeProceduralBrush(30), 28, makeProceduralBrush(27), 32,
        makeProceduralBrush(32), 32};
    check(plan.brushes() == expected,
          "stamp plan brushes use existing MSB procedural/legacy conversion");
    check(plan.hasProceduralBrushes(),
          "mixed stamp plan reports procedural brushes");
    for (std::size_t i = 0; i < plan.brushes().size(); ++i) {
        check(plan.resolutions()[i].available(),
              "stamp plan resolution is available");
    }

    tree::TreeMaterialStampPlan repeated;
    check(tree::TreeMaterialStampPlan::build(binding, repeated, &error) &&
              repeated.valid() && repeated.brushes() == plan.brushes() &&
              repeated.binding() == plan.binding(),
          "stamp plan construction is deterministic and reusable");

    tree::TreeMaterialStampPlan emptyPlan;
    check(!tree::TreeMaterialStampPlan::build(
              BotanicalMaterialBinding{}, emptyPlan, &error) &&
              !emptyPlan.valid() && error.find("empty") != std::string::npos,
          "empty binding rejected by stamp plan");
    BotanicalMaterialBinding partial = binding;
    partial.deadwood.clear();
    check(!tree::TreeMaterialStampPlan::build(partial, emptyPlan, &error) &&
              error.find("deadwood") != std::string::npos,
          "partial binding rejected by stamp plan");
    BotanicalMaterialBinding unavailable =
        BotanicalMaterialCatalog::defaultBinding(tree::TreeSpeciesId::Beech);
    check(!tree::TreeMaterialStampPlan::build(unavailable, emptyPlan, &error) &&
              error.find("fagus-sylvatica") != std::string::npos,
          "known unavailable identity rejected by stamp plan");

    Octree direct = makeOctree();
    Octree planned = makeOctree();
    Octree::OctreeNodeDataHandler noop = [](const OctreeNodeData&) {};
    error.clear();
    check(handler.applyToOctree(direct, noop, noop, model, binding,
                                kSimplifier, glm::vec2(0.01f), &error),
          "direct semantic stamp succeeds: " + error);
    std::string planError;
    check(handler.applyToOctree(planned, noop, noop, model, plan,
                                kSimplifier, glm::vec2(0.01f), &planError) &&
              planError.empty(),
          "plan semantic stamp succeeds: " + planError);
    check(snapshotOctree(direct) == snapshotOctree(planned),
          "plan semantic stamp matches direct semantic stamp exactly");

    Octree invalidOctree = makeOctree();
    const auto beforeInvalid = snapshotOctree(invalidOctree);
    tree::TreeMaterialStampPlan invalid;
    error.clear();
    check(!handler.applyToOctree(invalidOctree, noop, noop, model, invalid,
                                 kSimplifier, glm::vec2(0.01f), &error) &&
              !error.empty() && snapshotOctree(invalidOctree) == beforeInvalid,
          "invalid plan fails before octree mutation");

    Octree defaultSize = makeOctree();
    Octree overrideSize = makeOctree();
    check(handler.applyToOctree(defaultSize, noop, noop, model, plan,
                                kSimplifier, glm::vec2(0.01f), &error),
          "default min-size plan stamp succeeds: " + error);
    check(handler.applyToOctree(overrideSize, noop, noop, model, plan,
                                kSimplifier, glm::vec2(0.01f), &error,
                                0.75f),
          "explicit min-size override plan stamp succeeds: " + error);
    check(snapshotOctree(defaultSize) != snapshotOctree(overrideSize),
          "explicit min-size override changes octree refinement");
    check(handler.params.meshMinSize == 2.0f,
          "explicit min-size override does not mutate cached handler params");
}

}  // namespace

int main() {
    testSlotMapping();
    testTrunkVersusBranch();
    testSixDistinctSlots();
    testKnownProbesAndTransforms();
    testOverlapTieBreak();
    testTransformsAndNonUniformScale();
    testRadiusFloorConsistency();
    testBvhParityStructuredAndRandom();

    tree::TreeHandler handler;
    handler.params = tree::treePresetParameters(tree::TreePreset::Paper3a);
    handler.params.meshMinSize = 2.0f;
    handler.generate();
    const Transformation model(glm::vec3(32.0f),
                                glm::vec3(0.0f, -32.0f, 0.0f), 0.0f, 0.0f,
                                0.0f);
    check(handler.stats.nodes > 1, "shared stress tree generated");

    testSingleBrushFastPath(handler, model);
    testMultiMaterialOneGeometryOneApply(handler, model);
    testUnavailablePreflightBeforeOctreeMutation(handler, model);
    testLegacyOverload(handler, model);
    testMixedProceduralLegacyMsb(handler, model);
    testMaterialStampPlanAndMinSizeOverride(handler, model);
    testDeterminismRepeated(handler, model);
    runStress(handler, model);

    std::printf("tree material stamp test: %d checks, %d failure(s)\n",
                g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
