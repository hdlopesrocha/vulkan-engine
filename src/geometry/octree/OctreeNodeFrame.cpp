#include "src/geometry/octree/OctreeNodeFrame.hpp"
#include <cstring>
#include <cmath>
#include "src/geometry/sdf/core/SDF.hpp"


OctreeNodeFrame::OctreeNodeFrame(const OctreeNodeFrame &t)
    : node(t.node), iteratedNode(t.iteratedNode), cube(t.cube), type(t.type), level(t.level), brushIndex(t.brushIndex), hsv(t.hsv), chunkCube(t.chunkCube)
{
    std::memcpy(this->sdf, t.sdf, sizeof(this->sdf));
}

OctreeNodeFrame::OctreeNodeFrame(OctreeNode* node_, OctreeNode* iteratedNode_, const BoundingCube &cube_, SpaceType type_, uint level_, const float * sdf_, int brushIndex_, const BoundingCube &chunkCube_)
    : node(node_), iteratedNode(iteratedNode_), cube(cube_), type(type_), level(level_), brushIndex(brushIndex_), hsv(0.0f, 0.5f, 0.5f), chunkCube(chunkCube_)
{
    if (sdf_) std::memcpy(this->sdf, sdf_, sizeof(this->sdf)); else for(int i=0;i<8;++i) this->sdf[i]=INFINITY;
}
