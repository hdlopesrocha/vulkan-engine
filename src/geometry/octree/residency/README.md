# `src/geometry/octree/residency/`

Vulkan-free CPU native chunk storage, bounded parallel pager (Phases 1--2) and
persistence-aware chunk residency lifecycle/Task 27 integration (Phase 4 + Phase 5 coordination hooks). The
module owns stable chunk identity, a versioned independent-chunk directory
store, fixed-header container validation, canonical `OCTREE_GZIP` and verbatim
`SDFCMP01_NATIVE` codecs, detached immutable `ChunkSnapshot` values, real
octree snapshot capture/transactional attach+detach under the tree lock,
bounded save/load worker pools with revision ledger/coalescing/cancellation/
atomic durable publication, and the `ChunkResidencyManager` per-chunk
residency/durability/access/representation ledger, explicit external-consumer
gate, Task 27 region/scratch accounting, pressure policy and default-off
`LocalScene` integration.

**API reference:** [API.md](API.md)  
**Product specification / storage contract:** [`docs/specs/disk_backed_chunk_residency.md`](../../../../docs/specs/disk_backed_chunk_residency.md)

## Scope boundary

Implemented in this module (Phases 1--2 storage/pager + Phase 4 residency
lifecycle):

- stable integer `ChunkKey` + versioned `ChunkStoreManifest` canonical lattice,
  bounded parsing and atomic manifest publication;
- one independent file per chunk under integer-derived sharded paths, with a
  fixed 136-byte little-endian `ChunkFileHeader`, header/payload CRC32, strict
  identity/bounds/size/version validation and configured caps;
- `ChunkCodec` canonical fixed-width octree record stream (preserving
  `OctreeNodeSerialized` field semantics, exact float bit patterns, local
  pre-order child topology and an explicit aligned node-version table) wrapped
  in bounded streaming gzip (`16 + MAX_WBITS`, configurable level and buffer),
  plus `SDFCMP01_NATIVE` exact-byte passthrough with no gzip wrapper, no
  decode/re-encode and no `SdfCompressionEngine::compress()` call;
- immutable `ChunkSnapshot` validation and `ChunkSnapshotBuilder` capture of a
  target octree chunk-cell subtree under `Octree::treeMutex` shared lock; the
  lock is released before encode/compress/IO and no raw node/child pointer
  escapes;
- `ChunkStore` atomic publication: unique same-directory `O_EXCL` temp file,
  checked writes, fsync, close check, revision guard, atomic rename and parent
  directory fsync; bounded validated loading that validates the header and file
  length before payload allocation;
- `ChunkPager` with independent bounded save/load worker pools (default 2/2),
  bounded priority descriptor queues (default 32/32), fixed per-job transient
  byte reservations, optional Task 27 `Transient`/`Streaming` scratch
  admission/accounting, open-file permits, bounded completion handoff,
  duplicate save/load coalescing, per-key revision ledger, explicit
  `markDirty`, cancellation at phase boundaries, stale-load rejection,
  `unregisterSource`, shutdown join/cleanup and point-in-time diagnostics.
- **Phase 4 `ChunkResidencyManager`**: per-chunk orthogonal residency
  (`Resident/Unloading/PagedOut/Loading/Failed`), durability
  (`NeverPersisted/Dirty/Saving/CleanPersisted`), current/persisted revisions,
  file identity/crc, exact-vs-native representation policy, pin/active-user/
  reader-snapshot counts, in-flight flags and derived diagnostics.
  - `ChunkResidencyPin`, `ChunkResidencyLease` (active/reader) RAII guards;
    page-out atomically reserves `Unloading` and rejects new readers; scene
    reset/shutdown cancel pending loads only when no users/waiters remain.
  - `ChunkOctreeAttachment` transactional detach/attach under exclusive
    `Octree::treeMutex`: staging restores exact SDF/material/UV/HSV/LOD/node
    version/flags, fresh child indices, parent link published last, full
    rollback and reclamation on failure; surviving sibling slabs/indices never
    move.
  - `ChunkExternalConsumerGate` explicit quiescence acknowledgement; no
    production GPU provider exists in Phase 4 so page-out is refused for
    production callers. Controlled CPU test gates exercise detach/attach.
  - Mutation hooks on `Octree::apply`/`expand`/`reset` collect changed node
    cubes, mark only affected chunk revisions (no-op applies do not bump),
    dispatch after releasing `treeMutex`, and keep stale save completions from
    authorizing page-out.
  - Task 27 integration: per-chunk authoritative regions keyed by stable
    chunk-derived `MemoryRegionId` (collision rejected, never silently merged),
    runtime pin/active preservation on metadata updates, explicit pager-owned
    begin/complete/abort page-out/page-in transitions; generic
    `MemoryRegionResidency::evictable`/`evictSafe` still reject authoritative
    data. Pager scratch is admitted/charged as `Transient`/`Streaming` before
    large job allocations and released once on completion/failure/cancel/stop;
    independent pager hard caps remain. Maintenance pressure policy saves
    distant dirty chunks, pages out eligible clean persisted chunks, suppresses
    speculative page-ins and resumes deferred required loads; `LocalScene`
    owns an optional default-off manager and rejects global/Video layers.

Deliberately **not** implemented here (later phases):

- Phase 5 production gate provider and host/renderer coordination live in
  `src/app/controllers/RendererChunkQuiescenceGate.*` and `MyApp`; automatic
  camera-driven/default-on runtime paging remains excluded. `ChunkManager`/
  `ChunkState` rewrite is not part of this system.
- `ChunkStore` format changes, legacy `SCNBNNDL1` V1--V9 changes or automatic
  recompression of `SDFCMP01` documents;
- live-slab compaction or chunk-owned arenas (Option B).

## Files

| File | Responsibility |
| --- | --- |
| `ChunkKey.hpp/.cpp` | Stable value identity `(worldIdHash, layerId, gridX/Y/Z, chunkLevel)` with deterministic ordering, FNV-1a stable hash and `Hash` functor. |
| `ChunkErrorCode.hpp` | Typed error code enum and name table. |
| `ChunkError.hpp/.cpp` | Error record `{code, key, revision, message}` with formatting. |
| `ChunkResult.hpp` | `{success, error}` result wrapper with `ok()`/`fail()` helpers. |
| `ChunkPayloadKind.hpp` / `ChunkCodecId.hpp` | Explicit on-disk payload kind (`OCTREE_GZIP=0`, `SDFCMP01_NATIVE=1`) and codec (`none=0`, `gzip=1`). |
| `ChunkNodeRecord.hpp` | Detached 96-byte field-semantics node record: raw SDF/data/HSV bit patterns, local pre-order children (`kNoChild`), brush/texture/bits/lod/chunkLod. |
| `ChunkSnapshot.hpp/.cpp` | Immutable owning snapshot (octree records + aligned versions, or exact native bytes), validation and factories (`createEmpty`, `createNative`, `estimatedBytes`). |
| `ChunkFileHeader.hpp/.cpp` | Fixed 136-byte explicit little-endian header (`Spec`, `fromSpec`, `encode`, `decode`, CRC, flags/kind/codec/version/reserved validation). |
| `ChunkCodecOptions.hpp/.cpp` | Gzip level/buffer/limits (`maxUncompressedBytes`, `maxStoredBytes`, `maxSnapshotBytes`, `maxNodeCount`) validation. |
| `ChunkEncodedPayload.hpp` | Encoded stored bytes plus header metadata (kind/version/codec/flags/counts/CRC). |
| `ChunkCodec.hpp/.cpp` | Canonical octree serialize/parse, bounded streaming gzip compress/decompress, snapshot encode/decode, native passthrough, CRC32. |
| `ChunkStoreFaults.hpp` | Optional CPU-test fault injection flags (temp create, partial/write, file fsync, close, rename, directory fsync, manifest write). |
| `ChunkStoreManifest.hpp/.cpp` | Versioned manifest (`Spec`, `Layer`, hierarchy policy, lattice origin/cell size, root cube metadata, layer table, encoding/decoding/CRC/validation, atomic save/load, key validation and deterministic bounds). |
| `ChunkStore.hpp/.cpp` | Store directory layout, deterministic integer paths, header/key validation, atomic durable `publishChunk`, bounded `readChunk`, manifest create/open. |
| `ChunkSource.hpp/.cpp` | Immutable source registration: `Octree` shared-owner source, native SDFCMP01 byte source, synthetic snapshot source. |
| `ChunkSnapshotBuilder.hpp/.cpp` | Shared-lock chunk-cell resolution and detached pre-order capture with `isChunkNode` anchoring, node/version copy, cap checks and lock-hold timing. |
| `ChunkLoadState.hpp` / `ChunkSaveState.hpp` / `ChunkPriority.hpp` | Pager ledger enums and request priority. |
| `ChunkLedgerState.hpp` | Per-key ledger snapshot (current/persisted revisions, save/load state, in-flight/queued metadata, file metadata, last errors, counters). |
| `ChunkSaveCompletion.hpp` / `ChunkLoadCompletion.hpp` | Coalesced completion notices with request id list; load carries the detached snapshot. |
| `ChunkPagerConfig.hpp/.cpp` | Bounded worker/queue/completion/budget/open-file config, conservative per-job reservation arithmetic and validation. |
| `ChunkPagerDiagnostics.hpp` | Current/peak bytes, staging, compression buffers, open files, active/queued jobs, error/counter metrics and lock-hold stats. |
| `ChunkPager.hpp/.cpp` | Bounded save/load worker pools, coalescing, revision ledger, cancellation, atomic publication guard, bounded handoff, diagnostics and shutdown policy. |
| `ChunkResidencyState.hpp` / `ChunkDurabilityState.hpp` / `ChunkRepresentationKind.hpp` | Orthogonal per-chunk residency, durability and representation enums with name helpers. |
| `ChunkPageOutRefusalReason.hpp` | Typed refusal reason enum + names for page-out diagnostics counters. |
| `ChunkLifecycleEvent.hpp` / `ChunkLifecycleListener.hpp` | CPU-side lifecycle notification POD and optional non-owning listener interface for future Phase 5 consumers. |
| `ChunkExternalConsumerGate.hpp` | Explicit external-consumer quiescence boundary with Phase 5 non-blocking `beginPageOut`/`pollPageOut`/`cancelPageOut`/`onPageOutCommitted` methods; defaults delegate to the Phase 4 synchronous `acknowledgeQuiescent` for CPU tests. |
| `ChunkQuiescenceStatus.hpp`, `ChunkQuiescenceRequest.hpp`, `ChunkPageOutPhase.hpp` | CPU-only gate status, stable request descriptor and pending phase diagnostics. |
| `ChunkResidencyConfig.hpp` | Opt-in manager/store/pager/pressure/distance configuration. |
| `ChunkResidencyRecord.hpp` | Copyable diagnostic snapshot of one chunk's full residency/durability/revision/access/representation state. |
| `ChunkResidencyDiagnostics.hpp` | Aggregate residency, queue, refusal-by-reason, byte, scratch, pressure and lock-timing diagnostics. |
| `ChunkResidencyPin.hpp/.cpp` / `ChunkResidencyLease.hpp/.cpp` | Move-only RAII pin and active-user/reader-snapshot guards. |
| `ChunkOctreeAttachment.hpp/.cpp` | Read-only probe, transactional validate/detach and staged attach with exact field/version restore and rollback. |
| `ChunkResidencyManager.hpp/.cpp` | Per-chunk persistence-aware residency ledger, revision/mutation hooks, access/Unloading gate, page-out/page-in transactions, Task 27 regions/scratch/pressure maintenance, lifecycle events and shutdown. |
| `detail/ChunkByteIo.hpp` | Internal explicit little-endian scalar encoding/decoding helpers. |
| `detail/ChunkChecksum.hpp` | Internal CRC32 wrapper shared by header/payload/manifest. |

## Durable format summary

Paths:

```text
<root>/manifest.vkchunk
<root>/v1/layers/<layerId>/<shard2hex>/l<chunkLevel>_<gridX>_<gridY>_<gridZ>.chk
```

The manifest (`VKCHMN01`, schema/implementation version 1, CRC32) records world
identity (`worldId` + `worldIdHash`), store kind, canonical lattice origin and
base cell size, hierarchy policy (`FixedChunkCell` or `DyadicSubdivision` with
levels `0..12`), root cube metadata, default payload policy and layer table
`{id, name, role}`. Bounds are derived deterministically from integer key
coordinates; no float filename or pointer/allocator value enters durable
identity. Chunk headers duplicate layer/coords/cube/world hash/revision/sizes/
kind/codec/CRC and are validated against the manifest lattice on load.

Chunk header (`VKCHNK01`, 136 bytes, little-endian explicit fields):

| Bytes | Field | Notes |
| --- | --- | --- |
| 0..7 | magic | `VKCHNK01` |
| 8..15 | containerVersion, headerBytes | 1 and 136; future container versions rejected |
| 16..23 | flags, payloadKind | flags bit0 = node-version table (required for `OCTREE_GZIP`); payloadKind 0/1 |
| 24..31 | payloadVersion, layerId | octree 1; native 1..2 matching inner SDFCMP01 version |
| 32..47 | chunkLevel, gridX, gridY, gridZ | `u32` + three `i32` lattice coordinates |
| 48..63 | cubeMin[3], cubeLength | exact cube-bound validation against manifest key |
| 64..71 | worldIdHash | store/world identity hash |
| 72..79 | chunkRevision | monotonic snapshot revision |
| 80..103 | nodeCount, uncompressedBytes, storedBytes | checked arithmetic and configured caps before allocation |
| 104..111 | codec, codecFlags | `none=0` / `gzip=1`; gzip flags encode level (low byte) and window bits 31 |
| 112..115 | payloadCrc32 | CRC32 of stored payload bytes |
| 116..119 | headerCrc32 | CRC32 of header with this field zeroed |
| 120..135 | reserved[4] | must be zero |

`OCTREE_GZIP` payload before gzip is a 48-byte preamble (`VKOCT001`, version 1,
node count, root index 0, flags version-table+preorder, cube bounds, reserved)
followed by `nodeCount` fixed 96-byte records (little-endian fields preserving
`OctreeNodeSerialized` semantics, children encoded as local pre-order indices
with 0 absent, root index 0) and an aligned `u32` node-version table. Floats
are stored as raw IEEE-754 bits; signed zero and NaN payload patterns are not
normalized. Gzip uses standard `16 + MAX_WBITS` streaming with configurable
level (default 6) and 64 KiB default buffer; decode enforces declared/capped
uncompressed size and node count before/during inflation.

`SDFCMP01_NATIVE` stores the exact bytes produced by
`SdfCompressedSerializer::serialize` with `codec=none`, `flags=0`,
`payloadVersion=1|2` and `storedBytes == uncompressedBytes`; validation uses
`SdfCompressedSerializer::deserialize` on load. It is never gzip-wrapped,
transcoded or passed through `SdfCompressionEngine::compress`.

## Pager architecture and bounds

Two independent worker pools (default save 2, load 2) process one chunk
end-to-end without a shared output stream or global serialization lock. Save
workers capture the snapshot under the tree shared lock, release it, validate,
serialize/compress, write a unique temp file, verify checksums, check the
publication guard, atomically rename and fsync the parent directory. Load
workers read and validate the header/file length before allocating payload
memory, bounded-decompress/decode, validate the detached snapshot and publish a
bounded completion handoff.

Bounds (configurable): worker counts, queued save/load descriptors (default
32/32, unique per key), completion notice counts (default 64 save / 16 load),
per-job fixed transient reservations against `maxSaveScratchBytes` /
`maxLoadScratchBytes` (default 128 MiB each), configured codec caps, open-file
permits (`maxOpenFiles`, default 8), and a per-key ledger with at most one
active save and one active load. Duplicate requests coalesce onto the same job
and list all request ids in one completion. Save revisions are explicit via
`markDirty`; a newer request while an older save is active becomes a trailing
queued job. A stale load (persisted revision older than local current revision)
is rejected with `ChunkErrorCode::LoadStale` and leaves the file/ledger intact.

Transient reservations are fixed per active job
(`maxSnapshot + maxUncompressed + maxStored + 2*buffer + overhead`) and charged
before snapshot/payload/compression allocations; queued work waits when budget
is full, and queue capacity rejects excess submissions with `QueueFull`.
Completed load staging remains charged to the load budget until its completion
is polled/discarded. Diagnostics expose current/peak reservations, snapshot,
stored/load staging, compression buffers, open files, queue/active counts,
coalescing/cancel/stale/error counters and snapshot lock hold durations.

`stop()` stops accepting work, cancels queued descriptors without emitting
completions, flags active jobs to abort at phase boundaries (before publication
for saves), discards undrained completion handoffs releasing their staging,
joins all workers and releases retained source pointers/reservations. It is
idempotent; pending completions are not delivered after `stop()`.

## Tests and benchmark

- [`scripts/test_disk_backed_chunk_residency.sh`](../../../../scripts/test_disk_backed_chunk_residency.sh)
  builds/runs `tests/disk_backed_chunk_residency_test.cpp` CPU-only (**537
  checks, 0 failures**): manifest/key/header, exact octree roundtrip and all
  bit patterns, malformed topology, corruption/truncation/caps, native
  SDFCMP01 v1/v2 exact bytes and rejection, atomic fault injection, concurrent
  save/load/coalescing, determinism/priority, revision/stale/concurrent edit,
  cancellation/queue/byte-budget/handoff/shutdown, fd/temp leak cycles and real
  octree shared-owner capture/load.
- [`scripts/bench_disk_backed_chunk_residency.sh`](../../../../scripts/bench_disk_backed_chunk_residency.sh)
  builds/runs `tests/disk_backed_chunk_residency_bench.cpp` and writes raw
  results to `logs/disk-backed-chunk-residency/benchmark_raw.json` and
  `benchmark.log` (host/CPU/OS/compiler/filesystem in the log/JSON).
- [`scripts/test_persistence_aware_chunk_residency.sh`](../../../../scripts/test_persistence_aware_chunk_residency.sh)
  builds/runs `tests/persistence_aware_chunk_residency_test.cpp` CPU-only
  (Phase 4 lifecycle mutants, access gates, transactional detach/attach,
  Task 27 regions/scratch/pressure, payload targeted reclamation and lifecycle
  races).
- [`scripts/bench_persistence_aware_chunk_residency.sh`](../../../../scripts/bench_persistence_aware_chunk_residency.sh)
  builds/runs `tests/persistence_aware_chunk_residency_bench.cpp` and writes
  `persistence_benchmark_raw.json` / `benchmark.log` under
  `logs/persistence-aware-chunk-residency/`.

See [`docs/reports/disk_backed_chunk_residency_implementation.tex`](../../../../docs/reports/disk_backed_chunk_residency_implementation.tex)
for the dated Phases 1--2 measurement report, exact test/benchmark results and
limitations. Phase 3 allocator slab reclamation is documented separately in
[`docs/reports/allocator_slab_reclamation_implementation.tex`](../../../../docs/reports/allocator_slab_reclamation_implementation.tex)
and [`docs/specs/disk_backed_chunk_residency.md`](../../../../docs/specs/disk_backed_chunk_residency.md).

## Phase 5 coordination additions

`ChunkResidencyManager` now owns bounded asynchronous page-out requests:
`requestPageOut`, `processPageOutRequests`, `cancelPageOutRequest`,
`cancelAllPageOut` and the retained synchronous `pageOut` convenience.
Reservations move `Resident -> Unloading/Preparing -> Unloading/ReadyToDetach
-> PagedOut`; `Pending` keeps the reservation and blocks new pins/leases/reader
guards. Header validation runs outside manager metadata locks. Gate calls and
listeners run outside metadata/tree locks. `PageOutRequested` is emitted once
per reservation and every terminal outcome emits `PageOutCompleted` or
`PageOutAborted` with a typed refusal reason. Diagnostics expose pending
request counts/phases/ages, gate polls and reset/shutdown/unregister
cancellations. `ChunkExternalConsumerGate` adds a default-false
`residencyTransitionsBlocked` policy hook for served scenes; all gate methods
remain Vulkan-free. See `docs/reports/renderer_world_chunk_residency_implementation.tex`.


## Progressive refinement coordinator (Phase 6B Task E)

`src/app/controllers/progressive/` consumes the unchanged manager/pager/store/
reader-guard/lifecycle APIs here. It requests page-in through
`ChunkResidencyManager::requestPageIn`, protects exact source capture with
`ChunkResidencyLease` reader guards from `tryAcquireReaderGuard`, and subscribes
as a bounded-queue `ChunkLifecycleListener`; the coordinator owns no second
manager/pager or manager state and creates no default paging behavior. See
[`src/app/controllers/progressive/README.md`](../../../../app/controllers/progressive/README.md).
