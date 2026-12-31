# `src/geometry/octree/residency/` API

Signature-level reference for the Vulkan-free native chunk storage and bounded
parallel pager. See [README.md](README.md) for the file map, durable format,
worker topology and bounds.

## Value / error types

### `ChunkKey` (`ChunkKey.hpp`)
Stable integer durable identity.
- Public fields: `std::uint64_t worldIdHash`, `std::uint32_t layerId`, `std::int32_t gridX`, `gridY`, `gridZ`, `std::uint32_t chunkLevel`.
- `bool operator==(const ChunkKey&) const` / `operator!=`, comparisons `<`, `>`, `<=`, `>=`.
- `std::uint64_t stableHash() const` — deterministic FNV-1a over little-endian fields.
- `struct ChunkKey::Hash { std::size_t operator()(const ChunkKey&) const; }`.

### `ChunkErrorCode` (`ChunkErrorCode.hpp`)
`enum class ChunkErrorCode : std::uint32_t` with codes: `Ok`, `InvalidArgument`, `UnknownSource`, `AlreadyRegistered`, `ManifestInvalid`, `ManifestVersionUnsupported`, `ChunkNotFound`, `HeaderTruncated`, `HeaderInvalid`, `HeaderChecksumMismatch`, `UnsupportedContainerVersion`, `UnsupportedFlags`, `UnsupportedPayloadKind`, `UnsupportedCodec`, `UnsupportedPayloadVersion`, `IdentityMismatch`, `LayerMismatch`, `WorldMismatch`, `KeyMismatch`, `BoundsMismatch`, `SizeMismatch`, `SizeOverflow`, `SizeLimitExceeded`, `NodeCountLimitExceeded`, `PayloadTruncated`, `PayloadCorrupt`, `PayloadChecksumMismatch`, `CompressionError`, `DecompressionError`, `InvalidSnapshot`, `InvalidTopology`, `LoadStale`, `StaleRevision`, `Cancelled`, `QueueFull`, `MemoryBudgetUnavailable`, `PagerStopped`, `IoOpenFailed`, `IoWriteFailed`, `IoFsyncFailed`, `IoCloseFailed`, `IoRenameFailed`, `IoDirectorySyncFailed`, `PublicationGuardRejected`, `InvalidState`, `UnsupportedOperation`, `InternalError`.
- `inline constexpr const char* chunkErrorCodeName(ChunkErrorCode)`.

### `ChunkError` (`ChunkError.hpp/.cpp`)
- Public fields: `ChunkErrorCode code = Ok`, `ChunkKey key`, `std::uint64_t revision = 0`, `std::string message`.
- `bool ok() const`, `explicit operator bool() const`.
- `static ChunkError success()`.
- `static ChunkError failure(ChunkErrorCode, const std::string& message, const ChunkKey& = {}, std::uint64_t revision = 0)`.
- `std::string toString() const`.

### `ChunkResult` (`ChunkResult.hpp`)
- Public fields: `bool success = false`, `ChunkError error`.
- `explicit operator bool() const`.
- `static ChunkResult ok()`, `static ChunkResult fail(const ChunkError&)`, `static ChunkResult fail(ChunkErrorCode, const std::string& message, const ChunkKey& = {}, std::uint64_t revision = 0)`.

### Enums (`ChunkPayloadKind.hpp`, `ChunkCodecId.hpp`, `ChunkPriority.hpp`, `ChunkSaveState.hpp`, `ChunkLoadState.hpp`)
- `enum class ChunkPayloadKind : std::uint32_t { OctreeGzip = 0, SdfCmp01Native = 1 }`; `chunkPayloadKindName()`.
- `enum class ChunkCodecId : std::uint32_t { None = 0, Gzip = 1 }`; `chunkCodecIdName()`.
- `enum class ChunkPriority : std::uint8_t { Background = 0, Prefetch = 1, Normal = 2, High = 3, Critical = 4 }` (higher served first; FIFO ties).
- `enum class ChunkSaveState : std::uint8_t { Clean, Dirty, Queued, Saving, Failed }`; `chunkSaveStateName()`.
- `enum class ChunkLoadState : std::uint8_t { Idle, Queued, Loading, Completed, Failed }`; `chunkLoadStateName()`.

### `ChunkNodeRecord` (`ChunkNodeRecord.hpp`)
POD field-semantics mirror of `OctreeNodeSerialized` (96 serialized bytes; no raw pointers/indices).
- Constants: `static constexpr std::uint32_t kNoChild = 0xFFFFFFFFu`, `kSerializedBytes = 96`, `kFieldBytes = 96`.
- Public fields: `std::array<std::uint32_t, 8> sdfBits`; `std::array<std::uint32_t, 8> children` (local pre-order indices or `kNoChild`); `std::int32_t brushIndex`; `std::int32_t textureType`; `std::array<std::uint32_t, 2> dataBits`; `std::array<std::uint32_t, 3> hsvBits`; `std::uint8_t bits`, `lod`, `chunkLod`; defaulted `operator==`.

## Snapshot and serialization

### `ChunkSnapshot` (`ChunkSnapshot.hpp/.cpp`)
Immutable detached chunk value.
- Public fields: `ChunkKey key`; `glm::vec3 cubeMin`; `float cubeLength`; `std::uint64_t revision`; `ChunkPayloadKind payloadKind`; `std::uint32_t payloadVersion`; `std::vector<ChunkNodeRecord> nodes`; `std::vector<std::uint32_t> nodeVersions`; `std::vector<std::uint8_t> nativeBytes`.
- `bool operator==(const ChunkSnapshot&) const = default`.
- `ChunkError validate() const` — bounds, topology/pre-order reachability/cycle/duplicate/unreachable, version alignment, native SDFCMP01 magic/version/full deserialize validation.
- `std::uint64_t nodeCount() const`; `std::uint64_t estimatedBytes() const`.
- `static ChunkResult createEmpty(const ChunkKey&, const glm::vec3& cubeMin, float cubeLength, std::uint64_t revision, ChunkSnapshot& out)`.
- `static ChunkResult createNative(const ChunkKey&, const glm::vec3& cubeMin, float cubeLength, std::uint64_t revision, const std::vector<std::uint8_t>& bytes, ChunkSnapshot& out)`.

### `ChunkFileHeader` (`ChunkFileHeader.hpp/.cpp`)
Fixed explicit little-endian header.
- Constants: `kMagic = "VKCHNK01"`, `kMagicBytes = 8`, `kContainerVersion = 1`, `kFixedHeaderBytes = 136`, `kFlagHasNodeVersions = 1u`, `kKnownFlags`, `kGzipWindowBits = 31`, `kOctreePreambleBytes = 48`.
- `struct ChunkFileHeader::Spec` with public fields: `containerVersion`, `flags`, `payloadKind`, `payloadVersion`, `layerId`, `chunkLevel`, `gridX/Y/Z`, `cubeMin`, `cubeLength`, `worldIdHash`, `chunkRevision`, `nodeCount`, `uncompressedBytes`, `storedBytes`, `codec`, `codecFlags`, `payloadCrc32`, `headerCrc32`, `reserved[4]`.
- `ChunkFileHeader()`; `static ChunkFileHeader fromSpec(const Spec&)` (computes CRC); `const Spec& spec() const`; `uint32_t headerCrc32() const`; `uint32_t headerBytes() const`.
- `std::vector<std::uint8_t> encode() const`.
- `static ChunkResult decode(const std::uint8_t* data, std::size_t size, ChunkFileHeader& out)` — magic/version/header size/flags/kind/codec/codecFlags/versions/reserved/CRC validation without payload allocation.
- `bool totalBytes(std::uint64_t& outBytes) const` — checked header+stored arithmetic.

### `ChunkCodecOptions` (`ChunkCodecOptions.hpp/.cpp`)
- Public fields: `int gzipLevel = 6`; `std::size_t gzipBufferBytes = 64*1024`; `std::uint64_t maxUncompressedBytes = 8 MiB`; `maxStoredBytes = 16 MiB`; `maxSnapshotBytes = 8 MiB`; `maxNodeCount = 1 Mi`.
- `ChunkError validate() const`.

### `ChunkEncodedPayload` (`ChunkEncodedPayload.hpp`)
- Public fields: `payloadKind`, `payloadVersion`, `codec`, `codecFlags`, `nodeCount`, `uncompressedBytes`, `payloadCrc32`, `bool hasNodeVersions`, `std::vector<std::uint8_t> storedBytes`.
- `std::uint64_t estimatedBytes() const`.

### `ChunkCodec` (`ChunkCodec.hpp/.cpp`)
All methods static; per-call independent streaming zlib context.
- `static ChunkResult encode(const ChunkSnapshot&, const ChunkCodecOptions&, ChunkEncodedPayload& out, const std::atomic<bool>* cancel = nullptr)`.
- `static ChunkResult decode(const ChunkFileHeader&, const std::uint8_t* storedPayload, std::size_t storedSize, const ChunkCodecOptions&, ChunkSnapshot& out, const std::atomic<bool>* cancel = nullptr)`.
- `static ChunkResult serializeCanonicalOctree(const ChunkSnapshot&, const ChunkCodecOptions&, std::vector<std::uint8_t>& out, const std::atomic<bool>* cancel = nullptr)`.
- `static ChunkResult parseCanonicalOctree(const std::uint8_t* data, std::size_t size, const ChunkFileHeader&, const ChunkCodecOptions&, ChunkSnapshot& out, const std::atomic<bool>* cancel = nullptr)`.
- `static ChunkResult gzipCompress(const std::uint8_t* input, std::size_t inputSize, int level, std::size_t bufferBytes, std::uint64_t maxOutputBytes, std::vector<std::uint8_t>& out, const std::atomic<bool>* cancel = nullptr)`.
- `static ChunkResult gzipDecompress(const std::uint8_t* input, std::size_t inputSize, std::size_t bufferBytes, std::uint64_t maxOutputBytes, std::vector<std::uint8_t>& out, const std::atomic<bool>* cancel = nullptr)`.
- `static std::uint32_t crc32(const void* data, std::size_t size)`.

## Manifest and store

### `ChunkStoreManifest` (`ChunkStoreManifest.hpp/.cpp`)
- Constants: `kMagic = "VKCHMN01"`, `kMagicBytes = 8`, `kSchemaVersion = 1`, `kImplementationVersion = 1`, `kMaxChunkLevel = 12`, `kMaxEncodedBytes = 1 MiB`.
- `enum class HierarchyPolicy : std::uint32_t { FixedChunkCell = 0, DyadicSubdivision = 1 }`.
- `enum class StoreKind : std::uint32_t { SceneWorldLayers = 0 }`.
- `struct Layer { std::uint32_t id; std::string name; std::uint32_t role; }`.
- `struct Spec` with public fields: `schemaVersion`, `implementationVersion`, `storeKind`, `std::string worldId`, `worldIdHash`, `latticeOrigin`, `chunkSize`, `hierarchyPolicy`, `rootMin`, `rootLength`, `defaultPayloadKind`, `defaultCodec`, `defaultGzipLevel`, `std::vector<Layer> layers`.
- `ChunkStoreManifest()`; `explicit ChunkStoreManifest(const Spec&)`; `static ChunkStoreManifest create(const Spec&, std::string* error = nullptr)`.
- `const Spec& spec() const`; `schemaVersion()`, `implementationVersion()`, `worldId()`, `worldIdHash()`, `latticeOrigin()`, `chunkSize()`, `hierarchyPolicy()`, `layers()`, `bool hasLayer(std::uint32_t layerId) const`.
- `ChunkError validate() const`; `std::vector<std::uint8_t> encode() const`.
- `static ChunkResult decode(const std::uint8_t*, std::size_t, ChunkStoreManifest& out)`; `static ChunkResult saveAtomic(const std::string& path, const ChunkStoreManifest&, const ChunkStoreFaults* = nullptr)`; `static ChunkResult load(const std::string& path, ChunkStoreManifest& out)`.
- `ChunkError validateKey(const ChunkKey&) const`; `ChunkResult boundsForKey(const ChunkKey&, glm::vec3& cubeMin, float& cubeLength) const`; `static std::uint64_t hashWorldId(const std::string& worldId)`.

### `ChunkStoreFaults` (`ChunkStoreFaults.hpp`)
Test fault-injection POD: `failTempCreate`, `failWrite`, `std::int64_t failWriteAfterBytes = -1`, `failFileFsync`, `failClose`, `failRename`, `failDirectoryFsync`, `failManifestWrite`.

### `ChunkStore` (`ChunkStore.hpp/.cpp`)
- Constants: `kManifestFileName = "manifest.vkchunk"`, `kFormatDirectory = "v1"`.
- `ChunkStore(std::string rootPath, ChunkStoreManifest manifest, const ChunkStoreFaults* faults = nullptr)` (non-copyable).
- `static ChunkResult create(const std::string& rootPath, const ChunkStoreManifest&, std::unique_ptr<ChunkStore>& out, const ChunkStoreFaults* = nullptr)`.
- `static ChunkResult open(const std::string& rootPath, std::unique_ptr<ChunkStore>& out, const ChunkStoreFaults* = nullptr)`.
- `const std::string& rootPath() const`; `const ChunkStoreManifest& manifest() const`; `std::string manifestPath() const`.
- `ChunkError validateKey(const ChunkKey&) const`; `ChunkResult boundsForKey(const ChunkKey&, glm::vec3&, float&) const`.
- `std::string relativeChunkPath(const ChunkKey&) const`; `std::string chunkPath(const ChunkKey&) const`; `ChunkResult ensureChunkDirectory(const ChunkKey&) const`.
- `bool hasChunkFile(const ChunkKey&) const`; `ChunkResult readChunkHeader(const ChunkKey&, ChunkFileHeader& outHeader) const` (header-only bounded validation without payload allocation).
- `ChunkResult validateHeaderFor(const ChunkKey&, const ChunkFileHeader&) const`.
- `ChunkResult publishChunk(const ChunkKey&, const ChunkFileHeader&, std::span<const std::uint8_t> payload, const std::function<ChunkResult()>& revisionGuard = {}, bool syncFile = true, bool syncDirectory = true)`.
- `ChunkResult readChunk(const ChunkKey&, const ChunkCodecOptions&, ChunkFileHeader& outHeader, std::vector<std::uint8_t>& outStoredPayload) const`.

### `ChunkSource` (`ChunkSource.hpp/.cpp`)
- `enum class Kind : std::uint8_t { Octree = 0, NativeSdfCmp01 = 1, Snapshot = 2 }`.
- `static ChunkSource octree(const ChunkKey&, std::shared_ptr<Octree> tree, const glm::vec3& cubeMin, float cubeLength)`.
- `static ChunkSource nativeSdfCmp01(const ChunkKey&, const glm::vec3&, float, std::shared_ptr<const std::vector<std::uint8_t>> nativeBytes)`.
- `static ChunkSource snapshot(const ChunkKey&, const glm::vec3&, float, std::shared_ptr<const ChunkSnapshot>)`.
- `Kind kind() const`; `const ChunkKey& chunkKey() const`; `glm::vec3 cubeMin() const`; `float cubeLength() const`; `tree()`, `nativeBytes()`, `snapshot()` shared accessors; `bool valid() const`.

### `ChunkSnapshotBuilder` (`ChunkSnapshotBuilder.hpp/.cpp`)
All methods static.
- `static ChunkResult captureOctree(const Octree& tree, const ChunkKey&, const glm::vec3& cubeMin, float cubeLength, std::uint64_t revision, const ChunkCodecOptions&, ChunkSnapshot& out, std::uint64_t* outLockHoldNanoseconds = nullptr, const std::atomic<bool>* cancel = nullptr)`.
- `static ChunkResult snapshotFromSource(const ChunkSource&, std::uint64_t revision, const ChunkCodecOptions&, ChunkSnapshot& out, std::uint64_t* outLockHoldNanoseconds = nullptr, const std::atomic<bool>* cancel = nullptr)`.

## Ledger, completions, pager

### `ChunkLedgerState` (`ChunkLedgerState.hpp`)
POD snapshot: `ChunkKey key`; `bool sourceRegistered`; `currentRevision`; `persistedRevision`; `ChunkSaveState saveState`; `ChunkLoadState loadState`; `bool dirty`; `inFlightSaveRevision`; `queuedSaveRevision`; `queuedSavePriority`; `inFlightLoadGeneration`; `inFlightLoadRevision`; `std::uint64_t queuedLoadPriority`; `bool hasPersistedFile`; `persistedKind`; `persistedPayloadVersion`; `fileBytes`; `fileCrc32`; `lastLoadedRevision`; `lastLoadedKind`; `ChunkError lastSaveError`, `lastLoadError`; `saveSuccessCount`, `saveFailureCount`, `loadSuccessCount`, `loadFailureCount`.

### `ChunkSaveCompletion` (`ChunkSaveCompletion.hpp`)
POD: `key`, `revision`, `persistedRevision`, `bool success`, `published`, `cancelled`, `stale`, `kind`, `fileBytes`, `payloadCrc32`, `std::vector<uint64_t> requestIds`, `ChunkError error`.

### `ChunkLoadCompletion` (`ChunkLoadCompletion.hpp`)
POD: `key`, `revision`, `bool success`, `stale`, `cancelled`, `kind`, `fileBytes`, `payloadCrc32`, `ChunkSnapshot snapshot`, `std::vector<uint64_t> requestIds`, `ChunkError error`.

### `ChunkPagerConfig` (`ChunkPagerConfig.hpp/.cpp`)
Public fields: `saveWorkers = 2`, `loadWorkers = 2`, `maxQueuedSaveRequests = 32`, `maxQueuedLoadRequests = 32`, `maxCompletedSaveNotices = 64`, `maxCompletedLoadNotices = 16`, `maxSaveScratchBytes = 128 MiB`, `maxLoadScratchBytes = 128 MiB`, `maxOpenFiles = 8`, `bool syncFile = true`, `bool syncDirectory = true`, `ChunkCodecOptions codec`.
- `uint64_t saveJobReservationBytes() const`; `uint64_t loadJobReservationBytes() const`; `ChunkError validate() const`.

### `ChunkPagerDiagnostics` (`ChunkPagerDiagnostics.hpp`)
POD with worker/queue/active/pending counts and peaks; current/peak reserved/snapshot/stored/load-staging/compression/open-file values; cumulative save/load request/coalesce/completed/failed/cancelled/stale/queue-full/budget-deferred counters; total bytes written/read; snapshot capture count and total/max lock-hold nanoseconds.

### `ChunkPager` (`ChunkPager.hpp/.cpp`)
- `explicit ChunkPager(std::shared_ptr<ChunkStore> store, const ChunkPagerConfig& config = {})`; `~ChunkPager()`; non-copyable.
- `ChunkResult init()` — validates config, starts bounded save/load worker pools.
- `ChunkResult registerSource(const ChunkSource&)` — validates key and manifest cube bounds; rejects duplicates with `AlreadyRegistered`.
- `ChunkResult unregisterSource(const ChunkKey&)` — cancels queued/active work and drops source/ledger entry without publishing or delivering completions.
- `void setMemoryAccount(MemoryBudgetController*, MemorySubsystem = Streaming, MemoryRegionId = kMemoryRegionGlobal)` — optional Task 27 scratch admission/accounting, charged before job allocations and released exactly once on completion/failure/cancel/handoff poll/stop.
- `ChunkResult markDirty(const ChunkKey&, std::uint64_t* outRevision = nullptr)` — explicit revision bump/dirty state.
- `ChunkResult requestSave(const ChunkKey&, ChunkPriority = ChunkPriority::Normal, std::uint64_t* outRequestId = nullptr)`.
- `ChunkResult requestLoad(const ChunkKey&, ChunkPriority = ChunkPriority::Normal, std::uint64_t* outRequestId = nullptr)`.
- `ChunkResult cancelRequest(std::uint64_t requestId)` — removes queued waiter/descriptor or flags active job to abort at phase boundary.
- `ChunkResult queryLedger(const ChunkKey&, ChunkLedgerState& out) const`.
- `std::uint64_t persistedRevision(const ChunkKey&) const`; `std::uint64_t currentRevision(const ChunkKey&) const`.
- `std::vector<ChunkSaveCompletion> pollSaveCompletions(std::size_t maxCount = max)`.
- `std::vector<ChunkLoadCompletion> pollLoadCompletions(std::size_t maxCount = max)` — releases completion-handoff load reservation/staging accounting.
- `ChunkPagerDiagnostics diagnostics() const`.
- `void stop()` — idempotent shutdown/cancel/join/cleanup policy documented in README.
- `bool running() const`.


## Phase 4 persistence-aware residency (`ChunkResidencyManager`)

### State dimensions and records

- `enum class ChunkResidencyState : uint8_t { Resident, Unloading, PagedOut, Loading, Failed }` + `chunkResidencyStateName`.
- `enum class ChunkDurabilityState : uint8_t { NeverPersisted, Dirty, Saving, CleanPersisted }` + `chunkDurabilityStateName`.
- `enum class ChunkRepresentationKind : uint8_t { Unknown, ExactOctree, NativeCompressed }` + name helper. Only `ExactOctree` (`OCTREE_GZIP`) is attachable as authoritative octree data; native SDFCMP01 is never treated as an exact editable substitute.
- `enum class ChunkPageOutRefusalReason : uint8_t { None, NotRegistered, NotResident, RootOrSkeleton, ParentAnchorMissing, NotPersisted, PersistedRevisionMismatch, Dirty, SavingInFlight, LoadingInFlight, Unloading, Pinned, ActiveUsers, ReaderGuard, ExternalConsumerGateMissing, ExternalConsumerNotQuiescent, RepresentationNotExact, StaleGeneration, TreeUnavailable, InternalError, Count }` + `kChunkPageOutRefusalReasonCount`, name helper.
- `struct ChunkResidencyRecord`: `key`, `tree`, `cubeMin/cubeLength`, `residency`, `durability`, `representation`, `persistedLosslessExact`, `currentRevision/persistedRevision`, `dirty`, `hasPersistedFile`, `persistedKind/persistedPayloadVersion`, `fileBytes/fileCrc32`, `pinCount/activeUsers/readerCount/pendingLoadWaiters/pendingLoadTicket/pagerLoadTicket`, `saveRequested/saveInFlight/loadInFlight/pendingDetach/pendingAttach/deferredLoad/deferredLoadPriority`, `generation/lastUseTick/cameraDistance/priority/regenerationCost`, `nodeCount/childBlockCount/logicalResidentBytes`, `lastLogicalBytesRemoved/lastAllocatorBytesReleased/lastPayloadBytesReleased`, last errors/refusal/message.
- `struct ChunkResidencyDiagnostics`: resident/dirty/saving/clean/unloading/paged-out/loading/failed counts; pin/user/reader totals; pager queue/active counts; save/page-out/page-in counters and `pageOutRefusalsByReason`; logical/allocator/payload bytes; Task 27 transient/pending/scratch-admission counters; failed/missing/corrupt file counts; pressure/maintenance counters; tree-lock wait/hold and attach/detach timings.
- `struct ChunkResidencyConfig`: `enabled`, `store` (`shared_ptr<ChunkStore>`), `registerRegionsWithMemoryController`, `enablePressurePolicy`, `pageOutDistance`, `maxChunksSavedPerMaintenance`, `maxChunksPagedOutPerMaintenance`, `pager` (`ChunkPagerConfig`).
- `struct ChunkLifecycleEvent` (`Kind` variants Registered/Dirty/SaveRequested/Saved/SaveFailed/PageOutRequested/PageOutCompleted/PageOutAborted/PageInRequested/PageInCompleted/PageInFailed/Unregistered + key/revisions/generation/error/message).
- `class ChunkLifecycleListener`: `virtual void onChunkLifecycleEvent(const ChunkLifecycleEvent&) = 0`; non-owning, invoked outside manager/tree locks.
- `enum class ChunkQuiescenceStatus : uint8_t { Ready, Pending, Refused }`; `ChunkQuiescenceRequest { requestId, key, generation, treeGeneration }`; `enum class ChunkPageOutPhase { None, Preparing, ReadyToDetach }`.
- `class ChunkExternalConsumerGate`: `acknowledgeQuiescent(key, generation, reason)` remains for synchronous CPU test gates; Phase 5 adds `beginPageOut(request, outTicket, reason, outRefusal=nullptr)`, `pollPageOut(ticket, request, reason, outRefusal=nullptr)`, `cancelPageOut(ticket, request)`, `onPageOutCommitted(ticket, request)` and `residencyTransitionsBlocked(reason, outRefusal=nullptr)`. Default async methods delegate to `acknowledgeQuiescent`; provider methods never block and are called without manager/tree locks.

### RAII access guards

- `ChunkResidencyPin`: default or `(ChunkResidencyManager&, const ChunkKey&)`; move-only; `valid()`, `key()`, `reset()`; destructor releases exactly once; acquisition fails while chunk missing/Unloading/non-resident.
- `ChunkResidencyLease`: default or `(ChunkResidencyManager&, const ChunkKey&, bool readerGuard = false)`; move-only; `valid()`, `readerGuard()`, `key()`, `reset()`; active-user or reader-snapshot count; same lifecycle rules.

### Transactional octree attach/detach

- `class ChunkOctreeAttachment` with nested `Measure { nodes, childBlocks, logicalBytes }`:
  - `static ChunkResult probe(Octree&, const ChunkKey&, const glm::vec3& cubeMin, float cubeLength, bool& exists, bool& isRoot, Measure&)` — shared-lock resolution/measurement.
  - `static ChunkResult detachLocked(Octree&, key, cubeMin, cubeLength, Measure& removed)` — caller holds exclusive `treeMutex`; validates parent link + complete subtree before mutation; clears parent slot, clears/deallocates detached nodes/blocks via ownership APIs; root/skeleton rejected.
  - `static ChunkResult attachLocked(Octree&, key, cubeMin, cubeLength, const ChunkSnapshot&, Measure& attached)` — caller holds exclusive `treeMutex`; requires exact `OCTREE_GZIP` snapshot, absent target, existing parent anchor; allocates all fresh nodes/child blocks, restores exact SDF/material/UV/HSV/flags/LOD/chunkLod/node versions, builds local child indices, links parent slot last; failure rolls back all staged allocations and reclaims empty slabs without partial publish.

### `ChunkResidencyManager` (`ChunkResidencyManager.hpp/.cpp`)

- `explicit ChunkResidencyManager(std::shared_ptr<ChunkStore>, MemoryBudgetController* = nullptr, const ChunkResidencyConfig& = {})`; non-copyable; `~ChunkResidencyManager()` calls `shutdown()`.
- `bool enabled() const` (supplied store + `config.enabled`), `initialized()`, `running()`.
- `ChunkResult init()`; `void shutdown()` (idempotent: cancels pager work, joins workers, clears callbacks/regions/records and releases octree ownership).
- `setMemoryBudgetController`, `memoryBudgetController`, `setExternalConsumerGate`, `externalConsumerGate`, `addListener`, `removeListener`, `store()`, `pager()`.
- `ChunkResult registerChunk(const ChunkKey&, std::shared_ptr<Octree>)` — validates manifest key/bounds and representation; claims single-manager octree ownership; live chunk becomes Resident/Dirty (revision 1, source registered), absent persisted chunk becomes PagedOut seeded from validated file header; rejects duplicate keys/owner conflicts/region-id collisions; registers mutation/reset hooks and authoritative Task 27 region.
- `ChunkResult unregisterChunk(const ChunkKey&)` — refuses if pinned/active/reader or attach/detach in progress; cancels source/pending tickets/region; releases callbacks/owner on last chunk.
- `void unregisterTree(const Octree&)` — cancels pending work and removes all chunks for a tree (layer removal path).
- `ChunkResult requestSave(const ChunkKey&, ChunkPriority = Normal, uint64_t* outId = nullptr)`; `ChunkResult markDirty(const ChunkKey&, uint64_t* outRevision = nullptr)`.
- `ChunkResult requestPageIn(const ChunkKey&, ChunkPriority = Normal, uint64_t* outTicket = nullptr)` — coalesces Loading waiters, rejects non-exact/native representations, suppresses low-priority loads under High/Critical pressure (records deferred request), starts pager load.
- `ChunkResult cancelLoadRequest(uint64_t ticket)` — removes one waiter; last waiter cancels pager request and returns record to PagedOut/Failed without attach.
- `bool tryAcquirePin/tryAcquireLease/tryAcquireReaderGuard(key, out)`; `void touch(key, float cameraDistance = -1.0f)`.
- `ChunkResult pageOut(const ChunkKey&, ChunkPageOutRefusalReason* outReason = nullptr)` — compatibility wrapper for immediate gates: starts a request, processes once, returns `ChunkErrorCode::Deferred` if the gate stays Pending (reservation retained).
- `ChunkResult requestPageOut(const ChunkKey&, uint64_t* outRequestId = nullptr)` — non-blocking reservation (`Unloading/Preparing`), emits `PageOutRequested` once, validates persisted header outside metadata locks, invokes `beginPageOut` outside locks.
- `ChunkResult processPageOutRequests(size_t maxCount = 16)` — bounded gate polling, metadata revalidation, out-of-lock header revalidation and legacy transactional `detachLocked` + slab reclamation; finalizes `PagedOut`, generation, Task 27 region/bytes and `PageOutCompleted` only after successful detach; failures emit typed `PageOutAborted`.
- `ChunkResult cancelPageOutRequest(requestId, reason=PageOutCancelled, message)` / `cancelAllPageOut(reason, message)` — provider cancellation outside locks and Resident restoration for matching generation; reset/unregister/shutdown also cancel pending tickets.
- New `ChunkPageOutRefusalReason` append-only values: `SceneServedByServer`, `PageOutCancelled`, `ExternalConsumerUnavailable`. New `ChunkErrorCode::Deferred`.
- Record diagnostics add `pendingPageOutRequestId`, `pendingPageOutPhase`, `pendingGateTicket`, `pendingPageOutAgeTicks`, `pendingGateReason`; manager diagnostics add pending counts/phases, abort/poll/cancellation counters.
- `ChunkResult processCompletions(size_t maxCount = max)` — polls pager completions; updates save ledger/durability/stale state; validates and transactionally attaches load snapshots; rejects key/bounds/revision/representation/corruption failures without partial publish; marks allocation-denied loads retryable PagedOut.
- `ChunkResult maintenance()` — polls completions, updates pressure, prioritizes distant/LRU dirty saves under Elevated/High/Critical, attempts eligible clean page-outs under pressure or configured distance, resumes deferred page-ins when pressure allows; no synchronous disk I/O or frame-critical tree scan.
- `ChunkResult syncLedger(const ChunkKey&)`; `bool record(const ChunkKey&, ChunkResidencyRecord& out) const`; `std::vector<ChunkResidencyRecord> records() const`; `ChunkResidencyDiagnostics diagnostics() const`.
- `static MemoryRegionId regionIdForKey(const ChunkKey&)` — deterministic nonzero chunk-derived region id; registration rejects collisions between distinct keys.
- Mutation hooks on `Octree`: `setMutationCallback(...)`, `setResetCallback(...)`, `structureGeneration()`, `noteStructureChanged()`, `structureGeneration`/ownership methods; callbacks fire after tree mutations release `treeMutex`; no-op applies do not produce changed cube notifications. `LocalScene`: `enableChunkResidency(config, controller)`, `shutdownChunkResidency()`, `chunkResidencyEnabled()`, `chunkResidency()`, `registerChunkInLayer(Layer&, ChunkKey)` (rejects global/Video layers), `pollChunkResidency()`; `World::chunkResidency()` delegates to the local scene.
- `MemoryRegionResidency` extensions: persistence fields in `RegionRecord` (`persisted`, `durableCurrent`, `pagingOut`, `pagingIn`, current/persisted revision, file bytes/crc, durability), `beginPageOut/completePageOut/abortPageOut`, `beginPageIn/completePageIn/abortPageIn`, `setPersistence`; `registerRegion(..., keepRuntime=true)` preserves pins/active users/paging flags in addition to runtime state/generation/use tick; generic eviction still rejects authoritative records.
- `Allocator<T>` Phase 4 targeted reclamation addition: `bool deallocateAndReclaimIfSlabEmpty(T*)` releases only the just-emptied slab in O(blockSize), used by `OctreeNodePayloadPool::release` instead of an allocator-wide scan.
