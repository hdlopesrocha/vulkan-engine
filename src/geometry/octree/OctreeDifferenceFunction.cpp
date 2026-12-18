#include "src/geometry/octree/OctreeDifferenceFunction.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"

namespace {

// Conservative sphere over an axis-aligned box, expanded by `bias`.
BoundingSphere boxBound(const BoundingBox &box, float bias) {
    return BoundingSphere(box.getCenter(), glm::length(box.getLength()) * 0.5f + bias);
}

} // namespace

OctreeDifferenceFunction::OctreeDifferenceFunction(Octree * tree_, const BoundingBox &box_, float bias_, const Transformation &model)
    : SignedDistanceFunction(box_.getCenter(), model), tree(tree_), bias(bias_)
    , clipBox_(box_), m_box(getBox(bias_)) {
    m_bound = boxBound(box_, bias_);
    // Composition wrappers (IntersectedDistanceFunction, brush effects) read
    // this instead of calling check()/isContained().
    m_sphere = m_bound;
}

OctreeDifferenceFunction::OctreeDifferenceFunction(Octree * tree_, const BoundingSphere &sphere_, float bias_)
    : SignedDistanceFunction(sphere_.center, Transformation()), tree(tree_), bias(bias_)
    , sphereVolume_(true), clipSphere_(sphere_), m_box(BoundingBox(clipSphere_))
    , m_bound(clipSphere_.center, clipSphere_.radius + bias_) {
    m_box = BoundingBox(m_box.getMin() - glm::vec3(bias_),
                        m_box.getMax() + glm::vec3(bias_));
    m_sphere = m_bound;
}

float OctreeDifferenceFunction::distance(const glm::vec3 &p) const {
    const float outer = sphereVolume_
        ? glm::length(p - clipSphere_.center) - clipSphere_.radius
        : BoxDistanceFunction::boxDistance(p - clipBox_.getCenter() + m_model.translate,
                                           clipBox_.getLength() * 0.5f);
    return glm::max(
        outer,
        -(tree->getSdfAt(p)+bias)
    );
}

glm::vec3 OctreeDifferenceFunction::getCenter() const {
    return m_center;
}

BoundingBox OctreeDifferenceFunction::getBox(float bias_) const {
    if (sphereVolume_) {
        const BoundingBox bounds(clipSphere_);
        return BoundingBox(bounds.getMin()-glm::vec3(bias_),
                           bounds.getMax()+glm::vec3(bias_));
    }
    return BoundingBox(clipBox_.getMin()-glm::vec3(bias_), clipBox_.getMax()+glm::vec3(bias_));
}

BoundingSphere OctreeDifferenceFunction::getSphere(const Transformation &model, float bias_) const {
    (void)model;
    return BoundingSphere(m_bound.center, m_bound.radius + bias_);
}

ContainmentType OctreeDifferenceFunction::check(const BoundingCube &cube) const {
    if (sphereVolume_) return m_bound.test(cube);
    return m_box.test(cube);
}

bool OctreeDifferenceFunction::isContained(const BoundingCube &cube) const {
    // The expanded AABB is tight for boxes and conservative (a superset of the
    // sphere) for spheres, so one test covers both volumes.
    return cube.contains(m_box);
}
