#pragma once

#include "src/core/types/SpaceType.hpp"
#include "src/core/types/BrushMode.hpp"
#include "src/core/math/Math.hpp"
#include "src/geometry/sdf/core/SDF.hpp"
#include <glm/glm.hpp>
class OctreeNode;

struct NodeOperationResult {
    OctreeNode * node;
    SpaceType shapeType;
    SpaceType resultType;
    float resultSDF[8] = {INFINITY,INFINITY,INFINITY,INFINITY,INFINITY,INFINITY,INFINITY,INFINITY};
    float shapeSDF[8] = {INFINITY,INFINITY,INFINITY,INFINITY,INFINITY,INFINITY,INFINITY,INFINITY};
    int brushIndex;
    glm::vec3 brushHsv;
    // Per-vertex mapping state painted alongside brushIndex/brushHsv (see
    // TextureCoordPainter::textureType / paintUV).
    int textureType = 0;
    glm::vec2 data = glm::vec2(0.0f, 0.0f);

    uint8_t selectedLod;
    uint8_t selectedChunkLod;
    // Memory-admission bookkeeping: true when this call created a new node
    // (so an aborted parent can recycle it) or stopped due to failure.
    bool nodeCreated = false;
    bool allocationFailed = false;
    bool refinementReduced = false;
    NodeOperationResult();
};