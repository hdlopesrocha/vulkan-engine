#pragma once
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include <glm/glm.hpp>
#include "src/core/math/geometry/Transformation.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"

class BoxDistanceFunction : public SignedDistanceFunction {
public:
    BoxDistanceFunction(const Transformation &model, float bias);
    virtual ~BoxDistanceFunction() = default;
    float distance(const glm::vec3 &p) const override;
    BoundingSphere getSphere(const Transformation &model, float bias) const override;

    // Tight box support tests. The inherited sphere implementation uses the
    // diagonal radius |scale|, which makes Octree::expand() grow a finite map
    // clip far past the map box (for example an 8,192 m Open World root to
    // 32,768 m). check() classifies a fully enclosed cell as Contains and uses
    // the conservative world AABB only for the Disjoint/Intersects split;
    // isContained() tests all eight oriented box corners against the cube.
    ContainmentType check(const BoundingCube &cube) const override;
    bool isContained(const BoundingCube &cube) const override;

    // Axis-aligned box distance in the primitive's local space. Shared with
    // HeightMapDistanceFunction / OctreeDifferenceFunction, which clamp their
    // fields with the same box.
    static float boxDistance(const glm::vec3 &p, const glm::vec3 &len);

private:
    // Conservative world-space AABB of the oriented box (exact for unrotated
    // models), used for disjoint culling without the diagonal sphere slack.
    BoundingBox m_bounds;
};
