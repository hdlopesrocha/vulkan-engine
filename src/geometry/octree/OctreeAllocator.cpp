#include "src/geometry/octree/OctreeAllocator.hpp"
#include "src/geometry/octree/Allocator.hpp"
#include "src/core/memory/MemoryBudgetController.hpp"

OctreeNode * OctreeAllocator::allocate(){
    // The allocator constructs the node directly with its owning pool bound;
    // callers initialize geometry/material state through init().
    return nodeAllocator.emplace(&payloadPool_);
}

OctreeAllocator::OctreeAllocator() : nodeAllocator(1024), childAllocator(1024) {}

OctreeAllocator::~OctreeAllocator() = default;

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
    // deallocate() validates the live slot and runs ~OctreeNode exactly once;
    // the destructor releases the node's payload reference.
    if (node) nodeAllocator.deallocate(node);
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

std::size_t OctreeAllocator::reclaimEmptySlabs() {
    // Each allocator has its own lock; node/child reclamation never touches a
    // slab with live objects. Payload slabs are reclaimed after their entries
    // are removed from all shard buckets.
    std::size_t reclaimed = nodeAllocator.reclaimEmptySlabs();
    reclaimed += childAllocator.reclaimEmptySlabs();
    reclaimed += payloadPool_.reclaimEmptySlabs();
    return reclaimed;
}

OctreeMemoryStats OctreeAllocator::memoryStats() const {
    OctreeMemoryStats stats;
    const AllocatorStats node = nodeAllocator.stats();
    const AllocatorStats child = childAllocator.stats();
    stats.nodeLive = node.liveSlots;
    stats.nodeCapacity = node.capacitySlots;
    stats.nodeBlocks = node.activeSlabs;
    stats.nodeEmptySlabs = node.emptySlabs;
    stats.nodeReclaimedSlabs = node.reclaimedSlabs;
    stats.nodeReservedBytes = node.reservedBytes;
    stats.nodeLiveBytes = node.liveBytes;
    stats.nodeReclaimedBytes = node.bytesReclaimed;
    stats.childLive = child.liveSlots;
    stats.childCapacity = child.capacitySlots;
    stats.childBlocks = child.activeSlabs;
    stats.childEmptySlabs = child.emptySlabs;
    stats.childReclaimedSlabs = child.reclaimedSlabs;
    stats.childReservedBytes = child.reservedBytes;
    stats.childLiveBytes = child.liveBytes;
    stats.childReclaimedBytes = child.bytesReclaimed;
    const OctreeNodePayloadPoolStats payload = payloadPool_.stats();
    stats.payloadUnique = payload.uniquePayloads;
    stats.payloadLiveReferences = payload.liveReferences;
    stats.payloadSlots = payload.liveSlots;
    stats.payloadCapacitySlots = payload.capacitySlots;
    stats.payloadSharedBytesSaved = payload.sharedBytesSaved;
    stats.payloadActiveSlabs = payload.activeSlabs;
    stats.payloadEmptySlabs = payload.emptySlabs;
    stats.payloadReclaimedSlabs = payload.reclaimedSlabs;
    stats.payloadReservedBytes = payload.reservedBytes;
    stats.payloadUsedBytes = payload.usedBytes;
    stats.payloadReclaimedBytes = payload.bytesReclaimed;
    stats.activeSlabs = node.activeSlabs + child.activeSlabs +
                        payload.activeSlabs;
    stats.emptySlabs = node.emptySlabs + child.emptySlabs + payload.emptySlabs;
    stats.reclaimedSlabs = node.reclaimedSlabs + child.reclaimedSlabs +
                           payload.reclaimedSlabs;
    stats.reservedBytes = stats.nodeReservedBytes +
                          stats.childReservedBytes +
                          stats.payloadReservedBytes;
    stats.bytesReclaimed = stats.nodeReclaimedBytes +
                           stats.childReclaimedBytes +
                           stats.payloadReclaimedBytes;
    stats.usedBytes = stats.nodeLiveBytes + stats.childLiveBytes +
                      stats.payloadUsedBytes;
    stats.liveBytes = stats.usedBytes;
    stats.budgetDeniedCount = node.budgetDeniedCount +
                              child.budgetDeniedCount + payload.budgetDeniedCount;
    stats.allocationFailureCount = node.allocationFailureCount +
                                   child.allocationFailureCount +
                                   payload.allocationFailureCount;
    return stats;
}
