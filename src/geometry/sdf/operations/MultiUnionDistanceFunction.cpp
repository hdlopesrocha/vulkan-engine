#include "src/geometry/sdf/operations/MultiUnionDistanceFunction.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <limits>
#include <utility>

namespace {

// Leaves hold a few operands so the hierarchy stays shallow (a whole tree is
// a few hundred capsules) and each visited leaf keeps its shapes contiguous.
constexpr std::size_t kLeafCapacity = 4;

// Stack for the depth-first traversals. The hierarchy halves the operand count
// per level and a leaf keeps up to four, so 64 entries cover any input that
// fits in memory; it is a fixed array so no query allocates.
constexpr std::size_t kTraversalStack = 64;

// Signed distance to an axis-aligned box: Euclidean distance outside, negative
// distance to the nearest face inside. Inside a box that contains a shape, the
// nearest face is never deeper than the shape itself, so this is a valid lower
// bound on every operand's distance and the traversal can prune with it.
inline float boxDistance(const glm::vec3& p, const glm::vec3& min,
                         const glm::vec3& max) {
    const glm::vec3 center = 0.5f * (min + max);
    const glm::vec3 half = 0.5f * (max - min);
    const glm::vec3 q = glm::abs(p - center) - half;
    const glm::vec3 outside = glm::max(q, glm::vec3(0.0f));
    const float outsideDistance = glm::length(outside);
    const float insideDistance = glm::min(glm::max(q.x, glm::max(q.y, q.z)), 0.0f);
    return outsideDistance + insideDistance;
}

inline bool boxIntersects(const glm::vec3& min, const glm::vec3& max,
                          const BoundingCube& cube) {
    const glm::vec3 cubeMin = cube.getMin();
    const glm::vec3 cubeMax = cube.getMax();
    return max.x >= cubeMin.x && min.x <= cubeMax.x &&
           max.y >= cubeMin.y && min.y <= cubeMax.y &&
           max.z >= cubeMin.z && min.z <= cubeMax.z;
}

inline bool boxContains(const glm::vec3& min, const glm::vec3& max,
                        const BoundingCube& cube) {
    const glm::vec3 cubeMin = cube.getMin();
    const glm::vec3 cubeMax = cube.getMax();
    return min.x >= cubeMin.x && max.x <= cubeMax.x &&
           min.y >= cubeMin.y && max.y <= cubeMax.y &&
           min.z >= cubeMin.z && max.z <= cubeMax.z;
}

} // namespace

MultiUnionDistanceFunction::MultiUnionDistanceFunction(
    std::vector<const SignedDistanceFunction*> shapes)
    : shapes_(std::move(shapes)) {
    shapes_.erase(std::remove(shapes_.begin(), shapes_.end(), nullptr),
                  shapes_.end());
    order_.reserve(shapes_.size());
    glm::vec3 min(std::numeric_limits<float>::max());
    glm::vec3 max(std::numeric_limits<float>::lowest());
    bool hasFinite = false;
    for (std::size_t i = 0; i < shapes_.size(); ++i) {
        const SignedDistanceFunction* shape = shapes_[i];
        if (shape->isInfinite()) {
            unbounded_.push_back(i);
            continue;
        }
        const BoundingSphere& sphere = shape->getBoundingSphere();
        min = glm::min(min, sphere.center - glm::vec3(sphere.radius));
        max = glm::max(max, sphere.center + glm::vec3(sphere.radius));
        hasFinite = true;
        order_.push_back(i);
    }

    if (hasFinite) {
        bounds_ = BoundingBox(min, max);
        m_center = bounds_.getCenter();
        m_sphere = BoundingSphere(m_center, glm::length(max - m_center));
    } else {
        bounds_ = BoundingBox();
        m_center = glm::vec3(0.0f);
        m_sphere = BoundingSphere();
    }

    if (!order_.empty()) {
        nodes_.reserve(2 * order_.size());
        root_ = buildNode(0, order_.size());
    }
}

int MultiUnionDistanceFunction::buildNode(std::size_t begin, std::size_t end) {
    glm::vec3 min(std::numeric_limits<float>::max());
    glm::vec3 max(std::numeric_limits<float>::lowest());
    for (std::size_t i = begin; i < end; ++i) {
        const BoundingSphere& sphere = shapes_[order_[i]]->getBoundingSphere();
        min = glm::min(min, sphere.center - glm::vec3(sphere.radius));
        max = glm::max(max, sphere.center + glm::vec3(sphere.radius));
    }

    Node node;
    node.min = min;
    node.max = max;
    if (end - begin > kLeafCapacity) {
        const glm::vec3 extent = max - min;
        const int axis = (extent.x >= extent.y && extent.x >= extent.z)
            ? 0 : (extent.y >= extent.z ? 1 : 2);
        const std::size_t mid = begin + (end - begin) / 2;
        // Split on the world-space centre: getCenter() for a capsule is the
        // unrotated local midpoint plus translation, so a yaw-rotated instance
        // would split on a skew axis.
        std::nth_element(order_.begin() + static_cast<std::ptrdiff_t>(begin),
                         order_.begin() + static_cast<std::ptrdiff_t>(mid),
                         order_.begin() + static_cast<std::ptrdiff_t>(end),
                         [this, axis](std::size_t a, std::size_t b) {
                             return shapes_[a]->getBoundingSphere().center[axis] <
                                    shapes_[b]->getBoundingSphere().center[axis];
                         });
        node.left = buildNode(begin, mid);
        node.right = buildNode(mid, end);
    } else {
        node.begin = begin;
        node.end = end;
    }

    const int index = static_cast<int>(nodes_.size());
    nodes_.push_back(node);
    return index;
}

float MultiUnionDistanceFunction::distance(const glm::vec3& p) const {
    float best = std::numeric_limits<float>::infinity();
    for (std::size_t i : unbounded_) {
        best = glm::min(best, shapes_[i]->distance(p));
    }
    if (root_ < 0) return best;

    std::array<int, kTraversalStack> stack;
    int count = 0;
    stack[count++] = root_;
    while (count > 0) {
        const Node& node = nodes_[static_cast<std::size_t>(stack[--count])];
        if (boxDistance(p, node.min, node.max) >= best) continue;
        if (node.left < 0) {
            for (std::size_t i = node.begin; i < node.end; ++i) {
                best = glm::min(best, shapes_[order_[i]]->distance(p));
            }
        } else {
            assert(count + 2 <= static_cast<int>(kTraversalStack));
            stack[count++] = node.left;
            stack[count++] = node.right;
        }
    }
    return best;
}

ContainmentType MultiUnionDistanceFunction::check(const BoundingCube& cube) const {
    // An infinite operand crosses any cube: it never proves disjoint and it
    // never fills a cube on its own.
    bool intersects = !unbounded_.empty();
    if (root_ >= 0) {
        std::array<int, kTraversalStack> stack;
        int count = 0;
        stack[count++] = root_;
        while (count > 0) {
            const Node& node = nodes_[static_cast<std::size_t>(stack[--count])];
            if (!boxIntersects(node.min, node.max, cube)) continue;
            if (node.left < 0) {
                for (std::size_t i = node.begin; i < node.end; ++i) {
                    switch (shapes_[order_[i]]->check(cube)) {
                    case ContainmentType::Contains:
                        return ContainmentType::Contains;
                    case ContainmentType::Intersects:
                        intersects = true;
                        break;
                    case ContainmentType::Disjoint:
                        break;
                    }
                }
            } else {
                assert(count + 2 <= static_cast<int>(kTraversalStack));
                stack[count++] = node.left;
                stack[count++] = node.right;
            }
        }
    }
    for (std::size_t i : unbounded_) {
        if (shapes_[i]->check(cube) == ContainmentType::Contains) {
            return ContainmentType::Contains;
        }
    }
    return intersects ? ContainmentType::Intersects : ContainmentType::Disjoint;
}

bool MultiUnionDistanceFunction::isContained(const BoundingCube& cube) const {
    // An infinite operand never fits a finite cube.
    if (!unbounded_.empty()) return false;
    if (root_ < 0) return true;

    std::array<int, kTraversalStack> stack;
    int count = 0;
    stack[count++] = root_;
    while (count > 0) {
        const Node& node = nodes_[static_cast<std::size_t>(stack[--count])];
        // Every operand's bounds are inside this box, so the whole subtree
        // already fits and does not need to be visited.
        if (boxContains(node.min, node.max, cube)) continue;
        if (node.left < 0) {
            for (std::size_t i = node.begin; i < node.end; ++i) {
                if (!shapes_[order_[i]]->isContained(cube)) return false;
            }
        } else {
            assert(count + 2 <= static_cast<int>(kTraversalStack));
            stack[count++] = node.left;
            stack[count++] = node.right;
        }
    }
    return true;
}

bool MultiUnionDistanceFunction::isInfinite() const {
    return !unbounded_.empty();
}

glm::vec3 MultiUnionDistanceFunction::getCenter() const {
    return m_center;
}

BoundingSphere MultiUnionDistanceFunction::getSphere(const Transformation& model,
                                                     float bias) const {
    (void)model;
    return BoundingSphere(m_sphere.center, m_sphere.radius + bias);
}
