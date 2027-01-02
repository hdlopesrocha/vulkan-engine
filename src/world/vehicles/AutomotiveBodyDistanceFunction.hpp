#pragma once

#include <memory>

#include <glm/glm.hpp>

#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/world/vehicles/AutomotiveBodyDesign.hpp"
#include "src/world/vehicles/AutomotiveBodyModel.hpp"
#include "src/world/vehicles/AutomotiveBodyRegion.hpp"

// SignedDistanceFunction adapter around AutomotiveBodyModel. `origin` is the
// component/vehicle-local translation that the compiled field's parent
// transform uses; evaluating p + origin keeps the analytic design in vehicle
// coordinates while component transforms (e.g. openable panels) stay valid.
class AutomotiveBodyDistanceFunction : public SignedDistanceFunction {
public:
    AutomotiveBodyDistanceFunction(std::shared_ptr<const AutomotiveBodyModel> model,
                                   AutomotiveBodyRegion region,
                                   const glm::vec3& origin, float bias);
    float distance(const glm::vec3& p) const override;
    BoundingSphere getSphere(const Transformation& model, float bias) const override;
    bool isFiniteRegion() const;
    AutomotiveBodyRegion region() const { return region_; }
    const AutomotiveBodyModel& bodyModel() const { return *model_; }

private:
    std::shared_ptr<const AutomotiveBodyModel> model_;
    AutomotiveBodyRegion region_ = AutomotiveBodyRegion::Shell;
    glm::vec3 origin_{0.0f};
    bool finiteRegion_ = true;
};
