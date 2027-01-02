# `src/geometry/octree/` API

The octree world representation and its CPU build machinery: node storage, SDF apply, simplification, threaded traversal, the offline topology walk and binary serialization. The nested `residency/` module owns native chunk persistence and the bounded parallel pager; its signature-level API is in [`residency/API.md`](residency/API.md). The nested `morton/` module owns the Vulkan-free canonical Morton spatial index, hierarchical prefix intervals, world/ChunkKey lattice mapping and optional fixed cyclic traversal orders; its signature-level API is in [`morton/API.md`](morton/API.md). The nested `traversal/` module owns the Vulkan-free camera priority evaluation layer (`CameraPrioritySnapshot`, `CellPriorityInput`, `CellPriority`, `CameraPriorityEvaluator`) and Task C hierarchical work scheduler (`WorkIdentity`, `WorkCandidateInput`, `WorkItem`, `FrameBudget`, `FrameScheduleResult`, `HierarchicalWorkScheduler`); its signature-level API is in [`traversal/API.md`](traversal/API.md). The `raymarch/` module owns CPU raymarch table records (`OctreeRaymarchNode`, `OctreeRaymarchRoot`, `OctreeRaymarchTable`) and its nested `raymarch/progressive/` Task D progressive representation/schema bridge (`ProgressiveNodeSet`, `NodeSetDelta`, `ProgressiveRepresentationController`, `ProgressiveOctreeCapture`, `ProgressiveTableBuilder`, `ProgressiveTableParity`); signatures are in [`raymarch/API.md`](raymarch/API.md) and [`raymarch/progressive/API.md`](raymarch/progressive/API.md).

## Classes

### `Octree` (`Octree.hpp`)
Root `BoundingCube` plus `chunkSize`; owns nodes, the allocator, the thread pool and `treeMutex`.
- Handler typedefs: `using OctreeNodeDataHandler = std::function<void(const OctreeNodeData&)>`, `IterateHandler = std::function<bool(const Octree&, OctreeNodeData&)>`, `IterateOrderHandler = std::function<void(const Octree&, OctreeNodeData&, uint8_t[8])>`, `IterateThreadedHandler = std::function<bool(const Octree&, OctreeNodeData&)>`.
- Public fields: `float chunkSize`, `OctreeNode *root`, `OctreeAllocator *allocator`, `ThreadPool threadPool`, `mutable std::shared_mutex treeMutex`.
- `Octree(const BoundingCube &minCube, float chunkSize)`, `Octree()`, `~Octree()`
- `void expand(const ShapeArgs &args)` — grows the root around the shape; no-op for infinite fields.
- `void apply(const SignedDistanceOperation &operation, const SignedDistanceFunction &function, const BrushPainter &painter, const TextureCoordPainter &coordPainter, float minSize, const Simplifier &simplifier, OctreeNodeDataHandler &updateHandler, OctreeNodeDataHandler &deleteHandler)` — takes the exclusive tree lock, expands, configures the shape cache and runs `shape`.
- `void reset()` — when a root exists, destroys every live node/child-block/payload object, releases all slab storage, clears the shared payload pool stats/state and reinitializes the root.
- `std::size_t reclaimEmptySlabs()` — forwards to `OctreeAllocator::reclaimEmptySlabs()` (safe with concurrent allocator operations; live slabs are never reclaimed).
- Phase 4 hooks: `void setMutationCallback(std::function<void(const Octree&, const std::vector<BoundingCube>&)>)`, `void setResetCallback(std::function<void(const Octree&)>)` (invoked after mutation lock release / after reset), `std::uint64_t structureGeneration() const`, `void noteStructureChanged()`, `void* residencyOwner() const`, `bool claimResidencyOwner(void*)`, `void releaseResidencyOwner(void*)`.
- `OctreeNodePayloadPoolStats payloadPoolStats() const` — copies the allocator's persistent payload pool counters (intern calls, reusable hits, unique payloads, live references, entry/saved bytes).
- `void shape(NodeOperationResult &r, OctreeNodeFrame frame, const ShapeArgs &args, OctreeThreadContext *threadContext, OctreeNodeDataHandler &updateHandler, OctreeNodeDataHandler &deleteHandler)` — recursive build entry (also callable from the traversal).
- `bool intersect(const Ray& ray, glm::vec3& outPos) const` — nearest surface-cell hit; takes the shared lock.
- `float getSdfAt(const glm::vec3 &pos) const` — trilinearly interpolated stored field (finite-corner reconstruction for cells with unknown corners); `INFINITY` outside the root.
- `bool getSdfAndGradient(const glm::vec3 &pos, float &value, glm::vec3 &gradient) const` — stored trilinear value plus unnormalized gradient (tetrahedral finite difference when a cell has non-finite corners), matching the GPU raymarch sampler used by surface mapping.
- `int heightRootToChunk(int lod, float minSize) const` — `floor(log2(chunkSize / minSize)) - lod`; negative means the frontier is too deep for the chunk.
- `bool isChunkNode(float nodeLength) const` — `chunkSize/2 < nodeLength <= chunkSize`.
- `bool isThreadNode(float nodeLength, float minSize, int threadSize) const` — whether a node falls in the fork band `(minSize*threadSize/4, minSize*threadSize]`.

### `OctreeTransaction` (`OctreeTransaction.hpp`)
- `explicit OctreeTransaction(Octree&)`, `~OctreeTransaction()` (active destructor rolls back, logging severe rollback failure).
- `bool begin(std::string* error = nullptr)`, `bool commit(std::string* error = nullptr)`, `bool rollback(std::string* error = nullptr)` — exclusive `treeMutex` transaction lifecycle; commit frees deferred pre-existing detaches, bumps `structureGeneration` once and dispatches the aggregated mutation callback after unlocking; rollback restores root bounds/pointer, pre-existing node/child-block snapshots, `structureGeneration`, destroys transaction-owned allocations, leaves deferred pre-existing objects live and emits no mutation callback.
- `bool active() const`, `bool committed() const`, `bool rolledBack() const`, `bool rollbackSucceeded() const`, `Stats stats() const` — state/metrics (`journalEntries`, `nodeSnapshots`, `blockSnapshots`, `createdNodes`, `createdBlocks`, `deferredNodes`, `deferredBlocks`, `changedCubes`, logical `journalBytes`/`peakJournalBytes`, `beginMs`, `finishMs`, `rollbackSucceeded`).
- Mutation-boundary helpers: `captureNodeForMutation()`, `captureBlockForMutation()`, `noteNodeAllocated()`, `noteBlockAllocated()`, `isNodeCreated()`, `isBlockCreated()`, `recordChangedCube()`, `markStructureChanged()`, `clearNodeChildren()`, `destroyCreatedSubtree()`, `deferNodeDeletion()`, `deferBlockDeletion()`, `ownsLockForCurrentThread()`.
- `Octree::apply()` routes through the active transaction when the caller owns its lock; `expand()`/`shape()` use the same journal for node/child-block field writes, child topology, root growth, deferred detach and transaction-owned allocation cleanup. Rollback restores exact payload values/pointers, node bits/lod/chunkLod/version, blockId/child indices, allocator live/used/capacity accounting and structure generation; mutation callbacks are suppressed during rollback and aggregated on commit.

### `OctreeNode` (`OctreeNode.hpp`) / `OctreeNodePayload` / `OctreeNodePayloadPool`
One lattice node control record plus an immutable shared `OctreeNodePayload` (SDF corners + brush/texture/UV/HSV) interned in `OctreeNodePayloadPool`.
- Public control fields: `uint blockId`, `uint8_t bits`, `uint8_t lod`, `uint8_t chunkLod`, `uint version`. Geometry/material values are accessed through methods: `int getBrush() const`, `void setBrush(int)`, `int getTextureType() const`, `void setTextureType(int)`, `glm::vec2 getData() const`, `void setData(glm::vec2)`, `glm::vec3 getHSV() const`, `void setHSV(glm::vec3)`, `const float* sdfData() const`, `void copySdf(float out[8]) const`, `void setSDF(float value[8])`, `void setState(SpaceType, const float[8], bool chunk, uint8_t lod, uint8_t chunkLod, int brush, glm::vec3 hsv, int textureType, glm::vec2 data)`.
- `OctreeNode()`, `~OctreeNode()`, copy/move constructors and assignments (reference-counted payload retain/release), `OctreeNode * init(Vertex vert)`, `void bindPayloadPool(OctreeNodePayloadPool*)`, `void releasePayload()`.
- Existing geometry/children methods: `ChildBlock * clear(OctreeAllocator&, ChildBlock*)`, `getBlock()`, `allocate()`, `getChildren()`, `setChildren()`, `setType()`, `getType()`, `getLod()/setLod()`, `getChunkLod()/setChunkLod()`, `isChunk()/setChunk()`, `isLeaf()`.
- `struct OctreeNodePayload` (`OctreeNodePayload.hpp`): `mutable std::atomic<uint32_t> references`, `int32_t brushIndex`, `textureType`, `glm::vec2 data`, `glm::vec3 hsv`, `float sdf[8]`; copy constructor/assignment copy values with a fresh reference count.
- `class OctreeNodePayloadPool` (`OctreeNodePayloadPool.hpp`): 16-shard mutex-protected `intern(const OctreeNodePayload&)`, `retain(const OctreeNodePayload*)`, `release(const OctreeNodePayload*)`, `reset()`, `reclaimEmptySlabs()`, `stats()`; `static hashPayload()`/`payloadEqual()` canonicalize `-0` to `+0` and NaNs to one quiet NaN while keeping `+Inf/-Inf` distinct. `release()` removes the last-reference entry from its shard bucket before destroying the slot and automatically reclaims fully empty payload slabs; shard locks are always taken before the payload allocator lock. `struct OctreeNodePayloadPoolStats` has `internCalls`, `reusableHits`, `uniquePayloads`, `liveReferences`, `payloadEntryBytes`, `sharedBytesSaved`, `reservedBytes`, `usedBytes`, `capacitySlots`, `liveSlots`, `budgetDeniedCount`, `activeSlabs`, `emptySlabs`, `reclaimedSlabs`, `bytesReclaimed`, `allocationFailureCount`.
- `class OctreeNodePayloadAnalysis`: `static OctreeNodePayloadAnalysisResult analyze(const Octree&)` traverses read-only and reports `nodes`, `uniqueFullPayloads`, `uniqueSdfLattices`, `uniqueMaterialStates`, `inlineNodeBytes`, `dedupNodeBytes`, `poolEntryBytes`, `uniqueInlinePayloadBytes`, `separateSdfBytes`, `separateMaterialBytes`, `fullDedupSavedBytes`, `separateDedupSavedBytes` and `fullDedupRatio()`.

### `ChildBlock` (`ChildBlock.hpp`)
Eight child node indices (`UINT_MAX` = absent).
- Public field: `uint children[8]`.
- `ChildBlock * init()`
- `void clear(OctreeAllocator &allocator)` — recursively frees children.
- `bool isEmpty()`
- `void set(uint i, OctreeNode * node, OctreeAllocator &allocator)`, `OctreeNode * get(uint i, OctreeAllocator &allocator)`

### `OctreeAllocator` (`OctreeAllocator.hpp`)
Pooled stable-slab allocators for nodes and child blocks.
- Public fields: `Allocator<OctreeNode> nodeAllocator`, `Allocator<ChildBlock> childAllocator`.
- `OctreeAllocator()` — 1024-element slabs; destructor destroys live objects before the payload pool (payload pool member is declared before the allocators).
- `OctreeNode * allocate()` — constructs the node with its owning payload pool bound.
- `void get(OctreeNode * nodes[8], uint indices[8])`, `OctreeNode * get(uint index)`
- `OctreeNode * deallocate(OctreeNode * node)` — validates the live slot, runs `~OctreeNode` (releasing the payload reference) exactly once.
- `uint getIndex(OctreeNode * node)`
- `void reset()` — child allocator, node allocator, then payload pool reset; all live objects destroyed and all slabs released.
- `std::size_t reclaimEmptySlabs()` — reclaims fully empty node, child-block and payload slabs; returns slabs reclaimed.
- `OctreeNodePayloadPoolStats payloadPoolStats() const`, `OctreeMemoryStats memoryStats() const`, `freeNodeSlots()`, `freeChildSlots()`.

### `Allocator<T>` (`Allocator.hpp`, `Allocator.tpp`)
Stable non-compacting slab allocator with O(1) index↔pointer mapping and explicit reclamation.
- `explicit Allocator(size_t blockSize_)`, `~Allocator()` — destroys live objects and releases active slabs.
- `T* allocate()` / `template <typename... Args> T* emplace(Args&&... args)` — acquires a slot, placement-constructs T, increments slab live count/live slots and accounting (returns `nullptr` on budget/malloc denial).
- `void deallocate(T* ptr)` — validates live slot/pointer, runs `~T` once, returns the slot index to the free list and records deallocation (throws on double-free/invalid pointer).
- `uint getIndex(T* ptr)`, `T* getFromIndex(uint index)`, `void getFromIndices(T * nodes[8], uint indices[8])` — resolve only live slots in active slabs; throw on released slabs, unallocated slots or non-live pointers.
- `void reset()` — destroys live objects, releases all active slabs and keeps reusable slab-table slots.
- `bool deallocateAndReclaimIfSlabEmpty(T* ptr)` — deallocates the object and releases only its own slab if live count reaches zero (O(blockSize), no whole-table/free-list scan; used by payload pool final release).
- `std::size_t reclaimEmptySlabs()` — removes free-list indices/debug tracking for zero-live slabs, releases backing storage (`mmap`/`munmap` on POSIX, `malloc`/`free` fallback), records Task 27 slab deallocation and marks the table slot inactive; table entries are never erased or shifted, so surviving indices and reused slots keep their original `startIndex = blockIdx * blockSize` range.
- `std::size_t emptySlabCount()`, `reclaimedSlabCount()`, `bytesReclaimed()`, `AllocatorStats stats() const` (`tableSlots`, `activeSlabs`, `emptySlabs`, `reclaimedSlabs`, `capacitySlots`, `liveSlots`, `freeSlots`, `reservedBytes`, `liveBytes`, `bytesReclaimed`, `budgetDeniedCount`, `allocationFailureCount`, `blockSizeSlots`, `slotBytes`).
- Existing accessors: `setMemoryAccount`, `setMemoryRegion`, `memoryController`, `capacitySlots()`, `liveSlots()`, `freeSlots()`, `blockCount()` (active slabs), `budgetDeniedCount()`, `allocationFailureCount()`, `slotBytes()`.

### `OctreeNodeFrame` (`OctreeNodeFrame.hpp`)
Per-recursion frame: node, cube, type, level and working SDF/material state.
- Public fields: `OctreeNode* node`, `OctreeNode * iteratedNode`, `BoundingCube cube`, `SpaceType type`, `uint level`, `float sdf[8]`, `int brushIndex`, `glm::vec3 hsv`, `BoundingCube chunkCube`.
- `OctreeNodeFrame(const OctreeNodeFrame &t)`
- `OctreeNodeFrame(OctreeNode* node, OctreeNode* iteratedNode, const BoundingCube &cube, SpaceType type, uint level, float * sdf, int brushIndex, const BoundingCube &chunkCube)`

### `OctreeNodeData` (`OctreeNodeData.hpp`)
Traversal payload describing one visited node.
- Public fields: `uint level`, `OctreeNode *node`, `BoundingCube cube`.
- `OctreeNodeData(uint level, OctreeNode * node, const BoundingCube &cube)`, `OctreeNodeData(const OctreeNodeData &data) = default`, `OctreeNodeData()`

### `NodeOperationResult` (`NodeOperationResult.hpp`)
Result of combining one apply operation with a node.
- Public fields: `OctreeNode *node`, `SpaceType shapeType`, `SpaceType resultType`, `float resultSDF[8]`, `float shapeSDF[8]`, `int brushIndex`, `glm::vec3 brushHsv`, `int textureType`, `glm::vec2 data`, `uint8_t selectedLod`, `uint8_t selectedChunkLod`.
- `NodeOperationResult()`

### `ShapeArgs` (`ShapeArgs.hpp`)
Inputs of one `Octree::apply`.
- Public fields: `const SignedDistanceOperation *operation`, `const SignedDistanceFunction &function`, `const BrushPainter &painter`, `const TextureCoordPainter &coordPainter`, `const Simplifier &simplifier`, `float minSize`, `glm::vec3 cacheOrigin`, `float cacheSpacing`, `uint32_t cacheGeneration`, `const HeightFieldSurface *heightField`, `OctreeTransaction *transaction` (non-null only while an active transaction owns `treeMutex`).
- `ShapeArgs(const SignedDistanceOperation &operation, const SignedDistanceFunction &function, const BrushPainter &painter, const TextureCoordPainter &coordPainter, const Simplifier &simplifier, float minSize)`

### `ShapeSdfCache` (`ShapeSdfCache.hpp`)
Per-thread, generation-tagged lattice cache for SDF values and heightfield columns.
- Constants: `static constexpr uint32_t kAxisBits = 21`, `static constexpr uint64_t kAxisLimit = 1ull << kAxisBits`, `static constexpr uint64_t kAxisMask = kAxisLimit - 1`.
- `static uint64_t pack(int64_t x, int64_t y, int64_t z)` — packs a 21-bit-per-axis lattice index.
- `void beginGeneration(uint32_t generation)` — switches generation; generation `0` disables the lattice table.
- `bool find(uint64_t key, float &out) const`, `void insert(uint64_t key, float value)`
- `tsl::robin_map<glm::vec3, float>& fallback()` — slow path for non-lattice positions.
- `bool findColumn(const glm::vec2 &key, HeightFieldColumn &out) const`, `void insertColumn(const glm::vec2 &key, const HeightFieldColumn &value)`

### `OctreeThreadContext` (`OctreeThreadContext.hpp`)
Reusable per-thread apply context.
- Public field: `ShapeSdfCache shapeSdfCache`.

### `Simplifier` (`Simplifier.hpp`)
Decides whether eight children can collapse into their parent.
- `Simplifier(float toleranceMultiplier)`
- `static BrushTally tallyBrushes(const NodeOperationResult * children)` — allocation-free parent material aggregation.
- `SimplificationResult simplify(const BoundingCube &cube, const float * sdf, NodeOperationResult * children, const BoundingCube& chunkCube) const` — rejects mixed materials, direct chunk children and coarse-boundary crossings; checks re-interpolation against `cube.getLengthX() * toleranceMultiplier`.

### `OctreeTriangleTessellator` (`OctreeTriangleTessellator.hpp`)
CPU adaptive Surface Nets topology walk; reference/offline path only.
- `explicit OctreeTriangleTessellator(const Octree &octree)`
- `void iterateTriangles(OctreeNode * from, const BoundingCube &fromCube, OctreeNodeTriangleHandler &func, int targetLod, const std::function<CellVertex(OctreeNode*, const BoundingCube&)>& vertexFn)` — `targetLod` is the `+1`-shifted stored level (`0` = legacy full walk); `vertexFn` is required.

### `EdgeCell` (`EdgeCell.hpp`)
One cell visited by the topology walk.
- Public fields: `OctreeNode *node`, `BoundingCube cube`.
- `bool isSurface() const` — surface node with corner samples actually straddling the surface.
- `static bool ownerLess(const EdgeCell &a, const EdgeCell &b)` — deterministic segment ownership: finest cube, then position, then node pointer.

### `EdgeSpan` (`EdgeSpan.hpp`)
One sampled sub-span of a cube edge.
- Public fields: `int axis`, `int u`, `int v`, `float fixedU`, `float fixedV`, `float start`, `float end`, `float eps`, `float sampleOffset`.
- `static EdgeSpan fromCellEdge(int edgeIndex, const BoundingCube &cellCube, float rootLength)`
- `glm::vec3 point(float t) const`
- `glm::vec3 samplePoint(float t, int quadrant) const` — nudges into the intended quadrant cell.

### `CellVertex` (`CellVertex.hpp`)
Surface point/normal of one cell; material stays on the node.
- Public fields: `glm::vec3 position`, `glm::vec3 normal`.

### `OctreeNodeTriangleHandler` (`OctreeNodeTriangleHandler.hpp`)
Receives triangles from the walk.
- Public field: `long * count`.
- `OctreeNodeTriangleHandler(long * count)`
- `virtual void handle(OctreeNode &o0, OctreeNode &o1, OctreeNode &o2, const CellVertex &v0, const CellVertex &v1, const CellVertex &v2) = 0`

### `Tesselator` (`Tesselator.hpp`)
Collects the triangles of one node into a `Geometry`; inherits `OctreeNodeTriangleHandler`.
- Public field: `Geometry geometry`.
- `Tesselator(long * count)`
- `void handle(OctreeNode &o0, OctreeNode &o1, OctreeNode &o2, const CellVertex &v0, const CellVertex &v1, const CellVertex &v2) override`

### `IteratorHandler` (`IteratorHandler.hpp`)
Multithreaded traversal driver.
- `void iterateMultiThreaded(const Octree &tree, OctreeNodeData &params, ThreadPool& pool, const Octree::IterateHandler &iterateHandler, const Octree::IterateOrderHandler &getOrderHandler, const Octree::IterateThreadedHandler &iterateThreadedHandler)`

### `ThreadPool` (`ThreadPool.hpp`, `ThreadPool.tpp`)
Cooperative fork-join thread pool.
- `explicit ThreadPool(size_t threads)`, `~ThreadPool()`
- `template<class F, class... Args> auto enqueue(F&& f, Args&&... args) -> std::future<std::invoke_result_t<F, Args...>>` — throws `std::runtime_error` after `stop()`.
- `template<typename T> T getCooperative(std::future<T>& fut)` — waits while draining queued tasks to avoid fork-join starvation.
- `void stop()` — idempotent, drains the queue and joins workers; call before destroying referenced state.
- `bool runOneTask()` — pops/runs one task; false when empty.

### `SmallFunction` (`SmallFunction.hpp`)
Move-only type-erased callable with a 48-byte inline buffer.
- `SmallFunction()`; `template <typename F> SmallFunction(F&& f)`
- `SmallFunction(SmallFunction&&) noexcept`, `SmallFunction& operator=(SmallFunction&&) noexcept`
- Copy construction/assignment deleted.
- `~SmallFunction()`
- `void operator()()`

### `OctreeSharedLock` (`OctreeSharedLock.hpp`)
Nesting-aware shared read guard for `Octree::treeMutex`.
- `explicit OctreeSharedLock(std::shared_mutex &m)` — only the outermost guard locks.
- `~OctreeSharedLock()`
- Copy construction/assignment deleted.

### `UniqueChangeCollector` (`UniqueChangeCollector.hpp`)
Deduplicates per-node add/delete events from apply traversals.
- `UniqueChangeCollector()`
- Public fields: `Octree::OctreeNodeDataHandler updateHandler`, `Octree::OctreeNodeDataHandler deleteHandler`.
- `void dispatch(const Octree::OctreeNodeDataHandler& onAdded, const Octree::OctreeNodeDataHandler& onDeleted)` — replays the final state once per node on the calling thread and empties the set.
- `void clear()`
- `size_t size() const`

### `OctreeFile` (`OctreeFile.hpp`)
Whole-tree binary stream serialization.
- `OctreeFile(Octree * tree, std::string filename)`
- `void writeToStream(std::ostream& out)`
- `void readFromStream(std::istream& in)`

### `OctreeNodeFile` (`OctreeNodeFile.hpp`)
Per-node/chunk file serialization; friend of `OctreeFile`.
- `OctreeNodeFile(Octree * tree, OctreeNode * node, std::string filename)`
- `void save()`
- `void load(const BoundingCube &cube)`

### Task 27 memory integration additions

- `Octree(const BoundingCube&, float chunkSize, MemoryBudgetController* = nullptr)`, `Octree()`; `setMemoryBudgetController(MemoryBudgetController*)`, `memoryBudgetController()`, `static std::uint64_t estimatedBytesPerNode()` (shared per-node byte estimate for apply refinement admission and placement root-budget diagnostics), `setMemoryRegion(MemoryRegionId)`, `memoryStats() -> OctreeMemoryStats`, `countNodesByRegion(float regionSizeMeters, uint64_t* totalNodes = nullptr)`, `reducedApplyCount()`, `budgetDeniedApplyCount()`.
- `Octree::apply(..., OctreeNodeDataHandler& updateHandler, OctreeNodeDataHandler& deleteHandler, const std::atomic<bool>* cancel = nullptr)`.
- `OctreeAllocator`: `setMemoryBudgetController(MemoryBudgetController*)`, `setMemoryRegion(MemoryRegionId)`, `memoryBudgetController()`, `memoryStats()`, `reclaimEmptySlabs()`, `freeNodeSlots()`, `freeChildSlots()`; destructor destroys live nodes before the payload pool.
- `Allocator<T>`: `setMemoryAccount(MemoryBudgetController*, MemoryCategory, MemorySubsystem, MemoryRegionId = 0)`, `setMemoryRegion`, `memoryController()`, `capacitySlots()`, `liveSlots()`, `freeSlots()`, `blockCount()` (active slabs), `reclaimEmptySlabs()`, `emptySlabCount()`, `reclaimedSlabCount()`, `bytesReclaimed()`, `stats()`, `budgetDeniedCount()`, `allocationFailureCount()`; `allocate()`/`emplace()` construct T and return `nullptr` on budget/malloc denial (callers handle cleanly).
- `OctreeNode::setChildren(OctreeAllocator&, OctreeNode* [8])` returns `bool` (false on child-block budget denial, leaving existing block unchanged).
- `OctreeNodePayloadPool`: `setMemoryAccount(MemoryBudgetController*, MemoryRegionId = 0)`, `reclaimEmptySlabs()`; payload slabs are automatically reclaimed after their final entry reference is removed from its shard bucket. `OctreeNodePayloadPoolStats` adds `reservedBytes`, `usedBytes`, `capacitySlots`, `liveSlots`, `budgetDeniedCount`, `activeSlabs`, `emptySlabs`, `reclaimedSlabs`, `bytesReclaimed`, `allocationFailureCount`.
- `ShapeArgs`: `refinement` (`OctreeRefinementControl*`), `trimShapeCache`; `NodeOperationResult`: `nodeCreated`, `allocationFailed`, `refinementReduced`.
- `ShapeSdfCache`: `retainedBytes()`, `trim()`.
- `OctreeMemoryStats`: `nodeLive`, `nodeCapacity`, `nodeBlocks`, `nodeEmptySlabs`, `nodeReclaimedSlabs`, `nodeReservedBytes`, `nodeLiveBytes`, `nodeReclaimedBytes`, `childLive`, `childCapacity`, `childBlocks`, `childEmptySlabs`, `childReclaimedSlabs`, `childReservedBytes`, `childLiveBytes`, `childReclaimedBytes`, `payloadUnique`, `payloadLiveReferences`, `payloadSlots`, `payloadCapacitySlots`, `payloadSharedBytesSaved`, `payloadActiveSlabs`, `payloadEmptySlabs`, `payloadReclaimedSlabs`, `payloadReservedBytes`, `payloadUsedBytes`, `payloadReclaimedBytes`, aggregate `activeSlabs`, `emptySlabs`, `reclaimedSlabs`, `reservedBytes`, `usedBytes`, `liveBytes`, `bytesReclaimed`, `budgetDeniedCount`, `allocationFailureCount`.
- `AllocatorStats` (`AllocatorStats.hpp`): stable-slab diagnostics snapshot.

## Structs and enums

| Type | Header | Fields / values | Notes |
| --- | --- | --- | --- |
| `SpaceType` | `SpaceType.hpp` | `Empty`, `Surface`, `Solid` | Unscoped node classification. |
| `NodeID` | `NodeID.hpp` | `using NodeID = uintptr_t` | Change-collector key; allocator addresses are recycled, so entries are replaced rather than version-compared. |
| `BrushTally` | `BrushTally.hpp` | `int brush = DISCARD_BRUSH_INDEX`, `glm::vec3 hsv`, `int textureType`, `glm::vec2 data` | Parent material inherited from the last painted surface child. |
| `SimplificationResult` | `SimplificationResult.hpp` | `bool isSimplified`, `BrushTally brushTally` | Constructor `SimplificationResult(bool simplified)`; tally is filled even when collapse is rejected. |
| `Model3DVersion` | `Model3DVersion.hpp` | `uint32_t meshId = UINT32_MAX`, `uint version = 0` | Tracks an `IndirectRenderer` slot against its source node revision. |
| `OctreeNodeSerialized` | `OctreeNodeSerialized.hpp` | `float sdf[8]`, `uint children[8]`, `int brushIndex`, `int textureType`, `glm::vec2 data`, `glm::vec3 hsv`, `uint8_t bits`, `uint8_t lod`, `uint8_t chunkLod` | `#pragma pack(16)` disk record. |
| `OctreeSerialized` | `OctreeSerialized.hpp` | `glm::vec3 min`, `float length`, `float chunkSize` | `#pragma pack(16)` tree header. |
| `UINT_MAX_ARRAY` | `ChildBlock.hpp` | `const uint[8]` of `UINT_MAX` | Empty-child sentinel table. |

## Free functions

None.

## Contracts

- `treeMutex` is shared for traversals and exclusive for `apply`; `OctreeSharedLock` takes the shared lock only at the outermost nesting depth because `std::shared_mutex` is not recursive.
- Workers must use their own `OctreeThreadContext`; the shape cache is generation-tagged, so a new apply invalidates it without clearing storage. A `cacheGeneration` of `0` means "not in an apply".
- Node/block addresses are recycled. Change collectors key on `NodeID` and replace entries; do not compare stored versions through a recycled pointer.
- Stable-slab reclamation preserves live `ChildBlock::children[8]` indices and `OctreeNode::blockId` values: slab table entries are never erased, shifted or compacted. Released slots stay rejected by `getFromIndex`/`getFromIndices`/`getIndex` while inactive; when an empty slot is reused it keeps its original index range (there is no generation tag inside the 32-bit index, so callers must drop stale indices before reuse). `reset()` destroys live objects and releases all slabs; `deallocate()` runs `~T` exactly once. Task 27 slab capacity/reclamation and object counters balance exactly across normal frees, reclamation, reset and destruction.
- Stored `lod`/`chunkLod` are `+1` shifted (`0` = unset); `heightRootToChunk`, `isChunkNode` and the walker use that representation consistently.
- The CPU triangle walker is the offline reference used by `src/world/scenes/export/BlenderExport.cpp`; runtime chunk vertices are written by `shaders/computation/octree/OctreeTriangles.comp` through `src/render/passes/octree/OctreeTopologyCompute`. Keep the topology rules in sync with the shader.
- Parent API: [../math/API.md](../math/API.md) and [../math/geometry/API.md](../math/geometry/API.md). Consumers: [../services/API.md](../services/API.md), [../server/API.md](../server/API.md). Design notes: [../docs/handbook/chapters/geometry/09-octree-and-meshing.tex](../docs/handbook/chapters/geometry/09-octree-and-meshing.tex), [../docs/specs/blender_export.md](../docs/specs/blender_export.md).

## Adaptive compression subsystem (`compression/`)

The adaptive compression subsystem lives in `compression/` with its own
[README](compression/README.md) and [API](compression/API.md). It snapshots an
octree to `SdfSourceTree`, builds `SdfCompressedOctree` template/instance
documents with exact recursive structural dedup, Symbol Dictionary, Fourier,
Wavelet, LowRank, progressive residuals and hybrid rate-distortion selection,
and provides error/LOD evaluation, Copy-on-Write/incremental editing, validated
serialization and GPU table packing. The original octree and 96-byte raymarch
node table remain the authoritative fallback; full GPU traversal dispatch of
compressed templates is not yet enabled (see
`docs/advanced_sdf_compression.tex`).

## Native chunk residency subsystem (`residency/`)

Phases 1--2 of disk-backed chunk residency live in `residency/` with their own
[README](residency/README.md) and [API](residency/API.md):
`ChunkKey`, `ChunkStoreManifest`/`ChunkStore`, `ChunkFileHeader`,
`ChunkSnapshot`/`ChunkSnapshotBuilder`, `ChunkCodec` (`OCTREE_GZIP` canonical
pre-order records + gzip, `SDFCMP01_NATIVE` exact bytes), `ChunkSource` and the
bounded parallel `ChunkPager` (independent save/load worker pools, priority
descriptor queues, coalescing, revision ledger, atomic publication and
diagnostics). Phase 3 Option A stable-slab reclamation exists in
`Allocator<T>`/`OctreeAllocator`/`OctreeNodePayloadPool` (see above), and
Phase 4 adds the optional `ChunkResidencyManager`/`ChunkOctreeAttachment`
lifecycle (transactional page-out/page-in, access guards, explicit
external-consumer gate, Task 27 region/scratch/pressure integration and
mutation hooks) plus default-off `LocalScene` ownership; no Phase 5 renderer/
Vulkan/GPU integration, production gate provider or `ChunkManager` change is
part of this module yet.

### Phase 5 helpers
- `bool Octree::intersectLocked(const Ray&, glm::vec3& outPos) const` — same walk as `intersect` when the caller already holds a shared `treeMutex`.
- `size_t UniqueChangeCollector::discardCube(const glm::vec3& min, float length)` — erase pending entries whose stored cube lies inside the target chunk cube without dereferencing `OctreeNode*`.

## Clipped shape traversal note

`Octree::apply`/`shape` descends through clipped `SignedDistanceFunction`s
whose centre sample is `INFINITY` when `check(cube) != Disjoint`, allowing a
local `MoonTerrainRegionSdf` refinement sphere inside a larger persistent root.
Existing finite SDF behaviour and the `OctreeNode` payload format are unchanged.
