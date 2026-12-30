#include "src/world/trees/TreeMaterialBrush.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

#include "src/core/types/BrushIndex.hpp"

namespace tree {

namespace {

constexpr std::size_t kLeafCapacity = 4;
constexpr std::size_t kTraversalStack = 64;

int slotPriority(TreeMaterialSlot slot) {
    switch (slot) {
        case TreeMaterialSlot::Deadwood:    return 1;
        case TreeMaterialSlot::DetailWood:  return 2;
        case TreeMaterialSlot::TrunkBark:   return 3;
        case TreeMaterialSlot::RootBark:    return 4;
        case TreeMaterialSlot::ExposedRoot: return 5;
        case TreeMaterialSlot::BranchBark:  return 6;
        default:                            return 7;
    }
}

bool finiteVec3(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool finiteQuat(const glm::quat& q) {
    return std::isfinite(q.w) && std::isfinite(q.x) &&
           std::isfinite(q.y) && std::isfinite(q.z);
}

// Signed Euclidean distance to an AABB: negative inside, matching the
// MultiUnionDistanceFunction lower-bound convention. Local units are converted
// to octree/SDF distance units by multiplying by minScale_ at the call site.
inline float boxDistance(const glm::vec3& p, const glm::vec3& min,
                         const glm::vec3& max) {
    const glm::vec3 center = 0.5f * (min + max);
    const glm::vec3 half = 0.5f * (max - min);
    const glm::vec3 q = glm::abs(p - center) - half;
    const glm::vec3 outside = glm::max(q, glm::vec3(0.0f));
    const float outsideDistance = glm::length(outside);
    const float insideDistance =
        glm::min(glm::max(q.x, glm::max(q.y, q.z)), 0.0f);
    return outsideDistance + insideDistance;
}

}  // namespace

TreeMaterialBrush::TreeMaterialBrush(
    std::span<const TreeSegment> allSegments, const Transformation& model,
    float radiusFloor,
    const std::array<int, kTreeMaterialSlotCount>& slotBrushes,
    float meshMinSize, bool buildLookup)
    : slotBrushes_(slotBrushes) {
    (void)meshMinSize;
    if (!finiteVec3(model.scale) || !finiteVec3(model.translate) ||
        !finiteQuat(model.quaternion)) {
        validationError_ = "tree material brush: non-finite model transform";
        return;
    }
    if (model.scale.x <= 0.0f || model.scale.y <= 0.0f ||
        model.scale.z <= 0.0f) {
        validationError_ = "tree material brush: model scale must be positive";
        return;
    }
    if (!std::isfinite(radiusFloor) || radiusFloor < 0.0f) {
        validationError_ = "tree material brush: invalid radius floor";
        return;
    }
    for (std::size_t slot = 0; slot < slotBrushes_.size(); ++slot) {
        if (!isValidBrush(slotBrushes_[slot])) {
            validationError_ =
                "tree material brush: invalid brush for slot '" +
                std::string(treeMaterialSlotName(
                    static_cast<TreeMaterialSlot>(slot))) + "'";
            return;
        }
    }

    inverseRotation_ = glm::inverse(model.quaternion);
    scale_ = model.scale;
    translate_ = model.translate;
    minScale_ = glm::min(glm::min(model.scale.x, model.scale.y),
                         model.scale.z);

    capsules_.reserve(allSegments.size());
    for (std::size_t segmentIndex = 0; segmentIndex < allSegments.size();
         ++segmentIndex) {
        const TreeSegment& segment = allSegments[segmentIndex];
        if (!finiteVec3(segment.start) || !finiteVec3(segment.end) ||
            !std::isfinite(segment.r1) || !std::isfinite(segment.r2)) {
            validationError_ =
                "tree material brush: non-finite segment at index " +
                std::to_string(segmentIndex);
            capsules_.clear();
            return;
        }
        const TreeMaterialSlot slot = treeMaterialSlotFor(segment.kind);
        if (slot == TreeMaterialSlot::Count) {
            validationError_ =
                "tree material brush: invalid segment kind at index " +
                std::to_string(segmentIndex);
            capsules_.clear();
            return;
        }
        const glm::vec3 span = segment.end - segment.start;
        if (glm::dot(span, span) <= 1.0e-10f) continue;

        Capsule capsule;
        capsule.a = segment.start;
        capsule.b = segment.end;
        capsule.axis = span;
        capsule.axisLengthSquared = glm::dot(span, span);
        capsule.r1 = std::max(segment.r1, radiusFloor);
        capsule.r2 = std::max(segment.r2, radiusFloor);
        const float rho = std::max(capsule.r1, capsule.r2);
        capsule.boundsMin =
            glm::min(capsule.a, capsule.b) - glm::vec3(rho);
        capsule.boundsMax =
            glm::max(capsule.a, capsule.b) + glm::vec3(rho);
        capsule.boundsCenter = 0.5f * (capsule.boundsMin + capsule.boundsMax);
        capsule.slot = slot;
        capsule.segmentIndex = segmentIndex;
        capsules_.push_back(capsule);
    }

    if (!buildLookup || capsules_.empty()) return;

    order_.resize(capsules_.size());
    std::iota(order_.begin(), order_.end(), std::size_t{0});
    nodes_.reserve(2 * capsules_.size());
    root_ = buildNode(0, order_.size());
}

int TreeMaterialBrush::buildNode(std::size_t begin, std::size_t end) {
    glm::vec3 boundsMin(std::numeric_limits<float>::max());
    glm::vec3 boundsMax(std::numeric_limits<float>::lowest());
    for (std::size_t i = begin; i < end; ++i) {
        const Capsule& capsule = capsules_[order_[i]];
        boundsMin = glm::min(boundsMin, capsule.boundsMin);
        boundsMax = glm::max(boundsMax, capsule.boundsMax);
    }

    Node node;
    node.min = boundsMin;
    node.max = boundsMax;
    const int index = static_cast<int>(nodes_.size());
    nodes_.push_back(node);

    if (end - begin <= kLeafCapacity) {
        nodes_[static_cast<std::size_t>(index)].begin = begin;
        nodes_[static_cast<std::size_t>(index)].end = end;
        ++leafCount_;
        return index;
    }

    const glm::vec3 extent = boundsMax - boundsMin;
    const int axis = (extent.x >= extent.y && extent.x >= extent.z)
                         ? 0
                         : (extent.y >= extent.z ? 1 : 2);
    std::sort(order_.begin() + static_cast<std::ptrdiff_t>(begin),
              order_.begin() + static_cast<std::ptrdiff_t>(end),
              [this, axis](std::size_t a, std::size_t b) {
                  const float ca = capsules_[a].boundsCenter[axis];
                  const float cb = capsules_[b].boundsCenter[axis];
                  if (ca != cb) return ca < cb;
                  return capsules_[a].segmentIndex <
                         capsules_[b].segmentIndex;
              });
    const std::size_t mid = begin + (end - begin) / 2;
    const int left = buildNode(begin, mid);
    const int right = buildNode(mid, end);
    nodes_[static_cast<std::size_t>(index)].left = left;
    nodes_[static_cast<std::size_t>(index)].right = right;
    return index;
}

bool TreeMaterialBrush::query(const glm::vec3& worldPoint,
                              TreeMaterialSelection& out,
                              TreeMaterialLookupStats* stats) const {
    if (stats) *stats = {};
    out = {};
    if (!validationError_.empty() || capsules_.empty() ||
        !std::isfinite(worldPoint.x) || !std::isfinite(worldPoint.y) ||
        !std::isfinite(worldPoint.z)) {
        return false;
    }

    glm::vec3 pos = worldPoint - translate_;
    pos = inverseRotation_ * pos;
    const glm::vec3 q = pos / scale_;

    bool found = false;
    float bestDistance = std::numeric_limits<float>::infinity();
    int bestPriority = std::numeric_limits<int>::max();
    TreeMaterialSlot bestSlot = TreeMaterialSlot::Count;
    std::size_t bestSegmentIndex = static_cast<std::size_t>(-1);

    auto evaluate = [&](const Capsule& capsule) {
        if (stats) {
            ++stats->candidateCapsules;
            ++stats->evaluatedCapsules;
        }
        const glm::vec3 pa = q - capsule.a;
        const float h = glm::clamp(
            glm::dot(pa, capsule.axis) / capsule.axisLengthSquared,
            0.0f, 1.0f);
        const float r = glm::mix(capsule.r1, capsule.r2, h);
        const float d =
            (glm::length(pa - capsule.axis * h) - r) * minScale_;
        const int priority = slotPriority(capsule.slot);
        const bool better =
            !found || d < bestDistance ||
            (d == bestDistance &&
             (priority < bestPriority ||
              (priority == bestPriority &&
               capsule.segmentIndex < bestSegmentIndex)));
        if (better) {
            found = true;
            bestDistance = d;
            bestPriority = priority;
            bestSlot = capsule.slot;
            bestSegmentIndex = capsule.segmentIndex;
        }
    };

    if (root_ < 0) {
        for (const Capsule& capsule : capsules_) evaluate(capsule);
    } else {
        auto lowerBound = [&](const Node& node) -> double {
            return static_cast<double>(
                       boxDistance(q, node.min, node.max)) *
                   static_cast<double>(minScale_);
        };
        auto prune = [&](double lower) -> bool {
            if (!found) return false;
            const double best = static_cast<double>(bestDistance);
            const double margin =
                8.0 * static_cast<double>(
                          std::numeric_limits<float>::epsilon()) *
                (std::abs(lower) + std::abs(best) + 1.0);
            return lower > best + margin;
        };

        std::array<int, kTraversalStack> stack;
        std::size_t count = 0;
        stack[count++] = root_;
        while (count > 0) {
            const int nodeIndex = stack[--count];
            const Node& node = nodes_[static_cast<std::size_t>(nodeIndex)];
            if (stats) ++stats->visitedNodes;
            if (node.left < 0) {
                for (std::size_t i = node.begin; i < node.end; ++i) {
                    evaluate(capsules_[order_[i]]);
                }
                continue;
            }
            const int childA = node.left;
            const int childB = node.right;
            const double lowerA =
                lowerBound(nodes_[static_cast<std::size_t>(childA)]);
            const double lowerB =
                lowerBound(nodes_[static_cast<std::size_t>(childB)]);
            const bool visitA = !prune(lowerA);
            const bool visitB = !prune(lowerB);
            if (visitA && visitB) {
                const bool aFirst =
                    lowerA < lowerB ||
                    (lowerA == lowerB && childA < childB);
                if (aFirst) {
                    stack[count++] = childB;
                    stack[count++] = childA;
                } else {
                    stack[count++] = childA;
                    stack[count++] = childB;
                }
            } else if (visitA) {
                stack[count++] = childA;
            } else if (visitB) {
                stack[count++] = childB;
            }
        }
    }

    if (!found) return false;
    out.slot = bestSlot;
    out.segmentIndex = bestSegmentIndex;
    out.distance = bestDistance;
    out.brush = slotBrushes_[static_cast<std::size_t>(bestSlot)];
    return true;
}

int TreeMaterialBrush::paint(const OctreeNode& o,
                             const glm::vec3& nodeCenter) const {
    (void)o;
    TreeMaterialSelection selection;
    if (!query(nodeCenter, selection, nullptr)) {
        return DISCARD_BRUSH_INDEX;
    }
    return selection.brush;
}

int TreeMaterialBrush::paint(const OctreeNode& o) const {
    return paint(o, glm::vec3(0.0f));
}

}  // namespace tree
