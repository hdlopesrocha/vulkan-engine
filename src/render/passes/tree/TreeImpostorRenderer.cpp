#include "src/render/passes/tree/TreeImpostorRenderer.hpp"

#include "src/render/scene/CommandBufferState.hpp"
#include "src/render/scene/DescriptorAllocator.hpp"
#include "src/render/scene/DescriptorWriter.hpp"
#include "src/render/gpu/core/PipelineCompileLock.hpp"
#include "src/render/gpu/includes/shader/vertex_layouts.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <iostream>
#include <limits>
#include <stdexcept>

#include <backends/imgui_impl_vulkan.h>

namespace {
struct ImpostorVertex {
    glm::vec2 position;
    glm::vec2 uv;
};

struct PushConstants {
    // x = near-cull distance, y = atlas columns, z = atlas rows, w = tile size
    // x is refreshed per asset before each draw (see draw()).
    glm::vec4 params{0.0f};
    // x/y/z/w = baked pitch row elevations (radians)
    glm::vec4 rowPitch{0.0f};
    // xy = horizontal wind direction, z = strength, w = seconds since start
    glm::vec4 wind{0.0f};
};
static_assert(sizeof(PushConstants) == 48, "Tree impostor push constants");

// Copies the base atlas plus its whole mip chain in one synchronous submit.
// Level `i` starts at the sum of all previous tightly packed levels in the
// staging buffer.
void copyBufferToImageMips(VulkanApp* app, VkBuffer buffer, VkImage image,
                           VkFormat format, uint32_t mipLevels,
                           uint32_t baseWidth, uint32_t baseHeight) {
    app->runSingleTimeCommands([&](VkCommandBuffer cmd) {
        // One transition covers every level: the whole image is written by
        // the following copies and read by the sampler afterwards.
        app->recordTransitionImageLayoutLayer(
            cmd, image, format, VK_IMAGE_LAYOUT_UNDEFINED,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, mipLevels, 0, 1);
        VkDeviceSize offset = 0;
        for (uint32_t level = 0; level < mipLevels; ++level) {
            const uint32_t width = std::max(1u, baseWidth >> level);
            const uint32_t height = std::max(1u, baseHeight >> level);
            VkBufferImageCopy region{};
            region.bufferOffset = offset;
            region.bufferRowLength = 0;
            region.bufferImageHeight = 0;
            region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            region.imageSubresource.mipLevel = level;
            region.imageSubresource.baseArrayLayer = 0;
            region.imageSubresource.layerCount = 1;
            region.imageOffset = {0, 0, 0};
            region.imageExtent = {width, height, 1};
            vkCmdCopyBufferToImage(cmd, buffer, image,
                                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
            offset += static_cast<VkDeviceSize>(width) * height * 4u;
        }
        app->recordTransitionImageLayoutLayer(
            cmd, image, format, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, mipLevels, 0, 1);
    });
}

VkSampler createAtlasSampler(VulkanApp* app, uint32_t mipLevels) {
    VkSamplerCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    info.magFilter = VK_FILTER_LINEAR;
    info.minFilter = VK_FILTER_LINEAR;
    // Trilinear minification over the premultiplied CPU chain: distant
    // impostors fade between levels instead of aliasing on leaf cut-outs.
    info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    info.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    info.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    info.anisotropyEnable = VK_FALSE;
    info.compareEnable = VK_FALSE;
    info.unnormalizedCoordinates = VK_FALSE;
    info.minLod = 0.0f;
    info.maxLod = static_cast<float>(mipLevels > 0 ? mipLevels - 1u : 0u);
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
        app->releasePipeline(pipeline_);
    }
    if (app && pipelineLayout_ != VK_NULL_HANDLE) {
        app->releasePipelineLayout(pipelineLayout_);
    }
    if (app && descSetLayout_ != VK_NULL_HANDLE) {
        app->releaseDescriptorSetLayout(descSetLayout_);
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
        VkDescriptorSetLayoutBinding bindings[2]{};
        bindings[0].binding = 0;
        bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        bindings[0].descriptorCount = 1;
        bindings[0].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        bindings[1].binding = 1;
        bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        bindings[1].descriptorCount = 1;
        bindings[1].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        DescriptorAllocator alloc{device, app};
        descSetLayout_ = alloc.createLayout(
            bindings, 2, 0, nullptr,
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
    const float canonicalHeight = std::max(0.01f, cpu.canonicalHeight());
    const float canonicalWidth = std::max(0.01f, cpu.canonicalWidth());
    // The atlas cell is a square fit box with a safety margin, so the quad must
    // use that cell extent rather than the tree's tight bounds. This keeps the
    // billboard isotropic (no stretched top-down canopy) and makes the far
    // impostor match the SDF tree's world height at the hand-off.
    const float fitExtent = std::max(
        canonicalHeight, canonicalWidth * LayerImpostor::kWidthMargin);
    const float cellAspect =
        (fitExtent / LayerImpostor::kCellFill) / canonicalHeight;

    std::vector<GPUInstance> gpu;
    gpu.reserve(cpu.instances.size());
    for (const LayerImpostorInstance& inst : cpu.instances) {
        GPUInstance g{};
        g.positionHeight = glm::vec4(inst.position,
                                     canonicalHeight * std::max(0.001f, inst.scale));
        g.yawAspect = glm::vec4(inst.yaw, cellAspect,
                                std::max(0.0f, inst.sway),
                                cpu.impostorDistance);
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

    // Upload the colour atlas. The staging buffer is intentionally synchronous:
    // this runs once per content build, not in the frame loop, and the asset
    // must be sampleable before the first frame that can draw it. A legacy
    // base-only asset still works; it just gets a single mip level.
    asset.mipLevels = cpu.hasMipChain() ? LayerImpostor::kMipLevels : 1u;
    const LayerImpostorAtlas* atlas = cpu.atlas();
    VkDeviceSize uploadBytes = atlas ? atlas->atlas.size() : 0u;
    for (uint32_t level = 1; level < asset.mipLevels; ++level) {
        uploadBytes += atlas->mips[level - 1u].size();
    }
    Buffer staging = app->createBuffer(
        uploadBytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (staging.buffer == VK_NULL_HANDLE || !staging.mappedData) {
        if (staging.buffer != VK_NULL_HANDLE) app->destroyBuffer(staging);
        return false;
    }
    {
        uint8_t* dst = static_cast<uint8_t*>(staging.mappedData);
        std::memcpy(dst, atlas->atlas.data(), atlas->atlas.size());
        dst += atlas->atlas.size();
        for (uint32_t level = 1; level < asset.mipLevels; ++level) {
            const std::vector<uint8_t>& mip = atlas->mips[level - 1u];
            std::memcpy(dst, mip.data(), mip.size());
            dst += mip.size();
        }
    }

    app->createImage(LayerImpostor::kAtlasWidth, LayerImpostor::kAtlasHeight,
                     VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_TILING_OPTIMAL,
                     asset.mipLevels,
                     VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                     VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                     asset.image, asset.allocation, asset.memory,
                     "TreeImpostorRenderer: atlas");
    if (asset.image != VK_NULL_HANDLE) {
        copyBufferToImageMips(app, staging.buffer, asset.image,
                              VK_FORMAT_R8G8B8A8_UNORM, asset.mipLevels,
                              LayerImpostor::kAtlasWidth,
                              LayerImpostor::kAtlasHeight);
    }
    app->destroyBuffer(staging);
    if (asset.image == VK_NULL_HANDLE) return false;

    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = asset.image;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.levelCount = asset.mipLevels;
    viewInfo.subresourceRange.layerCount = 1;
    if (vkCreateImageView(app->getDevice(), &viewInfo, nullptr, &asset.view) != VK_SUCCESS)
        return false;
    app->resources.addImageView(asset.view, "TreeImpostorRenderer: atlas view");
    asset.sampler = createAtlasSampler(app, asset.mipLevels);

    // Shading atlas: octahedral normal, leaf mask and AO. It is sampled at
    // level 0 only, so it gets a single mip. Legacy assets without one receive
    // a neutral atlas (normal toward the viewer, full leaf weight, AO 1) so
    // the shared pipeline keeps rendering.
    std::vector<uint8_t> fallbackShading;
    const uint8_t* shadingData = atlas->normalAtlas.data();
    VkDeviceSize shadingBytes = atlas->normalAtlas.size();
    if (!cpu.validNormalAtlas()) {
        fallbackShading.resize(static_cast<size_t>(LayerImpostor::kNormalAtlasBytes));
        for (size_t i = 0; i < fallbackShading.size(); i += 4u) {
            fallbackShading[i + 0u] = 128u;
            fallbackShading[i + 1u] = 128u;
            fallbackShading[i + 2u] = 255u;
            fallbackShading[i + 3u] = 255u;
        }
        shadingData = fallbackShading.data();
        shadingBytes = static_cast<VkDeviceSize>(fallbackShading.size());
    }
    Buffer shadingStaging = app->createBuffer(
        shadingBytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (shadingStaging.buffer == VK_NULL_HANDLE || !shadingStaging.mappedData) {
        if (shadingStaging.buffer != VK_NULL_HANDLE) app->destroyBuffer(shadingStaging);
        return false;
    }
    std::memcpy(shadingStaging.mappedData, shadingData,
                static_cast<size_t>(shadingBytes));
    app->createImage(LayerImpostor::kNormalAtlasWidth,
                     LayerImpostor::kNormalAtlasHeight,
                     VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_TILING_OPTIMAL, 1,
                     VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                     VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                     asset.normalImage, asset.normalAllocation, asset.normalMemory,
                     "TreeImpostorRenderer: shading atlas");
    if (asset.normalImage != VK_NULL_HANDLE) {
        copyBufferToImageMips(app, shadingStaging.buffer, asset.normalImage,
                              VK_FORMAT_R8G8B8A8_UNORM, 1,
                              LayerImpostor::kNormalAtlasWidth,
                              LayerImpostor::kNormalAtlasHeight);
    }
    app->destroyBuffer(shadingStaging);
    if (asset.normalImage == VK_NULL_HANDLE) return false;

    VkImageViewCreateInfo normalViewInfo{};
    normalViewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    normalViewInfo.image = asset.normalImage;
    normalViewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    normalViewInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
    normalViewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    normalViewInfo.subresourceRange.levelCount = 1;
    normalViewInfo.subresourceRange.layerCount = 1;
    if (vkCreateImageView(app->getDevice(), &normalViewInfo, nullptr,
                          &asset.normalView) != VK_SUCCESS) {
        return false;
    }
    app->resources.addImageView(asset.normalView,
                                "TreeImpostorRenderer: shading atlas view");

    VkDescriptorPoolSize poolSize{};
    poolSize.type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    poolSize.descriptorCount = 2;
    DescriptorAllocator alloc{app->getDevice(), app};
    asset.descPool = alloc.createPool(&poolSize, 1, 1, 0,
                                      "TreeImpostorRenderer: descriptor pool");
    asset.descSet = alloc.allocateSet(asset.descPool, descSetLayout_,
                                      "TreeImpostorRenderer: descriptor set");
    DescriptorWriter(app->getDevice())
        .writeImage(asset.descSet, 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                    asset.sampler, asset.view,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
        .writeImage(asset.descSet, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                    asset.sampler, asset.normalView,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
        .flush();
    if (asset.descSet == VK_NULL_HANDLE) return false;

    // ImGui's backend owns its own 1-binding SAMPLED_IMAGE layout, so the
    // two-binding render descriptor set cannot be passed to ImGui. Register the
    // colour atlas view through the backend; the caller destroys the asset on
    // failure, which removes this set through destroyAsset().
    asset.imguiDescSet = static_cast<VkDescriptorSet>(
        ImGui_ImplVulkan_AddTexture(asset.sampler, asset.view,
                                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL));
    if (asset.imguiDescSet == VK_NULL_HANDLE) return false;
    const double atlasMiB =
        static_cast<double>(uploadBytes) / (1024.0 * 1024.0);
    const double shadingMiB =
        static_cast<double>(shadingBytes) / (1024.0 * 1024.0);
    std::cout << "[TreeImpostorRenderer] layer " << asset.layer
              << ": " << asset.instanceCount << " instances, atlas "
              << LayerImpostor::kAtlasWidth << "x"
              << LayerImpostor::kAtlasHeight << " (" << asset.mipLevels
              << " mips, " << atlasMiB << " MiB) + shading "
              << LayerImpostor::kNormalAtlasWidth << "x"
              << LayerImpostor::kNormalAtlasHeight << " ("
              << shadingMiB << " MiB)\n";
    return true;
}

void TreeImpostorRenderer::destroyAsset(VulkanApp* app, Asset& asset) {
    if (!app) {
        asset = Asset{};
        return;
    }
    VkDevice device = app->getDevice();
    if (asset.instances.buffer != VK_NULL_HANDLE) app->destroyBuffer(asset.instances);
    // The ImGui set lives in the backend's pool and must be released while the
    // backend is alive, before its atlas view/image and the render pool go away.
    if (asset.imguiDescSet != VK_NULL_HANDLE) {
        ImGui_ImplVulkan_RemoveTexture(asset.imguiDescSet);
        asset.imguiDescSet = VK_NULL_HANDLE;
    }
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
    if (asset.normalView != VK_NULL_HANDLE) {
        app->resources.removeImageView(asset.normalView);
        vkDestroyImageView(device, asset.normalView, nullptr);
    }
    if (asset.image != VK_NULL_HANDLE) {
        app->destroyImageWithVma(asset.image, asset.allocation, asset.memory);
    }
    if (asset.normalImage != VK_NULL_HANDLE) {
        app->destroyImageWithVma(asset.normalImage, asset.normalAllocation,
                                 asset.normalMemory);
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
        std::shared_ptr<const LayerImpostor> impostor,
        bool impostorEnabled, bool renderEnabled) {
    if (!app) return;
    // Render off + impostor on is the full-impostor mode: the renderer keeps
    // drawing every instance, including the near range MyApp's real SDF root
    // would otherwise cover.
    const bool fullImpostor = impostorEnabled && !renderEnabled;
    Asset* existing = findAsset(layer);
    if (existing) {
        if (existing->cpu == impostor) {
            existing->enabled = impostorEnabled;
            existing->fullImpostor = fullImpostor;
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
    asset.enabled = impostorEnabled;
    asset.fullImpostor = fullImpostor;
    if (ensureAsset(app, asset, std::move(impostor))) {
        assets_.push_back(std::move(asset));
    } else {
        destroyAsset(app, asset);
    }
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

std::vector<Layer::Id> TreeImpostorRenderer::treeLayers() const {
    std::vector<Layer::Id> layers;
    layers.reserve(assets_.size());
    for (const Asset& asset : assets_) {
        if (asset.cpu && asset.instanceCount > 0) layers.push_back(asset.layer);
    }
    return layers;
}

bool TreeImpostorRenderer::hasTreeImpostor(Layer::Id layer) const {
    for (const Asset& asset : assets_) {
        if (asset.layer == layer) return asset.cpu && asset.instanceCount > 0;
    }
    return false;
}

VkDescriptorSet TreeImpostorRenderer::getAtlasImGuiDescSet(Layer::Id layer) const {
    for (const Asset& asset : assets_) {
        if (asset.layer == layer) return asset.imguiDescSet;
    }
    return VK_NULL_HANDLE;
}

void TreeImpostorRenderer::setLayerNameResolver(LayerNameResolver resolver) {
    nameResolver_ = std::move(resolver);
}

std::string TreeImpostorRenderer::layerLabel(Layer::Id layer) const {
    if (nameResolver_) {
        std::string name = nameResolver_(layer);
        if (!name.empty()) return name;
    }
    return "Tree layer " + std::to_string(static_cast<int>(layer));
}

void TreeImpostorRenderer::setWind(const glm::vec2& directionXZ, float strength) {
    const float len2 = glm::dot(directionXZ, directionXZ);
    if (len2 > 1e-6f) windDirection_ = directionXZ * glm::inversesqrt(len2);
    windStrength_ = std::clamp(strength, 0.0f, 1.0f);
}

void TreeImpostorRenderer::draw(VulkanApp* app, VkCommandBuffer commandBuffer,
                                uint32_t frameIndex, VkDescriptorSet mainSet,
                                float impostorDistance) {
    (void)frameIndex;
    if (!app || commandBuffer == VK_NULL_HANDLE || mainSet == VK_NULL_HANDLE ||
        !hasContent()) {
        return;
    }
    if (pipeline_ == VK_NULL_HANDLE || pipelineLayout_ == VK_NULL_HANDLE ||
        quadIndexCount_ == 0) {
        return;
    }

    if (cmdState) cmdState->bindGraphicsPipeline(commandBuffer, pipeline_);
    else vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);

    PushConstants pc{};
    // params.x is the near-cull distance and is refreshed per asset below:
    // a normal asset uses its baked distance (or the shared setting), while a
    // full-impostor asset gets a near-zero value so it covers the range where
    // the real SDF root is hidden by MyApp.
    pc.params = glm::vec4(impostorDistance,
                          static_cast<float>(LayerImpostor::kAtlasColumns),
                          static_cast<float>(LayerImpostor::kAtlasRows),
                          static_cast<float>(LayerImpostor::kTileSize));
    pc.rowPitch = glm::vec4(LayerImpostor::kRowPitchRadians[0],
                            LayerImpostor::kRowPitchRadians[1],
                            LayerImpostor::kRowPitchRadians[2],
                            LayerImpostor::kRowPitchRadians[3]);
    // Wind time comes from the shared scene clock (MyApp sets it every frame)
    // so tree impostors match grass/foliage and deterministic offline time.
    pc.wind = glm::vec4(windDirection_, windStrength_, windTime_);

    VkBuffer vertexBuffers[2] = {quadVertexBuffer_.buffer, VK_NULL_HANDLE};
    VkDeviceSize offsets[2] = {0, 0};
    vkCmdBindIndexBuffer(commandBuffer, quadIndexBuffer_.buffer, 0,
                         VK_INDEX_TYPE_UINT32);

    for (const Asset& asset : assets_) {
        if (!asset.enabled || asset.instanceCount == 0 ||
            asset.descSet == VK_NULL_HANDLE || asset.instances.buffer == VK_NULL_HANDLE) {
            continue;
        }
        // The baked layer distance overrides the shared setting for static
        // landmarks (Cristo Rei, Ponte 25 de Abril). The 0.5 threshold matches
        // the LayerImpostor convention that 0 means "use Settings". A global
        // distance of 0 still disables normal hand-off billboards, but not a
        // full-impostor layer, whose gate is the explicit one.
        float nearCull = 0.0f;
        if (asset.fullImpostor) {
            nearCull = 1e-6f;
        } else {
            if (impostorDistance <= 0.0f) continue;
            nearCull = asset.cpu && asset.cpu->impostorDistance > 0.5f
                           ? asset.cpu->impostorDistance
                           : impostorDistance;
        }
        pc.params.x = nearCull;
        vkCmdPushConstants(commandBuffer, pipelineLayout_,
                           VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                           0, sizeof(pc), &pc);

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
