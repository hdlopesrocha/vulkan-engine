# `vulkan/pipeline/`

Unified Vulkan pipeline management: canonical, address-independent pipeline
descriptions; content-addressed shader-module reuse; descriptor-set-layout and
pipeline-layout registries; a deduplicating graphics/compute pipeline registry;
priority-based asynchronous compilation and scene prewarming; device-specific
persistent pipeline cache and optional pipeline-binary storage; optional
graphics-pipeline-library component cache; diagnostics; and the original
`ShaderStage`/push-constant shader-side contracts.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `PipelineHash.hpp`, `.cpp` | Deterministic FNV-1a 64 hashing and little-endian canonical serialization helpers. Never hashes raw Vulkan structures. |
| `ShaderStageKey.hpp`, `.cpp` | Canonical stage description: stage flag, entry point, SPIR-V content hash/size, canonical specialisation map values. |
| `GraphicsPipelineDesc.hpp`, `.cpp` | Canonical graphics pipeline description including every state affecting compilation/compatibility, layout content key, sorted/canonicalised stages, vertex input, raster/multisample/depth-stencil/blend, dynamic state and dynamic-rendering formats. |
| `ComputePipelineDesc.hpp`, `.cpp` | Canonical compute pipeline description (stage key, layout key, flags, base index). |
| `PipelineState.hpp`, `PipelinePriority.hpp`, `PipelineKind.hpp` | Lifecycle states (`NotRequested`/`Queued`/`Compiling`/`Ready`/`Failed`), compile priorities (`High`/`Medium`/`Low`) and pipeline kind enum. |
| `ShaderModuleCache.hpp`, `.cpp` | Content-addressed `VkShaderModule` cache (hash+size identity, path cache, handle-to-identity reverse map, reuse counters, per-cache lock, destroy-all). |
| `DescriptorSetLayoutDesc.hpp`, `.cpp` | Canonical descriptor set layout description (sorted bindings, type/count/stage flags, binding flags, immutable samplers, layout flags). |
| `DescriptorSetLayoutRegistry.hpp`, `.cpp` | Content-deduplicated descriptor set layout registry with reference counting and canonical key query. |
| `PipelineLayoutDesc.hpp`, `.cpp` | Canonical pipeline layout description using descriptor content keys (fallback handle identity), flags and sorted push-constant ranges. |
| `PipelineLayoutRegistry.hpp`, `.cpp` | Reference-counted shared `VkPipelineLayout` registry keyed by canonical layout description. |
| `PipelineRegistry.hpp`, `.cpp` | Central graphics/compute request registry: canonical key lookup, per-key condition-variable slot (single compilation for concurrent identical requests), failure state/retry, reference-counted release, configurable dedupe and compile-credit concurrency limit. |
| `AsyncPipelineCompiler.hpp`, `.cpp` | Priority worker pool with duplicate suppression, queued-job cancellation, per-key state/wait, failure reporting, timings and clean shutdown. |
| `PipelinePrewarmer.hpp`, `.cpp` | Scene requirement declarations (`essential`/priority/job), activation queues missing pipelines, waits only for essential, cancels stale queued optional work on scene switch and reuses ready keys. |
| `PipelineStats.hpp`, `.cpp` | Diagnostics snapshot: requests/unique/dedup graphics+compute, compile counts/times/failures, module/layout/cache reuse, cache load/save, library components/links, binaries, queue/workers, prewarm; `format()` produces the shutdown summary. |
| `PipelineCacheIdentity.hpp`, `.cpp` | Device/driver/cache-format identity (vendor, device, driver version, API version, pipeline-cache UUID, device UUID, driver UUID, format version); device filename and string. |
| `PipelineCacheStore.hpp`, `.cpp` | Persistent cache files at `cache/pipelines/<identity>.bin` with magic/version/identity/checksum header, atomic save, validation/corruption recovery and legacy `pipeline_cache.bin` raw mirror for snapshot tooling. |
| `GraphicsPipelineLibrary.hpp`, `.cpp` | `VK_EXT_graphics_pipeline_library` capability/enable decision, four component subset keys, component cache with reuse counters, linking wrapper and fallback accounting. |
| `PipelineBinaryCache.hpp`, `.cpp` | Optional `VK_KHR_pipeline_binary` entry-point resolution, extraction/restore wrappers, validated per-device persistent key/data storage; failure degrades to unavailable. |
| `PipelineManager.hpp`, `.cpp` | Facade owning the shader/layout registries, pipeline registry, graphics library cache, async compiler and prewarmer; implements shader-stage canonicalisation, layout helpers, graphics/compute requests, async enqueue, diagnostics and ordered shutdown. |
| `ShaderStage.hpp`, `.cpp` | Original `VkPipelineShaderStageCreateInfo` wrapper (entry point `"main"`). |
| `PerlinPushConstants.hpp`, `VideoConvertPushConstants.hpp`, `VideoTestShapePushConstants.hpp` | CPU mirrors of compute/fragment push-constant blocks. |

## Request flow

1. `VulkanApp::createGraphicsPipeline*` / `createComputePipeline` /
   `RendererUtils::buildFullscreenPipeline` build a canonical description and
   obtain/create the pipeline layout through the central manager.
2. `PipelineManager::getOrCreateGraphics` / `getOrCreateCompute` fills the
   layout content key and calls `PipelineRegistry`.
3. The registry maps the serialized description to a per-key slot. One caller
   compiles (under the configurable compile-credit limit); identical concurrent
   callers wait on the slot and reuse the published handle. Failed creation
   stores state/error and never publishes a partial handle; a later request can
   retry.
4. Successful handles are registered with `VulkanResourceManager` by the
   creating translation unit (factory callback). Registry release callbacks
   remove the handle from the resource manager and destroy it only when the
   last reference is dropped.
5. Shutdown order: stop async workers (finish running jobs, drop queued) →
   destroy pipelines → pipeline layouts → descriptor set layouts → shader
   modules → device/resource cleanup. The persistent cache is saved before
   `vkDestroyPipelineCache` (device-specific file plus legacy mirror).

## Environment toggles (diagnostics/benchmarks)

| Variable | Default | Effect |
|---|---|---|
| `VULKAN_PIPELINE_WORKERS` | `1` | Async compiler worker count (`1..16`). |
| `VULKAN_PIPELINE_COMPILE_CONCURRENCY` | `1` | Maximum simultaneous driver pipeline-creation calls (`1..16`); default one preserves RADV stability on the reference 680M. |
| `VULKAN_PIPELINE_REGISTRY` | `1` | `0` disables deduplication (benchmark baseline; layouts/modules still reuse). |
| `VULKAN_PIPELINE_LIBRARIES` | unset | `1` enables `VK_EXT_graphics_pipeline_library` partial-component creation/linking when detected and supported; failures fall back to conventional creation. |
| `VULKAN_PIPELINE_BINARIES` | unset | `1` enables optional `VK_KHR_pipeline_binary` extraction/storage/restore when all entry points resolve; unsupported drivers report unavailable. |

## Tests and benchmarks

- `scripts/test_pipelines.sh` compiles and runs `tests/pipeline_test.cpp`
  (CPU-only, 157 checks) covering canonical hashing/equality, concurrent
  deduplication, shader module and layout reuse, async priorities/cancellation/
  failure/shutdown, scene prewarming, GPL component caching/fallback,
  persistent-cache validation/device separation/corruption recovery and binary
  cache persistence.
- `scripts/bench_pipelines.sh` runs the built app across cold/warm cache,
  registry on/off, worker concurrency, GPL, pipeline-binary and corrupt-cache
  scenarios, writing `logs/pipeline_bench/summary.csv` and per-run logs.
  `--cpu` runs the CPU test suite and registry microbenchmark.

## Contracts

- Raw Vulkan structs are never hashed; every key is explicitly serialized.
- Handles are published only after successful creation; failed attempts leave
  no registered pipeline.
- Shared layouts/modules/pipelines outlive every caller reference; explicit
  renderer cleanup uses `releasePipeline*` rather than `vkDestroy*`.
- Async jobs must finish or be dropped before device teardown; `PipelineManager`
  shutdown is called before `VulkanResourceManager::cleanup`.
- Optional extensions never gate startup; unsupported or failed optional paths
  fall back to conventional creation.
- `vulkan/pipeline/README.md` and `API.md` describe the public APIs; push
  constant field layouts remain part of the shader contract.
