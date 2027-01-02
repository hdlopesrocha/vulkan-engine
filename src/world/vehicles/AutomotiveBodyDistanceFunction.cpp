#include "src/world/vehicles/AutomotiveBodyDistanceFunction.hpp"

AutomotiveBodyDistanceFunction::AutomotiveBodyDistanceFunction(
    std::shared_ptr<const AutomotiveBodyModel> model,
    AutomotiveBodyRegion region, const glm::vec3& origin, float bias)
    : model_(std::move(model)), region_(region), origin_(origin) {
    if (!model_ || !model_->valid()) {
        finiteRegion_ = false;
        m_center = glm::vec3(0.0f);
        m_sphere = BoundingSphere(m_center, 1.0e-3f);
        return;
    }
    const AutomotiveBodyModel::RegionBounds bounds =
        model_->regionBounds(region_);
    finiteRegion_ = bounds.radius > 0.005f;
    m_center = bounds.center - origin_;
    m_sphere = BoundingSphere(m_center, bounds.radius + bias);
}

float AutomotiveBodyDistanceFunction::distance(const glm::vec3& p) const {
    if (!model_ || !finiteRegion_) return 1.0e3f;
    return model_->regionDistance(region_, p + origin_);
}

BoundingSphere AutomotiveBodyDistanceFunction::getSphere(
    const Transformation&, float bias) const {
    if (!finiteRegion_) return BoundingSphere(m_center, 1.0e-3f);
    return BoundingSphere(m_center, m_sphere.radius + bias);
}

bool AutomotiveBodyDistanceFunction::isFiniteRegion() const {
    return finiteRegion_;
}
