#pragma once

#include "src/render/gpu/pipeline/AsyncPipelineCompiler.hpp"
#include "src/render/gpu/pipeline/ComputePipelineDesc.hpp"
#include "src/render/gpu/pipeline/DescriptorSetLayoutRegistry.hpp"
#include "src/render/gpu/pipeline/GraphicsPipelineDesc.hpp"
#include "src/render/gpu/pipeline/GraphicsPipelineLibrary.hpp"
#include "src/render/gpu/pipeline/PipelineLayoutRegistry.hpp"
#include "src/render/gpu/pipeline/PipelinePrewarmer.hpp"
#include "src/render/gpu/pipeline/PipelineRegistry.hpp"
#include "src/render/gpu/pipeline/PipelineStats.hpp"
#include "src/render/gpu/pipeline/ShaderModuleCache.hpp"

#include <vulkan/vulkan.h>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

// Facade that owns the unified pipeline infrastructure: content-addressed
// shader modules, canonical descriptor-set/pipeline-layout registries, the
// deduplicating graphics/compute pipeline registry, the asynchronous priority
// compiler and scene prewarmer.
class PipelineManager {
public:
    struct Hooks {
        ShaderModuleCache::CreateFn createShaderModule;
        ShaderModuleCache::DestroyFn destroyShaderModule;
        ShaderModuleCache::ReadFileFn readShaderFile;

        DescriptorSetLayoutRegistry::CreateFn createDescriptorSetLayout;
        DescriptorSetLayoutRegistry::DestroyFn destroyDescriptorSetLayout;

        PipelineLayoutRegistry::CreateFn createPipelineLayout;
        PipelineLayoutRegistry::DestroyFn destroyPipelineLayout;

        PipelineRegistry::DestroyPipelineFn destroyPipeline;

        unsigned asyncWorkers = 1;
        unsigned maxConcurrentCompiles = 1;
        bool registryDeduplication = true;

        bool pipelineLibrariesSupported = false;
        bool pipelineLibrariesEnabled = false;
        bool pipelineBinariesSupported = false;
    };

    explicit PipelineManager(Hooks hooks);
    ~PipelineManager();

    PipelineManager(const PipelineManager&) = delete;
    PipelineManager& operator=(const PipelineManager&) = delete;

    ShaderModuleCache& shaderModules() { return shaderModules_; }
    const ShaderModuleCache& shaderModules() const { return shaderModules_; }
    DescriptorSetLayoutRegistry& descriptorSetLayouts() {
        return descriptorSetLayouts_;
    }
    PipelineLayoutRegistry& pipelineLayouts() { return pipelineLayouts_; }
    PipelineRegistry& pipelines() { return pipelines_; }
    const PipelineRegistry& pipelines() const { return pipelines_; }
    GraphicsPipelineLibrary& graphicsLibraries() { return graphicsLibraries_; }
    const GraphicsPipelineLibrary& graphicsLibraries() const {
        return graphicsLibraries_;
    }
    AsyncPipelineCompiler& asyncCompiler() { return asyncCompiler_; }
    const AsyncPipelineCompiler& asyncCompiler() const {
        return asyncCompiler_;
    }
    PipelinePrewarmer& prewarmer() { return prewarmer_; }
    const PipelinePrewarmer& prewarmer() const { return prewarmer_; }

    VkShaderModule getOrCreateShaderModule(const std::string& path);
    VkShaderModule getOrCreateShaderModuleByContent(
        const std::vector<char>& code);
    bool shaderStageKeyFromCreateInfo(
        const VkPipelineShaderStageCreateInfo& stage,
        ShaderStageKey& out) const;

    VkDescriptorSetLayout getOrCreateDescriptorSetLayout(
        const VkDescriptorSetLayoutBinding* bindings, uint32_t bindingCount,
        VkDescriptorSetLayoutCreateFlags flags = 0,
        const VkDescriptorBindingFlags* bindingFlags = nullptr);
    VkPipelineLayout getOrCreatePipelineLayout(
        const VkDescriptorSetLayout* setLayouts, uint32_t setLayoutCount,
        const VkPushConstantRange* pushConstantRanges,
        uint32_t pushConstantRangeCount,
        VkPipelineLayoutCreateFlags flags = 0);
    bool pipelineLayoutKey(VkPipelineLayout layout,
                           std::vector<uint8_t>& outKey) const;

    void releaseDescriptorSetLayout(VkDescriptorSetLayout layout);
    void releasePipelineLayout(VkPipelineLayout layout);
    bool releasePipeline(VkPipeline pipeline);

    VkPipeline getOrCreateGraphics(
        GraphicsPipelineDesc desc, VkPipelineLayout layout,
        const PipelineRegistry::CreatePipelineFn& create,
        const char* name = nullptr, std::string* error = nullptr);
    VkPipeline getOrCreateCompute(
        ComputePipelineDesc desc, VkPipelineLayout layout,
        const PipelineRegistry::CreatePipelineFn& create,
        const char* name = nullptr, std::string* error = nullptr);

    PipelineState graphicsState(const GraphicsPipelineDesc& desc) const;
    PipelineState computeState(const ComputePipelineDesc& desc) const;

    bool enqueueGraphics(GraphicsPipelineDesc desc, VkPipelineLayout layout,
                         const PipelineRegistry::CreatePipelineFn& create,
                         PipelinePriority priority,
                         const char* name = nullptr);
    static std::string graphicsPipelineKey(const GraphicsPipelineDesc& desc);

    void noteCacheLoad(uint64_t bytes, double ms, bool loaded);
    void noteCacheSave(uint64_t bytes, double ms);
    void notePipelineBinaryStored();
    void notePipelineBinaryMiss();

    PipelineStats stats() const;

    // Stop background workers without destroying Vulkan objects.
    void stopWorkers();
    // Stop workers and destroy all managed pipelines/layouts/modules.
    void shutdown();

private:
    ShaderModuleCache shaderModules_;
    DescriptorSetLayoutRegistry descriptorSetLayouts_;
    PipelineLayoutRegistry pipelineLayouts_;
    PipelineRegistry pipelines_;
    GraphicsPipelineLibrary graphicsLibraries_;
    PipelineRegistry::DestroyPipelineFn destroyPipelineHook_;
    AsyncPipelineCompiler asyncCompiler_;
    PipelinePrewarmer prewarmer_;

    mutable std::mutex noteMutex_;
    uint64_t cacheLoadBytes_ = 0;
    double cacheLoadMs_ = 0.0;
    bool cacheLoaded_ = false;
    uint64_t cacheSaveBytes_ = 0;
    double cacheSaveMs_ = 0.0;
    uint64_t binaryStored_ = 0;
    uint64_t binaryMisses_ = 0;
    bool librarySupported_ = false;
    bool libraryEnabled_ = false;
    bool binarySupported_ = false;
    bool shutdownDone_ = false;
};
