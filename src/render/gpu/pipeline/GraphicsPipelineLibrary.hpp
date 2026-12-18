#pragma once

#include "src/render/gpu/pipeline/GraphicsPipelineDesc.hpp"

#include <vulkan/vulkan.h>

#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

// Registry for VK_EXT_graphics_pipeline_library components. Components are
// keyed by the canonical subset of the pipeline description that affects that
// component, so identical vertex-input/pre-raster/fragment/output interfaces
// are created once and reused across final pipelines. Unsupported or disabled
// devices fall back to conventional pipeline creation (shouldUse() == false).
class GraphicsPipelineLibrary {
public:
    static constexpr uint32_t kVertexInputInterface =
        VK_GRAPHICS_PIPELINE_LIBRARY_VERTEX_INPUT_INTERFACE_BIT_EXT;
    static constexpr uint32_t kPreRasterizationShaders =
        VK_GRAPHICS_PIPELINE_LIBRARY_PRE_RASTERIZATION_SHADERS_BIT_EXT;
    static constexpr uint32_t kFragmentShader =
        VK_GRAPHICS_PIPELINE_LIBRARY_FRAGMENT_SHADER_BIT_EXT;
    static constexpr uint32_t kFragmentOutputInterface =
        VK_GRAPHICS_PIPELINE_LIBRARY_FRAGMENT_OUTPUT_INTERFACE_BIT_EXT;

    using CreateComponentFn = std::function<VkPipeline()>;
    using DestroyFn = std::function<void(VkPipeline)>;

    struct Counters {
        uint64_t componentsCreated = 0;
        uint64_t componentsReused = 0;
        uint64_t linkedPipelines = 0;
        uint64_t linkFailures = 0;
        uint64_t fallbacks = 0;
    };

    GraphicsPipelineLibrary(bool supported, bool enabled);

    bool supported() const { return supported_; }
    bool enabled() const { return enabled_; }
    bool shouldUse() const { return supported_ && enabled_; }
    void setEnabled(bool enabled);

    // Canonical key for one of the four graphics-pipeline-library subsets.
    static std::vector<uint8_t> componentKey(const GraphicsPipelineDesc& desc,
                                             uint32_t libraryFlags);
    // Complete canonical key for all four components (used for fast existence
    // checks and diagnostics).
    static std::vector<uint8_t> fullPipelineKey(const GraphicsPipelineDesc& desc);

    VkPipeline getOrCreateComponent(uint32_t libraryFlags,
                                    const std::vector<uint8_t>& key,
                                    const CreateComponentFn& create,
                                    bool* outReused = nullptr);
    VkPipeline linkComponents(const std::vector<VkPipeline>& components,
                              const std::function<VkPipeline()>& link,
                              bool* outSucceeded = nullptr);
    void noteFallback();
    void destroyAll(const DestroyFn& destroy);
    Counters counters() const;
    size_t componentCount() const;

private:
    struct ComponentEntry {
        std::string key;
        uint32_t flags = 0;
        VkPipeline pipeline = VK_NULL_HANDLE;
    };

    bool supported_ = false;
    bool enabled_ = false;
    mutable std::mutex mutex_;
    std::unordered_map<std::string, ComponentEntry> components_;
    Counters counters_{};
};
