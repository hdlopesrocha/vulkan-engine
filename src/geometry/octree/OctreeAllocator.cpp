#include "src/geometry/octree/OctreeAllocator.hpp"
#include "src/geometry/octree/Allocator.hpp"

OctreeNode * OctreeAllocator::allocate(){
    OctreeNode * result = nodeAllocator.allocate();
    result->bindPayloadPool(&payloadPool_);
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
    if (node) node->releasePayload();
    nodeAllocator.deallocate(node);
    return NULL;
}

uint OctreeAllocator::getIndex(OctreeNode * node){
    return nodeAllocator.getIndex(node);
}

void OctreeAllocator::reset() {
    childAllocator.reset();
    nodeAllocator.reset();
    payloadPool_.reset();
}
