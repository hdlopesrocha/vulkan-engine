#include "src/geometry/sdf/primitives/StarTetrahedronDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/RegularPolyhedronMeshes.hpp"

StarTetrahedronDistanceFunction::StarTetrahedronDistanceFunction(
    const Transformation &model, float bias, float spikeHeight)
    : StarPolyhedronDistanceFunction(model, bias,
                                     RegularPolyhedronMeshes::tetrahedron(),
                                     spikeHeight) {}
