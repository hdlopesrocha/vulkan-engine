#pragma once
#include "src/geometry/octree/Allocator.hpp"
#include "src/geometry/octree/OctreeNode.hpp"
#include "src/geometry/octree/ChildBlock.hpp"
#include "src/geometry/octree/OctreeNodePayloadPool.hpp"
#include "src/geometry/octree/OctreeMemoryStats.hpp"

class MemoryBudgetController;

class OctreeAllocator {
public:
    Allocator<OctreeNode> nodeAllocator;
    Allocator<ChildBlock> childAllocator;

    OctreeAllocator();

    void setMemoryBudgetController(MemoryBudgetController* controller);
    void setMemoryRegion(MemoryRegionId region);
    MemoryBudgetController* memoryBudgetController() const {
        return memoryBudgetController_;
    }

    OctreeNode * allocate();
    void get(OctreeNode * nodes[8], uint indices[8]);
    OctreeNode * get(uint index);
    OctreeNode * deallocate(OctreeNode * node);
    uint getIndex(OctreeNode * node);

    void reset();
    OctreeNodePayloadPoolStats payloadPoolStats() const {
        return payloadPool_.stats();
    }
    OctreeMemoryStats memoryStats() const;
    std::size_t freeNodeSlots() const {
        return nodeAllocator.freeSlots();
    }
    std::size_t freeChildSlots() const {
        return childAllocator.freeSlots();
    }

private:
    OctreeNodePayloadPool payloadPool_;
    MemoryBudgetController* memoryBudgetController_ = nullptr;
    MemoryRegionId memoryRegion_ = kMemoryRegionGlobal;
};
