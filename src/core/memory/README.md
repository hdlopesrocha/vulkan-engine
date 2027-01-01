# `src/core/memory/` — hierarchical memory accounting and budget control

Vulkan-free, CPU-only memory-management layer added by Task 27. It provides
reliable CPU/GPU accounting, configurable budgets (total engine, CPU, GPU,
per-subsystem, per-region, safety margin, emergency headroom), explicit
admission outcomes, safe reconstructible-cache eviction hooks, pressure
levels with hysteresis, region residency tracking and diagnostics.

**API reference:** [API.md](API.md)

## Files

| File | Role |
|---|---|
| `MemoryCategory.hpp/.cpp` | Four ownership categories: AuthoritativeWorld, ReconstructibleDerived, Transient, GpuResident. |
| `MemorySubsystem.hpp/.cpp` | Fixed logical-owner enum (Octree, SdfPayload, Terrain, Vegetation, WorldGeneration, Streaming, Rendering, Geology, ...). |
| `MemoryRegionId.hpp/.cpp` | Stable 64-bit region id and FNV-1a key helper (`0` = global). |
| `MemoryPressureLevel.hpp/.cpp` | Normal / Elevated / High / Critical levels with names/keys. |
| `MemoryAllocationOutcome.hpp/.cpp` | Five admission outcomes: Granted, Deferred, ReducedDetail, EvictedReconstructible, Failed. |
| `MemoryRequestPriority.hpp/.cpp` | Speculative / Background / Normal / High / Emergency priority. |
| `MemoryAllocationRequest.hpp` | Admission request (bytes, minimum/reducible detail, category, subsystem, region, priority, GPU/authoritative flags, deferrability). |
| `MemoryAccountingSnapshot.hpp` | Point-in-time snapshot (categories, subsystems, regions, caches, budgets, pressure, host info, counters). |
| `MemoryAccounting.hpp/.cpp` | Lock-light atomic accounting: allocated/used/reserved bytes, peaks, allocation/deallocation counts, per-category/subsystem atomics and per-region map (only touched when a region is supplied). |
| `MemoryReclaimProvider.hpp` | Interface implemented by reconstructible-cache owners; owner enforces pinning/in-flight safety and keeps accounting in sync. |
| `MemoryReservation.hpp/.cpp` | Move-only RAII admission reservation with commit/cancel. |
| `MemoryAdmissionResult.hpp` | Admission decision + reservation + diagnostic. |
| `MemoryWorkloadPolicy.hpp` | Derived per-pressure-level work policy (detail scale, background scale, streaming/cache/speculative gates). |
| `MemoryRegionResidency.hpp/.cpp` | Region residency records (authoritative/unsaved/pinned/active/in-flight barriers, stable generation, deterministic eviction selection). |
| `MemoryBudgetConfig.hpp/.cpp` | Configurable budgets/limits/thresholds with host-derived defaults and environment overrides. |
| `HostMemoryInfo.hpp/.cpp` | `/proc/meminfo` MemAvailable fallback sysconf, process RSS. |
| `GpuResourceKind.hpp/.cpp`, `GpuMemoryAccounting.hpp/.cpp` | Separate GPU lifetime accounting by resource kind, driver heap usage/budget, staging, in-flight uploads, deferred-destruction bytes. |
| `MemoryBudgetController.hpp/.cpp` | Central controller: budgets, pressure/hysteresis, admission reservations, reclaim providers, snapshots. |
| `MemoryDiagnostics.hpp/.cpp` | Text and JSON diagnostics formatting. |

## Ownership and accounting rules

- Authorities (`AuthoritativeWorld`: octree node/child-block/payload slabs,
  saved terrain/edits) are never evicted or discarded for budget. Under
  pressure refinement stops or requests reduced detail instead.
- Reconstructible data (`ReconstructibleDerived`) may be evicted only through a
  registered `MemoryReclaimProvider`; providers skip pinned, active,
  in-flight and authoritative entries.
- Transient CPU scratch/upload data has explicit owner lifetimes and is
  trimmed (e.g. `ShapeSdfCache` peak capacity) under pressure.
- GPU bytes are accounted separately from CPU bytes. `GpuMemoryAccounting`
  keeps resources counted until the actual Vulkan destroy runs after the
  relevant fence; pending deferred destruction bytes remain visible.
- Pool accounting distinguishes actual slab capacity (`allocatedBytes` /
  `reservedBytes`) from live logical bytes (`usedBytes`). Shared payload
  entries are charged once by the payload pool, never per referencing node.

## Integration

- Phase 4 `ChunkResidencyManager` integration: authoritative chunk regions use
  stable chunk-derived region ids with collision rejection and mirror
  residency/durability/revision/pin/active/in-flight/file metadata;
  `MemoryRegionResidency` gained explicit pager-owned
  `begin/complete/abortPageOut/PageIn` transitions and preserves pins/active
  users/paging flags on descriptor updates. Generic `isEvictable`/`evictSafe`
  still reject authoritative data. Chunk pager transient scratch is admitted
  and charged as `Transient`/`Streaming` before large job allocations and
  released exactly once on completion/failure/cancel/poll/shutdown; the
  authoritative allocator category/subsystem/region stay unchanged.
- `OctreeAllocator` / `Allocator<T>` / `OctreeNodePayloadPool`: slab growth is
  admitted against the controller; `Octree` applies the pressure detail scale,
  tracks per-apply new-node allowance and cooperative cancellation, rolls back
  newly created nodes on failure and exposes `OctreeMemoryStats` plus
  per-region node counts. Stable-slab reclamation (Phase 3 Option A) releases
  completely empty node/child/payload slabs (POSIX `mmap`/`munmap` with
  `malloc`/`free` fallback) and accounts the full slab capacity deallocation
  exactly once with object allocation/deallocation counters and used-byte deltas
  kept balanced across deallocate, reclaim, reset and destruction. Accounting
  category (`AuthoritativeWorld`), subsystem (`Octree`/`SdfPayload`) and region
  are unchanged; no authoritative data is routed through reconstructible
  providers or `MemoryRegionResidency` eviction.
- `InfiniteTerrainListener`: defers non-essential terrain streaming under High
  pressure (preserving the pending request) and registers generated terrain
  regions as authoritative residency records.
- `BiomeTreeCache`: implements `MemoryReclaimProvider`, evicts only models with
  no external references (LRU), and accounts tracked model bytes through
  shared_ptr deleter ownership.
- `VulkanResourceManager` / `VulkanApp`: records VMA buffer/image lifetimes,
  driver heap budgets and staging usage into `GpuMemoryAccounting`; `VulkanApp`
  exposes `gpuMemorySnapshot()` and accepts a central controller.
- App-wide wiring (Tasks 27--29 closure): `MyApp` owns one
  `MemoryBudgetController` and passes it to `VulkanApp`, `BiomeTreeCache`,
  `GlobalTrees`, every `scene::LoadOptions` load (`World`/`LocalScene`/layer
  octrees), the chunk-residency hook and the Open World `GeologicalTimeMachine`.
  `Octree::setMemoryBudgetController()` migrates existing private-controller
  live slab bytes once into the shared controller. `StatsOverlayData`/
  `StatsWidget` render the unified snapshot, region/cache list and active-scene
  octree pool rows (`VULKAN_MEMORY_WIDGET=1` auto-shows the panel);
  `scripts/test_memory_geology_runtime_stress.sh` adds bounded progressive
  scale-1..4 stress/perf coverage. See
  `docs/memory_geology_runtime_validation_closure.tex`.

## Pressure levels and hysteresis

Normal -> Elevated -> High -> Critical thresholds default to 75%, 88%, 96% of
usable budget (after safety margin and emergency headroom). Upward transitions
are immediate; downward transitions require usage below the current threshold
minus hysteresis for `recoveryHoldSamples` consecutive evaluations.
Emergency-priority requests may use emergency headroom but never the safety
margin; normal requests cannot use either. Environment overrides:
`VULKAN_MEMORY_BUDGET_MB`, `VULKAN_MEMORY_GPU_BUDGET_MB`,
`VULKAN_MEMORY_TOTAL_MB`, `VULKAN_MEMORY_SAFETY_MARGIN_PCT`,
`VULKAN_MEMORY_HEADROOM_MB`/`_PCT`, `VULKAN_MEMORY_ELEVATED_PCT`,
`VULKAN_MEMORY_HIGH_PCT`, `VULKAN_MEMORY_CRITICAL_PCT`,
`VULKAN_MEMORY_HYSTERESIS_PCT`, `VULKAN_MEMORY_RECOVERY_SAMPLES`,
`VULKAN_MEMORY_UPDATE_MS`.

## Tests

`scripts/test_memory_budget.sh` CPU-only acceptance suite covers accounting,
admission outcomes, budgets/limits, eviction safety, pressure/hysteresis,
residency eviction, GPU lifetime accounting, octree protection/cancellation,
serialization after pressure and diagnostics. See
`docs/memory_management_budget_control.tex`. Stable-slab reclamation/accounting
coverage is in `scripts/test_allocator_slab_reclamation.sh` and the dated report
`docs/reports/allocator_slab_reclamation_implementation.tex`.
