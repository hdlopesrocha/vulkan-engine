# `src/core/memory/` API

## Categories, subsystems and regions

- `enum class MemoryCategory : uint8_t { AuthoritativeWorld, ReconstructibleDerived, Transient, GpuResident, Count }`
  - `kMemoryCategoryCount`, `memoryCategoryName/Key`, `memoryCategoryIsCpu`.
- `enum class MemorySubsystem : uint8_t { Octree, SdfPayload, SdfCache, Terrain, Vegetation, WorldGeneration, Streaming, Rendering, Assets, Ecology, Geology, Ui, Other, Count }`
  - `kMemorySubsystemCount`, `memorySubsystemName/Key`, `memorySubsystemFromKey`.
- `using MemoryRegionId = uint64_t`; `kMemoryRegionGlobal = 0`; `MemoryRegionId memoryRegionIdFromKey(const char* key)`.
- `enum class MemoryPressureLevel : uint8_t { Normal, Elevated, High, Critical, Count }`
  - `memoryPressureLevelName/Key`.
- `enum class MemoryAllocationOutcome : uint8_t { Granted, Deferred, ReducedDetail, EvictedReconstructible, Failed, Count }`
  - `memoryAllocationOutcomeName/Key`.
- `enum class MemoryRequestPriority : uint8_t { Speculative, Background, Normal, High, Emergency, Count }`
  - `memoryRequestPriorityName`.

## Request, result and policy

- `MemoryAllocationRequest`: `bytes`, `minimumBytes`, `category`, `subsystem`, `region`, `priority`, `gpu`, `authoritative`, `reconstructible`, `allowEvictReconstructible`, `allowDetailReduction`, `deferrable`, `description`; `sanitize()`.
- `MemoryAdmissionResult`: `outcome`, `grantedBytes`, `requestedBytes`, `detailScale`, `evictedBytes`, `evictedProvider`, `diagnostic`, `reservation`; `admitted()`.
- `MemoryReservation`: `active()`, `reservedBytes()`, `id()`, `commit(allocatedBytes, usedBytes=0)`, `cancel()`; move-only.
- `MemoryWorkloadPolicy`: `level`, `detailScale`, `backgroundScale`, `allowSpeculative`, `allowBackgroundRefinement`, `allowNonEssentialStreaming`, `allowNewCaches`, `evictUnusedCaches`, `evictDistantDetail`, `rejectExpensiveNewAllocations`.

## Accounting

- `MemoryAccounting`:
  - `recordAllocation(allocatedBytes, usedBytes, reservedBytes, category, subsystem, region = 0)`
  - `recordDeallocation(allocatedBytes, usedBytes, reservedBytes, category, subsystem, region = 0)`
  - `recordUsedDelta(category, subsystem, region, deltaUsed)`
  - `recordObjectAllocation(count = 1)`, `recordObjectDeallocation(count = 1)`
  - `recordReservation(bytes, gpu)`, `releaseReservation(bytes, gpu)`
  - `recordSharedBytesSaved(bytes)`
  - `fillSnapshot(MemoryAccountingSnapshot&) const`, `resetPeaks()`
  - `categoryAllocated(category)`, `subsystemAllocated(subsystem)`, `totalAllocated()`, `gpuAllocated()`, `cpuAllocated()`, `pendingReservationBytes(gpu)`, `regionAllocated(region, subsystem)`, `allocationCount()`, `deallocationCount()`.
- `MemoryAccountingSnapshot`: totals (`allocatedBytes`, `usedBytes`, `reservedBytes`, `cpuAllocatedBytes`, `gpuAllocatedBytes`, peaks, counts, `pendingAdmissionBytes`, `sharedBytesSaved`, category sums, budget/pressure/host/process fields, admission/eviction counters, `lastDiagnostic`), nested `Usage`, `CategoryUsage`, `SubsystemUsage`, `RegionUsage`, `CacheUsage`; arrays `categories`, `subsystems`, vectors `regions`, `caches`.

## Reclaim and residency

- `MemoryReclaimProvider`: `memoryReclaimName()`, `memoryReclaimSubsystem()`, `memoryReclaimCategory()` (default ReconstructibleDerived), `memoryReclaimRegion()`, `memoryReclaimableBytes()`, `memoryCacheBytes()`, `memoryCacheEntries()`, `memoryReclaim(targetBytes, urgent) -> Result{bytesFreed, entriesEvicted}`.
- `MemoryRegionResidency`:
  - nested `RegionState { Unloaded, Loading, Resident, Evicted, Failed }`, `RegionRecord`, `EvictionCandidate`.
  - `RegionRecord` Phase 4 persistence fields: `persisted`, `durableCurrent`, `pagingOut`, `pagingIn`, `currentRevision`, `persistedRevision`, `persistedFileBytes`, `persistedFileCrc32`, `durability` (plus existing fields).
  - `registerRegion(record, keepRuntime=true)` (preserves state/generation/lastUse/inFlight/pins/activeUsers/paging flags), `eraseRegion(id)`, `clear()`, `setState`, `setInFlight`, `setAuthoritative`, `setUnsavedChanges`, `setBytes`, `touch(id, cameraDistance=-1)`, `pin/unpin`, `acquireUser/releaseUser`, `recordLoaded`, `beginPageOut`, `completePageOut`, `abortPageOut`, `beginPageIn`, `completePageIn(id, bytes)`, `abortPageIn(id, failed=false)`, `setPersistence(id, currentRevision, persistedRevision, persisted, durableCurrent, fileBytes, fileCrc32, durability)`, `find(id, out)`, `records()`, `totalBytes()`, `selectEvictionCandidates(targetBytes, subsystem, maxCount)`, `evictSafe(targetBytes, subsystem, maxCount, outCount=nullptr)`, `isEvictable(record)` (always rejects `AuthoritativeWorld`).

## Budget controller and diagnostics

- `MemoryBudgetConfig`: `cpuBudgetBytes`, `gpuBudgetBytes`, `totalEngineBudgetBytes`, `safetyMarginFraction`, `emergencyHeadroomFraction`, `emergencyHeadroomBytes`, `elevatedThreshold`, `highThreshold`, `criticalThreshold`, `hysteresisFraction`, `recoveryHoldSamples`, `pressureUpdateIntervalMs`, `elevatedBackgroundScale`, `highDetailScale`, `highBackgroundScale`, `criticalDetailScale`, `criticalRejectBackground`, `defaultRegionBudgetBytes`, `subsystemBudgetBytes`; `defaultsFromHost()`, `fromEnvironment()`, `sanitize()`, `subsystemLimit`, `setSubsystemLimit`, `emergencyHeadroomFor(budget)`.
- `HostMemoryInfo`: `totalBytes`, `availableBytes`, `totalReliable`, `availableReliable`, `source`; `readHostMemoryInfo()`, `currentProcessResidentBytes()`.
- `MemoryBudgetController`:
  - `configure(config)`, `reconfigureFromEnvironment()`, `config()`, setters `setCpuBudgetBytes`, `setGpuBudgetBytes`, `setTotalEngineBudgetBytes`, `setSubsystemBudget`, `setDefaultRegionBudget`, `refreshHostMemory()`
  - `accounting()`, `gpuAccounting()`, `regionResidency()`
  - `admit(request) -> MemoryAdmissionResult`, `commitReservation(id, allocated, used)`, `cancelReservation(id)`
  - `registerReclaimProvider(provider)`, `unregisterReclaimProvider(provider)`, `reclaimReconstructible(targetBytes, urgent, subsystem=Other)`
  - `updatePressure(force=false)`, `performMaintenance()`, `pressureLevel()`, `pressureRatio()`, `workloadPolicy()`, `snapshot()`
  - `admissionCount(outcome)`, `evictionCount()`, `evictedBytes()`, `lastDiagnostic()`
  - `effectiveCpuUsableBytes()`, `effectiveGpuUsableBytes()`, `admissionHeadroom(request)`.
- `MemoryDiagnostics`: `formatText(snapshot, gpu=nullptr)`, `formatJson(snapshot, gpu=nullptr)`.

## GPU accounting

- `enum class GpuResourceKind : uint8_t { Buffer, Image, Texture, AccelerationStructure, Staging, TempGpu, Other, Count }`; `kGpuResourceKindCount`, `gpuResourceKindName`.
- `GpuMemoryAccounting`: `recordAllocation(handle, kind, bytes)`, `recordDeallocation(handle)`, `markDeferredDestroy(handle, fenceSerial)`, `completeDeferredDestroy(handle)`, `recordDeferredDestroyBytes(bytes, fenceSerial)`, `completeDeferredDestroyBytes(bytes)`, `setDriverHeapBudget(usage, budget, size)`, `setStaging(capacity, inUse)`, `setUploadsInFlight(count)`, `snapshot()`, `pendingDestructionBytes()`, `reset()`.
- `GpuMemoryAccounting::Snapshot`: `trackedAllocatedBytes`, `pendingDestructionBytes`, `liveResourceCount`, counts, driver heap usage/budget/size/known, staging capacity/inUse, uploadsInFlight, per-kind `Usage`.

## Existing integrations

- `Octree(const BoundingCube&, float, MemoryBudgetController* = nullptr)`, `setMemoryBudgetController`, `memoryBudgetController`, `setMemoryRegion`, `memoryStats() -> OctreeMemoryStats`, `countNodesByRegion(regionSize, totalNodes=nullptr)`, `reducedApplyCount()`, `budgetDeniedApplyCount()`; `apply(..., const std::atomic<bool>* cancel = nullptr)`.
- `OctreeAllocator`: `setMemoryBudgetController`, `setMemoryRegion`, `memoryController()`, `memoryRegion()`, `memoryStats()`, `reclaimEmptySlabs()`, `freeNodeSlots()`, `freeChildSlots()`; `Octree::setMemoryBudgetController()` also migrates existing live slab reservations from a private owned controller to the new shared controller once (node/child in `Octree`, payload in `SdfPayload`).
- Stable-slab reclamation accounting: `Allocator<T>::reclaimEmptySlabs()`/`reset()`/destructor record exact slab capacity deallocation (`recordDeallocation(bytes, 0, bytes)`) and balanced object deallocation/used-byte deltas; `OctreeNodePayloadPool` reclaims empty payload slabs after final reference release; `AllocatorStats`, `OctreeNodePayloadPoolStats` and `OctreeMemoryStats` expose active/empty/reclaimed slabs and reserved/live/reclaimed bytes while category/subsystem/region stay `AuthoritativeWorld`/`Octree` or `SdfPayload`.
- `VulkanResourceManager`: `setGpuMemoryAccounting`, `setMemoryBudgetController`.
- `VulkanApp`: `setMemoryBudgetController`, `gpuMemoryAccounting()`, `syncGpuMemoryAccounting()`, `gpuMemorySnapshot()`.
