#include "src/geometry/octree/OctreeNodePayload.hpp"

OctreeNodePayload::OctreeNodePayload(const OctreeNodePayload& other)
    : references(1), brushIndex(other.brushIndex),
      textureType(other.textureType), data(other.data), hsv(other.hsv) {
    for (int i = 0; i < 8; ++i) sdf[i] = other.sdf[i];
}

OctreeNodePayload& OctreeNodePayload::operator=(const OctreeNodePayload& other) {
    if (this == &other) return *this;
    brushIndex = other.brushIndex;
    textureType = other.textureType;
    data = other.data;
    hsv = other.hsv;
    for (int i = 0; i < 8; ++i) sdf[i] = other.sdf[i];
    return *this;
}
