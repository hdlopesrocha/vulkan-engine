#pragma once
#include "src/geometry/octree/ThreadPool.hpp"
#include "src/geometry/octree/OctreeThreadContext.hpp"
#include "src/geometry/octree/OctreeNodeFrame.hpp"
#include "src/geometry/octree/OctreeAllocator.hpp"
#include "src/geometry/octree/OctreeNodePayloadPoolStats.hpp"
#include "src/core/memory/MemoryRegionId.hpp"
#include "src/geometry/octree/OctreeMemoryStats.hpp"
#include <atomic>
#include <functional>
#include <memory>
#include <thread>
#include <mutex>
#include <vector>
#include "src/geometry/octree/NodeID.hpp"
#include "src/geometry/octree/ShapeArgs.hpp"
#include <shared_mutex>
#include "src/core/math/geometry/BoundingCube.hpp"
#include <cstdint>

class Ray;
class MemoryBudgetController;
class OctreeTransaction;

class Octree: public BoundingCube {
    public:
    // Published chunk metadata lives in src/render/scene/LodMesh.hpp (struct LoDMesh).

    float chunkSize;

    OctreeNode * root;
    typedef unsigned int uint;

    using OctreeNodeDataHandler = std::function<void(const OctreeNodeData&)>;
    using IterateHandler = std::function<bool(const Octree&, OctreeNodeData&)>;
    using IterateOrderHandler = std::function<void(const Octree&, OctreeNodeData&, uint8_t[8])>;
    using IterateThreadedHandler = std::function<bool(const Octree&, OctreeNodeData&)>;

    OctreeAllocator * allocator;
    MemoryBudgetController * memoryBudgetController_ = nullptr;
    // Declared before allocator-related state conceptually: destruction of
    // this member happens after ~Octree deletes the allocator.
    std::unique_ptr<MemoryBudgetController> ownedBudgetController_;
    std::atomic<std::uint64_t> reducedApplyCount_{0};
    std::atomic<std::uint64_t> budgetDeniedApplyCount_{0};
    ThreadPool threadPool = ThreadPool(std::thread::hardware_concurrency());
    // Read/write guard for tree structure + node data. iterate* take a shared
    // (read) lock; apply takes a unique (write) lock so traversal threads never
    // walk nodes that a concurrent brush/mesh op is mutating.
    mutable std::shared_mutex treeMutex;

    // Optional shared memory budget controller. When null, the octree owns a
    // private controller configured from the host/environment so standalone
    // trees still enforce budgets and expose accounting. Must remain valid for
    // the lifetime of the octree.
    Octree(const BoundingCube &minCube, float chunkSize,
           MemoryBudgetController* memoryBudget = nullptr);
    Octree();
    ~Octree();

    void setMemoryBudgetController(MemoryBudgetController* controller);
    MemoryBudgetController* memoryBudgetController() const {
        return memoryBudgetController_;
    }
    // Per-node byte estimate used by apply() refinement admission and by
    // placement root-budget diagnostics (node + child block + payload).
    static std::uint64_t estimatedBytesPerNode();
    void setMemoryRegion(MemoryRegionId region);
    OctreeMemoryStats memoryStats() const;
    // Counts live nodes in this tree and per axis-aligned XZ region grid of
    // `regionSizeMeters` (on-demand diagnostics; never called per frame).
    struct RegionNodeCount {
        int x = 0;
        int z = 0;
        std::uint64_t nodes = 0;
        MemoryRegionId region = kMemoryRegionGlobal;
    };
    std::vector<RegionNodeCount> countNodesByRegion(
        float regionSizeMeters, std::uint64_t* totalNodes = nullptr) const;
    std::uint64_t reducedApplyCount() const {
        return reducedApplyCount_.load(std::memory_order_relaxed);
    }
    std::uint64_t budgetDeniedApplyCount() const {
        return budgetDeniedApplyCount_.load(std::memory_order_relaxed);
    }

    void expand(const ShapeArgs &args);
    void apply(
        const SignedDistanceOperation &operation, 
        const SignedDistanceFunction &function, 
        const BrushPainter &painter, 
        const TextureCoordPainter &coordPainter,
        float minSize, 
        const Simplifier &simplifier,
        OctreeNodeDataHandler &updateHandler,
        OctreeNodeDataHandler &deleteHandler,
        const std::atomic<bool> *cancel = nullptr
    );

    void reset();
    // Releases fully empty node, child-block and payload slabs. Safe with
    // concurrent allocator operations; never frees slabs with live objects.
    std::size_t reclaimEmptySlabs();

    // Phase 4 mutation hooks: callbacks are invoked outside treeMutex after
    // tree modifications. `mutation` receives node cubes whose stored state or
    // topology changed; `reset` fires after Octree::reset(). Only one observer
    // is expected per tree (the residency manager enforces this).
    void setMutationCallback(
        std::function<void(const Octree&, const std::vector<BoundingCube>&)> cb);
    void setResetCallback(std::function<void(const Octree&)> cb);
    std::uint64_t structureGeneration() const {
        return structureGeneration_.load(std::memory_order_acquire);
    }
    void noteStructureChanged() {
        structureGeneration_.fetch_add(1, std::memory_order_acq_rel);
    }
    // Single-owner claim preventing two independent residency managers from
    // paging the same octree owner simultaneously.
    void* residencyOwner() const {
        return residencyOwner_.load(std::memory_order_acquire);
    }
    bool claimResidencyOwner(void* owner) {
        void* expected = nullptr;
        if (residencyOwner_.compare_exchange_strong(expected, owner,
                                                   std::memory_order_acq_rel))
            return true;
        return expected == owner;
    }
    void releaseResidencyOwner(void* owner) {
        void* expected = owner;
        residencyOwner_.compare_exchange_strong(expected, nullptr,
                                               std::memory_order_acq_rel);
    }
    OctreeNodePayloadPoolStats payloadPoolStats() const {
        return allocator ? allocator->payloadPoolStats()
                         : OctreeNodePayloadPoolStats{};
    }
    void shape(
        NodeOperationResult &r,
        OctreeNodeFrame frame, 
        const ShapeArgs &args, 
        OctreeThreadContext * threadContext,
        OctreeNodeDataHandler &updateHandler,
        OctreeNodeDataHandler &deleteHandler
    );
    bool intersect(const Ray& ray, glm::vec3& outPos) const;
    // Same walk under a caller-held shared treeMutex; lets a multi-call query
    // (intersect + getSdfAt gradient samples) stay one coherent read scope.
    bool intersectLocked(const Ray& ray, glm::vec3& outPos) const;
    float getSdfAt(const glm::vec3 &pos) const;
    // Value + unnormalized trilinear gradient from the same node cell used by
    // getSdfAt(). Returns false outside the root cube, on missing nodes or
    // non-finite fields/degenerate gradients. Used by CPU surface-mapping
    // chart/seed preprocessing (the GPU raymarcher uses the matching
    // rmTrilinearSdf/sdfCellNormal helpers).
    bool getSdfAndGradient(const glm::vec3 &pos, float &value, glm::vec3 &gradient) const;

    // Triangle topology (the adaptive walker) no longer lives here: it moved to
    // OctreeTriangleTessellator (src/geometry/octree/OctreeTriangleTessellator.hpp) — the
    // GPU port is src/geometry/procedural/OctreeTopologyCompute + OctreeTriangles.comp, and
    // this class owns only the SDF/octree data itself.

    // HeightRootToChunk(N): how many LoD levels a chunk can hold above its
    // tessellation frontier before reaching the chunk-size boundary, i.e.
    // floor(log2(chunkSize / minSize)) - N. >= 0 means a cell at LoD N is
    // valid: its ladder (levels 0..N) fits inside its own size band.
    // Negative means the frontier sits deeper than the chunk can represent.
    int heightRootToChunk(int lod, float minSize) const;

    bool isChunkNode(float nodeLength) const;
    bool isThreadNode(float nodeLength, float minSize, int threadSize) const;
private:
    mutable std::mutex mutationCallbackMutex_;
    std::function<void(const Octree&, const std::vector<BoundingCube>&)>
        mutationCallback_;
    std::function<void(const Octree&)> resetCallback_;
    std::atomic<std::uint64_t> structureGeneration_{1};
    std::atomic<void*> residencyOwner_{nullptr};
    std::atomic<OctreeTransaction*> activeTransaction_{nullptr};
    mutable std::mutex transactionStateMutex_;
    std::thread::id activeTransactionOwner_{};
    friend class OctreeTransaction;

    void applyImpl(
        OctreeTransaction *transaction,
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
    );
    void buildShapeSDF(const ShapeArgs &args, OctreeNodeFrame &frame, NodeOperationResult &r, NodeOperationResult children[8], OctreeThreadContext * threadContext, bool leafPass) const;
    void buildResultSDF(const bool isLeaf,const ShapeArgs &args, OctreeNodeFrame &frame, NodeOperationResult &r, NodeOperationResult children[8]) const;
    float evaluateSDF(const ShapeArgs &args, OctreeThreadContext * threadContext, glm::vec3 p) const;
    // Fills the per-apply lattice fields of args (see ShapeArgs/ShapeSdfCache).
    void configureShapeCache(ShapeArgs &args) const;
    void shapeChildren(
        const OctreeNodeFrame &frame, 
        const ShapeArgs &args, 
        OctreeThreadContext * threadContext, 
        NodeOperationResult childResult[8],
        OctreeNodeDataHandler &updateHandler,
        OctreeNodeDataHandler &deleteHandler
    );
};


// Simplifier is declared in Simplifier.hpp
