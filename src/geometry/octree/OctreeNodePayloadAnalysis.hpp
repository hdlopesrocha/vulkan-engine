#pragma once

#include "src/geometry/octree/OctreeNodePayloadAnalysisResult.hpp"

class Octree;

// Traverses an octree read-only and measures shared-payload opportunities:
// full node payload (SDF + material), SDF lattice only, and material only.
class OctreeNodePayloadAnalysis {
public:
    static OctreeNodePayloadAnalysisResult analyze(const Octree& tree);
};
