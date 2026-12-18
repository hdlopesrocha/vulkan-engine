#include "src/geometry/sdf/primitives/StarHexahedronDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/RegularPolyhedronMeshes.hpp"

StarHexahedronDistanceFunction::StarHexahedronDistanceFunction(
    const Transformation &model, float bias, float spikeHeight)
    : StarPolyhedronDistanceFunction(model, bias,
                                     RegularPolyhedronMeshes::hexahedron(),
                                     spikeHeight) {}
