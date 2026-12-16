#pragma once

#include "AsyncPipelineCompiler.hpp"
#include "ComputePipelineDesc.hpp"
#include "DescriptorSetLayoutRegistry.hpp"
#include "GraphicsPipelineDesc.hpp"
#include "GraphicsPipelineLibrary.hpp"
#include "PipelineLayoutRegistry.hpp"
#include "PipelinePrewarmer.hpp"
#include "PipelineRegistry.hpp"
#include "PipelineStats.hpp"
#include "ShaderModuleCache.hpp"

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
    bool enqueueCompute(ComputePipelineDesc desc, VkPipelineLayout layout,
                        const PipelineRegistry::CreatePipelineFn& create,
                        PipelinePriority priority,
                        const char* name = nullptr);
    bool waitForGraphics(const GraphicsPipelineDesc& desc);
    bool waitForCompute(const ComputePipelineDesc& desc);

    static std::string graphicsPipelineKey(const GraphicsPipelineDesc& desc);
    static std::string computePipelineKey(const ComputePipelineDesc& desc);

    void noteCacheLoad(uint64_t bytes, double ms, bool loaded);
    void noteCacheSave(uint64_t bytes, double ms);
    void noteLibraryComponent(bool reused);
    void noteLibraryLinkedPipeline();
    void notePipelineBinaryRestored();
    void notePipelineBinaryStored();
    void notePipelineBinaryMiss();
    void setPipelineLibraryState(bool supported, bool enabled);

    PipelineStats stats() const;

    // Stop background workers without destroying Vulkan objects.
    void stopWorkers();
    // Stop workers and destroy all managed pipelines/layouts/modules.
    void shutdown();

private:
    void fillLayoutKey(const std::vector<VkDescriptorSetLayout>& layouts,
                       std::vector<uint8_t>& layoutKey) const;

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
    uint64_t libraryComponentsCreated_ = 0;
    uint64_t libraryComponentsReused_ = 0;
    uint64_t libraryLinked_ = 0;
    uint64_t binaryRestored_ = 0;
    uint64_t binaryStored_ = 0;
    uint64_t binaryMisses_ = 0;
    bool librarySupported_ = false;
    bool libraryEnabled_ = false;
    bool binarySupported_ = false;
    bool shutdownDone_ = false;
};
