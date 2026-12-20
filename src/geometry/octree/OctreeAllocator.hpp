#pragma once
#include "src/geometry/octree/Allocator.hpp"
#include "src/geometry/octree/OctreeNode.hpp"
#include "src/geometry/octree/ChildBlock.hpp"
#include "src/geometry/octree/OctreeNodePayloadPool.hpp"

class OctreeAllocator {
public:
    Allocator<OctreeNode> nodeAllocator;
    Allocator<ChildBlock> childAllocator;

    OctreeAllocator();

    OctreeNode * allocate();
    void get(OctreeNode * nodes[8], uint indices[8]);
    OctreeNode * get(uint index);
    OctreeNode * deallocate(OctreeNode * node);
    uint getIndex(OctreeNode * node);

    void reset();
    OctreeNodePayloadPoolStats payloadPoolStats() const {
        return payloadPool_.stats();
    }

private:
    OctreeNodePayloadPool payloadPool_;
};
