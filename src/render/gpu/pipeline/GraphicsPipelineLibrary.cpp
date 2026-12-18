#include "src/render/gpu/pipeline/GraphicsPipelineLibrary.hpp"

#include "src/render/gpu/pipeline/PipelineHash.hpp"

#include <algorithm>

namespace {
void appendSubset(std::vector<uint8_t>& out, const GraphicsPipelineDesc& desc,
                  uint32_t flags) {
    PipelineHash::appendU32(out, flags);
    if (flags & GraphicsPipelineLibrary::kVertexInputInterface) {
        std::vector<const GraphicsPipelineDesc::VertexBinding*> bindings;
        for (const auto& b : desc.vertexBindings) bindings.push_back(&b);
        std::sort(bindings.begin(), bindings.end(),
                  [](const auto* a, const auto* b) {
                      return a->binding < b->binding;
                  });
        PipelineHash::appendU32(out, static_cast<uint32_t>(bindings.size()));
        for (const auto* b : bindings) {
            PipelineHash::appendU32(out, b->binding);
            PipelineHash::appendU32(out, b->stride);
            PipelineHash::appendEnum(out, b->inputRate);
        }
        std::vector<const GraphicsPipelineDesc::VertexAttribute*> attrs;
        for (const auto& a : desc.vertexAttributes) attrs.push_back(&a);
        std::sort(attrs.begin(), attrs.end(),
                  [](const auto* a, const auto* b) {
                      if (a->location != b->location)
                          return a->location < b->location;
                      return a->binding < b->binding;
                  });
        PipelineHash::appendU32(out, static_cast<uint32_t>(attrs.size()));
        for (const auto* a : attrs) {
            PipelineHash::appendU32(out, a->location);
            PipelineHash::appendU32(out, a->binding);
            PipelineHash::appendEnum(out, a->format);
            PipelineHash::appendU32(out, a->offset);
        }
        PipelineHash::appendEnum(out, desc.topology);
        PipelineHash::appendU32(out, desc.primitiveRestartEnable);
    }
    if (flags & GraphicsPipelineLibrary::kPreRasterizationShaders) {
        std::vector<const ShaderStageKey*> stages;
        for (const auto& s : desc.stages) {
            if (s.stage == VK_SHADER_STAGE_FRAGMENT_BIT) continue;
            stages.push_back(&s);
        }
        std::sort(stages.begin(), stages.end(),
                  [](const auto* a, const auto* b) {
                      return static_cast<uint32_t>(a->stage) <
                             static_cast<uint32_t>(b->stage);
                  });
        PipelineHash::appendU32(out, static_cast<uint32_t>(stages.size()));
        for (const auto* s : stages) {
            const auto bytes = s->serialize();
            PipelineHash::appendU32(out, static_cast<uint32_t>(bytes.size()));
            PipelineHash::appendBytes(out, bytes.data(), bytes.size());
        }
        PipelineHash::appendU32(out, desc.patchControlPoints);
        PipelineHash::appendU32(out, desc.viewportCount);
        PipelineHash::appendU32(out, desc.scissorCount);
        PipelineHash::appendU32(out, desc.depthClampEnable);
        PipelineHash::appendU32(out, desc.rasterizerDiscardEnable);
        PipelineHash::appendEnum(out, desc.polygonMode);
        PipelineHash::appendU32(out, static_cast<uint32_t>(desc.cullMode));
        PipelineHash::appendEnum(out, desc.frontFace);
        PipelineHash::appendU32(out, desc.depthBiasEnable);
        PipelineHash::appendF32(out, desc.lineWidth);
        PipelineHash::appendEnum(out, desc.rasterizationSamples);
        PipelineHash::appendU32(out, desc.sampleShadingEnable);
        PipelineHash::appendF32(out, desc.minSampleShading);
        PipelineHash::appendU32(out, desc.alphaToCoverageEnable);
        PipelineHash::appendU32(out, desc.alphaToOneEnable);
        PipelineHash::appendU32(
            out, static_cast<uint32_t>(desc.dynamicStates.size()));
        std::vector<VkDynamicState> dyn = desc.dynamicStates;
        std::sort(dyn.begin(), dyn.end());
        for (VkDynamicState state : dyn) PipelineHash::appendEnum(out, state);
        const auto layoutSize = desc.layoutKey.size();
        PipelineHash::appendU32(out, static_cast<uint32_t>(layoutSize));
        PipelineHash::appendBytes(out, desc.layoutKey.data(), layoutSize);
    }
    if (flags & GraphicsPipelineLibrary::kFragmentShader) {
        for (const auto& s : desc.stages) {
            if (s.stage != VK_SHADER_STAGE_FRAGMENT_BIT) continue;
            const auto bytes = s.serialize();
            PipelineHash::appendU32(out, static_cast<uint32_t>(bytes.size()));
            PipelineHash::appendBytes(out, bytes.data(), bytes.size());
            break;
        }
        PipelineHash::appendU32(out, desc.depthTestEnable);
        PipelineHash::appendU32(out, desc.depthWriteEnable);
        PipelineHash::appendEnum(out, desc.depthCompareOp);
        PipelineHash::appendU32(out, desc.depthBoundsTestEnable);
        PipelineHash::appendF32(out, desc.minDepthBounds);
        PipelineHash::appendF32(out, desc.maxDepthBounds);
        PipelineHash::appendU32(out, desc.stencilTestEnable);
        PipelineHash::appendU32(out, desc.viewMask);
        PipelineHash::appendU32(out, static_cast<uint32_t>(desc.layoutKey.size()));
        PipelineHash::appendBytes(out, desc.layoutKey.data(),
                                  desc.layoutKey.size());
    }
    if (flags & GraphicsPipelineLibrary::kFragmentOutputInterface) {
        PipelineHash::appendU32(out, desc.logicOpEnable);
        PipelineHash::appendEnum(out, desc.logicOp);
        for (float value : desc.blendConstants)
            PipelineHash::appendF32(out, value);
        PipelineHash::appendU32(
            out, static_cast<uint32_t>(desc.colorAttachments.size()));
        for (const auto& a : desc.colorAttachments) {
            PipelineHash::appendU32(out, a.blendEnable);
            PipelineHash::appendEnum(out, a.srcColorBlendFactor);
            PipelineHash::appendEnum(out, a.dstColorBlendFactor);
            PipelineHash::appendEnum(out, a.colorBlendOp);
            PipelineHash::appendEnum(out, a.srcAlphaBlendFactor);
            PipelineHash::appendEnum(out, a.dstAlphaBlendFactor);
            PipelineHash::appendEnum(out, a.alphaBlendOp);
            PipelineHash::appendU32(out,
                                    static_cast<uint32_t>(a.colorWriteMask));
        }
        PipelineHash::appendU32(
            out, static_cast<uint32_t>(desc.colorFormats.size()));
        for (VkFormat format : desc.colorFormats)
            PipelineHash::appendEnum(out, format);
        PipelineHash::appendEnum(out, desc.depthFormat);
        PipelineHash::appendEnum(out, desc.stencilFormat);
        PipelineHash::appendU32(out, desc.renderingLayerCount);
        PipelineHash::appendEnum(out, desc.rasterizationSamples);
        PipelineHash::appendU32(out, desc.sampleShadingEnable);
        PipelineHash::appendF32(out, desc.minSampleShading);
        PipelineHash::appendU32(
            out, static_cast<uint32_t>(desc.sampleMask.size()));
        for (VkSampleMask mask : desc.sampleMask)
            PipelineHash::appendU32(out, mask);
        PipelineHash::appendU32(out, desc.alphaToCoverageEnable);
        PipelineHash::appendU32(out, desc.alphaToOneEnable);
        PipelineHash::appendU32(out, desc.libraryFlags);
    }
}
} // namespace

GraphicsPipelineLibrary::GraphicsPipelineLibrary(bool supported, bool enabled)
    : supported_(supported), enabled_(enabled && supported) {}

void GraphicsPipelineLibrary::setEnabled(bool enabled) {
    enabled_ = supported_ && enabled;
}

std::vector<uint8_t> GraphicsPipelineLibrary::componentKey(
    const GraphicsPipelineDesc& desc, uint32_t libraryFlags) {
    std::vector<uint8_t> out;
    appendSubset(out, desc, libraryFlags);
    return out;
}

std::vector<uint8_t> GraphicsPipelineLibrary::fullPipelineKey(
    const GraphicsPipelineDesc& desc) {
    std::vector<uint8_t> out;
    appendSubset(out, desc, kVertexInputInterface);
    appendSubset(out, desc, kPreRasterizationShaders);
    appendSubset(out, desc, kFragmentShader);
    appendSubset(out, desc, kFragmentOutputInterface);
    return out;
}

VkPipeline GraphicsPipelineLibrary::getOrCreateComponent(
    uint32_t libraryFlags, const std::vector<uint8_t>& key,
    const CreateComponentFn& create, bool* outReused) {
    if (!shouldUse() || !create) return VK_NULL_HANDLE;
    const std::string mapKey(reinterpret_cast<const char*>(key.data()),
                             key.size());
    // Component creation can compile shader stages; serialize the cache
    // lookup/creation so two different final-pipeline keys cannot create and
    // orphan duplicate component handles. The pipeline registry's own
    // per-key/credit machinery handles general compile concurrency.
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = components_.find(mapKey);
    if (it != components_.end()) {
        ++counters_.componentsReused;
        if (outReused) *outReused = true;
        return it->second.pipeline;
    }
    VkPipeline pipeline = create();
    if (pipeline == VK_NULL_HANDLE) return VK_NULL_HANDLE;
    components_.emplace(mapKey,
                        ComponentEntry{mapKey, libraryFlags, pipeline});
    ++counters_.componentsCreated;
    if (outReused) *outReused = false;
    return pipeline;
}

VkPipeline GraphicsPipelineLibrary::linkComponents(
    const std::vector<VkPipeline>& components,
    const std::function<VkPipeline()>& link, bool* outSucceeded) {
    if (!shouldUse() || components.empty() || !link) {
        if (outSucceeded) *outSucceeded = false;
        return VK_NULL_HANDLE;
    }
    VkPipeline pipeline = link();
    std::lock_guard<std::mutex> lock(mutex_);
    if (pipeline == VK_NULL_HANDLE) {
        ++counters_.linkFailures;
        if (outSucceeded) *outSucceeded = false;
        return VK_NULL_HANDLE;
    }
    ++counters_.linkedPipelines;
    if (outSucceeded) *outSucceeded = true;
    return pipeline;
}

void GraphicsPipelineLibrary::noteFallback() {
    std::lock_guard<std::mutex> lock(mutex_);
    ++counters_.fallbacks;
}

void GraphicsPipelineLibrary::destroyAll(const DestroyFn& destroy) {
    std::vector<VkPipeline> pipelines;
    DestroyFn destroyCopy;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        pipelines.reserve(components_.size());
        for (const auto& [key, entry] : components_) {
            (void)key;
            if (entry.pipeline != VK_NULL_HANDLE)
                pipelines.push_back(entry.pipeline);
        }
        components_.clear();
        destroyCopy = destroy;
    }
    if (destroyCopy) {
        for (VkPipeline pipeline : pipelines) destroyCopy(pipeline);
    }
}

GraphicsPipelineLibrary::Counters GraphicsPipelineLibrary::counters() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return counters_;
}

size_t GraphicsPipelineLibrary::componentCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return components_.size();
}
