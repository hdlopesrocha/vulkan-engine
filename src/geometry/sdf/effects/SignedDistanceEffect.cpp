#include "src/geometry/sdf/effects/SignedDistanceEffect.hpp"

SignedDistanceEffect::SignedDistanceEffect(SignedDistanceFunction &function_, const Transformation &model, float bias)
: SignedDistanceFunction(model), function(function_) {
    m_center = function_.getCenter();
    sphere = function.getSphere(model, bias);
}

SignedDistanceEffect::~SignedDistanceEffect() = default;

ContainmentType SignedDistanceEffect::check(const BoundingCube &cube) const {
    return sphere.test(cube);
}

bool SignedDistanceEffect::isContained(const BoundingCube &cube) const {
    return cube.contains(sphere);
}

glm::vec3 SignedDistanceEffect::getCenter() const {
    return m_center;
}
