#pragma once
#include "src/geometry/octree/Allocator.hpp"
#include "src/geometry/octree/OctreeNode.hpp"
#include "src/geometry/octree/ChildBlock.hpp"
#include "src/geometry/octree/OctreeNodePayloadPool.hpp"
#include "src/geometry/octree/OctreeMemoryStats.hpp"

class MemoryBudgetController;

class OctreeAllocator {
private:
    // Declared before the allocators so node destruction (payload release)
    // still has a live pool during allocator destruction.
    OctreeNodePayloadPool payloadPool_;
    MemoryBudgetController* memoryBudgetController_ = nullptr;
    MemoryRegionId memoryRegion_ = kMemoryRegionGlobal;

public:
    Allocator<OctreeNode> nodeAllocator;
    Allocator<ChildBlock> childAllocator;

    OctreeAllocator();
    ~OctreeAllocator();

    OctreeAllocator(const OctreeAllocator&) = delete;
    OctreeAllocator& operator=(const OctreeAllocator&) = delete;

    void setMemoryBudgetController(MemoryBudgetController* controller);
    void setMemoryRegion(MemoryRegionId region);
    MemoryBudgetController* memoryBudgetController() const {
        return memoryBudgetController_;
    }
    MemoryRegionId memoryRegion() const { return memoryRegion_; }

    OctreeNode * allocate();
    void get(OctreeNode * nodes[8], uint indices[8]);
    OctreeNode * get(uint index);
    OctreeNode * deallocate(OctreeNode * node);
    uint getIndex(OctreeNode * node);

    void reset();
    // Releases every fully empty node, child-block and payload slab. Returns
    // the number of slabs reclaimed; live slabs are never touched.
    std::size_t reclaimEmptySlabs();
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
};
