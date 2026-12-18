#include "src/geometry/sdf/primitives/DodecahedronDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/RegularPolyhedronMeshes.hpp"

DodecahedronDistanceFunction::DodecahedronDistanceFunction(const Transformation &model, float bias)
    : ConvexPolyhedronDistanceFunction(model, bias, RegularPolyhedronMeshes::dodecahedron()) {}
