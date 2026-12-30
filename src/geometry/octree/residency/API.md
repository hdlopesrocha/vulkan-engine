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
