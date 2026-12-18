#include "src/geometry/sdf/primitives/IcosahedronDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/RegularPolyhedronMeshes.hpp"

IcosahedronDistanceFunction::IcosahedronDistanceFunction(const Transformation &model, float bias)
    : ConvexPolyhedronDistanceFunction(model, bias, RegularPolyhedronMeshes::icosahedron()) {}
