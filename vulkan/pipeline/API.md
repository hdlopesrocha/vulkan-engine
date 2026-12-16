# `vulkan/pipeline/` API

Unified canonical pipeline descriptions, content-addressed shader modules,
descriptor/pipeline layout registries, the deduplicating pipeline registry,
asynchronous compilation/prewarming, persistent cache/binary stores, optional
graphics-pipeline-library cache, diagnostics and the original `ShaderStage` /
push-constant shader contracts.

## Classes

### `PipelineHash` (`PipelineHash.hpp`)

Deterministic hashing and canonical little-endian serialization helpers.

- `static uint64_t fnv1a64(const void* data, size_t size, uint64_t seed = 14695981039346656037ull)`
- `static uint64_t fnv1a64(const std::vector<uint8_t>& bytes, uint64_t seed = 14695981039346656037ull)`
- `static uint64_t combine(uint64_t a, uint64_t b)`
- `static std::string hex64(uint64_t value)`
- `static void appendU8/U16/U32/U64/I32/F32/Bool(...)`; `appendBytes(out, data, size)`; `appendString(out, value)`; template `appendEnum<Enum>(out, value)` (writes the enum as `u32`).

### `PipelineState` (`PipelineState.hpp`)

`enum class PipelineState { NotRequested, Queued, Compiling, Ready, Failed }`.

### `PipelinePriority` (`PipelinePriority.hpp`)

`enum class PipelinePriority { High = 0, Medium = 1, Low = 2 }`.

### `PipelineKind` (`PipelineKind.hpp`)

`enum class PipelineKind { Graphics, Compute }`.

### `ShaderStageKey` (`ShaderStageKey.hpp`)

`struct ShaderStageKey { VkShaderStageFlagBits stage; std::string entryPoint = "main"; uint64_t moduleHash; uint64_t moduleSize; std::vector<uint8_t> specialization; }`

- `std::vector<uint8_t> serialize() const`
- `operator==` defaulted.

### `GraphicsPipelineDesc` (`GraphicsPipelineDesc.hpp`)

Canonical graphics pipeline description. Nested structs:

- `VertexBinding { uint32_t binding; uint32_t stride; VkVertexInputRate inputRate; }`
- `VertexAttribute { uint32_t location; uint32_t binding; VkFormat format; uint32_t offset; }`
- `StencilOpState { VkStencilOp failOp, passOp, depthFailOp; VkCompareOp compareOp; uint32_t compareMask, writeMask, reference; }`
- `ColorBlendAttachment { VkBool32 blendEnable; VkBlendFactor srcColorBlendFactor, dstColorBlendFactor; VkBlendOp colorBlendOp; VkBlendFactor srcAlphaBlendFactor, dstAlphaBlendFactor; VkBlendOp alphaBlendOp; VkColorComponentFlags colorWriteMask; }`

Fields: `VkPipelineCreateFlags flags`; `uint32_t libraryFlags`; `std::vector<uint8_t> layoutKey`; `std::vector<ShaderStageKey> stages`; `vertexBindings`; `vertexAttributes`; `VkPrimitiveTopology topology`; `VkBool32 primitiveRestartEnable`; `uint32_t patchControlPoints`; `viewportCount`; `scissorCount`; `staticViewports` (`std::vector<std::array<float,6>>`); `staticScissors` (`std::vector<std::array<int32_t,4>>`); `dynamicStates`; raster fields (`depthClampEnable`, `rasterizerDiscardEnable`, `polygonMode`, `cullMode`, `frontFace`, `depthBiasEnable`, `lineWidth`); multisample fields (`rasterizationSamples`, `sampleShadingEnable`, `minSampleShading`, `sampleMask`, `alphaToCoverageEnable`, `alphaToOneEnable`); depth/stencil fields (`depthTestEnable`, `depthWriteEnable`, `depthCompareOp`, `depthBoundsTestEnable`, `minDepthBounds`, `maxDepthBounds`, `stencilTestEnable`, `frontStencil`, `backStencil`); blend fields (`logicOpEnable`, `logicOp`, `blendConstants`, `colorAttachments`); dynamic-rendering fields (`colorFormats`, `depthFormat`, `stencilFormat`, `viewMask`, `renderingLayerCount`).

- `std::vector<uint8_t> serialize() const` — deterministic, sorted stages/bindings/attributes/dynamic states.
- `operator==` defaulted.

### `ComputePipelineDesc` (`ComputePipelineDesc.hpp`)

`struct ComputePipelineDesc { VkPipelineCreateFlags flags = 0; ShaderStageKey stage; std::vector<uint8_t> layoutKey; int32_t basePipelineIndex = -1; }`

- `std::vector<uint8_t> serialize() const`; defaulted `operator==`.

### `DescriptorSetLayoutDesc` (`DescriptorSetLayoutDesc.hpp`)

- Nested `Binding { uint32_t binding; VkDescriptorType descriptorType; uint32_t descriptorCount; VkShaderStageFlags stageFlags; std::vector<VkSampler> immutableSamplers; VkDescriptorBindingFlags bindingFlags; }`.
- Fields `VkDescriptorSetLayoutCreateFlags flags`, `std::vector<Binding> bindings`.
- `std::vector<uint8_t> serialize() const` (sorts bindings by binding number); `operator==` compares serialization.

### `DescriptorSetLayoutRegistry` (`DescriptorSetLayoutRegistry.hpp`)

- `using CreateFn = std::function<VkDescriptorSetLayout(const DescriptorSetLayoutDesc&)>`; `using DestroyFn = std::function<void(VkDescriptorSetLayout)>`.
- `struct Counters { uint64_t created, reused, destroyed; }`.
- `DescriptorSetLayoutRegistry(CreateFn create, DestroyFn destroy)`; non-copyable; destructor calls `destroyAll()`.
- `VkDescriptorSetLayout getOrCreate(const DescriptorSetLayoutDesc& desc)` — returns shared handle, increments ref count.
- `bool release(VkDescriptorSetLayout layout)` — returns true if destroyed on last ref.
- `bool getKey(VkDescriptorSetLayout layout, std::vector<uint8_t>& outKey) const`.
- `void destroyAll()`; `Counters counters() const`; `size_t liveCount() const`.

### `PipelineLayoutDesc` (`PipelineLayoutDesc.hpp`)

Fields `std::vector<VkDescriptorSetLayout> setLayouts`; `std::vector<std::vector<uint8_t>> setLayoutContentKeys` (optional parallel canonical content keys; fallback handle identity); `std::vector<VkPushConstantRange> pushConstantRanges`; `VkPipelineLayoutCreateFlags flags`.

- `std::vector<uint8_t> serialize() const` (sorts push-constant ranges, uses content keys); `operator==` compares serialization.

### `PipelineLayoutRegistry` (`PipelineLayoutRegistry.hpp`)

- `using CreateFn = std::function<VkPipelineLayout(const PipelineLayoutDesc&)>`; `using DestroyFn = std::function<void(VkPipelineLayout)>`.
- `struct Counters { uint64_t created, reused, destroyed; }`.
- `PipelineLayoutRegistry(CreateFn create, DestroyFn destroy)`; non-copyable.
- `VkPipelineLayout getOrCreate(const PipelineLayoutDesc& desc)`.
- `bool release(VkPipelineLayout layout)`; `bool getKey(VkPipelineLayout layout, std::vector<uint8_t>& outKey) const`.
- `void destroyAll()`; `Counters counters() const`; `size_t liveCount() const`.

### `ShaderModuleCache` (`ShaderModuleCache.hpp`)

- `using CreateFn = std::function<VkShaderModule(const std::vector<char>&)>`; `using DestroyFn = std::function<void(VkShaderModule)>`; `using ReadFileFn = std::function<std::vector<char>(const std::string&)>`.
- `struct Identity { uint64_t contentHash; uint64_t contentSize; }`.
- `struct Counters { uint64_t created, reused, destroyed; }`.
- `ShaderModuleCache(CreateFn, DestroyFn, ReadFileFn readFile = {})`; non-copyable.
- `VkShaderModule getOrCreate(const std::string& path)` — path cache then content dedupe.
- `VkShaderModule getOrCreateByContent(const std::vector<char>& code)`.
- `bool getIdentity(VkShaderModule module, Identity& out) const`.
- `void destroyAll()`; `Counters counters() const`; `size_t liveCount() const`.

### `PipelineRegistry` (`PipelineRegistry.hpp`)

- `using CreatePipelineFn = std::function<VkResult(VkPipeline*)>`; `using DestroyPipelineFn = std::function<void(VkPipeline)>`.
- `struct Counters { uint64_t totalRequests, graphicsRequests, computeRequests, uniquePipelines, graphicsUnique, computeUnique, deduplicatedRequests, graphicsDeduplicated, computeDeduplicated, creationFailures, totalCompileCount, graphicsCompileCount, computeCompileCount; double totalCompileMs, graphicsCompileMs, computeCompileMs, maxCompileMs; uint64_t activeCompileSlots, maxConcurrentCompiles; }`.
- `PipelineRegistry(DestroyPipelineFn destroy, unsigned maxConcurrentCompiles = 1, bool deduplicate = true)`.
- `VkPipeline getOrCreateGraphics(const GraphicsPipelineDesc&, const CreatePipelineFn&, const char* name = nullptr, std::string* error = nullptr)`.
- `VkPipeline getOrCreateCompute(const ComputePipelineDesc&, const CreatePipelineFn&, const char* name = nullptr, std::string* error = nullptr)`.
- `VkPipeline findGraphics(const GraphicsPipelineDesc&) const`; `VkPipeline findCompute(const ComputePipelineDesc&) const`.
- `PipelineState graphicsState(const GraphicsPipelineDesc&) const`; `PipelineState computeState(const ComputePipelineDesc&) const`.
- `bool release(VkPipeline pipeline)` — true if last reference destroyed it.
- `void destroyAll()`; `Counters counters() const`; `size_t liveCount() const`.

### `AsyncPipelineCompiler` (`AsyncPipelineCompiler.hpp`)

- `using Job = std::function<bool()>` (true = success).
- `struct Counters { uint64_t queued, started, completed, failed, cancelled; double totalMs, maxMs, averageMs; }`.
- `explicit AsyncPipelineCompiler(unsigned workerCount = 1, size_t maxQueueSize = 0)`; destructor calls `shutdown()`.
- `bool enqueue(const std::string& key, PipelinePriority priority, Job job)` — false for duplicate active/ready key, shutdown, invalid/empty queue.
- `bool cancel(const std::string& key)` — cancels only queued state.
- `bool waitFor(const std::string& key)` — blocks until not queued/compiling; true only on `Ready`.
- `PipelineState state(const std::string& key) const`; `bool isReady(const std::string& key) const`.
- `void waitIdle()`; `void shutdown()` — joins workers, clears queued jobs, releases waiters.
- `size_t queueSize() const`; `unsigned activeWorkers() const`; `unsigned configuredWorkers() const`; `Counters counters() const`.

### `PipelinePrewarmer` (`PipelinePrewarmer.hpp`)

- `struct Requirement { std::string key; PipelinePriority priority = PipelinePriority::High; bool essential = false; AsyncPipelineCompiler::Job create; }`.
- `struct Counters { uint64_t sceneSwitches, queued, reused, cancelled, essentialFailures; }`.
- `explicit PipelinePrewarmer(AsyncPipelineCompiler& compiler)`.
- `void declareScene(const std::string& sceneName, std::vector<Requirement> requirements)`.
- `void clearScene(const std::string& sceneName)`.
- `bool activateScene(const std::string& sceneName, bool waitForEssential = true)` — queues missing requirements, reuses ready ones, cancels previous scene queued optional keys not needed by the new scene; waits only for essential if requested; returns false if scene unknown or an essential requirement failed.
- `bool isActive(const std::string& sceneName) const`; `std::string activeScene() const`; `Counters counters() const`.

### `PipelineStats` (`PipelineStats.hpp`)

Plain aggregate with `std::string format() const`. Fields: `totalRequests`, `graphicsRequests`, `computeRequests`, `uniquePipelines`, `graphicsUnique`, `computeUnique`, `deduplicatedRequests`, `graphicsDeduplicated`, `computeDeduplicated`, `cacheLoaded`, `cacheLoadBytes`, `cacheLoadMs`, `cacheSaved`, `cacheSaveBytes`, `cacheSaveMs`, `shaderModulesCreated`, `shaderModuleReuses`, `descriptorSetLayoutsCreated`, `descriptorSetLayoutReuses`, `pipelineLayoutsCreated`, `pipelineLayoutReuses`, `pipelineLibraryComponentsCreated`, `pipelineLibraryComponentReuses`, `pipelineLibraryLinkedPipelines`, `pipelineLibrariesSupported`, `pipelineLibrariesEnabled`, `creationFailures`, `compileQueueSize`, `activeCompilationWorkers`, `compileWorkers`, `totalCompileCount`, `totalCompileMs`, `averageCompileMs`, `maxCompileMs`, `graphicsCompileMs`, `computeCompileMs`, `graphicsCompileCount`, `computeCompileCount`, `pipelineBinariesSupported`, `pipelineBinariesRestored`, `pipelineBinariesStored`, `pipelineBinaryRestoreMisses`, `sceneSwitches`, `prewarmRequirementsQueued`, `prewarmRequirementsReused`, `prewarmRequirementsCancelled`.

### `PipelineCacheIdentity` (`PipelineCacheIdentity.hpp`)

Fields: `vendorId`, `deviceId`, `driverVersion`, `apiVersion`, `formatVersion = 1`, `pipelineCacheUUID`, `deviceUUID`, `driverUUID`, `hasDeviceUUID`, `hasDriverUUID`.

- `static PipelineCacheIdentity fromVulkan(VkPhysicalDevice physicalDevice)`.
- `operator==` defaulted; `std::vector<uint8_t> serialize() const`; `std::string toString() const`; `std::string fileName() const`.

### `PipelineCacheStore` (`PipelineCacheStore.hpp`)

- `struct LoadResult { bool found, valid, loadedLegacy; std::string path, error; std::vector<char> data; }`.
- `static constexpr const char* kMagic = "VKPLCACH"`; `static constexpr uint32_t kVersion = 1`.
- `PipelineCacheStore(PipelineCacheIdentity, std::string cacheDir, std::string legacyPath = {})`.
- `LoadResult load() const` — validates header/version/identity/size/checksum; accepts raw legacy file only when the device file is absent; invalid file returns `found=true, valid=false, error`, never crashes.
- `bool save(const std::vector<char>& data, std::string* error = nullptr) const` — writes device-specific file atomically (temp+rename) and legacy raw mirror; rejects empty data.
- `const PipelineCacheIdentity& identity() const`; `const std::string& cacheDir() const`; `const std::string& legacyPath() const`; `std::string cacheFilePath() const`.
- `static std::vector<uint8_t> encodeBlob(const PipelineCacheIdentity&, const std::vector<char>& payload)`; `static bool decodeBlob(const std::vector<uint8_t>& blob, const PipelineCacheIdentity&, std::vector<char>& outPayload, std::string* error)`.

### `GraphicsPipelineLibrary` (`GraphicsPipelineLibrary.hpp`)

- Constants `kVertexInputInterface`, `kPreRasterizationShaders`, `kFragmentShader`, `kFragmentOutputInterface` (mirror `VkGraphicsPipelineLibraryFlagBitsEXT`).
- `using CreateComponentFn = std::function<VkPipeline()>`; `using DestroyFn = std::function<void(VkPipeline)>`.
- `struct Counters { uint64_t componentsCreated, componentsReused, linkedPipelines, linkFailures, fallbacks; }`.
- `GraphicsPipelineLibrary(bool supported, bool enabled)`; `bool supported() const`; `bool enabled() const`; `bool shouldUse() const`; `void setEnabled(bool)`.
- `static std::vector<uint8_t> componentKey(const GraphicsPipelineDesc&, uint32_t libraryFlags)`; `static std::vector<uint8_t> fullPipelineKey(const GraphicsPipelineDesc&)`.
- `VkPipeline getOrCreateComponent(uint32_t libraryFlags, const std::vector<uint8_t>& key, const CreateComponentFn&, bool* outReused = nullptr)`.
- `VkPipeline linkComponents(const std::vector<VkPipeline>& components, const std::function<VkPipeline()>& link, bool* outSucceeded = nullptr)`.
- `void noteFallback()`; `void destroyAll(const DestroyFn&)`; `Counters counters() const`; `size_t componentCount() const`.

### `PipelineBinaryCache` (`PipelineBinaryCache.hpp`)

- `struct Blob { std::vector<uint8_t> key, data; bool valid() const; }`.
- `struct FnTable { PFN_vkCreatePipelineBinariesKHR createPipelineBinaries; PFN_vkDestroyPipelineBinaryKHR destroyPipelineBinary; PFN_vkGetPipelineBinaryDataKHR getPipelineBinaryData; }`.
- `PipelineBinaryCache()`; `PipelineBinaryCache(VkDevice, PipelineCacheIdentity, bool supported, std::string directory)`.
- `bool available() const`; `bool extract(VkPipeline, Blob& out) const`; `bool restore(const Blob&, std::vector<VkPipelineBinaryKHR>& outBinaries) const`; `void destroyBinaries(std::vector<VkPipelineBinaryKHR>&) const`.
- `bool store(const std::string& pipelineKey, const Blob&) const`; `bool load(const std::string& pipelineKey, Blob& out) const`; `std::string filePath(const std::string& pipelineKey) const`.
- `static FnTable resolveFunctions(VkDevice device)`.

### `PipelineManager` (`PipelineManager.hpp`)

- `struct Hooks { ShaderModuleCache::CreateFn createShaderModule; ShaderModuleCache::DestroyFn destroyShaderModule; ShaderModuleCache::ReadFileFn readShaderFile; DescriptorSetLayoutRegistry::CreateFn createDescriptorSetLayout; DescriptorSetLayoutRegistry::DestroyFn destroyDescriptorSetLayout; PipelineLayoutRegistry::CreateFn createPipelineLayout; PipelineLayoutRegistry::DestroyFn destroyPipelineLayout; PipelineRegistry::DestroyPipelineFn destroyPipeline; unsigned asyncWorkers = 1; unsigned maxConcurrentCompiles = 1; bool registryDeduplication = true; bool pipelineLibrariesSupported = false; bool pipelineLibrariesEnabled = false; bool pipelineBinariesSupported = false; }`.
- `explicit PipelineManager(Hooks hooks)`; non-copyable; destructor calls `shutdown()`.
- Accessors: `shaderModules()`, `descriptorSetLayouts()`, `pipelineLayouts()`, `pipelines()`, `graphicsLibraries()`, `asyncCompiler()`, `prewarmer()`.
- `VkShaderModule getOrCreateShaderModule(const std::string& path)`; `VkShaderModule getOrCreateShaderModuleByContent(const std::vector<char>& code)`; `bool shaderStageKeyFromCreateInfo(const VkPipelineShaderStageCreateInfo&, ShaderStageKey& out) const`.
- `VkDescriptorSetLayout getOrCreateDescriptorSetLayout(const VkDescriptorSetLayoutBinding* bindings, uint32_t bindingCount, VkDescriptorSetLayoutCreateFlags flags = 0, const VkDescriptorBindingFlags* bindingFlags = nullptr)`.
- `VkPipelineLayout getOrCreatePipelineLayout(const VkDescriptorSetLayout* setLayouts, uint32_t setLayoutCount, const VkPushConstantRange* pushConstantRanges, uint32_t pushConstantRangeCount, VkPipelineLayoutCreateFlags flags = 0)`.
- `bool pipelineLayoutKey(VkPipelineLayout, std::vector<uint8_t>&) const`.
- `void releaseDescriptorSetLayout(VkDescriptorSetLayout)`; `void releasePipelineLayout(VkPipelineLayout)`; `bool releasePipeline(VkPipeline)`.
- `VkPipeline getOrCreateGraphics(GraphicsPipelineDesc desc, VkPipelineLayout layout, const PipelineRegistry::CreatePipelineFn& create, const char* name = nullptr, std::string* error = nullptr)`; `VkPipeline getOrCreateCompute(ComputePipelineDesc desc, VkPipelineLayout layout, const PipelineRegistry::CreatePipelineFn& create, const char* name = nullptr, std::string* error = nullptr)`.
- `PipelineState graphicsState(const GraphicsPipelineDesc&) const`; `PipelineState computeState(const ComputePipelineDesc&) const`.
- `bool enqueueGraphics(GraphicsPipelineDesc, VkPipelineLayout, const PipelineRegistry::CreatePipelineFn&, PipelinePriority, const char* name = nullptr)`; `bool enqueueCompute(ComputePipelineDesc, VkPipelineLayout, const PipelineRegistry::CreatePipelineFn&, PipelinePriority, const char* name = nullptr)`.
- `bool waitForGraphics(const GraphicsPipelineDesc&)`; `bool waitForCompute(const ComputePipelineDesc&)`.
- `static std::string graphicsPipelineKey(const GraphicsPipelineDesc&)`; `static std::string computePipelineKey(const ComputePipelineDesc&)`.
- Diagnostic note methods: `noteCacheLoad(bytes, ms, loaded)`, `noteCacheSave(bytes, ms)`, `noteLibraryComponent(reused)`, `noteLibraryLinkedPipeline()`, `notePipelineBinaryRestored()`, `notePipelineBinaryStored()`, `notePipelineBinaryMiss()`, `setPipelineLibraryState(supported, enabled)`.
- `PipelineStats stats() const`; `void stopWorkers()`; `void shutdown()`.

### `ShaderStage` (`ShaderStage.hpp`)

`VkPipelineShaderStageCreateInfo` wrapper (unchanged): `ShaderStage() = default`; `ShaderStage(VkShaderModule module, VkShaderStageFlagBits stage)` sets `sType`, `stage`, `module`, `pName = "main"`; public field `VkPipelineShaderStageCreateInfo info{}`.

## Structs and enums (shader contracts)

| Type | Header | Fields | Notes |
|---|---|---|---|
| `PerlinPushConstants` | `PerlinPushConstants.hpp` | `float scale`, `octaves`, `persistence`, `lacunarity`; `uint32_t seed`; `float brightness`, `contrast`; `uint32_t textureSize`; `float time`; `uint32_t debugOutput` | 40-byte mirror of `TextureMixer.comp`. |
| `VideoConvertPushConstants` | `VideoConvertPushConstants.hpp` | six `int32_t` sizes, two padding ints, `offset[3]`, padding, three 3-float matrix rows + padding | 96-byte YUV-to-RGBA block mirror. |
| `VideoTestShapePushConstants` | `VideoTestShapePushConstants.hpp` | `glm::vec4 viewport`, `sphere`; `glm::ivec4 params` | 48-byte `VideoTestPush` block mirror. |

## Contracts

- Keys are deterministic explicit serializations; handle addresses are used
  only as a marked fallback when a descriptor/layout key is unknown.
- `getOrCreate*` returns only successfully created/published handles; failure
  returns `VK_NULL_HANDLE` with `error` when provided; retries are allowed.
- Reference-counted registries destroy only on the last release; `destroyAll`
  is the shutdown fallback.
- Async jobs run outside registry locks; the compile-credit semaphore limits
  simultaneous driver calls (default 1 for RADV). Shutdown waits for running
  jobs and drops queued ones.
- Graphics-pipeline-library and pipeline-binary paths are optional and always
  degrade to conventional creation/availability checks.
