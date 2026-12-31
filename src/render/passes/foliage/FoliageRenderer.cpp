#include "src/render/passes/foliage/FoliageRenderer.hpp"

#include "src/render/scene/CommandBufferState.hpp"
#include "src/render/scene/DescriptorAllocator.hpp"
#include "src/render/scene/DescriptorWriter.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>

#include <stb/stb_image.h>

namespace {

struct FoliagePushConstants {
    // x = time (s), y = wind X, z = wind Z, w = strength.
    glm::vec4 wind;
    // x = flutter amplitude, y = flutter frequency, z = branch sway,
    // w = cull distance (0 disables culling).
    glm::vec4 flutter;
    // x = alpha cutoff; yzw reserved for future LOD controls.
    glm::vec4 render;
    // x = first shared card, y = cards in this model, z = first tree
    // transform, w = tree transforms in this draw.
    glm::uvec4 layer;
};
static_assert(sizeof(FoliagePushConstants) == 64, "Foliage push constant size");

struct QuadVertex {
    glm::vec2 position;
    glm::vec2 uv;
};

void copyBufferToImageLayers(VulkanApp* app, VkBuffer buffer, VkImage image,
                             VkFormat format, int cellWidth, int cellHeight,
                             uint32_t mipLevels) {
    app->runSingleTimeCommands([&](VkCommandBuffer cmd) {
        // Every layer starts in UNDEFINED. Transition each base level
        // separately so the layout tracker knows every array layer before
        // recordGenerateMipmaps() walks the chain.
        for (uint32_t layer = 0; layer < static_cast<uint32_t>(foliage::kLeafTypeCount);
             ++layer) {
            app->recordTransitionImageLayoutLayer(
                cmd, image, format, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, layer, 1);
        }

        const VkDeviceSize cellBytes =
            static_cast<VkDeviceSize>(cellWidth) *
            static_cast<VkDeviceSize>(cellHeight) * 4ull;
        for (int cell = 0; cell < foliage::kLeafTypeCount; ++cell) {
            VkBufferImageCopy region{};
            region.bufferOffset = static_cast<VkDeviceSize>(cell) * cellBytes;
            // Cells are staged contiguously per atlas layer: the source
            // footprint is exactly cellWidth * cellHeight texels and cannot
            // span into the neighbouring VMA allocation (the previous
            // rowLength=atlasWidth sub-rect copy made validation conservatively
            // overlap the adjacent image allocation in VkDeviceMemory).
            region.bufferRowLength = static_cast<uint32_t>(cellWidth);
            region.bufferImageHeight = static_cast<uint32_t>(cellHeight);
            region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            region.imageSubresource.mipLevel = 0;
            region.imageSubresource.baseArrayLayer = static_cast<uint32_t>(cell);
            region.imageSubresource.layerCount = 1;
            region.imageOffset = {0, 0, 0};
            region.imageExtent = {static_cast<uint32_t>(cellWidth),
                                  static_cast<uint32_t>(cellHeight), 1};
            vkCmdCopyBufferToImage(cmd, buffer, image,
                                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                                   &region);
        }

        // Per-layer mip chain: no cross-cell bleeding because each atlas cell
        // is its own array layer with clamp-to-edge sampling.
        app->recordGenerateMipmaps(cmd, image, format, cellWidth, cellHeight,
                                   mipLevels,
                                   static_cast<uint32_t>(foliage::kLeafTypeCount),
                                   0);
    });
}

} // namespace

bool FoliageRenderer::init(VulkanApp* app) {
    if (!app) return false;
    if (initialized_) return true;

    VkDevice device = app->getDevice();

    // Linear, mipmapped, anisotropic atlas sampler. The array layers are the
    // six populated atlas cells; clamp-to-edge is per layer, so a leaf never
    // samples a neighbouring cell at any mip.
    VkSamplerCreateInfo samplerInfo{};
    samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    samplerInfo.magFilter = VK_FILTER_LINEAR;
    samplerInfo.minFilter = VK_FILTER_LINEAR;
    samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.anisotropyEnable = VK_FALSE;
    samplerInfo.maxLod = 10.0f;
    VkPhysicalDeviceProperties properties{};
    vkGetPhysicalDeviceProperties(app->getPhysicalDevice(), &properties);
    if (properties.limits.maxSamplerAnisotropy > 1.0f) {
        samplerInfo.anisotropyEnable = VK_TRUE;
        samplerInfo.maxAnisotropy =
            std::min(8.0f, properties.limits.maxSamplerAnisotropy);
    }
    try {
        atlasSampler_ = app->createSampler(samplerInfo,
                                           "FoliageRenderer: atlas sampler");
    } catch (const std::exception& error) {
        std::cerr << "[FoliageRenderer] sampler: " << error.what() << "\n";
        cleanup(app);
        return false;
    }

    VkDescriptorSetLayoutBinding bindings[5]{};
    for (uint32_t i = 0; i < 3; ++i) {
        bindings[i].binding = i;
        bindings[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        bindings[i].descriptorCount = 1;
        bindings[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    }
    for (uint32_t i = 3; i < 5; ++i) {
        bindings[i].binding = i;
        bindings[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        bindings[i].descriptorCount = 1;
        bindings[i].stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    }

    try {
        DescriptorAllocator allocator{device, app};
        descriptorSetLayout_ = allocator.createLayout(
            bindings, 5, 0, nullptr, "FoliageRenderer: descriptor set layout");

        VkDescriptorPoolSize poolSizes[2]{};
        poolSizes[0].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        poolSizes[0].descriptorCount = 3;
        poolSizes[1].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        poolSizes[1].descriptorCount = 2;
        descriptorPool_ = allocator.createPool(
            poolSizes, 2, 1, 0, "FoliageRenderer: descriptor pool");
        descriptorSet_ = allocator.allocateSet(
            descriptorPool_, descriptorSetLayout_,
            "FoliageRenderer: descriptor set");
    } catch (const std::exception& error) {
        std::cerr << "[FoliageRenderer] descriptors: " << error.what() << "\n";
        cleanup(app);
        return false;
    }

    const bool loaded =
        loadAtlas(app, "assets/textures/foliage/atlas/leaf_atlas_color.png",
                  VK_FORMAT_R8G8B8A8_SRGB, "FoliageRenderer: colour atlas",
                  true, colorAtlas_) &&
        loadAtlas(app, "assets/textures/foliage/atlas/leaf_atlas_normal.png",
                  VK_FORMAT_R8G8B8A8_UNORM, "FoliageRenderer: normal atlas",
                  false, normalAtlas_) &&
        loadAtlas(app, "assets/textures/foliage/atlas/leaf_atlas_params.png",
                  VK_FORMAT_R8G8B8A8_UNORM, "FoliageRenderer: params atlas",
                  false, paramsAtlas_);
    if (!loaded) {
        std::cerr << "[FoliageRenderer] atlas load failed; renderer disabled\n";
        cleanup(app);
        return false;
    }

    if (!updateDescriptors(app) || !createPipeline(app)) {
        cleanup(app);
        return false;
    }

    initialized_ = true;
    std::cout << "[FoliageRenderer] " << foliage::kLeafTypeCount
              << " leaf atlas layers, "
              << (colorAtlas_.mipLevels) << " mips\n";
    return true;
}

bool FoliageRenderer::loadAtlas(VulkanApp* app, const char* path, VkFormat format,
                                const char* debugName, bool makePreview,
                                AtlasImage& out) {
    if (!app || !path) return false;
    if (out.image != VK_NULL_HANDLE) destroyAtlas(app, out);

    int width = 0;
    int height = 0;
    int channels = 0;
    stbi_uc* pixels = stbi_load(path, &width, &height, &channels, STBI_rgb_alpha);
    if (!pixels || width <= 0 || height <= 0) {
        std::cerr << "[FoliageRenderer] " << path << " could not be loaded\n";
        if (pixels) stbi_image_free(pixels);
        return false;
    }

    if (width != foliage::kAtlasWidth || height != foliage::kAtlasHeight) {
        std::cerr << "[FoliageRenderer] " << path << " is " << width << "x"
                  << height << ", expected " << foliage::kAtlasWidth << "x"
                  << foliage::kAtlasHeight << "\n";
    }

    const int cellWidth = width / foliage::kAtlasColumns;
    const int cellHeight = height / foliage::kAtlasRows;
    if (cellWidth <= 0 || cellHeight <= 0) {
        stbi_image_free(pixels);
        std::cerr << "[FoliageRenderer] " << path << " has invalid cell size\n";
        return false;
    }

    if (makePreview) {
        const uint32_t previewWidth = std::max(1, width / 8);
        const uint32_t previewHeight = std::max(1, height / 8);
        previewPixels_.resize(static_cast<std::size_t>(previewWidth) *
                              static_cast<std::size_t>(previewHeight));
        const uint32_t stepX =
            std::max(1u, static_cast<uint32_t>(width) / previewWidth);
        const uint32_t stepY =
            std::max(1u, static_cast<uint32_t>(height) / previewHeight);
        for (uint32_t y = 0; y < previewHeight; ++y) {
            const uint32_t sourceY0 = std::min(
                static_cast<uint32_t>(height - 1), y * stepY);
            for (uint32_t x = 0; x < previewWidth; ++x) {
                const uint32_t sourceX0 = std::min(
                    static_cast<uint32_t>(width - 1), x * stepX);
                // Average the source block with alpha weighting: transparent
                // cell margins must not darken the preview into black.
                glm::vec3 colorSum(0.0f);
                float alphaSum = 0.0f;
                uint32_t samples = 0;
                for (uint32_t sy = 0;
                     sy < stepY && sourceY0 + sy < static_cast<uint32_t>(height);
                     ++sy) {
                    for (uint32_t sx = 0;
                         sx < stepX && sourceX0 + sx < static_cast<uint32_t>(width);
                         ++sx) {
                        const std::size_t index =
                            ((static_cast<std::size_t>(sourceY0 + sy) *
                                  static_cast<std::size_t>(width) +
                              (sourceX0 + sx)) *
                             4ull);
                        const float alpha = static_cast<float>(pixels[index + 3]) /
                                            255.0f;
                        colorSum += glm::vec3(pixels[index], pixels[index + 1],
                                              pixels[index + 2]) *
                                    alpha;
                        alphaSum += alpha;
                        ++samples;
                    }
                }
                glm::vec3 color(0.0f);
                if (alphaSum > 1e-5f) color = colorSum / alphaSum;
                const float coverage =
                    samples > 0 ? alphaSum / static_cast<float>(samples) : 0.0f;
                const glm::vec3 clamped =
                    glm::clamp(color, glm::vec3(0.0f), glm::vec3(255.0f));
                previewPixels_[static_cast<std::size_t>(y) * previewWidth + x] =
                    glm::u8vec4(static_cast<uint8_t>(clamped.x + 0.5f),
                                static_cast<uint8_t>(clamped.y + 0.5f),
                                static_cast<uint8_t>(clamped.z + 0.5f),
                                static_cast<uint8_t>(glm::clamp(coverage * 255.0f,
                                                                0.0f, 255.0f) +
                                                     0.5f));
            }
        }
        previewWidth_ = previewWidth;
        previewHeight_ = previewHeight;
    }

    const uint32_t layers = static_cast<uint32_t>(foliage::kLeafTypeCount);
    const VkDeviceSize cellBytes =
        static_cast<VkDeviceSize>(cellWidth) *
        static_cast<VkDeviceSize>(cellHeight) * 4ull;
    const VkDeviceSize imageSize = cellBytes * static_cast<VkDeviceSize>(layers);
    Buffer staging = app->createBuffer(
        imageSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (staging.buffer == VK_NULL_HANDLE || !staging.mappedData) {
        stbi_image_free(pixels);
        if (staging.buffer != VK_NULL_HANDLE) app->destroyBuffer(staging);
        std::cerr << "[FoliageRenderer] " << debugName
                  << " staging allocation failed\n";
        return false;
    }
    auto* dst = static_cast<std::uint8_t*>(staging.mappedData);
    for (int cell = 0; cell < foliage::kLeafTypeCount; ++cell) {
        const int column = cell % foliage::kAtlasColumns;
        const int row = cell / foliage::kAtlasColumns;
        std::uint8_t* layerDst = dst + static_cast<std::size_t>(cell) * cellBytes;
        for (int y = 0; y < cellHeight; ++y) {
            const std::size_t srcOffset =
                (static_cast<std::size_t>(row * cellHeight + y) *
                     static_cast<std::size_t>(width) +
                 static_cast<std::size_t>(column * cellWidth)) * 4ull;
            std::memcpy(layerDst + static_cast<std::size_t>(y) *
                                       static_cast<std::size_t>(cellWidth) * 4ull,
                        pixels + srcOffset,
                        static_cast<std::size_t>(cellWidth) * 4ull);
        }
    }
    stbi_image_free(pixels);

    const uint32_t mipLevels = 1u + static_cast<uint32_t>(
        std::floor(std::log2(static_cast<float>(std::max(cellWidth, cellHeight)))));

    VkImageCreateInfo imageInfo{};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent = {static_cast<uint32_t>(cellWidth),
                        static_cast<uint32_t>(cellHeight), 1};
    imageInfo.mipLevels = mipLevels;
    imageInfo.arrayLayers = layers;
    imageInfo.format = format;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                      VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                      VK_IMAGE_USAGE_SAMPLED_BIT;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    app->createImageWithVma(imageInfo, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                            out.image, out.allocation, out.memory, debugName);
    if (out.image == VK_NULL_HANDLE) {
        app->destroyBuffer(staging);
        std::cerr << "[FoliageRenderer] " << debugName
                  << " image allocation failed\n";
        return false;
    }
    app->resources.setImageArrayLayers(out.image, layers);
    out.mipLevels = mipLevels;

    copyBufferToImageLayers(app, staging.buffer, out.image, format, cellWidth,
                            cellHeight, mipLevels);
    app->destroyBuffer(staging);

    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = out.image;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
    viewInfo.format = format;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = mipLevels;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = layers;
    if (vkCreateImageView(app->getDevice(), &viewInfo, nullptr, &out.view) !=
        VK_SUCCESS) {
        std::cerr << "[FoliageRenderer] " << debugName << " view creation failed\n";
        destroyAtlas(app, out);
        return false;
    }
    app->resources.addImageView(out.view, debugName);
    return true;
}

void FoliageRenderer::destroyAtlas(VulkanApp* app, AtlasImage& atlas) {
    if (!app) {
        atlas = AtlasImage{};
        return;
    }
    VkDevice device = app->getDevice();
    if (atlas.view != VK_NULL_HANDLE) {
        app->resources.removeImageView(atlas.view);
        vkDestroyImageView(device, atlas.view, nullptr);
    }
    if (atlas.image != VK_NULL_HANDLE) {
        app->destroyImageWithVma(atlas.image, atlas.allocation, atlas.memory);
    }
    atlas = AtlasImage{};
}

bool FoliageRenderer::updateDescriptors(VulkanApp* app) {
    if (!app || descriptorSet_ == VK_NULL_HANDLE || atlasSampler_ == VK_NULL_HANDLE ||
        colorAtlas_.view == VK_NULL_HANDLE || normalAtlas_.view == VK_NULL_HANDLE ||
        paramsAtlas_.view == VK_NULL_HANDLE) {
        return false;
    }
    DescriptorWriter(app->getDevice())
        .writeImage(descriptorSet_, 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                    atlasSampler_, colorAtlas_.view,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
        .writeImage(descriptorSet_, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                    atlasSampler_, normalAtlas_.view,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
        .writeImage(descriptorSet_, 2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                    atlasSampler_, paramsAtlas_.view,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
        .flush();
    return true;
}

bool FoliageRenderer::createPipeline(VulkanApp* app) {
    if (!app) return false;
    if (pipeline_ != VK_NULL_HANDLE) return true;

    VkShaderModule vertex = app->getOrCreateShaderModule(
        "shaders/renderer/foliage/Foliage.vert.spv");
    VkShaderModule fragment = app->getOrCreateShaderModule(
        "shaders/renderer/foliage/Foliage.frag.spv");
    if (vertex == VK_NULL_HANDLE || fragment == VK_NULL_HANDLE) {
        std::cerr << "[FoliageRenderer] shader module unavailable\n";
        return false;
    }

    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vertex;
    stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = fragment;
    stages[1].pName = "main";

    VkVertexInputBindingDescription bindings[1]{};
    bindings[0] = {0, sizeof(QuadVertex), VK_VERTEX_INPUT_RATE_VERTEX};

    VkVertexInputAttributeDescription attributes[2]{};
    attributes[0] = {0, 0, VK_FORMAT_R32G32_SFLOAT,
                     static_cast<uint32_t>(offsetof(QuadVertex, position))};
    attributes[1] = {1, 0, VK_FORMAT_R32G32_SFLOAT,
                     static_cast<uint32_t>(offsetof(QuadVertex, uv))};

    VkPushConstantRange range{};
    range.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    range.offset = 0;
    range.size = sizeof(FoliagePushConstants);

    GraphicsPipelineConfig config{};
    config.cullMode = VK_CULL_MODE_NONE;
    config.depthTestEnable = true;
    config.depthWriteEnable = true;
    config.depthCompareOp = VK_COMPARE_OP_LESS;
    config.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    config.colorFormats = {app->getSwapchainImageFormat()};
    config.depthFormat = VK_FORMAT_D32_SFLOAT;

    auto [pipeline, layout] = app->createGraphicsPipeline(
        {stages[0], stages[1]},
        std::vector<VkVertexInputBindingDescription>{bindings[0]},
        std::vector<VkVertexInputAttributeDescription>(
            attributes, attributes + 2),
        std::vector<VkDescriptorSetLayout>{app->getDescriptorSetLayout(),
                                           descriptorSetLayout_},
        &range, config);
    if (pipeline == VK_NULL_HANDLE) {
        std::cerr << "[FoliageRenderer] pipeline creation failed\n";
        return false;
    }
    pipeline_ = pipeline;
    pipelineLayout_ = layout;

    const QuadVertex vertices[4] = {
        {{-0.5f, -0.5f}, {0.0f, 1.0f}},
        {{0.5f, -0.5f}, {1.0f, 1.0f}},
        {{0.5f, 0.5f}, {1.0f, 0.0f}},
        {{-0.5f, 0.5f}, {0.0f, 0.0f}},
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

void FoliageRenderer::destroyPipeline(VulkanApp* app) {
    if (!app) {
        pipeline_ = VK_NULL_HANDLE;
        pipelineLayout_ = VK_NULL_HANDLE;
        return;
    }
    if (pipeline_ != VK_NULL_HANDLE) {
        app->releasePipeline(pipeline_);
    }
    if (pipelineLayout_ != VK_NULL_HANDLE) {
        app->releasePipelineLayout(pipelineLayout_);
    }
    pipeline_ = VK_NULL_HANDLE;
    pipelineLayout_ = VK_NULL_HANDLE;

    if (quadVertexBuffer_.buffer != VK_NULL_HANDLE) app->destroyBuffer(quadVertexBuffer_);
    if (quadIndexBuffer_.buffer != VK_NULL_HANDLE) app->destroyBuffer(quadIndexBuffer_);
    quadVertexBuffer_ = {};
    quadIndexBuffer_ = {};
    quadIndexCount_ = 0;
}

void FoliageRenderer::cleanup(VulkanApp* app) {
    if (app) {
        if (cardBuffer_.buffer != VK_NULL_HANDLE) {
            app->destroyBuffer(cardBuffer_);
        }
        if (treeBuffer_.buffer != VK_NULL_HANDLE) {
            app->destroyBuffer(treeBuffer_);
        }
        // Reverse creation order: the pipeline layout refers to the descriptor
        // set layout, so it must be destroyed first.
        if (descriptorPool_ != VK_NULL_HANDLE) {
            app->resources.removeDescriptorPool(descriptorPool_);
            vkDestroyDescriptorPool(app->getDevice(), descriptorPool_, nullptr);
        }
        destroyPipeline(app);
        if (descriptorSetLayout_ != VK_NULL_HANDLE) {
            app->releaseDescriptorSetLayout(descriptorSetLayout_);
        }
        if (atlasSampler_ != VK_NULL_HANDLE) {
            app->resources.removeSampler(atlasSampler_);
            vkDestroySampler(app->getDevice(), atlasSampler_, nullptr);
        }
        destroyAtlas(app, colorAtlas_);
        destroyAtlas(app, normalAtlas_);
        destroyAtlas(app, paramsAtlas_);
    }

    cardBuffer_ = {};
    treeBuffer_ = {};
    layers_.clear();
    instanceCount_ = 0;
    visibleInstanceCount_ = 0;
    descriptorPool_ = VK_NULL_HANDLE;
    descriptorSet_ = VK_NULL_HANDLE;
    descriptorSetLayout_ = VK_NULL_HANDLE;
    atlasSampler_ = VK_NULL_HANDLE;
    previewPixels_.clear();
    previewWidth_ = 0;
    previewHeight_ = 0;
    initialized_ = false;
}

bool FoliageRenderer::setForest(VulkanApp* app,
                                std::span<const CardLayer> layers) {
    if (!app) return false;
    if (!initialized_ && !init(app)) return false;

    std::vector<foliage::FoliageInstance> cards;
    std::vector<GpuTree> trees;
    std::vector<LayerDraw> draws;
    draws.reserve(layers.size());

    for (const CardLayer& layer : layers) {
        if (layer.cards.empty() || layer.trees.empty()) continue;
        LayerDraw draw;
        draw.cardOffset = static_cast<uint32_t>(cards.size());
        draw.cardCount = static_cast<uint32_t>(layer.cards.size());
        draw.treeOffset = static_cast<uint32_t>(trees.size());
        draw.treeCount = static_cast<uint32_t>(layer.trees.size());
        cards.insert(cards.end(), layer.cards.begin(), layer.cards.end());
        trees.reserve(trees.size() + layer.trees.size());
        for (const Transformation& tree : layer.trees) {
            const glm::quat q = glm::normalize(tree.quaternion);
            GpuTree gpu;
            gpu.position = glm::vec4(tree.translate, 0.0f);
            gpu.scale = glm::vec4(tree.scale, 0.0f);
            gpu.rotation = glm::vec4(q.x, q.y, q.z, q.w);
            trees.push_back(gpu);
        }
        draws.push_back(draw);
    }

    if (cards.empty() || trees.empty() || draws.empty()) {
        clearInstances(app);
        return true;
    }

    // Debug-only world-space expansion for the offline overdraw heatmap. The
    // runtime renderer never expands the shared cards; this preserves the old
    // legacy overdraw diagnostic dump format when the variable is set.
    if (const char* dumpPath = std::getenv("VULKAN_DUMP_FOLIAGE")) {
        const std::string file = std::string(dumpPath) + ".bin";
        if (FILE* f = std::fopen(file.c_str(), "wb")) {
            std::vector<foliage::FoliageInstance> expanded;
            for (const CardLayer& layer : layers) {
                for (const Transformation& tree : layer.trees) {
                    const glm::quat q = glm::normalize(tree.quaternion);
                    const float sizeScale = std::max(
                        {std::abs(tree.scale.x), std::abs(tree.scale.y),
                         std::abs(tree.scale.z), 0.0f});
                    for (const foliage::FoliageInstance& card : layer.cards) {
                        foliage::FoliageInstance out = card;
                        out.center = tree.translate +
                            q * (tree.scale * card.center);
                        out.size = card.size * sizeScale;
                        out.axisX = glm::normalize(q * (tree.scale * card.axisX));
                        out.axisY = glm::normalize(q * (tree.scale * card.axisY));
                        out.axisZ = glm::normalize(q * (tree.scale * card.axisZ));
                        expanded.push_back(out);
                    }
                }
            }
            const uint32_t n = static_cast<uint32_t>(expanded.size());
            std::fwrite(&n, sizeof(n), 1, f);
            std::fwrite(expanded.data(), sizeof(foliage::FoliageInstance), n, f);
            std::fclose(f);
        }
    }

    if (cardBuffer_.buffer != VK_NULL_HANDLE) {
        app->destroyBuffer(cardBuffer_);
        cardBuffer_ = {};
    }
    if (treeBuffer_.buffer != VK_NULL_HANDLE) {
        app->destroyBuffer(treeBuffer_);
        treeBuffer_ = {};
    }
    layers_.clear();
    instanceCount_ = 0;

    const VkDeviceSize cardBytes = static_cast<VkDeviceSize>(
        cards.size() * sizeof(foliage::FoliageInstance));
    const VkDeviceSize treeBytes =
        static_cast<VkDeviceSize>(trees.size() * sizeof(GpuTree));
    cardBuffer_ = app->createDeviceLocalBuffer(
        cards.data(), cardBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    treeBuffer_ = app->createDeviceLocalBuffer(
        trees.data(), treeBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    if (cardBuffer_.buffer == VK_NULL_HANDLE || treeBuffer_.buffer == VK_NULL_HANDLE) {
        clearInstances(app);
        return false;
    }

    size_t rendered = 0;
    for (const LayerDraw& draw : draws) {
        rendered += static_cast<size_t>(draw.cardCount) * draw.treeCount;
    }
    instanceCount_ = static_cast<uint32_t>(rendered);
    visibleInstanceCount_ = instanceCount_;
    layers_ = std::move(draws);

    DescriptorWriter(app->getDevice())
        .writeBuffer(descriptorSet_, 3, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                     cardBuffer_.buffer, 0, cardBytes)
        .writeBuffer(descriptorSet_, 4, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                     treeBuffer_.buffer, 0, treeBytes)
        .flush();

    std::cout << "[FoliageRenderer] " << layers_.size()
              << " shared card sets, " << trees.size()
              << " tree transforms, " << instanceCount_
              << " rendered cards\n";
    return true;
}

void FoliageRenderer::clearInstances(VulkanApp* app) {
    if (app && cardBuffer_.buffer != VK_NULL_HANDLE) {
        app->destroyBuffer(cardBuffer_);
    }
    if (app && treeBuffer_.buffer != VK_NULL_HANDLE) {
        app->destroyBuffer(treeBuffer_);
    }
    cardBuffer_ = {};
    treeBuffer_ = {};
    layers_.clear();
    instanceCount_ = 0;
    visibleInstanceCount_ = 0;
}

void FoliageRenderer::setVisibleInstanceCount(uint32_t count) {
    visibleInstanceCount_ = std::min(count, instanceCount_);
}

void FoliageRenderer::setSettings(const foliage::FoliageSettings& settings) {
    settings_ = settings;
}

void FoliageRenderer::update(float timeSeconds, const glm::vec3& windDirection,
                             float windStrength) {
    timeSeconds_ = std::max(timeSeconds, 0.0f);
    glm::vec3 direction(windDirection.x, 0.0f, windDirection.z);
    const float length = glm::length(direction);
    windDirection_ = length > 1e-5f ? direction / length
                                    : glm::vec3(1.0f, 0.0f, 0.0f);
    windStrength_ = std::max(windStrength, 0.0f);
}

bool FoliageRenderer::ready() const {
    return initialized_ && pipeline_ != VK_NULL_HANDLE &&
           pipelineLayout_ != VK_NULL_HANDLE && descriptorSet_ != VK_NULL_HANDLE &&
           quadVertexBuffer_.buffer != VK_NULL_HANDLE &&
           quadIndexBuffer_.buffer != VK_NULL_HANDLE;
}

void FoliageRenderer::draw(VulkanApp* app, VkCommandBuffer commandBuffer,
                           uint32_t frameIndex, VkDescriptorSet mainSet) {
    (void)frameIndex;
    if (!app || commandBuffer == VK_NULL_HANDLE || mainSet == VK_NULL_HANDLE ||
        !ready() || !settings_.enabled || !hasContent()) {
        return;
    }

    if (cmdState) cmdState->bindGraphicsPipeline(commandBuffer, pipeline_);
    else vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);

    FoliagePushConstants push{};
    // update() supplies the ambient weather strength; the settings value is
    // the user-facing multiplier edited by FoliageWidget.
    const float liveStrength =
        windStrength_ * std::max(settings_.windStrength, 0.0f);
    push.wind = glm::vec4(timeSeconds_, windDirection_.x, windDirection_.z,
                          liveStrength);
    push.flutter = glm::vec4(std::max(settings_.flutterAmplitude, 0.0f),
                             std::max(settings_.flutterFrequency, 0.0f),
                             std::max(settings_.branchSway, 0.0f),
                             std::max(settings_.cullDistance, 0.0f));
    push.render = glm::vec4(
        std::clamp(settings_.alphaCutoff, 0.01f, 0.99f), 0.0f, 0.0f, 0.0f);

    VkBuffer vertexBuffer = quadVertexBuffer_.buffer;
    VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(commandBuffer, 0, 1, &vertexBuffer, &offset);
    vkCmdBindIndexBuffer(commandBuffer, quadIndexBuffer_.buffer, 0,
                         VK_INDEX_TYPE_UINT32);

    VkDescriptorSet sets[2] = {mainSet, descriptorSet_};
    if (cmdState) {
        cmdState->bindGraphicsDescriptorSets(commandBuffer, pipelineLayout_, 0, 2,
                                             sets);
    } else {
        vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                pipelineLayout_, 0, 2, sets, 0, nullptr);
    }

    if (visibleInstanceCount_ == 0) return;
    // Per-frame foliage overdraw diagnostic capture parameters. Overwritten
    // every frame; the last write before exit matches the exit screenshot.
    if (const char* dumpPath = std::getenv("VULKAN_DUMP_FOLIAGE")) {
        const std::string file = std::string(dumpPath) + ".txt";
        if (FILE* f = std::fopen(file.c_str(), "w")) {
            std::fprintf(f,
                         "visible=%u total=%u cull=%.9g time=%.9g "
                         "wind=%.9g,%.9g strength=%.9g cutoff=%.9g\n",
                         visibleInstanceCount_, instanceCount_,
                         settings_.cullDistance, timeSeconds_,
                         windDirection_.x, windDirection_.z, windStrength_,
                         settings_.alphaCutoff);
            std::fclose(f);
        }
    }
    // One draw per shared card set. gl_InstanceIndex restarts at 0 for each
    // draw; the shader splits it into card and tree indices with the layer
    // push constant. A partial trailing visibility trim limits the first
    // draws and then stops.
    uint32_t remaining = visibleInstanceCount_;
    for (const LayerDraw& draw : layers_) {
        if (remaining == 0) break;
        const uint32_t total = draw.cardCount * draw.treeCount;
        if (total == 0) continue;
        const uint32_t count = std::min(total, remaining);
        push.layer = glm::uvec4(draw.cardOffset, draw.cardCount,
                                draw.treeOffset, draw.treeCount);
        vkCmdPushConstants(commandBuffer, pipelineLayout_,
                           VK_SHADER_STAGE_VERTEX_BIT |
                               VK_SHADER_STAGE_FRAGMENT_BIT,
                           0, sizeof(push), &push);
        vkCmdDrawIndexed(commandBuffer, quadIndexCount_, count, 0, 0, 0);
        remaining -= count;
    }
}

glm::u8vec4 FoliageRenderer::atlasPreviewPixel(uint32_t x, uint32_t y) const {
    if (x >= previewWidth_ || y >= previewHeight_) return glm::u8vec4(0);
    return previewPixels_[static_cast<std::size_t>(y) * previewWidth_ + x];
}
