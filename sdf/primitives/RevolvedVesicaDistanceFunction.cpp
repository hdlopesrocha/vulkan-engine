#include "RevolvedVesicaDistanceFunction.hpp"
#include "Vesica2DDistanceFunction.hpp"

#include <memory>

RevolvedVesicaDistanceFunction::RevolvedVesicaDistanceFunction(
    float radius, float offset, const Transformation &model, float bias,
    const glm::vec3 &axis)
    : RevolveDistanceFunction(
          std::make_shared<Vesica2DDistanceFunction>(radius, offset),
          model, bias, axis) {}
