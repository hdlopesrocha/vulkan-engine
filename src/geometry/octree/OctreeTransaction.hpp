#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/geometry/octree/ChildBlock.hpp"
#include "src/geometry/octree/OctreeNode.hpp"

class Octree;
class OctreeAllocator;

// Exact bounded unit-of-mutation transaction at the Octree mutation boundary.
//
// The transaction holds Octree::treeMutex exclusively from begin() through
// commit()/rollback(), preserving reader/writer isolation and preventing any
// other writer from interleaving with the captured unit mutation. Calls to
// Octree::apply() on the owning thread reuse that exclusive lock while the
// transaction is active; all other callers block on treeMutex as usual.
//
// Journal entries are copy-on-write snapshots of only pre-existing nodes and
// child blocks actually modified/deleted by the transaction, plus allocation
// records for transaction-owned objects and deferred pre-existing deletions.
// Rollback restores exact node/child-block payload/state/topology and root
// bounds, destroys transaction-owned allocations and leaves pre-existing
// detached objects untouched. Successful commit releases deferred objects and
// publishes one aggregated mutation notification after releasing treeMutex.
class OctreeTransaction {
public:
    struct Stats {
        std::uint64_t journalEntries = 0;
        std::uint64_t nodeSnapshots = 0;
        std::uint64_t blockSnapshots = 0;
        std::uint64_t createdNodes = 0;
        std::uint64_t createdBlocks = 0;
        std::uint64_t deferredNodes = 0;
        std::uint64_t deferredBlocks = 0;
        std::uint64_t changedCubes = 0;
        std::uint64_t journalBytes = 0;
        std::uint64_t peakJournalBytes = 0;
        double beginMs = 0.0;
        double finishMs = 0.0;
        bool rollbackSucceeded = false;
    };

    explicit OctreeTransaction(Octree& tree);
    ~OctreeTransaction();
    OctreeTransaction(const OctreeTransaction&) = delete;
    OctreeTransaction& operator=(const OctreeTransaction&) = delete;

    bool begin(std::string* error = nullptr);
    bool commit(std::string* error = nullptr);
    bool rollback(std::string* error = nullptr);

    [[nodiscard]] bool active() const {
        return active_.load(std::memory_order_acquire);
    }
    [[nodiscard]] bool committed() const {
        return committed_.load(std::memory_order_acquire);
    }
    [[nodiscard]] bool rolledBack() const {
        return rolledBack_.load(std::memory_order_acquire);
    }
    [[nodiscard]] bool rollbackSucceeded() const {
        return rollbackSucceeded_.load(std::memory_order_acquire);
    }
    [[nodiscard]] Stats stats() const;

    // True when the current thread owns this transaction's exclusive tree lock.
    [[nodiscard]] bool ownsLockForCurrentThread(const Octree& tree) const;

    // Mutation-boundary helpers called by Octree::apply()/shape()/expand().
    // All are safe from the shape worker threads active under treeMutex.
    void captureNodeForMutation(OctreeNode* node);
    void captureBlockForMutation(ChildBlock* block);
    void noteNodeAllocated(OctreeNode* node);
    void noteBlockAllocated(ChildBlock* block);
    [[nodiscard]] bool isNodeCreated(const OctreeNode* node) const;
    [[nodiscard]] bool isBlockCreated(const ChildBlock* block) const;
    void recordChangedCube(const BoundingCube& cube);
    void markStructureChanged() {
        structureChanged_.store(true, std::memory_order_release);
    }

    // Transaction-aware structural deletion. A pre-existing child block/node
    // is detached and deferred until commit (its exact state stays live for
    // rollback); transaction-created subtrees are destroyed immediately and
    // removed from the rollback allocation set.
    void clearNodeChildren(OctreeNode* node);
    void destroyCreatedSubtree(OctreeNode* node);
    void deferNodeDeletion(OctreeNode* node);
    void deferBlockDeletion(ChildBlock* block);

private:
    struct NodeSnapshot {
        OctreeNode* pointer = nullptr;
        OctreeNode saved;
    };
    struct BlockSnapshot {
        ChildBlock* pointer = nullptr;
        ChildBlock saved;
    };
    struct AllocatedNode {
        OctreeNode* pointer = nullptr;
        bool live = true;
    };
    struct AllocatedBlock {
        ChildBlock* pointer = nullptr;
        bool live = true;
    };

    void releaseJournalResourcesLocked();
    void updateJournalBytesLocked();

    Octree& tree_;
    std::unique_lock<std::shared_mutex> treeLock_;
    std::thread::id ownerThread_{};
    std::atomic<bool> active_{false};
    std::atomic<bool> committed_{false};
    std::atomic<bool> rolledBack_{false};
    std::atomic<bool> rollbackSucceeded_{false};
    std::atomic<bool> structureChanged_{false};

    glm::vec3 savedRootMin_{0.0f};
    float savedRootLength_ = 0.0f;
    OctreeNode* savedRoot_ = nullptr;
    std::uint64_t savedStructureGeneration_ = 0;
    std::uint64_t savedAllocatorActiveSlabs_ = 0;

    mutable std::recursive_mutex journalMutex_;
    std::vector<NodeSnapshot> nodeSnapshots_;
    std::unordered_map<const OctreeNode*, std::size_t> nodeSnapshotIndex_;
    std::vector<BlockSnapshot> blockSnapshots_;
    std::unordered_map<const ChildBlock*, std::size_t> blockSnapshotIndex_;
    std::vector<AllocatedNode> allocatedNodes_;
    std::unordered_map<const OctreeNode*, std::size_t> allocatedNodeIndex_;
    std::vector<AllocatedBlock> allocatedBlocks_;
    std::unordered_map<const ChildBlock*, std::size_t> allocatedBlockIndex_;
    std::vector<OctreeNode*> deferredNodes_;
    std::unordered_set<const OctreeNode*> deferredNodeSet_;
    std::vector<ChildBlock*> deferredBlocks_;
    std::unordered_set<const ChildBlock*> deferredBlockSet_;
    std::vector<BoundingCube> changedCubes_;

    std::uint64_t nodeSnapshotCount_ = 0;
    std::uint64_t blockSnapshotCount_ = 0;
    std::uint64_t createdNodeCount_ = 0;
    std::uint64_t createdBlockCount_ = 0;
    std::uint64_t deferredNodeCount_ = 0;
    std::uint64_t deferredBlockCount_ = 0;
    std::uint64_t changedCubeCount_ = 0;
    std::uint64_t journalBytes_ = 0;
    std::uint64_t peakJournalBytes_ = 0;
    double beginMs_ = 0.0;
    double finishMs_ = 0.0;
};
