#include "src/geometry/sdf/primitives/StarIcosahedronDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/RegularPolyhedronMeshes.hpp"

StarIcosahedronDistanceFunction::StarIcosahedronDistanceFunction(
    const Transformation &model, float bias, float spikeHeight)
    : StarPolyhedronDistanceFunction(model, bias,
                                     RegularPolyhedronMeshes::icosahedron(),
                                     spikeHeight) {}
