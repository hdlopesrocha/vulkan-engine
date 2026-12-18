#pragma once

#include "src/geometry/sdf/operations/RevolveDistanceFunction.hpp"

// Vesica piscis profile (radius/offset in normalized units) revolved 360
// degrees around the model's local axis (default Y, override with `axis`).
// Profile coordinates are x = radial distance and y = axial height; the
// wrapper model maps them to world units with scale.x as the radial extent
// and scale.y as the axial extent.
class RevolvedVesicaDistanceFunction : public RevolveDistanceFunction {
public:
    RevolvedVesicaDistanceFunction(
        float radius = 1.0f, float offset = 0.5f,
        const Transformation &model = Transformation(), float bias = 0.0f,
        const glm::vec3 &axis = glm::vec3(0.0f, 1.0f, 0.0f));
    ~RevolvedVesicaDistanceFunction() override = default;
};
