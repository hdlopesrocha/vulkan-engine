# `src/geometry/octree/raymarch/progressive/gpu/`

Vulkan-free Phase 6B Task F CPU-to-GPU streaming/publication planning layer
for the existing raymarch table ABI. This module never creates Vulkan objects
itself and never depends on `LocalScene`, `ChunkResidencyManager`, `MyApp`,
shaders or renderer internals: it consumes validated Task D immutable node sets
and authoritative Task E source identities, builds the deterministic CPU table
through `ProgressiveTableBuilder`, derives exact upload operations and validates
CPU mirror parity. The production Vulkan owner
(`src/render/passes/octree/OctreeRaymarchRenderer`) executes the immutable
revision transfer and frame-slot binding from this plan.

**API reference:** [API.md](API.md)
**Contract:** [`docs/specs/progressive_gpu_streaming.md`](../../../../../../docs/specs/progressive_gpu_streaming.md)

## Contents

| File | Purpose |
|---|---|
| `ProgressiveGpuAbi.hpp` | Audited production ABI constants/validators: 96-byte `OctreeRaymarchNode` (6 x vec4), 48-byte `OctreeRaymarchRoot` (4 x 4 B + 2 x vec4), 16-byte record alignment and overflow-safe table validation. |
| `ProgressiveGpuRepresentationState.hpp` | Representation lifecycle state (Empty/Uploading/UploadComplete/Published/Retired/Failed/Cancelled). |
| `ProgressiveGpuRepresentationMetadata.hpp` | Exact Task D `ProgressiveVersion`, Task E `ProgressiveSourceIdentity`, scene binding token, publication sequence, ABI version, table hash, node/root counts/capacities, fresh/incremental flags and last GPU use token. |
| `ProgressiveGpuPlanFallbackReason.hpp` | Explicit full-replacement fallback reasons (initial, fresh base, truncation/count change, structural, too many ranges, byte fraction threshold, invalid target). |
| `ProgressiveGpuUploadOperationKind.hpp`, `ProgressiveGpuUploadOperation.hpp` | Deterministic full/range node/root upload operation with owned immutable staging bytes, byte range, alignment, target version/source and bounds/overlap validation. |
| `ProgressiveGpuUploadPlan.hpp` | Full/incremental/no-op plan with exact changed/avoided bytes, range counts, capacities and operations. |
| `ProgressiveGpuUploadPlanBuilder.hpp/.cpp` | Compares actual `ProgressiveTableBuilder` target bytes against the tracked CPU mirror, coalesces sparse changes, falls back deterministically to full replacement (shrink/truncation, range limit, changed-byte threshold), validates plan bounds/alignment/non-overlap/ordering. |
| `ProgressiveGpuStreamingConfig.hpp` | Explicit bounded policy: max node/root records, upload ops/bytes per pump, outstanding batches, staging bytes/blocks, unpublished/retired representation caps, full-replacement fraction, incremental range cap, coalescing gap. |
| `ProgressiveGpuTableMirror.hpp/.cpp` | Transactional CPU reconstruction mirror: initializes from base or target shape, applies owned operations with bounds/alignment checks (failed apply leaves bytes unchanged), checks exact target bytes and `ProgressiveTableParity` semantic parity. |
| `ProgressiveGpuUploadBatch.hpp`, `ProgressiveGpuFrameSlot.hpp`, `ProgressiveGpuRetiredRepresentation.hpp` | Immutable upload batch, frame-slot publication/use token, and bounded retired representation entries. |
| `ProgressiveGpuStreamingStatus.hpp`, `ProgressiveGpuStreamingResult.hpp` | Typed rejection/status values and per-operation counters/diagnostics. |
| `ProgressiveGpuStreamingCoordinator.hpp/.cpp` | Vulkan-free coordinator state machine: Task D/E submission validation, no-op metadata adoption, bounded batch scheduling, composite CPU mirror validation, latest-wins pending supersession, source invalidation/fresh-base recovery, atomic publication, multi-slot frame-use tracking and bounded retirement. |

## Production integration

- `OctreeRaymarchRenderer::uploadProgressive` is the opt-in production entry
  point (`VULKAN_PROGRESSIVE_GPU_STREAMING=1`, default off). It validates the
  Task D node set/source through this coordinator, executes the existing
  immutable revision transfer (T8 partial device-copy + staging transfer with
  transfer->shader barriers) and binds the frame slot only after upload success.
- Existing full-table `upload()` remains the default and fallback. Once a
  progressive GPU representation is published, ordinary uploads do not
  overwrite it; source invalidation preserves the last published representation
  and requires a fresh full base.
- `MyApp::pumpProgressiveGpuStreaming` consumes the Task E coordinator's
  current immutable representation when residency integration is active; the
  `VULKAN_PROGRESSIVE_GPU_STREAMING_TEST=1` opt-in headless diagnostic path
  bootstraps an initial captured base from the active scene layer to exercise
  the production upload/frame-slot path without changing default behavior.
- No Task E reader guards, scene/octree/chunk pointers or resident source
  lifetime are held by this module: only owned byte vectors and immutable
  value metadata are retained.

## Verification

- `scripts/test_progressive_gpu_streaming.sh` — CPU matrix A–H (197 checks) via
  `tests/progressive_gpu_streaming_test.cpp`; normal and ASan/UBSan, optional
  TSan build flag (runtime availability documented by the report).
- `scripts/bench_progressive_gpu_streaming.sh` — CPU planner/mirror/scheduler
  benchmark (`tests/progressive_gpu_streaming_bench.cpp`); deliberately reports
  no GPU transfer timing as CPU planner timing.
- Logs/JSON under `logs/camera-prioritized-morton/task-f/`.
