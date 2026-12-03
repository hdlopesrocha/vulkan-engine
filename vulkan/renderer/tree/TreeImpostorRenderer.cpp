#include "TreeImpostorRenderer.hpp"

#include "../CommandBufferState.hpp"
#include "../DescriptorAllocator.hpp"
#include "../DescriptorWriter.hpp"
#include "../../core/PipelineCompileLock.hpp"
#include "../../includes/shader/vertex_layouts.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
struct ImpostorVertex {
    glm::vec2 position;
    glm::vec2 uv;
};

struct PushConstants {
    // x = impostor distance, y = atlas columns, z = atlas rows, w = tile size
    glm::vec4 params{0.0f};
};
static_assert(sizeof(PushConstants) == 16, "Tree impostor push constants");

void copyBufferToImage(VulkanApp* app, VkBuffer buffer, VkImage image,
                       uint32_t width, uint32_t height) {
    const VkFormat format = VK_FORMAT_R8G8B8A8_UNORM;
    app->runSingleTimeCommands([&](VkCommandBuffer cmd) {
        app->recordTransitionImageLayoutLayer(
            cmd, image, format, VK_IMAGE_LAYOUT_UNDEFINED,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, 0, 1);
        VkBufferImageCopy region{};
        region.bufferOffset = 0;
        region.bufferRowLength = 0;
        region.bufferImageHeight = 0;
        region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        region.imageSubresource.mipLevel = 0;
        region.imageSubresource.baseArrayLayer = 0;
        region.imageSubresource.layerCount = 1;
        region.imageOffset = {0, 0, 0};
        region.imageExtent = {width, height, 1};
        vkCmdCopyBufferToImage(cmd, buffer, image,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
        app->recordTransitionImageLayoutLayer(
            cmd, image, format, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 0, 1);
    });
}

VkSampler createAtlasSampler(VulkanApp* app) {
    VkSamplerCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    info.magFilter = VK_FILTER_LINEAR;
    info.minFilter = VK_FILTER_LINEAR;
    info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    info.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    info.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    info.anisotropyEnable = VK_FALSE;
    info.compareEnable = VK_FALSE;
    info.unnormalizedCoordinates = VK_FALSE;
    VkSampler sampler = VK_NULL_HANDLE;
    if (vkCreateSampler(app->getDevice(), &info, nullptr, &sampler) != VK_SUCCESS)
        throw std::runtime_error("TreeImpostorRenderer: sampler creation failed");
    app->resources.addSampler(sampler, "TreeImpostorRenderer: atlas sampler");
    return sampler;
}
} // namespace

void TreeImpostorRenderer::cleanup(VulkanApp* app) {
    if (app) {
        for (Asset& asset : assets_) destroyAsset(app, asset);
    }
    assets_.clear();

    if (app && pipeline_ != VK_NULL_HANDLE) {
        app->resources.removePipeline(pipeline_);
        vkDestroyPipeline(app->getDevice(), pipeline_, nullptr);
    }
    if (app && pipelineLayout_ != VK_NULL_HANDLE) {
        app->resources.removePipelineLayout(pipelineLayout_);
        vkDestroyPipelineLayout(app->getDevice(), pipelineLayout_, nullptr);
    }
    if (app && descSetLayout_ != VK_NULL_HANDLE) {
        app->resources.removeDescriptorSetLayout(descSetLayout_);
        vkDestroyDescriptorSetLayout(app->getDevice(), descSetLayout_, nullptr);
    }
    pipeline_ = VK_NULL_HANDLE;
    pipelineLayout_ = VK_NULL_HANDLE;
    descSetLayout_ = VK_NULL_HANDLE;

    if (app) {
        if (quadVertexBuffer_.buffer != VK_NULL_HANDLE) app->destroyBuffer(quadVertexBuffer_);
        if (quadIndexBuffer_.buffer != VK_NULL_HANDLE) app->destroyBuffer(quadIndexBuffer_);
    }
    quadVertexBuffer_ = {};
    quadIndexBuffer_ = {};
    quadIndexCount_ = 0;
}

bool TreeImpostorRenderer::ensurePipeline(VulkanApp* app) {
    if (!app) return false;
    if (pipeline_ != VK_NULL_HANDLE && pipelineLayout_ != VK_NULL_HANDLE)
        return true;

    VkDevice device = app->getDevice();

    {
        VkDescriptorSetLayoutBinding binding{};
        binding.binding = 0;
        binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        binding.descriptorCount = 1;
        binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        DescriptorAllocator alloc{device, app};
        descSetLayout_ = alloc.createLayout(
            &binding, 1, 0, nullptr,
            "TreeImpostorRenderer: descriptor set layout");
    }

    VkPushConstantRange range{};
    range.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    range.offset = 0;
    range.size = sizeof(PushConstants);

    VkShaderModule vert = app->getOrCreateShaderModule(
        "shaders/renderer/tree/TreeImpostor.vert.spv");
    VkShaderModule frag = app->getOrCreateShaderModule(
        "shaders/renderer/tree/TreeImpostor.frag.spv");
    if (vert == VK_NULL_HANDLE || frag == VK_NULL_HANDLE) {
        std::cerr << "[TreeImpostorRenderer] shader module unavailable\n";
        return false;
    }

    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vert;
    stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = frag;
    stages[1].pName = "main";

    VkVertexInputBindingDescription bindings[2]{};
    bindings[0] = {0, sizeof(ImpostorVertex), VK_VERTEX_INPUT_RATE_VERTEX};
    bindings[1] = {1, sizeof(GPUInstance), VK_VERTEX_INPUT_RATE_INSTANCE};

    VkVertexInputAttributeDescription attrs[5]{};
    attrs[0] = {0, 0, VK_FORMAT_R32G32_SFLOAT,
                static_cast<uint32_t>(offsetof(ImpostorVertex, position))};
    attrs[1] = {1, 0, VK_FORMAT_R32G32_SFLOAT,
                static_cast<uint32_t>(offsetof(ImpostorVertex, uv))};
    attrs[2] = {2, 1, VK_FORMAT_R32G32B32A32_SFLOAT,
                static_cast<uint32_t>(offsetof(GPUInstance, positionHeight))};
    attrs[3] = {3, 1, VK_FORMAT_R32G32B32A32_SFLOAT,
                static_cast<uint32_t>(offsetof(GPUInstance, yawAspect))};
    attrs[4] = {4, 1, VK_FORMAT_R32G32B32A32_SFLOAT,
                static_cast<uint32_t>(offsetof(GPUInstance, tint))};

    GraphicsPipelineConfig cfg{};
    cfg.cullMode = VK_CULL_MODE_NONE;
    cfg.depthTestEnable = true;
    cfg.depthWriteEnable = true;
    cfg.depthCompareOp = VK_COMPARE_OP_LESS;
    cfg.colorFormats = {app->getSwapchainImageFormat()};
    cfg.depthFormat = VK_FORMAT_D32_SFLOAT;

    auto [pipe, layout] = app->createGraphicsPipeline(
        {stages[0], stages[1]},
        std::vector<VkVertexInputBindingDescription>{bindings[0], bindings[1]},
        std::vector<VkVertexInputAttributeDescription>{attrs[0], attrs[1],
                                                      attrs[2], attrs[3], attrs[4]},
        std::vector<VkDescriptorSetLayout>{app->getDescriptorSetLayout(),
                                           descSetLayout_},
        &range, cfg);
    if (pipe == VK_NULL_HANDLE) {
        std::cerr << "[TreeImpostorRenderer] pipeline creation failed\n";
        return false;
    }
    // createGraphicsPipeline registers the pipeline and layout; keep the
    // returned layout, which is the one recorded in the pipeline.
    pipeline_ = pipe;
    if (layout != VK_NULL_HANDLE) pipelineLayout_ = layout;

    // Unit quad: X in [-0.5, 0.5], Y in [0, 1]. The vertex shader expands it
    // around the instance's ground position so the tree stands vertically.
    const ImpostorVertex vertices[4] = {
        {{-0.5f, 0.0f}, {0.0f, 1.0f}},
        {{ 0.5f, 0.0f}, {1.0f, 1.0f}},
        {{ 0.5f, 1.0f}, {1.0f, 0.0f}},
        {{-0.5f, 1.0f}, {0.0f, 0.0f}},
    };
    const uint32_t indices[6] = {0, 1, 2, 2, 3, 0};
    quadVertexBuffer_ = app->createDeviceLocalBuffer(
        vertices, sizeof(vertices), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    quadIndexBuffer_ = app->createDeviceLocalBuffer(
        indices, sizeof(indices), VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
    quadIndexCount_ = 6;
    return quadVertexBuffer_.buffer != VK_NULL_HANDLE &&
           quadIndexBuffer_.buffer != VK_NULL_HANDLE &&
           pipeline_ != VK_NULL_HANDLE;
}

bool TreeImpostorRenderer::ensureAsset(
        VulkanApp* app, Asset& asset,
        std::shared_ptr<const LayerImpostor> impostor) {
    if (!app || !impostor || !impostor->valid() || impostor->instances.empty())
        return false;
    if (!ensurePipeline(app)) return false;

    asset.cpu = std::move(impostor);
    const LayerImpostor& cpu = *asset.cpu;
    const float canonicalHeight = std::max(0.01f, cpu.canonicalHeight);
    const float aspect = std::max(0.01f, cpu.canonicalWidth / canonicalHeight);

    std::vector<GPUInstance> gpu;
    gpu.reserve(cpu.instances.size());
    for (const LayerImpostorInstance& inst : cpu.instances) {
        GPUInstance g{};
        g.positionHeight = glm::vec4(inst.position,
                                     canonicalHeight * std::max(0.001f, inst.scale));
        g.yawAspect = glm::vec4(inst.yaw, aspect, 0.0f, 0.0f);
        g.tint = glm::vec4(inst.tint, 0.0f);
        gpu.push_back(g);
    }
    asset.instances = app->createBuffer(
        static_cast<VkDeviceSize>(gpu.size() * sizeof(GPUInstance)),
        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (asset.instances.buffer == VK_NULL_HANDLE || !asset.instances.mappedData)
        return false;
    std::memcpy(asset.instances.mappedData, gpu.data(),
                gpu.size() * sizeof(GPUInstance));
    asset.instanceCount = static_cast<uint32_t>(gpu.size());

    // Upload the atlas. The staging buffer is intentionally synchronous: this
    // runs once per content build, not in the frame loop, and the asset must be
    // sampleable before the first frame that can draw it.
    Buffer staging = app->createBuffer(
        cpu.atlas.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (staging.buffer == VK_NULL_HANDLE || !staging.mappedData) {
        if (staging.buffer != VK_NULL_HANDLE) app->destroyBuffer(staging);
        return false;
    }
    std::memcpy(staging.mappedData, cpu.atlas.data(), cpu.atlas.size());

    app->createImage(LayerImpostor::kAtlasWidth, LayerImpostor::kAtlasHeight,
                     VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_TILING_OPTIMAL, 1,
                     VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                     VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                     asset.image, asset.allocation, asset.memory,
                     "TreeImpostorRenderer: atlas");
    copyBufferToImage(app, staging.buffer, asset.image,
                      LayerImpostor::kAtlasWidth, LayerImpostor::kAtlasHeight);
    app->destroyBuffer(staging);
    if (asset.image == VK_NULL_HANDLE) return false;

    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = asset.image;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.layerCount = 1;
    if (vkCreateImageView(app->getDevice(), &viewInfo, nullptr, &asset.view) != VK_SUCCESS)
        return false;
    app->resources.addImageView(asset.view, "TreeImpostorRenderer: atlas view");
    asset.sampler = createAtlasSampler(app);

    VkDescriptorPoolSize poolSize{};
    poolSize.type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    poolSize.descriptorCount = 1;
    DescriptorAllocator alloc{app->getDevice(), app};
    asset.descPool = alloc.createPool(&poolSize, 1, 1, 0,
                                      "TreeImpostorRenderer: descriptor pool");
    asset.descSet = alloc.allocateSet(asset.descPool, descSetLayout_,
                                      "TreeImpostorRenderer: descriptor set");
    DescriptorWriter(app->getDevice())
        .writeImage(asset.descSet, 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                    asset.sampler, asset.view,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
        .flush();
    std::cout << "[TreeImpostorRenderer] layer " << asset.layer
              << ": " << asset.instanceCount << " instances, atlas "
              << LayerImpostor::kAtlasWidth << "x"
              << LayerImpostor::kAtlasHeight << "\n";
    return asset.descSet != VK_NULL_HANDLE;
}

void TreeImpostorRenderer::destroyAsset(VulkanApp* app, Asset& asset) {
    if (!app) {
        asset = Asset{};
        return;
    }
    VkDevice device = app->getDevice();
    if (asset.instances.buffer != VK_NULL_HANDLE) app->destroyBuffer(asset.instances);
    if (asset.descPool != VK_NULL_HANDLE) {
        app->resources.removeDescriptorPool(asset.descPool);
        vkDestroyDescriptorPool(device, asset.descPool, nullptr);
    }
    if (asset.sampler != VK_NULL_HANDLE) {
        app->resources.removeSampler(asset.sampler);
        vkDestroySampler(device, asset.sampler, nullptr);
    }
    if (asset.view != VK_NULL_HANDLE) {
        app->resources.removeImageView(asset.view);
        vkDestroyImageView(device, asset.view, nullptr);
    }
    if (asset.image != VK_NULL_HANDLE) {
        app->destroyImageWithVma(asset.image, asset.allocation, asset.memory);
    }
    asset = Asset{};
}

TreeImpostorRenderer::Asset* TreeImpostorRenderer::findAsset(Layer::Id layer) {
    for (Asset& asset : assets_) {
        if (asset.layer == layer) return &asset;
    }
    return nullptr;
}

void TreeImpostorRenderer::setLayerImpostor(
        VulkanApp* app, Layer::Id layer,
        std::shared_ptr<const LayerImpostor> impostor, bool enabled) {
    if (!app) return;
    Asset* existing = findAsset(layer);
    if (existing) {
        if (existing->cpu == impostor) {
            existing->enabled = enabled;
            return;
        }
        destroyAsset(app, *existing);
        assets_.erase(std::remove_if(assets_.begin(), assets_.end(),
                                     [layer](const Asset& a) { return a.layer == layer; }),
                      assets_.end());
    }
    if (!impostor || !impostor->valid() || impostor->instances.empty()) return;

    Asset asset;
    asset.layer = layer;
    asset.enabled = enabled;
    if (ensureAsset(app, asset, std::move(impostor))) {
        assets_.push_back(std::move(asset));
    } else {
        destroyAsset(app, asset);
    }
}

void TreeImpostorRenderer::clearLayerImpostor(VulkanApp* app, Layer::Id layer) {
    if (!app) return;
    for (Asset& asset : assets_) {
        if (asset.layer == layer) destroyAsset(app, asset);
    }
    assets_.erase(std::remove_if(assets_.begin(), assets_.end(),
                                 [layer](const Asset& a) { return a.layer == layer; }),
                  assets_.end());
}

void TreeImpostorRenderer::clearAll(VulkanApp* app) {
    if (app) {
        for (Asset& asset : assets_) destroyAsset(app, asset);
    }
    assets_.clear();
}

void TreeImpostorRenderer::retainLayers(VulkanApp* app,
                                        const std::vector<Layer::Id>& live) {
    if (!app) return;
    for (Asset& asset : assets_) {
        if (std::find(live.begin(), live.end(), asset.layer) == live.end())
            destroyAsset(app, asset);
    }
    assets_.erase(std::remove_if(assets_.begin(), assets_.end(),
                                 [&live](const Asset& a) {
                                     return std::find(live.begin(), live.end(),
                                                      a.layer) == live.end();
                                 }),
                  assets_.end());
}

bool TreeImpostorRenderer::hasContent() const {
    for (const Asset& asset : assets_) {
        if (asset.enabled && asset.instanceCount > 0) return true;
    }
    return false;
}

float TreeImpostorRenderer::nearestDistance(const glm::vec3& cameraPos) const {
    float best = std::numeric_limits<float>::infinity();
    for (const Asset& asset : assets_) {
        if (!asset.enabled || !asset.cpu) continue;
        for (const LayerImpostorInstance& inst : asset.cpu->instances) {
            best = std::min(best, glm::distance(cameraPos, inst.position));
        }
    }
    return best;
}

void TreeImpostorRenderer::draw(VulkanApp* app, VkCommandBuffer commandBuffer,
                                uint32_t frameIndex, VkDescriptorSet mainSet,
                                float impostorDistance) {
    (void)frameIndex;
    if (!app || commandBuffer == VK_NULL_HANDLE || mainSet == VK_NULL_HANDLE ||
        impostorDistance <= 0.0f || !hasContent()) {
        return;
    }
    if (pipeline_ == VK_NULL_HANDLE || pipelineLayout_ == VK_NULL_HANDLE ||
        quadIndexCount_ == 0) {
        return;
    }

    if (cmdState) cmdState->bindGraphicsPipeline(commandBuffer, pipeline_);
    else vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);

    PushConstants pc{};
    pc.params = glm::vec4(impostorDistance,
                          static_cast<float>(LayerImpostor::kAtlasColumns),
                          static_cast<float>(LayerImpostor::kAtlasRows),
                          static_cast<float>(LayerImpostor::kTileSize));
    vkCmdPushConstants(commandBuffer, pipelineLayout_,
                       VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                       0, sizeof(pc), &pc);

    VkBuffer vertexBuffers[2] = {quadVertexBuffer_.buffer, VK_NULL_HANDLE};
    VkDeviceSize offsets[2] = {0, 0};
    vkCmdBindIndexBuffer(commandBuffer, quadIndexBuffer_.buffer, 0,
                         VK_INDEX_TYPE_UINT32);

    for (const Asset& asset : assets_) {
        if (!asset.enabled || asset.instanceCount == 0 ||
            asset.descSet == VK_NULL_HANDLE || asset.instances.buffer == VK_NULL_HANDLE) {
            continue;
        }
        vertexBuffers[1] = asset.instances.buffer;
        vkCmdBindVertexBuffers(commandBuffer, 0, 2, vertexBuffers, offsets);
        VkDescriptorSet sets[2] = {mainSet, asset.descSet};
        if (cmdState) {
            cmdState->bindGraphicsDescriptorSets(commandBuffer, pipelineLayout_,
                                                 0, 2, sets);
        } else {
            vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                    pipelineLayout_, 0, 2, sets, 0, nullptr);
        }
        vkCmdDrawIndexed(commandBuffer, quadIndexCount_, asset.instanceCount,
                         0, 0, 0);
    }
}
