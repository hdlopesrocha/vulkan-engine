#include "src/geometry/sdf/primitives/StarDodecahedronDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/RegularPolyhedronMeshes.hpp"

StarDodecahedronDistanceFunction::StarDodecahedronDistanceFunction(
    const Transformation &model, float bias, float spikeHeight)
    : StarPolyhedronDistanceFunction(model, bias,
                                     RegularPolyhedronMeshes::dodecahedron(),
                                     spikeHeight) {}
