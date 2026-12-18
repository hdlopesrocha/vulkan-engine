#include "src/geometry/octree/topology/OctreeTopologyTypes.hpp"

// The topology types are plain data. The GPU pass writes Cartesian vertices
// directly into the renderer's packed pools; there is no host-side triangle
// stream to define here.
