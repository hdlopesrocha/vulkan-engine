#include "src/geometry/sdf/composition/CompositeBrushSdf.hpp"

CompositeBrushSdf::CompositeBrushSdf(const CompositeBrush& brush, SvgShapeLoader loader)
    : evaluator_(brush, loader) {
    m_center = evaluator_.bounds().center;
    m_sphere = evaluator_.bounds();
}

float CompositeBrushSdf::distance(const glm::vec3& p) const {
    return evaluator_.evaluate(p);
}

BoundingSphere CompositeBrushSdf::getSphere(const Transformation&, float bias) const {
    BoundingSphere sphere = evaluator_.bounds();
    sphere.radius += bias;
    return sphere;
}
