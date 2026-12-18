#include "src/geometry/sdf/primitives/RevolvedVesicaDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/Vesica2DDistanceFunction.hpp"

#include <memory>

RevolvedVesicaDistanceFunction::RevolvedVesicaDistanceFunction(
    float radius, float offset, const Transformation &model, float bias,
    const glm::vec3 &axis)
    : RevolveDistanceFunction(
          std::make_shared<Vesica2DDistanceFunction>(radius, offset),
          model, bias, axis) {}
