#include "src/geometry/sdf/primitives/StarOctahedronDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/RegularPolyhedronMeshes.hpp"

StarOctahedronDistanceFunction::StarOctahedronDistanceFunction(
    const Transformation &model, float bias, float spikeHeight)
    : StarPolyhedronDistanceFunction(model, bias,
                                     RegularPolyhedronMeshes::octahedron(),
                                     spikeHeight) {}
