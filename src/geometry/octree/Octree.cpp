#include "src/core/math/geometry/Vertex.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/core/types/BrushIndex.hpp"
#include <array>
#include <atomic>
#include <future>
#include <memory>
#include <mutex>
#include <string>
#include "src/core/types/BrushMode.hpp"
#include "src/geometry/octree/NodeOperationResult.hpp"
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <iostream>
#include <optional>
#include <vector>
#include <cstdint>
#include <algorithm>
#include "src/geometry/octree/OctreeAllocator.hpp"
#include "src/geometry/octree/OctreeTransaction.hpp"
#include "src/geometry/octree/OctreeNode.hpp"
#include "src/geometry/octree/OctreeRefinementControl.hpp"
#include "src/core/memory/MemoryBudgetController.hpp"
#include "src/geometry/octree/OctreeNodeData.hpp"
#include "src/geometry/sdf/core/SDF.hpp"
#include "src/geometry/sdf/core/HeightFieldSurface.hpp"
#include "src/core/math/geometry/Ray.hpp"


//      6-----7
//     /|    /|
//    4z+---5 |
//    | 2y--+-3
//    |/    |/
//    0-----1x


// ── OctreeTransaction: exact bounded mutation journal ───────────────────────

OctreeTransaction::OctreeTransaction(Octree& tree) : tree_(tree) {}

OctreeTransaction::~OctreeTransaction() {
    if (active_.load(std::memory_order_acquire)) {
        std::string error;
        if (!rollback(&error)) {
            std::fprintf(stderr,
                         "[OctreeTransaction] destructor rollback failed: %s\n",
                         error.empty() ? "unknown error" : error.c_str());
        }
    }
}

bool OctreeTransaction::ownsLockForCurrentThread(const Octree& tree) const {
    return active_.load(std::memory_order_acquire) &&
           &tree == &tree_ &&
           ownerThread_ == std::this_thread::get_id();
}

static double transactionMs(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<double, std::milli>(
               std::chrono::steady_clock::now() - start)
        .count();
}

bool OctreeTransaction::begin(std::string* error) {
    if (error) error->clear();
    if (active_.load(std::memory_order_acquire)) {
        if (error) *error = "octree transaction is already active";
        return false;
    }
    if (tree_.allocator == nullptr) {
        if (error) *error = "octree has no allocator";
        return false;
    }
    // Reject nested begin on the same thread before attempting a blocking
    // shared_mutex lock (std::shared_mutex is non-recursive). Owner state is
    // read under transactionStateMutex, never from another transaction
    // object's lifetime.
    const std::thread::id currentThread = std::this_thread::get_id();
    {
        std::lock_guard<std::mutex> stateLock(tree_.transactionStateMutex_);
        if (tree_.activeTransaction_.load(std::memory_order_acquire) != nullptr &&
            tree_.activeTransactionOwner_ == currentThread) {
            if (error) *error =
                "nested octree transaction on the same tree is not supported";
            return false;
        }
    }
    const auto start = std::chrono::steady_clock::now();
    treeLock_ = std::unique_lock<std::shared_mutex>(tree_.treeMutex);
    {
        std::lock_guard<std::mutex> stateLock(tree_.transactionStateMutex_);
        // No other transaction can be active once we own the exclusive lock.
        if (tree_.activeTransaction_.load(std::memory_order_acquire) != nullptr) {
            treeLock_.unlock();
            if (error) *error = "another octree transaction is still active";
            return false;
        }
        ownerThread_ = currentThread;
        tree_.activeTransactionOwner_ = currentThread;
        tree_.activeTransaction_.store(this, std::memory_order_release);
    }
    savedRootMin_ = tree_.getMin();
    savedRootLength_ = tree_.getLengthX();
    savedRoot_ = tree_.root;
    savedStructureGeneration_ =
        tree_.structureGeneration_.load(std::memory_order_acquire);
    savedAllocatorActiveSlabs_ = tree_.allocator->memoryStats().activeSlabs;
    active_.store(true, std::memory_order_release);
    committed_.store(false, std::memory_order_release);
    rolledBack_.store(false, std::memory_order_release);
    rollbackSucceeded_.store(false, std::memory_order_release);
    structureChanged_.store(false, std::memory_order_release);
    beginMs_ = transactionMs(start);
    return true;
}

void OctreeTransaction::updateJournalBytesLocked() {
    const std::uint64_t bytes =
        static_cast<std::uint64_t>(nodeSnapshots_.size()) *
            (sizeof(NodeSnapshot) + sizeof(std::size_t) + 32u) +
        static_cast<std::uint64_t>(blockSnapshots_.size()) *
            (sizeof(BlockSnapshot) + sizeof(std::size_t) + 32u) +
        static_cast<std::uint64_t>(allocatedNodes_.size()) *
            (sizeof(AllocatedNode) + sizeof(std::size_t) + 32u) +
        static_cast<std::uint64_t>(allocatedBlocks_.size()) *
            (sizeof(AllocatedBlock) + sizeof(std::size_t) + 32u) +
        static_cast<std::uint64_t>(deferredNodes_.size()) *
            (sizeof(OctreeNode*) + sizeof(std::size_t) + 32u) +
        static_cast<std::uint64_t>(deferredBlocks_.size()) *
            (sizeof(ChildBlock*) + sizeof(std::size_t) + 32u) +
        static_cast<std::uint64_t>(changedCubes_.size()) *
            sizeof(BoundingCube);
    journalBytes_ = bytes;
    peakJournalBytes_ = std::max(peakJournalBytes_, journalBytes_);
}

void OctreeTransaction::releaseJournalResourcesLocked() {
    nodeSnapshots_.clear();
    nodeSnapshotIndex_.clear();
    blockSnapshots_.clear();
    blockSnapshotIndex_.clear();
    allocatedNodes_.clear();
    allocatedNodeIndex_.clear();
    allocatedBlocks_.clear();
    allocatedBlockIndex_.clear();
    deferredNodes_.clear();
    deferredNodeSet_.clear();
    deferredBlocks_.clear();
    deferredBlockSet_.clear();
    changedCubes_.clear();
}

OctreeTransaction::Stats OctreeTransaction::stats() const {
    std::lock_guard<std::recursive_mutex> lock(journalMutex_);
    Stats out;
    out.nodeSnapshots = nodeSnapshotCount_;
    out.blockSnapshots = blockSnapshotCount_;
    out.createdNodes = createdNodeCount_;
    out.createdBlocks = createdBlockCount_;
    out.deferredNodes = deferredNodeCount_;
    out.deferredBlocks = deferredBlockCount_;
    out.changedCubes = changedCubeCount_;
    out.journalEntries = nodeSnapshotCount_ + blockSnapshotCount_ +
                         createdNodeCount_ + createdBlockCount_ +
                         deferredNodeCount_ + deferredBlockCount_;
    out.journalBytes = journalBytes_;
    out.peakJournalBytes = peakJournalBytes_;
    out.beginMs = beginMs_;
    out.finishMs = finishMs_;
    out.rollbackSucceeded = rollbackSucceeded_.load(std::memory_order_acquire);
    return out;
}

void OctreeTransaction::captureNodeForMutation(OctreeNode* node) {
    if (!active_.load(std::memory_order_acquire) || node == nullptr) return;
    std::lock_guard<std::recursive_mutex> lock(journalMutex_);
    if (allocatedNodeIndex_.find(node) != allocatedNodeIndex_.end()) return;
    if (nodeSnapshotIndex_.find(node) != nodeSnapshotIndex_.end()) return;
    const std::size_t index = nodeSnapshots_.size();
    NodeSnapshot entry;
    entry.pointer = node;
    entry.saved = *node;
    nodeSnapshots_.push_back(entry);
    nodeSnapshotIndex_.emplace(node, index);
    ++nodeSnapshotCount_;
    updateJournalBytesLocked();
}

void OctreeTransaction::captureBlockForMutation(ChildBlock* block) {
    if (!active_.load(std::memory_order_acquire) || block == nullptr) return;
    std::lock_guard<std::recursive_mutex> lock(journalMutex_);
    if (allocatedBlockIndex_.find(block) != allocatedBlockIndex_.end()) return;
    if (blockSnapshotIndex_.find(block) != blockSnapshotIndex_.end()) return;
    const std::size_t index = blockSnapshots_.size();
    BlockSnapshot entry;
    entry.pointer = block;
    entry.saved = *block;
    blockSnapshots_.push_back(entry);
    blockSnapshotIndex_.emplace(block, index);
    ++blockSnapshotCount_;
    updateJournalBytesLocked();
}

void OctreeTransaction::noteNodeAllocated(OctreeNode* node) {
    if (!active_.load(std::memory_order_acquire) || node == nullptr) return;
    std::lock_guard<std::recursive_mutex> lock(journalMutex_);
    auto it = allocatedNodeIndex_.find(node);
    if (it != allocatedNodeIndex_.end()) {
        allocatedNodes_[it->second].live = true;
        return;
    }
    const std::size_t index = allocatedNodes_.size();
    allocatedNodes_.push_back({node, true});
    allocatedNodeIndex_.emplace(node, index);
    ++createdNodeCount_;
    updateJournalBytesLocked();
}

void OctreeTransaction::noteBlockAllocated(ChildBlock* block) {
    if (!active_.load(std::memory_order_acquire) || block == nullptr) return;
    std::lock_guard<std::recursive_mutex> lock(journalMutex_);
    auto it = allocatedBlockIndex_.find(block);
    if (it != allocatedBlockIndex_.end()) {
        allocatedBlocks_[it->second].live = true;
        return;
    }
    const std::size_t index = allocatedBlocks_.size();
    allocatedBlocks_.push_back({block, true});
    allocatedBlockIndex_.emplace(block, index);
    ++createdBlockCount_;
    updateJournalBytesLocked();
}

bool OctreeTransaction::isNodeCreated(const OctreeNode* node) const {
    std::lock_guard<std::recursive_mutex> lock(journalMutex_);
    return allocatedNodeIndex_.find(node) != allocatedNodeIndex_.end();
}

bool OctreeTransaction::isBlockCreated(const ChildBlock* block) const {
    std::lock_guard<std::recursive_mutex> lock(journalMutex_);
    return allocatedBlockIndex_.find(block) != allocatedBlockIndex_.end();
}

void OctreeTransaction::recordChangedCube(const BoundingCube& cube) {
    if (!active_.load(std::memory_order_acquire)) return;
    std::lock_guard<std::recursive_mutex> lock(journalMutex_);
    changedCubes_.push_back(cube);
    ++changedCubeCount_;
    structureChanged_.store(true, std::memory_order_release);
    updateJournalBytesLocked();
}

void OctreeTransaction::deferNodeDeletion(OctreeNode* node) {
    if (!active_.load(std::memory_order_acquire) || node == nullptr) return;
    std::lock_guard<std::recursive_mutex> lock(journalMutex_);
    if (!deferredNodeSet_.insert(node).second) return;
    deferredNodes_.push_back(node);
    ++deferredNodeCount_;
    updateJournalBytesLocked();
}

void OctreeTransaction::deferBlockDeletion(ChildBlock* block) {
    if (!active_.load(std::memory_order_acquire) || block == nullptr) return;
    std::lock_guard<std::recursive_mutex> lock(journalMutex_);
    if (!deferredBlockSet_.insert(block).second) return;
    deferredBlocks_.push_back(block);
    ++deferredBlockCount_;
    updateJournalBytesLocked();
}

void OctreeTransaction::destroyCreatedSubtree(OctreeNode* node) {
    if (!active_.load(std::memory_order_acquire) || node == nullptr) return;
    std::lock_guard<std::recursive_mutex> lock(journalMutex_);
    auto it = allocatedNodeIndex_.find(node);
    if (it == allocatedNodeIndex_.end()) return;
    const std::size_t nodeIndex = it->second;
    if (!allocatedNodes_[nodeIndex].live) return;
    ChildBlock* block = nullptr;
    if (node->blockId != UINT_MAX) {
        block = tree_.allocator->childAllocator.getFromIndex(node->blockId);
        if (block != nullptr && allocatedBlockIndex_.find(block) !=
                                   allocatedBlockIndex_.end()) {
            OctreeNode* children[8] = {nullptr, nullptr, nullptr, nullptr,
                                       nullptr, nullptr, nullptr, nullptr};
            tree_.allocator->get(children, block->children);
            for (int i = 0; i < 8; ++i) {
                if (children[i] == nullptr) continue;
                if (allocatedNodeIndex_.find(children[i]) !=
                    allocatedNodeIndex_.end()) {
                    // Recursive call locks the recursive mutex; destroy child
                    // first so its own block is released.
                    destroyCreatedSubtree(children[i]);
                } else {
                    // A created block can temporarily anchor a pre-existing
                    // subtree (for example an expanded old root). Detach it:
                    // rollback restores the old root pointer, commit frees it.
                    deferNodeDeletion(children[i]);
                }
            }
            const auto blockIt = allocatedBlockIndex_.find(block);
            if (blockIt != allocatedBlockIndex_.end()) {
                allocatedBlocks_[blockIt->second].live = false;
                allocatedBlockIndex_.erase(blockIt);
                tree_.allocator->childAllocator.deallocate(block);
            }
        }
    }
    allocatedNodes_[nodeIndex].live = false;
    allocatedNodeIndex_.erase(node);
    tree_.allocator->deallocate(node);
    updateJournalBytesLocked();
}

void OctreeTransaction::clearNodeChildren(OctreeNode* node) {
    if (!active_.load(std::memory_order_acquire) || node == nullptr) return;
    std::lock_guard<std::recursive_mutex> lock(journalMutex_);
    const auto nodeAlloc = allocatedNodeIndex_.find(node);
    const bool createdNode =
        nodeAlloc != allocatedNodeIndex_.end() &&
        allocatedNodes_[nodeAlloc->second].live;
    if (!createdNode) captureNodeForMutation(node);
    if (node->blockId == UINT_MAX) return;
    ChildBlock* block =
        tree_.allocator->childAllocator.getFromIndex(node->blockId);
    if (block == nullptr) {
        node->blockId = UINT_MAX;
        return;
    }
    const auto blockAlloc = allocatedBlockIndex_.find(block);
    if (blockAlloc != allocatedBlockIndex_.end() &&
        allocatedBlocks_[blockAlloc->second].live) {
        // A transaction-created block can contain transaction-created child
        // nodes; destroy those allocations. Pre-existing children (only
        // possible for an expanded old root) stay live for restored root
        // ownership and are intentionally not deallocated.
        OctreeNode* children[8] = {nullptr, nullptr, nullptr, nullptr,
                                   nullptr, nullptr, nullptr, nullptr};
        tree_.allocator->get(children, block->children);
        for (int i = 0; i < 8; ++i) {
            if (children[i] == nullptr) continue;
            if (allocatedNodeIndex_.find(children[i]) !=
                allocatedNodeIndex_.end()) {
                destroyCreatedSubtree(children[i]);
            } else {
                deferNodeDeletion(children[i]);
            }
        }
        allocatedBlocks_[blockAlloc->second].live = false;
        allocatedBlockIndex_.erase(blockAlloc);
        tree_.allocator->childAllocator.deallocate(block);
        node->blockId = UINT_MAX;
        updateJournalBytesLocked();
        return;
    }
    if (!createdNode) {
        captureBlockForMutation(block);
        deferBlockDeletion(block);
    }
    node->blockId = UINT_MAX;
}

bool OctreeTransaction::commit(std::string* error) {
    if (error) error->clear();
    if (!active_.load(std::memory_order_acquire)) {
        if (error) *error = "octree transaction is not active";
        return false;
    }
    const auto finishStart = std::chrono::steady_clock::now();
    std::function<void(const Octree&, const std::vector<BoundingCube>&)>
        callback;
    std::vector<BoundingCube> changedCubes;
    bool changed = false;
    try {
        {
            std::lock_guard<std::recursive_mutex> journalLock(journalMutex_);
            // Release pre-existing detached subtrees only after the complete
            // unit work is accepted into the tree.
            for (ChildBlock* block : deferredBlocks_) {
                if (block == nullptr) continue;
                block->clear(*tree_.allocator);
                tree_.allocator->childAllocator.deallocate(block);
            }
            deferredBlocks_.clear();
            deferredBlockSet_.clear();
            for (OctreeNode* node : deferredNodes_) {
                if (node == nullptr) continue;
                node->clear(*tree_.allocator, nullptr);
                tree_.allocator->deallocate(node);
            }
            deferredNodes_.clear();
            deferredNodeSet_.clear();
            changedCubes = changedCubes_;
            changed = structureChanged_.load(std::memory_order_acquire) ||
                      !changedCubes.empty();
        }
        {
            std::lock_guard<std::mutex> lock(tree_.mutationCallbackMutex_);
            callback = tree_.mutationCallback_;
        }
        if (changed) tree_.noteStructureChanged();
        {
            std::lock_guard<std::mutex> stateLock(tree_.transactionStateMutex_);
            tree_.activeTransaction_.store(nullptr, std::memory_order_release);
            tree_.activeTransactionOwner_ = std::thread::id{};
        }
        active_.store(false, std::memory_order_release);
        committed_.store(true, std::memory_order_release);
        if (treeLock_.owns_lock()) treeLock_.unlock();
        {
            std::lock_guard<std::recursive_mutex> journalLock(journalMutex_);
            finishMs_ = transactionMs(finishStart);
            releaseJournalResourcesLocked();
        }
        if (callback && !changedCubes.empty())
            callback(tree_, changedCubes);
        return true;
    } catch (const std::exception& e) {
        if (error) *error = std::string("octree transaction commit failed: ") + e.what();
        // Keep ownership state consistent if deferred cleanup threw.
        {
            std::lock_guard<std::mutex> stateLock(tree_.transactionStateMutex_);
            tree_.activeTransaction_.store(nullptr, std::memory_order_release);
            tree_.activeTransactionOwner_ = std::thread::id{};
        }
        active_.store(false, std::memory_order_release);
        if (treeLock_.owns_lock()) treeLock_.unlock();
        return false;
    } catch (...) {
        if (error) *error = "octree transaction commit failed (unknown error)";
        {
            std::lock_guard<std::mutex> stateLock(tree_.transactionStateMutex_);
            tree_.activeTransaction_.store(nullptr, std::memory_order_release);
            tree_.activeTransactionOwner_ = std::thread::id{};
        }
        active_.store(false, std::memory_order_release);
        if (treeLock_.owns_lock()) treeLock_.unlock();
        return false;
    }
}

bool OctreeTransaction::rollback(std::string* error) {
    if (error) error->clear();
    if (!active_.load(std::memory_order_acquire)) {
        if (error) {
            *error = rolledBack_.load(std::memory_order_acquire)
                ? "octree transaction was already rolled back"
                : "octree transaction is not active";
        }
        return false;
    }
    const auto finishStart = std::chrono::steady_clock::now();
    bool ok = true;
    std::string failure;
    {
        std::lock_guard<std::recursive_mutex> journalLock(journalMutex_);
        try {
            // Restore root coordinate frame and pointer first. All pre-existing
            // nodes/blocks were kept live and unmodified at their allocator
            // slots (deletions deferred), so snapshots below restore in place.
            tree_.setMin(savedRootMin_);
            tree_.setLength(savedRootLength_);
            tree_.root = savedRoot_;
            for (const BlockSnapshot& entry : blockSnapshots_) {
                if (entry.pointer != nullptr) *entry.pointer = entry.saved;
            }
            for (const NodeSnapshot& entry : nodeSnapshots_) {
                if (entry.pointer != nullptr) *entry.pointer = entry.saved;
            }
            // Destroy only transaction-owned allocations. Pre-existing
            // detached objects stay allocated and are now reachable again via
            // restored root/block snapshots.
            for (AllocatedNode& entry : allocatedNodes_) {
                if (!entry.live || entry.pointer == nullptr) continue;
                entry.live = false;
                tree_.allocator->deallocate(entry.pointer);
            }
            for (AllocatedBlock& entry : allocatedBlocks_) {
                if (!entry.live || entry.pointer == nullptr) continue;
                entry.live = false;
                tree_.allocator->childAllocator.deallocate(entry.pointer);
            }
            tree_.structureGeneration_.store(savedStructureGeneration_,
                                             std::memory_order_release);
            // Reclaim only slabs that became empty due to transaction-owned
            // allocations when active slab count grew; live pre-existing slabs
            // are never touched.
            if (tree_.allocator->memoryStats().activeSlabs >
                savedAllocatorActiveSlabs_) {
                tree_.allocator->reclaimEmptySlabs();
            }
            finishMs_ = transactionMs(finishStart);
            rollbackSucceeded_.store(true, std::memory_order_release);
            releaseJournalResourcesLocked();
        } catch (const std::exception& e) {
            ok = false;
            failure = std::string("octree transaction rollback failed: ") + e.what();
        } catch (...) {
            ok = false;
            failure = "octree transaction rollback failed (unknown error)";
        }
        if (!ok) rollbackSucceeded_.store(false, std::memory_order_release);
    }
    {
        std::lock_guard<std::mutex> stateLock(tree_.transactionStateMutex_);
        tree_.activeTransaction_.store(nullptr, std::memory_order_release);
        tree_.activeTransactionOwner_ = std::thread::id{};
    }
    active_.store(false, std::memory_order_release);
    rolledBack_.store(ok, std::memory_order_release);
    if (treeLock_.owns_lock()) treeLock_.unlock();
    if (!ok && error) *error = failure;
    return ok;
}

Octree::Octree(const BoundingCube &minCube, float chunkSize_,
               MemoryBudgetController *memoryBudget)
    : BoundingCube(minCube), root(nullptr), allocator(nullptr) {
    this->chunkSize = chunkSize_;
    if (memoryBudget != nullptr) {
        memoryBudgetController_ = memoryBudget;
    } else {
        ownedBudgetController_ = std::make_unique<MemoryBudgetController>();
        memoryBudgetController_ = ownedBudgetController_.get();
    }
    std::unique_ptr<OctreeAllocator> created = std::make_unique<OctreeAllocator>();
    created->setMemoryBudgetController(memoryBudgetController_);
    OctreeNode *rootNode = created->allocate();
    if (!rootNode) {
        throw std::runtime_error(
            "Octree: memory budget denied initial root node allocation");
    }
    rootNode->init(glm::vec3(minCube.getCenter()));
    allocator = created.release();
    this->root = rootNode;
}

Octree::Octree() : Octree(glm::vec3(0.0f), 1.0f) {
    this->chunkSize = 1.0f;
}

std::uint64_t Octree::estimatedBytesPerNode() {
    return sizeof(OctreeNode) + sizeof(ChildBlock) + sizeof(OctreeNodePayload);
}

void Octree::setMemoryBudgetController(MemoryBudgetController *controller) {
    if (controller == nullptr || controller == memoryBudgetController_) return;
    // Migrate the existing live slab capacity from the private controller to
    // the shared controller exactly once so the app-wide snapshot is accurate
    // even for layers created before the controller was attached.
    if (allocator != nullptr && ownedBudgetController_ != nullptr) {
        const OctreeMemoryStats stats = allocator->memoryStats();
        const MemoryRegionId region = allocator->memoryRegion();
        auto migrate = [&](std::uint64_t reserved, std::uint64_t used,
                           MemorySubsystem subsystem) {
            if (reserved == 0 && used == 0) return;
            controller->accounting().recordAllocation(
                reserved, used, reserved, MemoryCategory::AuthoritativeWorld,
                subsystem, region);
        };
        migrate(stats.nodeReservedBytes + stats.childReservedBytes,
                stats.nodeLiveBytes + stats.childLiveBytes,
                MemorySubsystem::Octree);
        migrate(stats.payloadReservedBytes, stats.payloadUsedBytes,
                MemorySubsystem::SdfPayload);
    }
    memoryBudgetController_ = controller;
    ownedBudgetController_.reset();
    if (allocator != nullptr)
        allocator->setMemoryBudgetController(memoryBudgetController_);
}

void Octree::setMemoryRegion(MemoryRegionId region) {
    if (allocator != nullptr) allocator->setMemoryRegion(region);
}

OctreeMemoryStats Octree::memoryStats() const {
    return allocator ? allocator->memoryStats() : OctreeMemoryStats{};
}

std::vector<Octree::RegionNodeCount> Octree::countNodesByRegion(
    float regionSizeMeters, std::uint64_t *totalNodes) const {
    std::vector<RegionNodeCount> result;
    if (totalNodes) *totalNodes = 0;
    if (!root || !allocator) return result;
    const float size = regionSizeMeters > 0.0f && std::isfinite(regionSizeMeters)
                           ? regionSizeMeters
                           : 256.0f;
    std::shared_lock<std::shared_mutex> lock(treeMutex);
    struct Entry {
        OctreeNode *node;
        BoundingCube cube;
    };
    std::vector<Entry> stack;
    stack.push_back({root, *this});
    while (!stack.empty()) {
        Entry entry = stack.back();
        stack.pop_back();
        if (!entry.node) continue;
        const glm::vec3 center = entry.cube.getCenter();
        const int rx = static_cast<int>(std::floor(center.x / size));
        const int rz = static_cast<int>(std::floor(center.z / size));
        bool found = false;
        for (auto &region : result) {
            if (region.x == rx && region.z == rz) {
                ++region.nodes;
                found = true;
                break;
            }
        }
        if (!found) {
            RegionNodeCount region;
            region.x = rx;
            region.z = rz;
            region.nodes = 1;
            char key[96];
            std::snprintf(key, sizeof(key), "octree:%d:%d", rx, rz);
            region.region = memoryRegionIdFromKey(key);
            result.push_back(region);
        }
        if (totalNodes) ++(*totalNodes);
        OctreeNode *children[8] = {};
        entry.node->getChildren(*allocator, children);
        for (int i = 0; i < 8; ++i) {
            if (!children[i]) continue;
            if (children[i] == entry.node) continue;
            stack.push_back({children[i], entry.cube.getChild(i)});
        }
    }
    std::sort(result.begin(), result.end(),
              [](const RegionNodeCount &a, const RegionNodeCount &b) {
                  return a.region < b.region;
              });
    return result;
}

int getNodeIndex(const glm::vec3 &vec, const BoundingCube &cube) {
    return cube.getChildIndex(vec);
}

SpaceType childToParent(bool childSolid, bool childEmpty) {
    if(childSolid) {
        return SpaceType::Solid;
    } else if(childEmpty) {
        return SpaceType::Empty;
    } else {
        return SpaceType::Surface;
    }
}

bool Octree::intersect(const Ray& ray, glm::vec3& outPos) const {
    // Also used as a live terrain-occupancy probe by the infinite-terrain
    // listener. Hold the shared tree lock so a concurrent apply cannot mutate
    // child links while this walk follows them.
    std::shared_lock<std::shared_mutex> treeLock(treeMutex);
    return intersectLocked(ray, outPos);
}

bool Octree::intersectLocked(const Ray& ray, glm::vec3& outPos) const {
    float tNear, tFar;
    if (!ray.intersects(*this, &tNear, &tFar))
        return false;

    struct Entry { OctreeNode* node; BoundingCube cube; float tNear; };
    std::vector<Entry> stack;
    stack.reserve(64); // one allocation per pick instead of one per level
    stack.push_back({root, *this, tNear});

    float bestT = tFar;
    bool found = false;

    while (!stack.empty()) {
        Entry e = stack.back();
        stack.pop_back();

        if (e.tNear >= bestT) continue;

        if (e.node->isLeaf()) {
            if (e.node->getType() == SpaceType::Surface) {
                float tn, tf;
                if (ray.intersects(e.cube, &tn, &tf) && tn < bestT) {
                    bestT = tn;
                    found = true;
                }
            }
            continue;
        }

        ChildBlock* block = e.node->getBlock(*allocator);
        if (!block) continue;

        struct ChildE { OctreeNode* node; int idx; float tNear; };
        ChildE children[8];
        int childCount = 0;
        for (int i = 0; i < 8; ++i) {
            OctreeNode* child = block->get(i, *allocator);
            if (!child) continue;
            BoundingCube childCube = e.cube.getChild(i);
            float tn, tf;
            if (ray.intersects(childCube, &tn, &tf) && tf >= 0.0f && tn < bestT) {
                children[childCount++] = {child, i, tn};
            }
        }

        // Std::sort's inlined introsort emits a final insertion-sort step that
        // assumes a block of 16 elements; GCC cannot prove this 8-slot stack
        // array is smaller and warns (-Warray-bounds) on the unreachable path.
        // An insertion sort over at most eight entries is both warning-free and
        // cheaper for this hot pick path.
        for (int i = 1; i < childCount; ++i) {
            ChildE key = children[i];
            int j = i - 1;
            while (j >= 0 && children[j].tNear > key.tNear) {
                children[j + 1] = children[j];
                --j;
            }
            children[j + 1] = key;
        }
        for (int i = childCount - 1; i >= 0; --i) {
            stack.push_back({children[i].node, e.cube.getChild(children[i].idx), children[i].tNear});
        }
    }

    if (found) {
        outPos = ray.pointAt(bestT);
        return true;
    }
    return false;
}




float Octree::getSdfAt(const glm::vec3 &pos) const {
    OctreeNode * candidate = root;
    OctreeNode * node = candidate;
    BoundingCube candidateCube = *this;
    BoundingCube nodeCube = candidateCube;

	if(!contains(pos)) {
		return INFINITY;
	}
    while (candidate) {
        node = candidate;
        nodeCube = candidateCube;
        int i = getNodeIndex(pos, candidateCube);
        candidateCube = nodeCube.getChild(i);
        ChildBlock * block = node->getBlock(*allocator);
        candidate = block != NULL ? block->get(i, *allocator) : NULL;
    }

    if(node) {
        return SDF::interpolate(node->sdfData(), pos, nodeCube);
    }
    return INFINITY;
}

bool Octree::getSdfAndGradient(const glm::vec3 &pos, float &value,
                               glm::vec3 &gradient) const {
    if (!contains(pos)) return false;
    OctreeNode *candidate = root;
    OctreeNode *node = candidate;
    BoundingCube candidateCube = *this;
    BoundingCube nodeCube = candidateCube;
    while (candidate) {
        node = candidate;
        nodeCube = candidateCube;
        const int i = getNodeIndex(pos, candidateCube);
        candidateCube = nodeCube.getChild(i);
        ChildBlock *block = node->getBlock(*allocator);
        candidate = block != nullptr ? block->get(i, *allocator) : nullptr;
    }
    if (!node) return false;
    float sdf[8];
    for (int i = 0; i < 8; ++i) sdf[i] = node->sdfData()[i];
    value = SDF::interpolate(sdf, pos, nodeCube);
    if (!std::isfinite(value)) return false;

    // Mirror SDF::getNormalFromPosition() / the GPU smNodeGradient(), but
    // keep the unnormalized gradient (Newton projection needs grad/|grad|^2).
    bool allFinite = true;
    for (int i = 0; i < 8; ++i)
        if (!std::isfinite(sdf[i])) allFinite = false;
    if (allFinite) {
        const glm::vec3 local = (pos - nodeCube.getMin()) / nodeCube.getLength();
        const float x = local.x, y = local.y, z = local.z;
        const float dx =
            (1.0f - y) * (1.0f - z) * (sdf[4] - sdf[0]) +
            (1.0f - y) * z * (sdf[5] - sdf[1]) +
            y * (1.0f - z) * (sdf[6] - sdf[2]) +
            y * z * (sdf[7] - sdf[3]);
        const float dy =
            (1.0f - x) * (1.0f - z) * (sdf[2] - sdf[0]) +
            (1.0f - x) * z * (sdf[3] - sdf[1]) +
            x * (1.0f - z) * (sdf[6] - sdf[4]) +
            x * z * (sdf[7] - sdf[5]);
        const float dz =
            (1.0f - x) * (1.0f - y) * (sdf[1] - sdf[0]) +
            (1.0f - x) * y * (sdf[3] - sdf[2]) +
            x * (1.0f - y) * (sdf[5] - sdf[4]) +
            x * y * (sdf[7] - sdf[6]);
        gradient = glm::vec3(dx, dy, dz) / nodeCube.getLength();
    } else {
        // Unknown/INF corners: tetrahedral finite difference of the same
        // finite-corner trilinear reconstruction used by SDF::interpolate().
        const float h = std::max(nodeCube.getLengthX() * 0.005f, 1.0e-4f);
        const glm::vec3 kTetra[4] = {
            glm::vec3( 0.57735027f,  0.57735027f,  0.57735027f),
            glm::vec3( 0.57735027f, -0.57735027f, -0.57735027f),
            glm::vec3(-0.57735027f,  0.57735027f, -0.57735027f),
            glm::vec3(-0.57735027f, -0.57735027f,  0.57735027f)};
        const float f0 = SDF::interpolate(sdf, pos, nodeCube);
        gradient = glm::vec3(0.0f);
        if (std::isfinite(f0)) {
            for (int i = 0; i < 4; ++i) {
                const float fi = SDF::interpolate(sdf, pos + kTetra[i] * h,
                                                  nodeCube);
                if (std::isfinite(fi))
                    gradient += (fi - f0) * kTetra[i];
            }
            gradient *= 3.0f / (4.0f * h);
        }
    }
    return std::isfinite(gradient.x) && std::isfinite(gradient.y) &&
           std::isfinite(gradient.z) &&
           glm::dot(gradient, gradient) > 1.0e-16f;
}






void Octree::expand(const ShapeArgs &args) {
    // Infinite fields have no finite root box to grow to: the current root is
    // their domain, and finite clips (boxes/spheres) arrive as composed
    // shapes. Expanding an infinite field would loop forever because no finite
    // cube ever contains it.
    if (args.function.isInfinite()) return;
    while (!args.function.isContained(*this)) {
        glm::vec3 point = args.function.getCenter();
        unsigned int i = getNodeIndex(point, *this) ^ 0x7;

        const glm::vec3 newMin =
            getMin() - Octree::getShift(i) * getLengthX();
        const float newLength = getLengthX() * 2.0f;

        OctreeNode* oldRoot = root;
        // Allocate the new root/block before mutating the root cube so a
        // memory-budget denial leaves the tree and its coordinate frame
        // unchanged.
        // The new root cube is the doubled cube centred at getCenter() - shift
        // along the old cube's coordinate frame; compute the centre from the
        // new bounds before mutating this->min/length.
        const BoundingCube nextCube(newMin, newLength);
        OctreeTransaction* transaction = args.transaction;
        OctreeNode* newRoot = allocator->allocate();
        if (!newRoot) {
            budgetDeniedApplyCount_.fetch_add(1, std::memory_order_relaxed);
            return;
        }
        if (transaction != nullptr) transaction->noteNodeAllocated(newRoot);
        // init() resets blockId, so it must run before allocating the child
        // block; allocating the block first orphaned it and detached oldRoot
        // from the new root (erasing the existing tree on the next shape).
        newRoot->init(nextCube.getCenter());
        ChildBlock* newBlock = newRoot->allocate(*allocator);
        if (transaction != nullptr && newBlock != nullptr)
            transaction->noteBlockAllocated(newBlock);
        if (!newBlock) {
            if (transaction != nullptr)
                transaction->destroyCreatedSubtree(newRoot);
            else
                allocator->deallocate(newRoot);
            budgetDeniedApplyCount_.fetch_add(1, std::memory_order_relaxed);
            return;
        }
        newBlock->init();

        setMin(newMin);
        setLength(newLength);

        if (oldRoot != NULL) {
            ChildBlock* oldBlock = oldRoot->getBlock(*allocator);
            bool emptyNode = oldRoot->getType() == SpaceType::Empty;
            bool emptyBlock = (oldBlock == NULL || oldBlock->isEmpty());

            if (emptyNode && emptyBlock) {
                if (transaction != nullptr) {
                    if (transaction->isNodeCreated(oldRoot))
                        transaction->destroyCreatedSubtree(oldRoot);
                    else
                        transaction->deferNodeDeletion(oldRoot);
                    oldRoot = nullptr;
                } else {
                    if (oldBlock != NULL) {
                        oldBlock = oldRoot->clear(*allocator, oldBlock);
                    }
                    oldRoot = allocator->deallocate(oldRoot);
                }
            }
        }
        if (newRoot == oldRoot) {
            throw std::runtime_error("Infinite recursion!");
        }

        if (oldRoot != NULL) {
            newBlock->set(i, oldRoot, *allocator);
        }
        root = newRoot;
        if (transaction != nullptr)
            transaction->markStructureChanged();
        else
            noteStructureChanged();
    }
}

void Octree::setMutationCallback(
    std::function<void(const Octree&, const std::vector<BoundingCube>&)> cb) {
    std::lock_guard<std::mutex> lock(mutationCallbackMutex_);
    mutationCallback_ = std::move(cb);
}

void Octree::setResetCallback(std::function<void(const Octree&)> cb) {
    std::lock_guard<std::mutex> lock(mutationCallbackMutex_);
    resetCallback_ = std::move(cb);
}

// Bit-exact float3 comparison (not operator==: -0.0f and +0.0f must not share
// a cache entry, since the SDF could in principle see the sign).
static inline bool sameFloatBits(const glm::vec3 &a, const glm::vec3 &b) {
    return std::bit_cast<uint32_t>(a.x) == std::bit_cast<uint32_t>(b.x)
        && std::bit_cast<uint32_t>(a.y) == std::bit_cast<uint32_t>(b.y)
        && std::bit_cast<uint32_t>(a.z) == std::bit_cast<uint32_t>(b.z);
}

// One generation per Octree::apply, process-wide: a recycled (thread_local)
// context can serve different Octrees, so the tag must not be per-tree.
static uint32_t nextShapeCacheGeneration() {
    static std::atomic<uint32_t> generation{0};
    uint32_t next = generation.fetch_add(1, std::memory_order_relaxed) + 1;
    if (next == 0) {
        // 2^32 applies; skip the reserved "no generation" value.
        next = generation.fetch_add(1, std::memory_order_relaxed) + 1;
    }
    return next;
}

float Octree::evaluateSDF(const ShapeArgs &args, OctreeThreadContext * threadContext, glm::vec3 p) const {
    ShapeSdfCache &cache = threadContext->shapeSdfCache;
    cache.beginGeneration(args.cacheGeneration);

    // Heightfield-backed shapes (an infinite heightmap, possibly clipped by a
    // composed intersection): the terrain sample (height + normal) is the
    // expensive part and depends only on (x, z), so every y along a column
    // shares it. Cache one column per (x, z) per apply; the remaining signed
    // distance is a cheap per-query y term plus any clip distance.
    if (args.heightField) {
        const glm::vec2 columnKey(p.x, p.z);
        HeightFieldColumn column;
        if (!cache.findColumn(columnKey, column)) {
            column = args.heightField->sampleColumn(p.x, p.z);
            cache.insertColumn(columnKey, column);
        }
        return args.heightField->distanceFromColumn(p, column);
    }

    // Fast path: canonical lattice points. The rounded index is accepted only
    // when it reconstructs p bit-for-bit, which makes the packed key injective
    // on the queried floats: a hit can only return the value that was computed
    // for exactly these coordinates in this apply. Anything else -- a query
    // off this apply's lattice (the stored tree can hold finer nodes from an
    // earlier apply with a smaller minSize, and the recursion follows them
    // below its own leaf length), or a lattice point whose accumulated
    // subdivision rounding did not reproduce the canonical bits -- falls
    // through to the float-keyed map, so behavior is unchanged for it.
    if (args.cacheSpacing > 0.0f && args.cacheGeneration != 0) {
        const glm::vec3 rel = (p - args.cacheOrigin) / args.cacheSpacing;
        const float limit = float(ShapeSdfCache::kAxisLimit);
        if (rel.x >= 0.0f && rel.x < limit &&
            rel.y >= 0.0f && rel.y < limit &&
            rel.z >= 0.0f && rel.z < limit) {
            const int64_t nx = std::llround(rel.x);
            const int64_t ny = std::llround(rel.y);
            const int64_t nz = std::llround(rel.z);
            const glm::vec3 canonical = args.cacheOrigin
                + glm::vec3(float(nx), float(ny), float(nz)) * args.cacheSpacing;
            if (sameFloatBits(canonical, p)) {
                const uint64_t key = ShapeSdfCache::pack(nx, ny, nz);
                float cached = 0.0f;
                if (cache.find(key, cached)) {
                    return cached;
                }
                const float d = args.function.distance(p);
                cache.insert(key, d);
                return d;
            }
        }
    }

    tsl::robin_map<glm::vec3, float> &fallback = cache.fallback();
    auto it = fallback.find(p);
    if (it != fallback.end()) {
        return it->second;
    }

    float d = args.function.distance(p);
    fallback.try_emplace(p, d);
    return d;
}

void Octree::buildShapeSDF(const ShapeArgs &args, OctreeNodeFrame &frame, NodeOperationResult &r, NodeOperationResult children[8], OctreeThreadContext * threadContext, bool leafPass) const {
    const glm::vec3 cubeMin = frame.cube.getMin();
    const glm::vec3 cubeLength = frame.cube.getLength();

    if(leafPass) {
        for (uint i = 0; i < 8; ++i) {
            r.shapeSDF[i] = evaluateSDF(args, threadContext, cubeMin + cubeLength * Octree::getShift(i));
        }
        r.shapeType = SDF::eval(r.shapeSDF);
    } else {
        bool childShapeSolid = true;
        bool childShapeEmpty = true;
        for(uint i = 0; i < 8; ++i) {
            NodeOperationResult &child = children[i];
            childShapeEmpty &= child.shapeType == SpaceType::Empty;
            childShapeSolid &= child.shapeType == SpaceType::Solid;
            r.shapeSDF[i] = child.shapeSDF[i];
        }
        r.shapeType = childToParent(childShapeSolid, childShapeEmpty);
    }
}

void Octree::buildResultSDF(const bool isLeaf, const ShapeArgs &args, OctreeNodeFrame &frame, NodeOperationResult &r, NodeOperationResult children[8]) const {
    if(isLeaf) {
        for (uint i = 0; i < 8; ++i) {
            r.resultSDF[i] = args.operation->combine(frame.sdf[i], r.shapeSDF[i]);
        }
        r.resultType = SDF::eval(r.resultSDF);
    } else {
        bool childResultSolid = true;
        bool childResultEmpty = true;
        for(uint i = 0; i < 8; ++i) {
            NodeOperationResult &child = children[i];
            childResultEmpty &= child.resultType == SpaceType::Empty;
            childResultSolid &= child.resultType == SpaceType::Solid;
            r.resultSDF[i] = child.resultSDF[i];
        }
        r.resultType = childToParent(childResultSolid, childResultEmpty);
    }
}

void Octree::configureShapeCache(ShapeArgs &args) const {
    // The cache lattice is this apply's own leaf lattice: corners are
    // origin + n*L_leaf and centers are its half steps, where L_leaf is the
    // first halving of the (already expanded) root length that is <= minSize
    // -- the same halving `shape` performs, so the value is bit-identical to
    // the one the recursion uses. The recursion can still visit finer cubes
    // when the stored tree holds nodes from an earlier apply with a smaller
    // minSize; those queries are off-lattice and take the cache's float-keyed
    // fallback, so the fast path is an optimization, never a correctness
    // requirement.
    float leafLength = getLengthX();
    for (int guard = 0; guard < 128 && leafLength > args.minSize && leafLength > 0.0f; ++guard) {
        leafLength *= 0.5f;
    }
    const float spacing = leafLength * 0.5f;
    if (args.minSize > 0.0f && spacing > 0.0f && std::isfinite(spacing)) {
        args.cacheOrigin = getMin();
        args.cacheSpacing = spacing;
    }
    args.cacheGeneration = nextShapeCacheGeneration();
}

void Octree::apply(
        const SignedDistanceOperation &operation,
        const SignedDistanceFunction &function,
        const BrushPainter &painter,
        const TextureCoordPainter &coordPainter,
        float minSize,
        const Simplifier &simplifier,
        OctreeNodeDataHandler &updateHandler,
        OctreeNodeDataHandler &deleteHandler,
        const std::atomic<bool> *cancel
    ) {
    OctreeTransaction* transaction =
        activeTransaction_.load(std::memory_order_acquire);
    if (transaction != nullptr &&
        transaction->ownsLockForCurrentThread(*this)) {
        std::vector<BoundingCube> ignoredChanged;
        std::function<void(const Octree&, const std::vector<BoundingCube>&)>
            ignoredCallback;
        applyImpl(transaction, operation, function, painter, coordPainter,
                  minSize, simplifier, updateHandler, deleteHandler, cancel,
                  ignoredChanged, ignoredCallback);
        return;
    }
    std::unique_lock<std::shared_mutex> writeLock(treeMutex);
    std::vector<BoundingCube> changedCubes;
    std::function<void(const Octree&, const std::vector<BoundingCube>&)>
        callback;
    applyImpl(nullptr, operation, function, painter, coordPainter, minSize,
              simplifier, updateHandler, deleteHandler, cancel, changedCubes,
              callback);
    if (!changedCubes.empty()) noteStructureChanged();
    writeLock.unlock();
    if (callback && !changedCubes.empty()) callback(*this, changedCubes);
}

void Octree::applyImpl(
        OctreeTransaction* transaction,
        const SignedDistanceOperation &operation,
        const SignedDistanceFunction &function,
        const BrushPainter &painter,
        const TextureCoordPainter &coordPainter,
        float minSize,
        const Simplifier &simplifier,
        OctreeNodeDataHandler &updateHandler,
        OctreeNodeDataHandler &deleteHandler,
        const std::atomic<bool> *cancel,
        std::vector<BoundingCube> &outChangedCubes,
        std::function<void(const Octree&, const std::vector<BoundingCube>&)>
            &outCallback
    ) {
    // Memory-budget admission for the refinement itself: compute the
    // degradation policy before any node allocation. Detail reduction raises
    // the leaf size (coarser cells) and the per-apply node allowance bounds
    // new node growth to the remaining budget headroom. Existing nodes are
    // never deleted by budget pressure.
    OctreeRefinementControl refinement;
    if (memoryBudgetController_ != nullptr) {
        const MemoryWorkloadPolicy policy =
            memoryBudgetController_->workloadPolicy();
        refinement.controller = memoryBudgetController_;
        refinement.detailScale = policy.detailScale;
        refinement.cancelFlag = cancel;
        if (policy.detailScale > 0.0 && policy.detailScale < 1.0) {
            const double inverse = 1.0 / policy.detailScale;
            const double scaled = static_cast<double>(minSize) * inverse;
            if (std::isfinite(scaled) &&
                scaled > static_cast<double>(minSize)) {
                const float rootLength = getLengthX();
                minSize = static_cast<float>(
                    std::min(scaled,
                             static_cast<double>(rootLength > 0.0f
                                                     ? rootLength
                                                     : scaled)));
                refinement.noteReduced();
            }
        }
        MemoryAllocationRequest request;
        request.bytes = 1;
        request.category = MemoryCategory::AuthoritativeWorld;
        request.subsystem = MemorySubsystem::Octree;
        request.priority = MemoryRequestPriority::High;
        request.authoritative = true;
        request.description = "octree refinement allowance";
        const std::uint64_t headroom =
            memoryBudgetController_->admissionHeadroom(request);
        const std::uint64_t freeNodes =
            static_cast<std::uint64_t>(allocator->freeNodeSlots());
        const std::uint64_t extra =
            headroom == std::numeric_limits<std::uint64_t>::max()
                ? std::numeric_limits<std::uint64_t>::max()
                : headroom / Octree::estimatedBytesPerNode();
        const std::uint64_t allowance =
            extra == std::numeric_limits<std::uint64_t>::max()
                ? extra
                : (freeNodes > std::numeric_limits<std::uint64_t>::max() - extra
                       ? std::numeric_limits<std::uint64_t>::max()
                       : freeNodes + extra);
        refinement.remainingNewNodes.store(
            allowance, std::memory_order_relaxed);
    }

    ShapeArgs args = ShapeArgs(operation, function, painter, coordPainter, simplifier, minSize);
    args.transaction = transaction;
    expand(args);
    // Must run after expand(): the root cube (and therefore the lattice
    // origin, leaf length and packed index range) is final then.
    configureShapeCache(args);
    if (memoryBudgetController_ != nullptr) {
        args.refinement = &refinement;
        args.trimShapeCache =
            memoryBudgetController_->pressureLevel() >=
            MemoryPressureLevel::High;
    }

    OctreeNodeFrame frame = OctreeNodeFrame(root, NULL, *this, root ? root->getType() : SpaceType::Empty, 0, root ? root->sdfData() : nullptr, DISCARD_BRUSH_INDEX, *this);
    OctreeThreadContext localChunkContext;
    NodeOperationResult r = NodeOperationResult();
    std::function<void(const Octree&, const std::vector<BoundingCube>&)>
        mutationCallback;
    if (transaction == nullptr) {
        std::lock_guard<std::mutex> lock(mutationCallbackMutex_);
        mutationCallback = mutationCallback_;
    }
    std::mutex mutationMutex;
    std::vector<BoundingCube> changedCubes;
    if (transaction != nullptr) {
        args.onNodeMutated = [transaction](const BoundingCube& cube) {
            transaction->recordChangedCube(cube);
        };
    } else if (mutationCallback) {
        args.onNodeMutated = [&](const BoundingCube& cube) {
            std::lock_guard<std::mutex> lock(mutationMutex);
            changedCubes.push_back(cube);
        };
    }
    shape(r, frame, args, &localChunkContext, updateHandler, deleteHandler);
    if (refinement.reduced.load(std::memory_order_acquire)) {
        reducedApplyCount_.fetch_add(1, std::memory_order_relaxed);
        // Release retained peak capacity of the transient apply cache when the
        // engine is under pressure; normal runs keep the reuse capacity.
        if (localChunkContext.shapeSdfCache.retainedBytes() > 0 &&
            memoryBudgetController_ != nullptr &&
            memoryBudgetController_->pressureLevel() !=
                MemoryPressureLevel::Normal) {
            localChunkContext.shapeSdfCache.trim();
        }
    }
    if (refinement.budgetStopped.load(std::memory_order_acquire)) {
        budgetDeniedApplyCount_.fetch_add(1, std::memory_order_relaxed);
    }
    if (transaction == nullptr) {
        outChangedCubes = std::move(changedCubes);
        outCallback = std::move(mutationCallback);
    }
}

int Octree::heightRootToChunk(int lod, float minSize) const {
    // Number of subdivision levels a chunk-size node can hold above minSize.
    // Guarded against degenerate configurations (chunkSize < minSize).
    const float ratio = std::max(1.0f, chunkSize / std::max(minSize, 1.0f));
    const int maxLevels = static_cast<int>(std::floor(std::log2(ratio)));
    return maxLevels - lod;
}


bool Octree::isChunkNode(float nodeLength) const {
    return chunkSize*0.5f < nodeLength && nodeLength <= chunkSize;
}

bool Octree::isThreadNode(float nodeLength, float minSize, int threadSize) const {
    // Fork band, chosen as (minSize*threadSize/4, minSize*threadSize] with
    // threadSize = 16: a 16*minSize node forks eight 8*minSize children and
    // each of those forks eight 4*minSize grandchildren, for up to 64 tasks
    // per fork (perf report 29, M5). The 4*minSize nodes are below the band
    // and do not fork again, which keeps the fork depth at two levels. Only
    // granularity changes: every value is a pure function of its position, so
    // which thread computes a node cannot affect the result.
    return minSize*threadSize*0.25f < nodeLength && nodeLength <= minSize*threadSize;
}

// Threaded children are ordinary pool futures: each task owns a copy of its
// frame and the ShapeArgs, writes into a shared result block, and is joined by
// FutureJoin. A child failure is stored in its future and ignored (the shape
// path has no exception contract).

void Octree::shapeChildren(
    const OctreeNodeFrame &frame, 
    const ShapeArgs &args, 
    OctreeThreadContext * threadContext, 
    NodeOperationResult childResult[8],
    OctreeNodeDataHandler &updateHandler,
    OctreeNodeDataHandler &deleteHandler) {
    float childLength = frame.cube.getLengthX()*0.5f;
    bool isChildThread = isThreadNode(childLength, args.minSize, 16);
    bool isChildChunk = isChunkNode(childLength);

    OctreeNode * children[8] = { NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL };
    OctreeNode * node = frame.node;
    if(node != NULL) {
        node->getChildren(*allocator, children);
    }

    int brushIndex = node ? node->getBrush() : frame.brushIndex;
    if(brushIndex == DISCARD_BRUSH_INDEX) {
        brushIndex = frame.brushIndex;
    }
    glm::vec3 hsv = node ? node->getHSV() : frame.hsv;

    // Threaded children write into a shared result block owned by the tasks:
    // if an enqueue fails the parent may unwind while already-enqueued tasks
    // still run, so the block must not live on this stack. Frames and ShapeArgs
    // are copied into each task for the same reason.
    std::shared_ptr<std::array<NodeOperationResult, 8>> threadedResults;
    std::array<std::future<void>, 8> futures;
    int futureCount = 0;
    if (isChildThread) {
        threadedResults = std::make_shared<std::array<NodeOperationResult, 8>>();
    }
    const ShapeArgs argsCopy = args;
    // Child frames are stored in place (optional::emplace) rather than copied
    // into an array: OctreeNodeFrame has no assignment operator.
    std::optional<OctreeNodeFrame> childFrames[8];

    // Join every enqueued future on both the normal and the unwind path. The
    // wait helps drain queued work, then blocks on the future: once runOneTask()
    // finds an empty queue the future's task is running, and the fork band's
    // deepest task never forks, so blocking cannot starve the pool. wait() (not
    // get()) keeps child exceptions from escaping; the shape path has no
    // exception contract.
    struct FutureJoin {
        ThreadPool& pool;
        std::array<std::future<void>, 8>& futures;
        int& count;
        void wait() {
            for (int i = 0; i < count; ++i) {
                while (futures[i].wait_for(std::chrono::milliseconds(0)) != std::future_status::ready) {
                    if (!pool.runOneTask())
                        futures[i].wait();
                }
            }
        }
        ~FutureJoin() { wait(); }
    } join{threadPool, futures, futureCount};

    // Validate the child links before anything is enqueued.
    if(node != NULL) {
        for (uint i = 0; i < 8; ++i) {
            if(children[i] == node) {
                throw std::runtime_error("Infinite loop " + std::to_string((long)children[i]) + " " + std::to_string((long)node));
            }
        }
    }

    // Iterate nodes and submit threaded children to the pool
    for (uint i = 0; i < 8; ++i) {
        OctreeNode * child = children[i];

        float childSDF[8] = {INFINITY,INFINITY,INFINITY,INFINITY,INFINITY,INFINITY,INFINITY,INFINITY};
        int childBrushIndex = child ? child->getBrush() : brushIndex;
        if(childBrushIndex == DISCARD_BRUSH_INDEX) {
            childBrushIndex = brushIndex;
        }
        glm::vec3 childHsv = child ? child->getHSV() : hsv;

        if(child != NULL) {
            SDF::copySDF(child->sdfData(), childSDF);
        } else {
            SDF::getChildSDF(frame.sdf, i, childSDF);
        }
        BoundingCube childCube = frame.cube.getChild(i);
        childFrames[i].emplace(
            child,
            child ? frame.iteratedNode : frame.node,
            childCube,
            child ? child->getType() : frame.type,
            frame.level + 1,
            childSDF,
            childBrushIndex,
            isChildChunk ? childCube : frame.chunkCube
        );
        childFrames[i]->hsv = childHsv;

        if(isChildThread) {
            futures[futureCount++] = threadPool.enqueue(
                [this, frame = childFrames[i].value(), results = threadedResults, i,
                 argsCopy, &updateHandler, &deleteHandler] {
                    thread_local OctreeThreadContext workerContext;
                    shape((*results)[i], frame, argsCopy, &workerContext,
                          updateHandler, deleteHandler);
                    if (argsCopy.trimShapeCache)
                        workerContext.shapeSdfCache.trim();
                });
        } else {
            shape(childResult[i], childFrames[i].value(), args, threadContext, updateHandler, deleteHandler);
        }
    }
    if(isChildThread) {
        join.wait();
        for (int i = 0; i < 8; ++i)
            childResult[i] = (*threadedResults)[i];
    }
}


// Report every published chunk rung in a subtree that is about to be freed,
// plus the node that stops being a surface chunk. The scene's change collector
// keys pending updates by node address; the octree allocator recycles freed
// nodes, so without the matching deletes a node allocated at a recycled
// address would inherit the old pending add (whose cube belongs to the freed
// occupant) and its own add would be dropped or built against the wrong cube.
// Must run before OctreeNode::clear() releases the children to the allocator.
static void collectSubtreeMutationCubes(
    OctreeNode* node, const BoundingCube& cube, OctreeAllocator& allocator,
    const std::function<void(const BoundingCube&)>& callback) {
    if (node == nullptr || !callback) return;
    struct Entry {
        OctreeNode* node = nullptr;
        BoundingCube cube;
    };
    std::vector<Entry> stack;
    stack.push_back({node, cube});
    std::size_t guard = 0;
    while (!stack.empty() && guard < 1000000u) {
        ++guard;
        Entry entry = stack.back();
        stack.pop_back();
        callback(entry.cube);
        OctreeNode* children[8] = {nullptr, nullptr, nullptr, nullptr,
                                   nullptr, nullptr, nullptr, nullptr};
        entry.node->getChildren(allocator, children);
        for (int i = 0; i < 8; ++i) {
            if (children[i] != nullptr)
                stack.push_back({children[i], entry.cube.getChild(static_cast<uint>(i))});
        }
    }
}

static void reportDeletedSubtree(OctreeNode* node, const BoundingCube &cube, uint level,
                                 OctreeAllocator &allocator,
                                 const Octree::OctreeNodeDataHandler &deleteHandler) {
    if (node == nullptr) return;
    if (node->getChunkLod() > 0) {
        deleteHandler(OctreeNodeData(level, node, cube));
    }
    OctreeNode * children[8] = { NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL };
    node->getChildren(allocator, children);
    for (uint i = 0; i < 8; ++i) {
        if (children[i] != NULL) {
            reportDeletedSubtree(children[i], cube.getChild(i), level + 1, allocator, deleteHandler);
        }
    }
}

void Octree::shape(
    NodeOperationResult &r,
    OctreeNodeFrame frame, 
    const ShapeArgs &args, 
    OctreeThreadContext * threadContext,
    OctreeNodeDataHandler &updateHandler,
    OctreeNodeDataHandler &deleteHandler
) {    
    r.node = frame.node;
    const bool observeMutation = static_cast<bool>(args.onNodeMutated);
    const bool hadNode = frame.node != nullptr;
    std::uint8_t oldBits = 0;
    std::uint8_t oldLod = 0;
    std::uint8_t oldChunkLod = 0;
    int oldBrush = 0;
    int oldTexture = 0;
    glm::vec2 oldData(0.0f);
    glm::vec3 oldHsv(0.0f);
    float oldSdf[8] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    OctreeNode* oldChildren[8] = {nullptr, nullptr, nullptr, nullptr,
                                  nullptr, nullptr, nullptr, nullptr};
    if (observeMutation && hadNode) {
        oldBits = frame.node->bits;
        oldLod = frame.node->lod;
        oldChunkLod = frame.node->chunkLod;
        oldBrush = frame.node->getBrush();
        oldTexture = frame.node->getTextureType();
        oldData = frame.node->getData();
        oldHsv = frame.node->getHSV();
        frame.node->copySdf(oldSdf);
        if (frame.node->blockId != UINT_MAX)
            frame.node->getChildren(*allocator, oldChildren);
    }
    bool childTopologyChanged = false;
    bool oldHadBlock = false;
    if (observeMutation && hadNode) {
        oldHadBlock = frame.node->blockId != UINT_MAX;
    }
    bool materialChanged = true;
    const float nodeLength = frame.cube.getLengthX();
    const bool isShapeLeaf = nodeLength <= args.minSize;
    const bool isNodeLeaf = r.node == NULL || r.node->isLeaf();
    r.brushIndex = r.node ? r.node->getBrush() : frame.brushIndex;
    r.brushHsv = r.node ? r.node->getHSV() : frame.hsv;
    // Mapping state: start from the node's existing values so an untouched node
    // keeps what an earlier apply painted. A subdivided node then overwrites
    // these with its dominant painted child below (same rule as the brush).
    r.textureType = r.node ? r.node->getTextureType() : 0;
    r.data = r.node ? r.node->getData() : glm::vec2(0.0f);
    bool isChunk = isChunkNode(nodeLength);
    bool isLeaf = isShapeLeaf && isNodeLeaf;
    r.selectedLod = isLeaf ? 1u : 0u;
    r.selectedChunkLod = isChunk ? 1u : 0u;

    auto preserveExistingNode = [&]() {
        if (!frame.node) return;
        r.node = frame.node;
        r.resultType = frame.type;
        r.shapeType = frame.type;
        for (int i = 0; i < 8; ++i) r.resultSDF[i] = frame.sdf[i];
        r.brushIndex = frame.node->getBrush();
        r.brushHsv = frame.node->getHSV();
        r.textureType = frame.node->getTextureType();
        r.data = frame.node->getData();
        r.selectedLod = frame.node->getLod();
        r.selectedChunkLod = frame.node->getChunkLod();
        r.refinementReduced = true;
        if (args.refinement) args.refinement->noteReduced();
    };

    // Entry cancellation/budget stop: never mutate an existing subtree once
    // the apply has no refinement allowance left; keep its exact state.
    if (args.refinement &&
        frame.node != nullptr &&
        (args.refinement->cancelled() ||
         args.refinement->remainingNewNodes.load(std::memory_order_relaxed) ==
            0)) {
        preserveExistingNode();
        return;
    }

    NodeOperationResult children[8] = { 
        NodeOperationResult(), NodeOperationResult(), 
        NodeOperationResult(), NodeOperationResult(),
        NodeOperationResult(), NodeOperationResult(), 
        NodeOperationResult(), NodeOperationResult() 
    };

    // Filled only when this cell is a simplification candidate. The brush
    // tally it carries is reused below instead of scanning the children twice.
    std::optional<SimplificationResult> simplificationResult;

    // Material painters only fill r here; the node is written once by the
    // materialization block at the end of this function. Painting directly on
    // the node in every branch would apply the same setters twice and make
    // each painter observe a partially updated node.
    auto paintNode = [&args, &r, &frame]() {
        const glm::vec3 nodeCenter = frame.cube.getCenter();
        r.brushHsv = args.painter.paintHSV(*r.node, nodeCenter);
        r.textureType = static_cast<int>(args.coordPainter.textureType());
        r.data = args.coordPainter.paintUV(*r.node);
        r.brushIndex = args.painter.paint(*r.node, nodeCenter);
    };

    auto allocateNode = [&](const glm::vec3 &center) -> OctreeNode* {
        if (args.refinement && !args.refinement->tryAcquireNode()) {
            args.refinement->noteReduced();
            return nullptr;
        }
        OctreeNode *node = allocator->allocate();
        if (!node) {
            if (args.refinement) {
                args.refinement->budgetStopped.store(true,
                                                     std::memory_order_release);
                args.refinement->noteReduced();
            }
            return nullptr;
        }
        if (args.transaction != nullptr)
            args.transaction->noteNodeAllocated(node);
        return node->init(Vertex(center));
    };

    buildShapeSDF(args, frame, r, children, threadContext, true);

    const glm::vec3 center = frame.cube.getCenter();
    float shapeSdfCenter = evaluateSDF(args, threadContext, center);

    bool process = true;
    bool processed = false;
    // True only when shapeChildren() populated `children` for this node in
    // this apply. The internal-cell brush/LoD aggregation below must not run
    // on an empty `children` array: a node materialized from an interpolated
    // existing surface (frame.node == NULL, process == false) is a terminal
    // surface node and must keep the brush state inherited from its frame,
    // and a Solid/Empty fast path never recursed into children.
    bool childrenProcessed = false;
    if(!isLeaf) {
        const float halfDiagonal = nodeLength * 0.866025403784439f;

        if(!processed && isNodeLeaf) {
            bool allInfinity = true;
            for(int i = 0; i < 8; ++i)
                if(frame.sdf[i] != INFINITY) { allInfinity = false; break; }
            if(allInfinity) {
                if(args.operation->propagatesFromInfinity()) {
                    if(shapeSdfCenter < -halfDiagonal) {
                        SDF::copySDF(r.shapeSDF, r.resultSDF);
                        r.shapeType = SpaceType::Solid;
                        r.resultType = SpaceType::Solid;
                        r.selectedLod = 0;
                        processed = true;
                    } else if(shapeSdfCenter > halfDiagonal) {
                        // A clipped/regional field uses +INFINITY as its
                        // outside-domain sentinel. An all-INFINITY seed cell
                        // can still intersect the shape's real domain (for a
                        // regional sphere much smaller than the root cube),
                        // so let the shape's conservative containment test
                        // decide before classifying the whole cell Empty.
                        const bool clippedOverlap =
                            shapeSdfCenter == INFINITY &&
                            args.function.check(frame.cube) !=
                                ContainmentType::Disjoint;
                        if (!clippedOverlap) {
                            SDF::copySDF(r.shapeSDF, r.resultSDF);
                            r.shapeType = SpaceType::Empty;
                            r.resultType = SpaceType::Empty;
                            r.selectedLod = 0;
                            processed = true;
                        }
                    }
                } else {
                    r.shapeType = SDF::eval(r.shapeSDF);
                    r.resultType = SpaceType::Empty;
                    r.selectedLod = 0;
                    processed = true;
                }
            }
            
        }

        if(!processed && frame.type == SpaceType::Solid &&
           args.operation->preservesSolid()) {
            bool allFinite = true;
            for(int i = 0; i < 8; ++i)
                if(frame.sdf[i] == INFINITY) { allFinite = false; break; }
            if(allFinite) {

            if(args.operation->paintsVertices() && r.shapeType != SpaceType::Empty) {
                if(r.node != NULL) {
                    // Painters only read the node; the octree build never
                    // computes the surface position/normal (no SDF::getPosition).
                    paintNode();
                }
            }
            for(uint i = 0; i < 8; ++i) {
                r.resultSDF[i] = args.operation->combine(frame.sdf[i], r.shapeSDF[i]);
            }
            r.resultType = SpaceType::Solid;
            processed = true;
            }
        }

        if(!processed && frame.type == SpaceType::Empty && args.operation->preservesEmpty()) {
            bool allFinite = true;
            for(int i = 0; i < 8; ++i)
                if(frame.sdf[i] == INFINITY) { allFinite = false; break; }
            if(allFinite) {
                for(uint i = 0; i < 8; ++i) {
                    r.resultSDF[i] = args.operation->combine(frame.sdf[i], r.shapeSDF[i]);
                }
                r.shapeType = SDF::eval(r.shapeSDF);
                r.resultType = SpaceType::Empty;
                r.brushIndex = frame.brushIndex;
                r.brushHsv = frame.hsv;
                processed = true;
            }
        }

        if(!processed && frame.type == SpaceType::Solid) {
            bool allFinite = true;
            for(int i = 0; i < 8; ++i)
                if(frame.sdf[i] == INFINITY) { allFinite = false; break; }
            if(allFinite) {

            const float existingSdfCenter = SDF::interpolate(frame.sdf, center, frame.cube);
            const float resultSdfCenter = args.operation->combine(existingSdfCenter, shapeSdfCenter);
            if(resultSdfCenter < -halfDiagonal) {
                for(uint i = 0; i < 8; ++i) {
                    r.resultSDF[i] = args.operation->combine(frame.sdf[i], r.shapeSDF[i]);
                }
                r.shapeType = SDF::eval(r.shapeSDF);
                r.resultType = SpaceType::Solid;
                if(args.operation->paintsVertices() && r.shapeType != SpaceType::Empty) {
                    if(r.node != NULL) {
                        paintNode();
                    }
                }
                processed = true;
            }
            }
            
        }

        if(!processed) {
            process = shapeSdfCenter <= halfDiagonal;
            if(!process && shapeSdfCenter == INFINITY) {
                // A clipped/regional field returns the INFINITY sentinel
                // outside its domain. Its cube centre can be outside the
                // domain while the cube still overlaps it (for example a
                // local refinement sphere inside a much larger root cube), so
                // an infinite centre value does not prove the cube disjoint:
                // let the shape's own conservative containment test decide.
                process = args.function.check(frame.cube) !=
                          ContainmentType::Disjoint;
            } else if(process) {
                const ContainmentType check = args.function.check(frame.cube);
                process = check != ContainmentType::Disjoint;
            }
            if(!process && frame.node == NULL && frame.type == SpaceType::Surface) {
                // Materialize an interpolated surface only where the shape
                // itself crosses this cell. The old unconditional force
                // rebuilt every node-less inherited Surface leaf down to
                // minSize: one 8 m water stamp over a single 1024 m ocean
                // leaf visited 2.4M cells. When the eight shape corners are
                // all positive and the center test above already failed, the
                // shape is outside this cell by the SDF's Lipschitz bound, so
                // there is no frontier to resolve and the coarse field stays.
                if(SDF::eval(r.shapeSDF) != SpaceType::Empty) {
                    process = true;
                }
            }
            if(process && args.refinement &&
               (args.refinement->cancelled() ||
                args.refinement->remainingNewNodes.load(
                    std::memory_order_relaxed) == 0)) {
                if (frame.node != nullptr) {
                    preserveExistingNode();
                    return;
                }
                process = false;
                r.refinementReduced = true;
                args.refinement->noteReduced();
            }
            if(process) {
                shapeChildren(frame, args, threadContext, children, updateHandler, deleteHandler);
                childrenProcessed = true;
                bool childAllocationFailed = false;
                bool childReduced = false;
                for (int i = 0; i < 8; ++i) {
                    if (children[i].allocationFailed) childAllocationFailed = true;
                    if (children[i].refinementReduced) childReduced = true;
                }
                if (childReduced) {
                    r.refinementReduced = true;
                    if (args.refinement) args.refinement->noteReduced();
                }
                if (childAllocationFailed) {
                    for (int i = 0; i < 8; ++i) {
                        if (children[i].nodeCreated && children[i].node) {
                            if (args.transaction != nullptr)
                                args.transaction->destroyCreatedSubtree(
                                    children[i].node);
                            else {
                                // Report the aborted subtree as deleted so
                                // change collectors cancel any update events
                                // already emitted by the failed child before
                                // its node memory is recycled.
                                if (deleteHandler)
                                    reportDeletedSubtree(
                                        children[i].node,
                                        frame.cube.getChild(
                                            static_cast<uint>(i)),
                                        frame.level + 1u, *allocator,
                                        deleteHandler);
                                children[i].node->clear(*allocator, NULL);
                                allocator->deallocate(children[i].node);
                            }
                            children[i].node = NULL;
                        }
                    }
                    if (frame.node != nullptr) {
                        preserveExistingNode();
                    } else {
                        r.allocationFailed = true;
                        r.resultType = SpaceType::Empty;
                        r.node = NULL;
                    }
                    r.allocationFailed = true;
                    return;
                }
            } else {
                r.shapeType = SDF::eval(r.shapeSDF);
                r.resultType = frame.type;
                for(uint i = 0; i < 8; ++i) {
                    r.resultSDF[i] = args.operation->combine(frame.sdf[i], r.shapeSDF[i]);
                }
            }
        }
    }

    if(isLeaf) {
        // The leafPass buildShapeSDF() at the top of this function already
        // filled r.shapeSDF with these eight corners: for a leaf it takes the
        // same `isLeaf || force` branch with the same cubeMin/cubeLength, and
        // nothing below touches r.shapeSDF on the leaf path. buildResultSDF
        // only reads those values, so the second corner pass is redundant
        // (perf report 29, C1).
        buildResultSDF(true, args, frame, r, children);
    } else if(process && !processed) {
        buildShapeSDF(args, frame, r, children, threadContext, false);
        buildResultSDF(false, args, frame, r, children);
    }

    // The stored result field is authoritative. Several fast paths classify a
    // cell from its center/type (preserve-solid, preserve-empty, the
    // all-INFINITY seed) and write a combined result SDF afterwards; when the
    // shape is not a perfect distance field, or the existing node was already
    // type/SDF-inconsistent, those two can disagree. A cell whose stored field
    // crosses zero MUST be Surface, otherwise both the mesh walk and the SDF
    // raymarch table skip the node (and its whole subtree) as empty/solid and
    // leave a hole in the rendered surface.
    bool promotedSurface = false;
    if(r.resultType != SpaceType::Surface
       && SDF::eval(r.resultSDF) == SpaceType::Surface) {
        r.resultType = SpaceType::Surface;
        promotedSurface = true;
    }

    bool interpolatedSurface = (frame.node == NULL)
                                && SDF::eval(frame.sdf) == SpaceType::Surface 
                                && frame.type == SpaceType::Surface
                                ;

    // A result crossing always needs a node, even when the shape itself is
    // empty here: the existing/interpolated field can still carry the surface
    // (Delete over an existing tree is the common case). Without this, a
    // Surface result could be linked into the parent's child block as NULL,
    // leaving a hole the mesh walk and the SDF raymarch both skip.
    bool createdNode = false;
    if(r.shapeType != SpaceType::Empty || interpolatedSurface
       || r.resultType == SpaceType::Surface || r.node != NULL) {
        if(r.resultType == SpaceType::Surface) {
            // Create nodes for surface results if they don't exist
            if(r.node == NULL) {
                r.node = allocateNode(frame.cube.getCenter());
                if (r.node == NULL) {
                    r.allocationFailed = true;
                    r.refinementReduced = true;
                    r.resultType = SpaceType::Empty;
                    return;
                }
                createdNode = true;
                r.nodeCreated = true;
            }

            if(r.node!= NULL) {
                // Simplification & Painting
                if(isLeaf || promotedSurface) {
                    // Leaf cells take the painter when the shape reaches them.
                    // A promoted terminal surface cell (the coarse fast paths
                    // classified it Empty/Solid from the cell centre, but the
                    // stored corner field crosses zero) is also a real surface
                    // created by this apply, so it needs the painter's material
                    // instead of an invalid inherited brush (-1). Use the
                    // shape's own corner classification here: the fast path
                    // overwrote r.shapeType from the centre test.
                    const bool paintLeaf =
                        isLeaf && r.shapeType != SpaceType::Empty;
                    const bool paintPromoted =
                        promotedSurface &&
                        SDF::eval(r.shapeSDF) != SpaceType::Empty;
                    if(paintLeaf || paintPromoted) {
                        // Painters only read the node; no SDF::getPosition.
                        paintNode();
                    }
                } else  {
                
                    if(process) {
                        // The simplifier collapses cells inside a chunk. Nodes
                        // at or above the chunk size are themselves published
                        // as coarse LoD meshes and must keep aggregating one
                        // ladder rung per size; collapsing one of them removes
                        // its whole rung (`lod == targetLod` finds nothing).
                        if (!isChunk && nodeLength < chunkSize) {
                            // Pass frame.chunkCube so the simplifier can guard chunk borders.
                            simplificationResult.emplace(args.simplifier.simplify(frame.cube, r.resultSDF, children, frame.chunkCube));
                            if(simplificationResult->isSimplified) {
                                r.selectedLod = 1u;
                            }
                        }
                        OctreeNode * childNodes[8] = {NULL,NULL,NULL,NULL,NULL,NULL,NULL,NULL};
                        bool childAllocFailed = false;
                        auto cleanupCreatedChildren = [&]() {
                            for (int c = 0; c < 8; ++c) {
                                if (children[c].nodeCreated && children[c].node &&
                                    children[c].node != r.node) {
                                    if (args.transaction != nullptr)
                                        args.transaction->destroyCreatedSubtree(
                                            children[c].node);
                                    else {
                                        if (deleteHandler)
                                            reportDeletedSubtree(
                                                children[c].node,
                                                frame.cube.getChild(
                                                    static_cast<uint>(c)),
                                                frame.level + 1u, *allocator,
                                                deleteHandler);
                                        children[c].node->clear(*allocator, NULL);
                                        allocator->deallocate(children[c].node);
                                    }
                                    children[c].node = NULL;
                                    children[c].nodeCreated = false;
                                    childNodes[c] = NULL;
                                }
                            }
                        };
                        for(uint i =0 ; i < 8 ; ++i) {
                            NodeOperationResult &child = children[i];
                            OctreeNode * childNode = child.node;
                            const BoundingCube childCube = frame.cube.getChild(i);

                            if(child.resultType != SpaceType::Surface) {
                                if(childNode == NULL) {
                                    childNode = allocateNode(childCube.getCenter());
                                    if (!childNode) {
                                        childAllocFailed = true;
                                        break;
                                    }
                                    children[i].node = childNode;
                                    children[i].nodeCreated = true;
                                }
                                if (args.transaction != nullptr)
                                    args.transaction->captureNodeForMutation(childNode);
                                childNode->setType(child.resultType);
                                childNode->setSDF(child.resultSDF);
                                childNode->setChunk(false);
                                childNode->setBrush(r.brushIndex);
                                childNode->setTextureType(r.textureType);
                                childNode->setData(r.data);
                                childNode->setLod(child.selectedLod);
                                childNode->setChunkLod(child.selectedChunkLod);
                                childNode->setHSV(child.brushHsv);
                            } else if(childNode == NULL) {
                                // Defensive: a Surface child must always own a
                                // node. The child shape call materializes one
                                // (see createdNode above), but linking NULL
                                // here would silently delete the child's whole
                                // surface subtree from the mesh and raymarch.
                                childNode = allocateNode(childCube.getCenter());
                                if (!childNode) {
                                    childAllocFailed = true;
                                    break;
                                }
                                children[i].node = childNode;
                                children[i].nodeCreated = true;
                                if (args.transaction != nullptr)
                                    args.transaction->captureNodeForMutation(childNode);
                                childNode->setType(SpaceType::Surface);
                                childNode->setSDF(child.resultSDF);
                                childNode->setChunk(child.selectedChunkLod > 0);
                                childNode->setBrush(child.brushIndex);
                                childNode->setTextureType(child.textureType);
                                childNode->setData(child.data);
                                childNode->setLod(child.selectedLod);
                                childNode->setChunkLod(child.selectedChunkLod);
                                childNode->setHSV(child.brushHsv);
                            }

                            if(frame.node != NULL && childNode == r.node) {
                                throw std::runtime_error("Infinite recursion! " + std::to_string((long) childNode) + " " + std::to_string((long)r.node) );
                            }        
                            childNodes[i] = childNode;
                        }
                        bool childrenSet = false;
                        if (!childAllocFailed) {
                            const bool hadBlock = r.node->blockId != UINT_MAX;
                            if (args.transaction != nullptr) {
                                args.transaction->captureNodeForMutation(r.node);
                                if (hadBlock) {
                                    ChildBlock* oldBlock =
                                        r.node->getBlock(*allocator);
                                    if (oldBlock != nullptr)
                                        args.transaction
                                            ->captureBlockForMutation(oldBlock);
                                }
                            }
                            childrenSet = r.node->setChildren(*allocator, childNodes);
                            if (childrenSet && args.transaction != nullptr &&
                                !hadBlock) {
                                ChildBlock* newBlock =
                                    r.node->getBlock(*allocator);
                                if (newBlock != nullptr)
                                    args.transaction->noteBlockAllocated(newBlock);
                            }
                            if (childrenSet && observeMutation) {
                                for (int ci = 0; ci < 8; ++ci) {
                                    if (childNodes[ci] != oldChildren[ci]) {
                                        childTopologyChanged = true;
                                        break;
                                    }
                                }
                            }
                        }
                        if (childAllocFailed || !childrenSet) {
                            cleanupCreatedChildren();
                            if (createdNode) {
                                if (args.transaction != nullptr)
                                    args.transaction->destroyCreatedSubtree(r.node);
                                else {
                                    if (deleteHandler)
                                        reportDeletedSubtree(
                                            r.node, frame.cube, frame.level,
                                            *allocator, deleteHandler);
                                    r.node->clear(*allocator, NULL);
                                    allocator->deallocate(r.node);
                                }
                                r.node = frame.node;
                                createdNode = false;
                            }
                            r.allocationFailed = true;
                            r.refinementReduced = true;
                            if (args.refinement) args.refinement->noteReduced();
                            if (frame.node != nullptr) {
                                preserveExistingNode();
                                return;
                            }
                            r.node = NULL;
                            r.resultType = SpaceType::Empty;
                            return;
                        }
                    }
                }
            }
        }
    }

    if(!isLeaf && childrenProcessed) {
        uint8_t selectedLod = 0;
        uint8_t selectedChunkLod = 0;

        for(uint i =0 ; i < 8 ; ++i) {
            OctreeNode * childNode = children[i].node;
            if(childNode != NULL && childNode->getType() == SpaceType::Surface) {
                const uint8_t childLod = childNode->getLod();
                const uint8_t childChunkLod = childNode->getChunkLod();
                if(childLod > 0u) {
                    selectedLod = selectedLod == 0u ?
                        childLod : glm::min(selectedLod, childLod);
                }
                if(childChunkLod > 0u) {
                    selectedChunkLod = selectedChunkLod == 0u ?
                        childChunkLod : glm::min(selectedChunkLod, childChunkLod);
                }
            }    
        }

        // The tally is authoritative for an internal cell: if no surface child
        // carries a painted brush, this node is unpainted and must stay
        // DISCARD instead of keeping a stale/default material index. Reuse the
        // simplifier's tally when it ran for this cell (same surface children).
        const BrushTally tally = simplificationResult
            ? simplificationResult->brushTally
            : Simplifier::tallyBrushes(children);
        r.brushIndex = tally.brush;
        if(isValidBrush(tally.brush)) {
            r.brushHsv = tally.hsv;
            r.textureType = tally.textureType;
            r.data = tally.data;
        }
        // A node the simplifier accepted is a terminal cell of the ladder
        // (stored lod 1). Do not overwrite that decision with min(child)+1:
        // the children still exist for later edits, but the mesh walk must
        // stop here, which is the whole point of simplification.
        if(selectedLod > 0u && r.selectedLod == 0u) {
            r.selectedLod = selectedLod + 1u;
        }
        if(selectedChunkLod > 0u) {
            r.selectedChunkLod = selectedChunkLod + 1u;
        }
    }

    // Collapse a promoted cell now that the children metadata above (LOD
    // aggregation and the brush tally) has been consumed. The node's own field
    // is the only representation left: keeping the non-surface children would
    // make the mesh and raymarch walkers descend into them and skip the
    // crossing that lives in this node's trilinear field.
    if(promotedSurface && r.node != NULL && !r.node->isLeaf()) {
        OctreeNode* removedChildren[8] = {};
        r.node->getChildren(*allocator, removedChildren);
        if (observeMutation) {
            collectSubtreeMutationCubes(r.node, frame.cube, *allocator,
                                        args.onNodeMutated);
            childTopologyChanged = true;
        }
        for(int c = 0; c < 8; ++c) {
            if(removedChildren[c] != NULL && deleteHandler) {
                reportDeletedSubtree(removedChildren[c], frame.cube.getChild(c),
                                     frame.level + 1, *allocator, deleteHandler);
            }
        }
        if (args.transaction != nullptr)
            args.transaction->clearNodeChildren(r.node);
        else
            r.node->clear(*allocator, NULL);
    }

    // Materialize this node's properties for both subdivided and terminal nodes.
    // `createdNode` also covers cells allocated on the process==false path
    // (interpolated existing surface / Surface result with no shape crossing),
    // and `promotedSurface` covers cells whose type is reconciled from their
    // result SDF after a center-based fast path. Without either, a fresh node
    // would keep init()'s all-INF SDF and a stale type, and both the
    // tessellator and the SDF raymarch would treat a real surface region as
    // empty.
    if((process || createdNode || promotedSurface) && r.node != NULL) {
        if(r.resultType != SpaceType::Surface) {
            // The node stops being a surface chunk and its children are about
            // to be recycled: report the whole subtree deleted first so the
            // scene drops its pending add / tessellation dedupe records for
            // these addresses.
            if (observeMutation && oldHadBlock) {
                collectSubtreeMutationCubes(r.node, frame.cube, *allocator,
                                            args.onNodeMutated);
                childTopologyChanged = true;
            }
            if (deleteHandler)
                reportDeletedSubtree(r.node, frame.cube, frame.level, *allocator, deleteHandler);
            if (args.transaction != nullptr)
                args.transaction->clearNodeChildren(r.node);
            else
                r.node->clear(*allocator, NULL);
        }
        if (args.transaction != nullptr)
            args.transaction->captureNodeForMutation(r.node);
        r.node->setType(r.resultType);
        r.node->setSDF(r.resultSDF);
        r.node->setChunk(isChunk);
        r.node->setLod(r.selectedLod);
        r.node->setChunkLod(r.selectedChunkLod);
        r.node->setBrush(r.brushIndex);
        r.node->setHSV(r.brushHsv);
        r.node->setTextureType(r.textureType);
        r.node->setData(r.data);

        if (observeMutation) {
            bool changed = !hadNode || createdNode || promotedSurface ||
                           childTopologyChanged;
            if (!changed && hadNode) {
                const auto bitsOf = [](float value) {
                    return std::bit_cast<std::uint32_t>(value);
                };
                changed = r.node->bits != oldBits ||
                          r.node->lod != oldLod ||
                          r.node->chunkLod != oldChunkLod ||
                          r.node->getBrush() != oldBrush ||
                          r.node->getTextureType() != oldTexture ||
                          bitsOf(r.node->getData().x) != bitsOf(oldData.x) ||
                          bitsOf(r.node->getData().y) != bitsOf(oldData.y) ||
                          bitsOf(r.node->getHSV().x) != bitsOf(oldHsv.x) ||
                          bitsOf(r.node->getHSV().y) != bitsOf(oldHsv.y) ||
                          bitsOf(r.node->getHSV().z) != bitsOf(oldHsv.z);
                if (!changed) {
                    const float* nowSdf = r.node->sdfData();
                    for (int ci = 0; ci < 8; ++ci) {
                        if (bitsOf(nowSdf[ci]) != bitsOf(oldSdf[ci])) {
                            changed = true;
                            break;
                        }
                    }
                }
            }
            materialChanged = changed;
            if (changed) args.onNodeMutated(frame.cube);
        }

        if(materialChanged && r.node->getChunkLod() > 0 && r.resultType == SpaceType::Surface) {
            ++r.node->version;
            OctreeNodeData data = OctreeNodeData(frame.level, r.node, frame.cube);
            updateHandler(data);
        }
    }
    r.nodeCreated = createdNode;
}

Octree::~Octree() {
    // stop() drains the queue and joins every worker, so no task can still
    // reference the tree or allocator. apply() is synchronous (every fork
    // waits for its children before returning), so no separate in-flight
    // counter is needed.
    threadPool.stop();
    delete allocator;
    allocator = nullptr;
}

void Octree::reset() {
    // The caller serializes against apply() (the undo path holds treeMutex;
    // scene resets join the tessellation thread first). apply() joins all of
    // its fork tasks before returning, so none can be using the allocator.
    if(root != NULL) {
        allocator->reset();
        this->root = allocator->allocate();
        if (this->root != NULL)
            this->root->init(glm::vec3(getCenter()));
        noteStructureChanged();
        std::function<void(const Octree&)> resetCallback;
        {
            std::lock_guard<std::mutex> lock(mutationCallbackMutex_);
            resetCallback = resetCallback_;
        }
        if (resetCallback) resetCallback(*this);
    }
}

std::size_t Octree::reclaimEmptySlabs() {
    if (!allocator) return 0;
    return allocator->reclaimEmptySlabs();
}

