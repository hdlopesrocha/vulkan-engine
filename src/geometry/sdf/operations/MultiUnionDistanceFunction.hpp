#pragma once

#include <cstddef>
#include <vector>

#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"

// Hard union of any number of signed distance fields:
//   distance(p) = min(shape_0.distance(p), ..., shape_n.distance(p)).
//
// This is one genuine N-input union, not a chain of binary wrappers: the
// operands are collected once and referenced, so a caller that stamps a whole
// procedural tree performs a single Octree::apply with no intermediate SDF
// geometry. It preserves the hard-union semantics of AddSignedDistanceOperation,
// so it adds no spatial extent of its own.
//
// The operands are referenced, not owned: the caller must keep them alive for
// the lifetime of this wrapper (the tree path keeps them in TreeGeometry and
// applies synchronously).
//
// A flat bounding-volume hierarchy over the operand bounds keeps distance()
// and check() proportional to the shapes near the query instead of all N.
// It is an acceleration structure over the same operands, not an intermediate
// SDF representation, and it is immutable after construction, so concurrent
// octree workers can query it.
//
// Value exactness: the BVH prunes with the signed distance to each node's AABB
// (a lower bound for a shape contained in that AABB). distance() is therefore
// exactly min() for operands whose reported value is no smaller than that box
// distance -- exact primitives, and the tree's uniform-scale capsules. A
// deliberately under-reporting field (for example a capsule with a strongly
// non-uniform model scale) can be pruned too early and report a less negative
// distance, but its sign/occupancy stays exact. The tree path uses uniform
// scale, so it takes the exact branch.
//
// The result contains every operand, so its centre and conservative bounding
// sphere enclose them, bounds() is the single AABB around all of them, and it
// is infinite when any operand is infinite. An infinite operand contributes
// no finite extent: bounds() then covers the finite operands only.
class MultiUnionDistanceFunction : public SignedDistanceFunction {
public:
    // Copies the operand pointers (not the shapes) and builds the BVH and AABB.
    explicit MultiUnionDistanceFunction(
        std::vector<const SignedDistanceFunction*> shapes);

    float distance(const glm::vec3& p) const override;
    ContainmentType check(const BoundingCube& cube) const override;
    bool isContained(const BoundingCube& cube) const override;
    bool isInfinite() const override;
    glm::vec3 getCenter() const override;
    BoundingSphere getSphere(const Transformation& model, float bias) const override;

    // The one axis-aligned box enclosing every finite operand. A hard union
    // adds no blend extent; a future smooth-union variant must widen this box
    // by its blend radius.
    const BoundingBox& bounds() const { return bounds_; }
    std::size_t shapeCount() const { return shapes_.size(); }

private:
    struct Node {
        glm::vec3 min{0.0f};
        glm::vec3 max{0.0f};
        // Internal nodes store child indices; leaves keep a [begin, end) range
        // into order_.
        int left = -1;
        int right = -1;
        std::size_t begin = 0;
        std::size_t end = 0;
    };

    // Returns the node index; children are appended before their parent so a
    // node's indices never move while the tree is built.
    int buildNode(std::size_t begin, std::size_t end);

    std::vector<const SignedDistanceFunction*> shapes_;
    // Finite operand indices in BVH leaf order.
    std::vector<std::size_t> order_;
    std::vector<Node> nodes_;
    // Operands without a finite bound (infinite fields): always evaluated and
    // treated as Intersects by check().
    std::vector<std::size_t> unbounded_;
    BoundingBox bounds_;
    int root_ = -1;
};
