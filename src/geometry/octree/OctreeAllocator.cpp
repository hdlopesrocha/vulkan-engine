#include "src/geometry/octree/OctreeAllocator.hpp"
#include "src/geometry/octree/Allocator.hpp"


OctreeNode * OctreeAllocator::allocate(){
    OctreeNode * result = nodeAllocator.allocate();
    return result;
}

OctreeAllocator::OctreeAllocator() : nodeAllocator(1024), childAllocator(1024) {}

void OctreeAllocator::get(OctreeNode * nodes[8], uint indices[8]){
    nodeAllocator.getFromIndices(nodes, indices);
}

OctreeNode * OctreeAllocator::get(uint index){
    return nodeAllocator.getFromIndex(index);
}

OctreeNode * OctreeAllocator::deallocate(OctreeNode * node){
    nodeAllocator.deallocate(node);
    return NULL;
}

uint OctreeAllocator::getIndex(OctreeNode * node){
    return nodeAllocator.getIndex(node);
}
