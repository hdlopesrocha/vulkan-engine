#pragma once
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/geometry/octree/Octree.hpp"

// Outer finite volume (box or sphere) minus an existing octree field:
//   distance(p) = max(volume(p), -(treeSdf(p) + bias))
// The volume and the octree are referenced, not owned.
//
// The box constructor keeps the legacy model transform; the sphere overload
// defines a world-space sphere and therefore takes no model.
class OctreeDifferenceFunction : public SignedDistanceFunction {
public:
    OctreeDifferenceFunction(Octree * tree_, const BoundingBox &box_, float bias_,
                             const Transformation &model = Transformation());
    OctreeDifferenceFunction(Octree * tree_, const BoundingSphere &sphere_, float bias_);
    float distance(const glm::vec3 &p) const override;
    glm::vec3 getCenter() const override;
    BoundingBox getBox(float bias) const;
    BoundingSphere getSphere(const Transformation &model, float bias) const override;
    ContainmentType check(const BoundingCube &cube) const override;
    bool isContained(const BoundingCube &cube) const override;

    Octree * tree;
    float bias;

private:
    bool sphereVolume_ = false;
    BoundingBox clipBox_{};
    BoundingSphere clipSphere_{};
    // Conservative bounds already expanded by `bias`.
    BoundingBox m_box;
    BoundingSphere m_bound;
};
