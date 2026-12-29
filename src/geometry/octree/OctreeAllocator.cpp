#include "src/geometry/octree/OctreeAllocator.hpp"
#include "src/geometry/octree/Allocator.hpp"
#include "src/core/memory/MemoryBudgetController.hpp"

OctreeNode * OctreeAllocator::allocate(){
    OctreeNode * result = nodeAllocator.allocate();
    if (!result) return nullptr;
    result->bindPayloadPool(&payloadPool_);
    return result;
}

OctreeAllocator::OctreeAllocator() : nodeAllocator(1024), childAllocator(1024) {}

void OctreeAllocator::setMemoryBudgetController(
    MemoryBudgetController* controller) {
    memoryBudgetController_ = controller;
    nodeAllocator.setMemoryAccount(controller, MemoryCategory::AuthoritativeWorld,
                                   MemorySubsystem::Octree, memoryRegion_);
    childAllocator.setMemoryAccount(controller, MemoryCategory::AuthoritativeWorld,
                                    MemorySubsystem::Octree, memoryRegion_);
    payloadPool_.setMemoryAccount(controller, memoryRegion_);
}

void OctreeAllocator::setMemoryRegion(MemoryRegionId region) {
    memoryRegion_ = region;
    if (memoryBudgetController_) setMemoryBudgetController(memoryBudgetController_);
}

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

OctreeMemoryStats OctreeAllocator::memoryStats() const {
    OctreeMemoryStats stats;
    stats.nodeLive = nodeAllocator.liveSlots();
    stats.nodeCapacity = nodeAllocator.capacitySlots();
    stats.nodeBlocks = nodeAllocator.blockCount();
    stats.childLive = childAllocator.liveSlots();
    stats.childCapacity = childAllocator.capacitySlots();
    stats.childBlocks = childAllocator.blockCount();
    const OctreeNodePayloadPoolStats payload = payloadPool_.stats();
    stats.payloadUnique = payload.uniquePayloads;
    stats.payloadLiveReferences = payload.liveReferences;
    stats.payloadSlots = payload.liveSlots;
    stats.payloadCapacitySlots = payload.capacitySlots;
    stats.payloadSharedBytesSaved = payload.sharedBytesSaved;
    stats.reservedBytes =
        stats.nodeCapacity * sizeof(OctreeNode) +
        stats.childCapacity * sizeof(ChildBlock) + payload.reservedBytes;
    stats.usedBytes =
        stats.nodeLive * sizeof(OctreeNode) +
        stats.childLive * sizeof(ChildBlock) + payload.usedBytes;
    stats.budgetDeniedCount =
        nodeAllocator.budgetDeniedCount() +
        childAllocator.budgetDeniedCount() + payload.budgetDeniedCount;
    stats.allocationFailureCount =
        nodeAllocator.allocationFailureCount() +
        childAllocator.allocationFailureCount();
    return stats;
}
