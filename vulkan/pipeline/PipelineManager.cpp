#include "PipelineManager.hpp"

#include "PipelineHash.hpp"

#include <algorithm>
#include <cstring>
#include <utility>

PipelineManager::PipelineManager(Hooks hooks)
    : shaderModules_(std::move(hooks.createShaderModule),
                     std::move(hooks.destroyShaderModule),
                     std::move(hooks.readShaderFile)),
      descriptorSetLayouts_(std::move(hooks.createDescriptorSetLayout),
                            std::move(hooks.destroyDescriptorSetLayout)),
      pipelineLayouts_(std::move(hooks.createPipelineLayout),
                       std::move(hooks.destroyPipelineLayout)),
      pipelines_(hooks.destroyPipeline, hooks.maxConcurrentCompiles,
                 hooks.registryDeduplication),
      graphicsLibraries_(hooks.pipelineLibrariesSupported,
                         hooks.pipelineLibrariesEnabled),
      destroyPipelineHook_(std::move(hooks.destroyPipeline)),
      asyncCompiler_(hooks.asyncWorkers),
      prewarmer_(asyncCompiler_),
      librarySupported_(hooks.pipelineLibrariesSupported),
      libraryEnabled_(hooks.pipelineLibrariesEnabled),
      binarySupported_(hooks.pipelineBinariesSupported) {}

PipelineManager::~PipelineManager() { shutdown(); }

VkShaderModule PipelineManager::getOrCreateShaderModule(
    const std::string& path) {
    return shaderModules_.getOrCreate(path);
}

VkShaderModule PipelineManager::getOrCreateShaderModuleByContent(
    const std::vector<char>& code) {
    return shaderModules_.getOrCreateByContent(code);
}

bool PipelineManager::shaderStageKeyFromCreateInfo(
    const VkPipelineShaderStageCreateInfo& stage, ShaderStageKey& out) const {
    out = ShaderStageKey{};
    out.stage = stage.stage;
    out.entryPoint = stage.pName ? stage.pName : "main";
    ShaderModuleCache::Identity identity;
    if (shaderModules_.getIdentity(stage.module, identity)) {
        out.moduleHash = identity.contentHash;
        out.moduleSize = identity.contentSize;
    } else if (stage.module != VK_NULL_HANDLE) {
        // Unknown module (created outside the cache): fall back to a handle
        // identity. All engine modules go through the content cache.
        uint64_t handle = 0;
        std::memcpy(&handle, &stage.module,
                    std::min(sizeof(handle), sizeof(stage.module)));
        out.moduleHash = PipelineHash::combine(0x6d6f64756c65ull, handle);
        out.moduleSize = 0;
    }

    if (stage.pSpecializationInfo) {
        const VkSpecializationInfo& info = *stage.pSpecializationInfo;
        struct Entry {
            uint32_t constantID;
            uint32_t size;
            uint32_t offset;
        };
        std::vector<Entry> entries;
        entries.reserve(info.mapEntryCount);
        for (uint32_t i = 0; i < info.mapEntryCount; ++i) {
            const VkSpecializationMapEntry& map = info.pMapEntries[i];
            entries.push_back({map.constantID,
                               static_cast<uint32_t>(map.size),
                               static_cast<uint32_t>(map.offset)});
        }
        std::sort(entries.begin(), entries.end(),
                  [](const Entry& a, const Entry& b) {
                      return a.constantID < b.constantID;
                  });
        std::vector<uint8_t>& spec = out.specialization;
        PipelineHash::appendU32(spec, static_cast<uint32_t>(entries.size()));
        for (const Entry& entry : entries) {
            PipelineHash::appendU32(spec, entry.constantID);
            PipelineHash::appendU32(spec, entry.size);
            if (info.pData && entry.size > 0 &&
                static_cast<size_t>(entry.offset) + entry.size <=
                    info.dataSize) {
                PipelineHash::appendBytes(
                    spec,
                    static_cast<const uint8_t*>(info.pData) + entry.offset,
                    entry.size);
            } else {
                PipelineHash::appendU32(spec, 0);
            }
        }
    }
    return true;
}

VkDescriptorSetLayout PipelineManager::getOrCreateDescriptorSetLayout(
    const VkDescriptorSetLayoutBinding* bindings, uint32_t bindingCount,
    VkDescriptorSetLayoutCreateFlags flags,
    const VkDescriptorBindingFlags* bindingFlags) {
    DescriptorSetLayoutDesc desc;
    desc.flags = flags;
    desc.bindings.reserve(bindingCount);
    for (uint32_t i = 0; i < bindingCount; ++i) {
        DescriptorSetLayoutDesc::Binding binding;
        binding.binding = bindings[i].binding;
        binding.descriptorType = bindings[i].descriptorType;
        binding.descriptorCount = bindings[i].descriptorCount;
        binding.stageFlags = bindings[i].stageFlags;
        binding.bindingFlags = bindingFlags ? bindingFlags[i] : 0;
        if (bindings[i].pImmutableSamplers && bindings[i].descriptorCount > 0) {
            binding.immutableSamplers.assign(
                bindings[i].pImmutableSamplers,
                bindings[i].pImmutableSamplers + bindings[i].descriptorCount);
        }
        desc.bindings.push_back(std::move(binding));
    }
    return descriptorSetLayouts_.getOrCreate(desc);
}

VkPipelineLayout PipelineManager::getOrCreatePipelineLayout(
    const VkDescriptorSetLayout* setLayouts, uint32_t setLayoutCount,
    const VkPushConstantRange* pushConstantRanges,
    uint32_t pushConstantRangeCount, VkPipelineLayoutCreateFlags flags) {
    PipelineLayoutDesc desc;
    desc.flags = flags;
    if (setLayouts && setLayoutCount > 0)
        desc.setLayouts.assign(setLayouts, setLayouts + setLayoutCount);
    if (pushConstantRanges && pushConstantRangeCount > 0)
        desc.pushConstantRanges.assign(pushConstantRanges,
                                       pushConstantRanges +
                                           pushConstantRangeCount);
    desc.setLayoutContentKeys.resize(desc.setLayouts.size());
    for (size_t i = 0; i < desc.setLayouts.size(); ++i) {
        descriptorSetLayouts_.getKey(desc.setLayouts[i],
                                     desc.setLayoutContentKeys[i]);
    }
    return pipelineLayouts_.getOrCreate(desc);
}

bool PipelineManager::pipelineLayoutKey(VkPipelineLayout layout,
                                        std::vector<uint8_t>& outKey) const {
    return pipelineLayouts_.getKey(layout, outKey);
}

void PipelineManager::releaseDescriptorSetLayout(VkDescriptorSetLayout layout) {
    descriptorSetLayouts_.release(layout);
}

void PipelineManager::releasePipelineLayout(VkPipelineLayout layout) {
    pipelineLayouts_.release(layout);
}

bool PipelineManager::releasePipeline(VkPipeline pipeline) {
    return pipelines_.release(pipeline);
}

void PipelineManager::fillLayoutKey(
    const std::vector<VkDescriptorSetLayout>& layouts,
    std::vector<uint8_t>& layoutKey) const {
    PipelineLayoutDesc desc;
    desc.setLayouts = layouts;
    desc.setLayoutContentKeys.resize(layouts.size());
    for (size_t i = 0; i < layouts.size(); ++i) {
        descriptorSetLayouts_.getKey(layouts[i], desc.setLayoutContentKeys[i]);
    }
    layoutKey = desc.serialize();
}

VkPipeline PipelineManager::getOrCreateGraphics(
    GraphicsPipelineDesc desc, VkPipelineLayout layout,
    const PipelineRegistry::CreatePipelineFn& create, const char* name,
    std::string* error) {
    if (desc.layoutKey.empty()) {
        if (!pipelineLayouts_.getKey(layout, desc.layoutKey)) {
            // Unknown layout: derive a deterministic handle key fallback.
            uint64_t handle = 0;
            std::memcpy(&handle, &layout,
                        std::min(sizeof(handle), sizeof(layout)));
            PipelineHash::appendU8(desc.layoutKey, 0x7fu);
            PipelineHash::appendU64(desc.layoutKey, handle);
        }
    }
    return pipelines_.getOrCreateGraphics(desc, create, name, error);
}

VkPipeline PipelineManager::getOrCreateCompute(
    ComputePipelineDesc desc, VkPipelineLayout layout,
    const PipelineRegistry::CreatePipelineFn& create, const char* name,
    std::string* error) {
    if (desc.layoutKey.empty()) {
        if (!pipelineLayouts_.getKey(layout, desc.layoutKey)) {
            uint64_t handle = 0;
            std::memcpy(&handle, &layout,
                        std::min(sizeof(handle), sizeof(layout)));
            PipelineHash::appendU8(desc.layoutKey, 0x7fu);
            PipelineHash::appendU64(desc.layoutKey, handle);
        }
    }
    return pipelines_.getOrCreateCompute(desc, create, name, error);
}

PipelineState PipelineManager::graphicsState(
    const GraphicsPipelineDesc& desc) const {
    GraphicsPipelineDesc copy = desc;
    if (copy.layoutKey.empty()) return PipelineState::NotRequested;
    return pipelines_.graphicsState(copy);
}

PipelineState PipelineManager::computeState(
    const ComputePipelineDesc& desc) const {
    ComputePipelineDesc copy = desc;
    if (copy.layoutKey.empty()) return PipelineState::NotRequested;
    return pipelines_.computeState(copy);
}

std::string PipelineManager::graphicsPipelineKey(
    const GraphicsPipelineDesc& desc) {
    const std::vector<uint8_t> bytes = desc.serialize();
    return "g:" + PipelineHash::hex64(PipelineHash::fnv1a64(bytes)) + ":" +
           std::to_string(bytes.size());
}

std::string PipelineManager::computePipelineKey(
    const ComputePipelineDesc& desc) {
    const std::vector<uint8_t> bytes = desc.serialize();
    return "c:" + PipelineHash::hex64(PipelineHash::fnv1a64(bytes)) + ":" +
           std::to_string(bytes.size());
}

bool PipelineManager::enqueueGraphics(
    GraphicsPipelineDesc desc, VkPipelineLayout layout,
    const PipelineRegistry::CreatePipelineFn& create,
    PipelinePriority priority, const char* name) {
    if (desc.layoutKey.empty()) {
        if (!pipelineLayouts_.getKey(layout, desc.layoutKey)) {
            uint64_t handle = 0;
            std::memcpy(&handle, &layout,
                        std::min(sizeof(handle), sizeof(layout)));
            PipelineHash::appendU8(desc.layoutKey, 0x7fu);
            PipelineHash::appendU64(desc.layoutKey, handle);
        }
    }
    const std::string key = graphicsPipelineKey(desc);
    auto job = [this, desc = std::move(desc), layout, create,
                name = name ? std::string(name) : std::string()]() -> bool {
        VkPipeline pipeline = pipelines_.getOrCreateGraphics(
            desc, create, name.empty() ? nullptr : name.c_str());
        return pipeline != VK_NULL_HANDLE;
    };
    return asyncCompiler_.enqueue(key, priority, std::move(job));
}

bool PipelineManager::enqueueCompute(
    ComputePipelineDesc desc, VkPipelineLayout layout,
    const PipelineRegistry::CreatePipelineFn& create,
    PipelinePriority priority, const char* name) {
    if (desc.layoutKey.empty()) {
        if (!pipelineLayouts_.getKey(layout, desc.layoutKey)) {
            uint64_t handle = 0;
            std::memcpy(&handle, &layout,
                        std::min(sizeof(handle), sizeof(layout)));
            PipelineHash::appendU8(desc.layoutKey, 0x7fu);
            PipelineHash::appendU64(desc.layoutKey, handle);
        }
    }
    const std::string key = computePipelineKey(desc);
    auto job = [this, desc = std::move(desc), layout, create,
                name = name ? std::string(name) : std::string()]() -> bool {
        VkPipeline pipeline = pipelines_.getOrCreateCompute(
            desc, create, name.empty() ? nullptr : name.c_str());
        return pipeline != VK_NULL_HANDLE;
    };
    return asyncCompiler_.enqueue(key, priority, std::move(job));
}

bool PipelineManager::waitForGraphics(const GraphicsPipelineDesc& desc) {
    GraphicsPipelineDesc copy = desc;
    if (copy.layoutKey.empty()) return false;
    return asyncCompiler_.waitFor(graphicsPipelineKey(copy));
}

bool PipelineManager::waitForCompute(const ComputePipelineDesc& desc) {
    ComputePipelineDesc copy = desc;
    if (copy.layoutKey.empty()) return false;
    return asyncCompiler_.waitFor(computePipelineKey(copy));
}

void PipelineManager::noteCacheLoad(uint64_t bytes, double ms, bool loaded) {
    std::lock_guard<std::mutex> lock(noteMutex_);
    cacheLoadBytes_ = bytes;
    cacheLoadMs_ = ms;
    cacheLoaded_ = loaded;
}

void PipelineManager::noteCacheSave(uint64_t bytes, double ms) {
    std::lock_guard<std::mutex> lock(noteMutex_);
    cacheSaveBytes_ = bytes;
    cacheSaveMs_ = ms;
}

void PipelineManager::noteLibraryComponent(bool reused) {
    std::lock_guard<std::mutex> lock(noteMutex_);
    if (reused) ++libraryComponentsReused_;
    else ++libraryComponentsCreated_;
}

void PipelineManager::noteLibraryLinkedPipeline() {
    std::lock_guard<std::mutex> lock(noteMutex_);
    ++libraryLinked_;
}

void PipelineManager::notePipelineBinaryRestored() {
    std::lock_guard<std::mutex> lock(noteMutex_);
    ++binaryRestored_;
}

void PipelineManager::notePipelineBinaryStored() {
    std::lock_guard<std::mutex> lock(noteMutex_);
    ++binaryStored_;
}

void PipelineManager::notePipelineBinaryMiss() {
    std::lock_guard<std::mutex> lock(noteMutex_);
    ++binaryMisses_;
}

void PipelineManager::setPipelineLibraryState(bool supported, bool enabled) {
    std::lock_guard<std::mutex> lock(noteMutex_);
    librarySupported_ = supported;
    libraryEnabled_ = enabled;
}

PipelineStats PipelineManager::stats() const {
    PipelineStats stats;
    const PipelineRegistry::Counters registry = pipelines_.counters();
    stats.totalRequests = registry.totalRequests;
    stats.graphicsRequests = registry.graphicsRequests;
    stats.computeRequests = registry.computeRequests;
    stats.uniquePipelines = registry.uniquePipelines;
    stats.graphicsUnique = registry.graphicsUnique;
    stats.computeUnique = registry.computeUnique;
    stats.deduplicatedRequests = registry.deduplicatedRequests;
    stats.graphicsDeduplicated = registry.graphicsDeduplicated;
    stats.computeDeduplicated = registry.computeDeduplicated;
    stats.creationFailures = registry.creationFailures;
    stats.totalCompileCount = registry.totalCompileCount;
    stats.graphicsCompileCount = registry.graphicsCompileCount;
    stats.computeCompileCount = registry.computeCompileCount;
    stats.totalCompileMs = registry.totalCompileMs;
    stats.graphicsCompileMs = registry.graphicsCompileMs;
    stats.computeCompileMs = registry.computeCompileMs;
    stats.maxCompileMs = registry.maxCompileMs;
    stats.averageCompileMs =
        registry.totalCompileCount == 0
            ? 0.0
            : registry.totalCompileMs / double(registry.totalCompileCount);

    const ShaderModuleCache::Counters shader = shaderModules_.counters();
    stats.shaderModulesCreated = shader.created;
    stats.shaderModuleReuses = shader.reused;

    const DescriptorSetLayoutRegistry::Counters dsl =
        descriptorSetLayouts_.counters();
    stats.descriptorSetLayoutsCreated = dsl.created;
    stats.descriptorSetLayoutReuses = dsl.reused;

    const PipelineLayoutRegistry::Counters layout =
        pipelineLayouts_.counters();
    stats.pipelineLayoutsCreated = layout.created;
    stats.pipelineLayoutReuses = layout.reused;

    stats.compileQueueSize = asyncCompiler_.queueSize();
    stats.activeCompilationWorkers = asyncCompiler_.activeWorkers();
    stats.compileWorkers = asyncCompiler_.configuredWorkers();

    const PipelinePrewarmer::Counters prewarm = prewarmer_.counters();
    stats.sceneSwitches = prewarm.sceneSwitches;
    stats.prewarmRequirementsQueued = prewarm.queued;
    stats.prewarmRequirementsReused = prewarm.reused;
    stats.prewarmRequirementsCancelled = prewarm.cancelled;

    {
        std::lock_guard<std::mutex> lock(noteMutex_);
        stats.cacheLoaded = cacheLoaded_ ? 1 : 0;
        stats.cacheLoadBytes = cacheLoadBytes_;
        stats.cacheLoadMs = cacheLoadMs_;
        stats.cacheSaveBytes = cacheSaveBytes_;
        stats.cacheSaveMs = cacheSaveMs_;
        stats.cacheSaved = cacheSaveBytes_ > 0 ? 1 : 0;
        stats.pipelineLibraryComponentsCreated = libraryComponentsCreated_;
        stats.pipelineLibraryComponentReuses = libraryComponentsReused_;
        stats.pipelineLibraryComponentsCreated +=
            graphicsLibraries_.counters().componentsCreated;
        stats.pipelineLibraryComponentReuses +=
            graphicsLibraries_.counters().componentsReused;
        stats.pipelineLibraryLinkedPipelines = libraryLinked_;
        stats.pipelineLibraryLinkedPipelines +=
            graphicsLibraries_.counters().linkedPipelines;
        stats.pipelineLibrariesSupported = librarySupported_;
        stats.pipelineLibrariesEnabled = libraryEnabled_;
        stats.pipelineBinariesSupported = binarySupported_ ? 1 : 0;
        stats.pipelineBinariesRestored = binaryRestored_;
        stats.pipelineBinariesStored = binaryStored_;
        stats.pipelineBinaryRestoreMisses = binaryMisses_;
    }
    return stats;
}

void PipelineManager::stopWorkers() { asyncCompiler_.shutdown(); }

void PipelineManager::shutdown() {
    if (shutdownDone_) return;
    shutdownDone_ = true;
    asyncCompiler_.shutdown();
    graphicsLibraries_.destroyAll(destroyPipelineHook_);
    pipelines_.destroyAll();
    pipelineLayouts_.destroyAll();
    descriptorSetLayouts_.destroyAll();
    shaderModules_.destroyAll();
}
