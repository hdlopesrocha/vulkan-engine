# Disk-backed chunk storage and bounded pager specification (Phases 1–2)

Status: **Phases 1--2 CPU storage/pager core and Phase 3 Option A allocator
stable-slab reclamation implemented independently**. This document is the
current contract for `src/geometry/octree/residency/` and the allocator
reclamation boundary it depends on. Live memory paging/page-out, pager-driven
allocator reclamation, Task 27 pressure-driven residency integration,
renderer/GPU coordination and `LocalScene` integration are intentionally
deferred to later phases; this feature is independent of live residency and
does not change existing scene, `SCNBNNDL1`, `OctreeNodeSerialized`, `SDFCMP01`
or live index semantics.

Architecture reference: `docs/reports/disk_backed_chunk_residency.tex`.
Phases 1--2 implementation/measurement report:
`docs/reports/disk_backed_chunk_residency_implementation.tex`.
Phase 3 allocator reclamation implementation/measurement report:
`docs/reports/allocator_slab_reclamation_implementation.tex`.

## Stable identity and manifest

- `ChunkKey` is a pure integer value:
  `worldIdHash`, `layerId`, signed `gridX/Y/Z`, `chunkLevel`. It never contains
  pointers, allocator indices, wall-clock values or floats. Equality, ordering,
  deterministic FNV-1a `stableHash` and `ChunkKey::Hash` are stable across
  processes, allocator reuse, worker order and root expansion on the same
  lattice.
- `ChunkStoreManifest` (`VKCHMN01`, schema/implementation version 1, CRC32,
  bounded 1 MiB decode) stores world id + hash, store kind, canonical lattice
  origin and base cell size, hierarchy policy, root cube metadata, default
  payload policy and a unique layer table `{id, name, role}`. Manifest parsing
  validates magic/version/CRC/lengths/reserved fields/unique layers/finite
  bounds. `saveAtomic` uses unique temp file + exclusive create + fsync + atomic
  rename + parent directory fsync. Chunk saves never rewrite the manifest.
- Lattice bounds: `FixedChunkCell` requires `chunkLevel == 0` and edge
  `chunkSize`; `DyadicSubdivision` allows levels 0–12 with edge
  `chunkSize / 2^chunkLevel`. `cubeMin = latticeOrigin + grid * edge`. Keys are
  validated against manifest world identity, layer membership, hierarchy policy
  and finite bounds; header cube bounds must match computed key bounds exactly
  (bitwise float equality).

## Store layout, container header and atomic publication

Paths are deterministic and integer-derived:

```text
<root>/manifest.vkchunk
<root>/v1/layers/<layerId>/<shard2hex>/l<chunkLevel>_<gridX>_<gridY>_<gridZ>.chk
```

`shard2hex` is two lowercase hex digits of the low byte of `ChunkKey::stableHash()`.
Each chunk is an independent file; no shared output stream couples chunks.

`ChunkFileHeader` is exactly 136 bytes, written/parsed field by field in little
endian (no host struct padding/endianness):

| Offset | Width | Field | Rule |
| --- | --- | --- | --- |
| 0 | 8 | magic | `VKCHNK01` |
| 8 | 4 | containerVersion | 1; futures rejected |
| 12 | 4 | headerBytes | 136 |
| 16 | 4 | flags | bit0 = node-version table (required for octree); unknown bits rejected |
| 20 | 4 | payloadKind | 0 `OCTREE_GZIP`, 1 `SDFCMP01_NATIVE` |
| 24 | 4 | payloadVersion | octree 1; native 1–2 matching inner SDFCMP01 version |
| 28 | 4 | layerId | stable layer id |
| 32 | 4 | chunkLevel | hierarchy level |
| 36 | 12 | gridX/Y/Z | signed lattice coordinates |
| 48 | 12 | cubeMin x/y/z | exact cube minimum validation |
| 60 | 4 | cubeLength | exact cube edge validation |
| 64 | 8 | worldIdHash | store/world identity |
| 72 | 8 | chunkRevision | monotonic captured snapshot revision |
| 80 | 8 | nodeCount | local node count (0 only for explicit empty marker) |
| 88 | 8 | uncompressedBytes | canonical payload bytes before codec |
| 96 | 8 | storedBytes | stored payload bytes after header |
| 104 | 4 | codec | 0 none, 1 gzip (must match payload kind) |
| 108 | 4 | codecFlags | gzip: window bits 31 in bits 8–15, level 1–9 in bits 0–7; native 0 |
| 112 | 4 | payloadCrc32 | CRC32 of stored payload bytes |
| 116 | 4 | headerCrc32 | CRC32 of header with this field zeroed |
| 120 | 16 | reserved[4] | must be zero |

Publication (`ChunkStore::publishChunk`) validates key/header/payload CRC and
checked file size, ensures the destination directory, creates a unique
same-directory temp file with `O_CREAT|O_EXCL` (`.tmp.<pid>.<counter>`), writes
the header and every payload byte with checked write loops, optionally fsyncs
the file, checks close, runs the optional revision guard (rejects older
publication before rename), atomically renames temp → final and fsyncs the
parent directory. Every failure removes the temp file; the previous final file
is untouched for failures before rename. A post-rename directory-sync failure
returns `IoDirectorySyncFailed`; the complete new final file is visible but
durability is reported failed and callers must not advance the persisted
revision ledger (documented limitation of POSIX ordering without a backup
file). Readers only open final files; orphan temp files are ignored. Default
durability assumes local Linux filesystems honouring fsync/rename; CRC32 detects
accidental corruption, not adversarial tampering.

## Payload codecs

### `OCTREE_GZIP` (payload kind 0, codec gzip)

Canonical pre-compression payload:

- 48-byte little-endian preamble: `VKOCT001` magic, version 1, `u32` node
  count, root index 0, flags `version-table | preorder` (required), reserved 0,
  cube min/edge bits matching the header, reserved2 0;
- `nodeCount` fixed 96-byte records. Field layout/order matches
  `OctreeNodeSerialized` semantics: 8 SDF bits, 8 local pre-order child indices
  (0 = absent; root index 0; present children always > parent and canonical
  DFS pre-order), brush index, texture type, 2 UV bits, 3 HSV bits, bits byte,
  stored lod, stored chunkLod, explicit zero reserved pad byte;
- aligned `u32 nodeVersion[nodeCount]` table (explicit policy retaining
  `OctreeNode::version`, which is absent from `OctreeNodeSerialized`).

Floats are copied as raw IEEE-754 bits; signed zero and NaN payload patterns are
never normalized/canonicalized by this layer. Note live `OctreeNodePayloadPool`
already canonicalizes `-0`/NaN in its interning keys; the codec itself preserves
whatever bit pattern is in the snapshot exactly.

Serialization/gzip are deterministic and streaming: per-call zlib context,
window bits `16 + MAX_WBITS` (31), configurable level (default 6 chosen from
measured 1/3/6/9 results) and buffer size (default 64 KiB; benchmarked
1/16/64/256 KiB), output capped by `maxStoredBytes`. Decode validates header
CRC/size/node count/caps and stored CRC before inflating; inflate output is
capped by declared `uncompressedBytes` and `maxUncompressedBytes`, rejects
truncated/trailing/corrupt streams with typed errors, and never returns a
partial snapshot. Level is a speed/ratio hint only; any standard gzip decoder
reads any level.

### `SDFCMP01_NATIVE` (payload kind 1, codec none)

Exact bytes produced by `SdfCompressedSerializer::serialize` (magic `SDFCMP01`,
version 1 or 2), stored verbatim as stored payload; `storedBytes ==
uncompressedBytes`, `nodeCount = 0`, no outer gzip, no decode/re-encode
conversion, no `SdfCompressionEngine::compress()` call. Snapshot validation and
loading validate with `SdfCompressedSerializer::deserialize` while preserving
the original bytes unchanged. Lossy/adaptive SDF documents are not treated as
an exact substitute for authoritative octree data; representation kind is
explicit in header/snapshot.

## Snapshot and capture

`ChunkSnapshot` is an immutable detached value: key, exact cube bounds, captured
revision, payload kind/version, pre-order node records + aligned version table
(octree) or exact native bytes. Validation checks finite/positive bounds,
payload kind/version combinations, canonical pre-order reachability (rejecting
cycles, duplicate parents, out-of-range/unreachable records), aligned versions
and native full document validation.

Capture (`ChunkSnapshotBuilder`) acquires `Octree::treeMutex` shared only while
resolving the target chunk-cell node via root cube octant descent and copying
the complete subtree into local pre-order records (no raw `OctreeNode*` /
`ChildBlock*` / allocator index escapes). Target cube must lie/aligned inside
the root cube, match the resolved cell, and anchor to `Octree::isChunkNode`:
level 0 edge itself must satisfy `chunkSize*0.5 < edge <= chunkSize`; level L
doubles the edge L times before the check. Missing root/subtree returns
`ChunkNotFound`; malformed live cycles/shared children return `InvalidTopology`;
node/snapshot caps return `SizeLimitExceeded`. The lock is released before
validation/serialization/compression/IO; `captureOctree` reports lock-hold
nanoseconds for diagnostics. `ChunkSource` octree sources hold a
`shared_ptr<Octree>` owner; workers resolve the subtree after acquiring the
lock and never keep a raw pointer in a queued descriptor.

## Bounded pager

- Two independent worker pools: save workers default 2, load workers default 2;
  each worker owns one chunk end-to-end (no split CPU/IO stages in this phase).
- Bounded descriptor queues: default 32 save / 32 load unique-key descriptors;
  priority ordering (Critical > High > Normal > Prefetch > Background, FIFO
  ties); submissions beyond capacity fail with `QueueFull`.
- Coalescing: at most one queued descriptor and one active job per key per
  direction; duplicate requests join the existing job/ticket and receive one
  completion listing all request ids. A save requested for a newer revision
  while an older save is active is preserved as a trailing queued descriptor
  and executed after the active job; stale completions never mark a newer
  current revision persisted or clean.
- Revision ledger: explicit `markDirty(key)` increments `currentRevision` and
  sets dirty; `persistedRevision` advances only after durable successful publish
  (never regresses); ledger records states, in-flight/queued revisions,
  generations/priorities, persisted file metadata, last errors and counters.
  No automatic scene edit tracking is claimed in this phase.
- Transient bounds: fixed per-job reservations
  `maxSnapshot + maxUncompressed + maxStored + 2*gzipBuffer + 64 KiB` charged
  to `maxSaveScratchBytes` / `maxLoadScratchBytes` (default 128 MiB each) before
  snapshot/payload/compression buffer allocation; configs smaller than one job
  reservation are rejected. Queued jobs wait when budget is full (deferred);
  diagnostics report peak reservations, actual snapshot/stored/load staging,
  compression buffers and deferral counts. Load completion snapshots keep their
  reservation/staging charged until the completion is polled or discarded,
  bounding completion handoff memory. `maxOpenFiles` permits (default 8) bound
  concurrent file operations; completion notice queues are bounded (default 64
  save / 16 load).
- Atomic revisions: before rename the save worker invokes the store revision
  guard under pager metadata lock; `persistedRevision > jobRevision` returns
  `StaleRevision` and cleans temp; cancellation/stopping before rename rejects
  publication. A failed/cancelled save never updates persisted revision or
  deletes resident data (this phase does not own live eviction).
- Loading validates header/identity/bounds/caps/file size/CRC before payload
  allocation, bounds node count/uncompressed size before/during inflation,
  returns detached snapshot; a load whose file revision is older than a
  registered source's dirty `currentRevision` is rejected with `LoadStale`
  (`stale=true`, empty snapshot) without modifying file/ledger.
- Cancellation: `cancelRequest(ticket)` removes a queued waiter; if last waiter
  the queued descriptor is removed with no completion; active jobs are flagged
  and abort at the next phase boundary/cancel check (encode/decode loops check
  cancellation; save guard checks before rename), releasing staging and temp
  files without partial publication. `stop()` is idempotent: rejects new work,
  cancels queued descriptors without notices, flags active jobs, discards
  undrained completion handoffs and releases staging, joins all workers, releases
  source owners/reservations and keeps ledger queryable.
- Diagnostics: `ChunkPager::diagnostics()` returns current/peak worker/queue/
  completion counts, reserved/snapshot/stored/decoding/compression/open-file
  bytes, request/coalesce/complete/fail/cancel/stale/queue-full/budget-deferred
  counters, total bytes read/written and snapshot capture lock-hold stats.

## Allocator stable-slab reclamation (Phase 3 Option A)

`Allocator<T>` keeps a stable, non-compacting slab table. Each table entry
stores its immutable `startIndex = blockIdx * blockSize`, active state, live
object count, per-slot live bitmap and reserved bytes; `getIndex()` still
returns `startIndex + offset`, `getFromIndex()`/`getFromIndices()` still resolve
`index / blockSize` and `index % blockSize`. Allocations construct `T` in the
slot, deallocations run `~T` exactly once, and `reset()`/destruction destroy
live objects before releasing storage. Slabs with zero live objects are
eligible but not freed implicitly by node/child deallocation:
`Allocator::reclaimEmptySlabs()` removes their indices from the free list and
debug tracking, releases the backing storage (`mmap`/`munmap` on POSIX,
`malloc`/`free` fallback), records the full slab capacity deallocation once in
Task 27 accounting and marks the table slot inactive without erasing or
shifting entries. A later allocation may reuse that empty table slot with its
original index range; while inactive, indices into the slot are rejected.
`OctreeAllocator::reclaimEmptySlabs()`/`Octree::reclaimEmptySlabs()` apply this
to node, child-block and payload allocators. `OctreeNodePayloadPool` preserves
its 16-shard canonical hashing/equality and reference counts, removes entries
from shard buckets before destroying slots, and reclaims payload slabs when all
entries in the slab reach zero references. Released slabs are never referenced
by live `ChildBlock::children[8]`, `OctreeNode::blockId`, roots or payload
refcounts; the 32-bit index has no generation tag, so stale indices must be
dropped before the same table slot is reused. Task 27 accounting keeps
`AuthoritativeWorld`/`Octree` or `SdfPayload` unchanged, releases reservations
exactly once and balances slab/object allocation and deallocation counters.
Reclamation frees allocator slabs and memory; it does not detach world chunks,
page out live nodes or wire `ChunkPager` to eviction. See
`docs/reports/allocator_slab_reclamation_implementation.tex`.

## Compatibility and limits

- Legacy `SCNBNNDL1` V1–V9 bundles, `OctreeFile`/`OctreeNodeFile` formats,
  `OctreeNodeSerialized`/`OctreeSerialized` layouts, existing gzip helpers in
  `src/core/math/Math.cpp` and `SDFCMP01` files remain unchanged and readable.
  The new store is an independent sidecar directory format.
- CRC32 is an integrity check, not a cryptographic digest; untrusted/adversarial
  stores would need a stronger versioned digest.
- Hard links/symlinks and unsupported filesystem rename/fsync semantics are not
  defended against; the durability contract applies to local POSIX filesystems
  that honour file/directory fsync and atomic rename.
- No live page-out/page-in, pager-triggered allocator slab reclamation, Task 27
  memory pressure integration, `MemoryRegionResidency` extension, GPU/renderer
  coordination, `ChunkManager`/`ChunkState` lifecycle or `LocalScene` wiring is
  implemented in this phase. Phase 3 Option A allocator reclamation exists as
  an independent allocator/octree API (see above) but is not invoked by
  `ChunkPager` and does not detach chunks. Pager scratch is not registered with
  Task 27 accounting and is not relabelled authoritative; its own explicit
  bounded reservations are the contract until Phase 4 integration.

## Tests and evidence

- `scripts/test_disk_backed_chunk_residency.sh` / `tests/disk_backed_chunk_residency_test.cpp`:
  537 CPU checks, 0 failures (see implementation report).
- `scripts/bench_disk_backed_chunk_residency.sh` / `tests/disk_backed_chunk_residency_bench.cpp`:
  raw results under `logs/disk-backed-chunk-residency/benchmark_raw.json` and
  `benchmark.log`.
- Existing CPU regressions rerun green with `SDF_COMPRESSION_SKIP_GPU=1`:
  `test_sdf_compression.sh` (312 checks), `test_octree_payload_pool.sh` (12),
  `test_memory_budget.sh` (85), `test_octree_paint.sh` (18). Their source lists
  were repaired to include the existing Task 27 memory translation units; no
  expected-result checks were changed. `test_virtual_sdf_octree.sh` exits on its
  pre-existing shader-size guard before its CPU test (`OctreeRaymarchTraceFlat`
  610,780 B > 600,000 B guard) and is unrelated to this storage module.
- Phase 3 allocator reclamation: `scripts/test_allocator_slab_reclamation.sh`
  (stable-slot reuse, lifetime, stale-index rejection, concurrency, payload
  sharing/refcount, Task 27 accounting) and
  `scripts/bench_allocator_slab_reclamation.sh` (accounting + separate process
  RSS measurements under `logs/allocator-slab-reclamation/`); see
  `docs/reports/allocator_slab_reclamation_implementation.tex`.
