#include "SkyRenderer.hpp"
#include "../RendererUtils.hpp"

#include "../../../utils/FileReader.hpp"
#include <glm/gtc/matrix_transform.hpp>

#include <stb/stb_image.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>

#include "../../includes/shader/locations.hpp"
#include "../../includes/shader/vertex_layouts.hpp"

SkyRenderer::SkyRenderer() {}

SkyRenderer::~SkyRenderer() { cleanup(nullptr); }

void SkyRenderer::init(VulkanApp* app) {
    // Use the application's main descriptor set layout (set 0 contains the shared UBO)
    std::vector<VkDescriptorSetLayout> setLayouts;
    setLayouts.push_back(app->getDescriptorSetLayout());

    // Real all-sky photo for the night sky (binding 29). Loading it here keeps
    // the texture next to the sky pipelines that sample it; SceneRenderer
    // writes the descriptor after this init group has joined.
    loadStarMap(app);
    // Real lunar maps (bindings 30/31/32): albedo, normal and packed surface.
    loadMoonMaps(app);

    // --- Fullscreen sky pipelines (no vertex input, 3-vertex triangle) ---
    // These are used for on-screen rendering. The vertex shader reconstructs
    // world-space position from clip space via invViewProjection, so no sphere
    // geometry is needed — reducing vertex processing from 3 328 vertices to 3.
    skyFullscreenVertModule = app->getOrCreateShaderModule("shaders/renderer/sky/SkyRendererFullscreen.vert.spv");
    skyFragModule = app->getOrCreateShaderModule("shaders/renderer/sky/SkyRenderer.frag.spv");
    skyGridFragModule = app->getOrCreateShaderModule("shaders/renderer/sky/SkyRendererGrid.frag.spv");

    ShaderStage fsVertStage(skyFullscreenVertModule, VK_SHADER_STAGE_VERTEX_BIT);
    ShaderStage fsFragStage(skyFragModule, VK_SHADER_STAGE_FRAGMENT_BIT);
    ShaderStage fsGridFragStage(skyGridFragModule, VK_SHADER_STAGE_FRAGMENT_BIT);

    VkFormat colorFormat = app->getSwapchainImageFormat();
    VkFormat depthFormat = VK_FORMAT_D32_SFLOAT;
    VkDevice device = app->getDevice();

    // Fullscreen gradient pipeline
    {
        VkPipelineLayoutCreateInfo layoutInfo{};
        layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        layoutInfo.setLayoutCount = 1;
        layoutInfo.pSetLayouts = setLayouts.data();
        VkPipelineLayout fsLayout = VK_NULL_HANDLE;
        if (vkCreatePipelineLayout(device, &layoutInfo, nullptr, &fsLayout) != VK_SUCCESS)
            throw std::runtime_error("Failed to create sky fullscreen pipeline layout!");
        app->resources.addPipelineLayout(fsLayout, "SkyRenderer: fullscreenGradientPipelineLayout");
        skyFullscreenPipelineLayout = fsLayout;

        RendererUtils::FullscreenPipelineOpts opts{};
        opts.cullMode = VK_CULL_MODE_NONE;
        opts.depthTestEnable = true;
        opts.depthWriteEnable = false;
        opts.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
        skyFullscreenPipeline = RendererUtils::buildFullscreenPipeline(
            device, app, colorFormat, depthFormat, fsLayout,
            { fsVertStage.info, fsFragStage.info }, opts, "SkyRenderer: fullscreen gradient");
        std::cerr << "[SKY FULLSCREEN PIPELINE] Created pipeline=" << (void*)(VkPipeline)skyFullscreenPipeline << std::endl;
    }

    // Fullscreen grid pipeline
    {
        VkPipelineLayoutCreateInfo layoutInfo{};
        layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        layoutInfo.setLayoutCount = 1;
        layoutInfo.pSetLayouts = setLayouts.data();
        VkPipelineLayout fsGridLayout = VK_NULL_HANDLE;
        if (vkCreatePipelineLayout(device, &layoutInfo, nullptr, &fsGridLayout) != VK_SUCCESS)
            throw std::runtime_error("Failed to create sky fullscreen grid pipeline layout!");
        app->resources.addPipelineLayout(fsGridLayout, "SkyRenderer: fullscreenGridPipelineLayout");
        skyFullscreenGridPipelineLayout = fsGridLayout;

        RendererUtils::FullscreenPipelineOpts opts{};
        opts.cullMode = VK_CULL_MODE_NONE;
        opts.depthTestEnable = true;
        opts.depthWriteEnable = false;
        opts.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
        skyFullscreenGridPipeline = RendererUtils::buildFullscreenPipeline(
            device, app, colorFormat, depthFormat, fsGridLayout,
            { fsVertStage.info, fsGridFragStage.info }, opts, "SkyRenderer: fullscreen grid");
        std::cerr << "[SKY FULLSCREEN GRID PIPELINE] Created pipeline=" << (void*)(VkPipeline)skyFullscreenGridPipeline << std::endl;
    }
}
void SkyRenderer::render(VulkanApp* app, VkCommandBuffer &cmd, VkDescriptorSet descriptorSet, SkySettings::Mode skyMode) {
    // Select fullscreen pipeline based on sky mode (no vertex input, 3-vertex triangle)
    VkPipeline activePipeline = (skyMode == SkySettings::Mode::Grid) ? (VkPipeline)skyFullscreenGridPipeline : (VkPipeline)skyFullscreenPipeline;
    VkPipelineLayout activeLayout = (skyMode == SkySettings::Mode::Grid) ? (VkPipelineLayout)skyFullscreenGridPipelineLayout : (VkPipelineLayout)skyFullscreenPipelineLayout;
    if (activePipeline == VK_NULL_HANDLE || activeLayout == VK_NULL_HANDLE) {
        std::cerr << "[SKY RENDER ERROR] Attempted to bind VK_NULL_HANDLE pipeline or layout!" << std::endl;
        return;
    }

    // No UBO modification needed — the fullscreen vertex shader reconstructs
    // world position from clip space via invViewProjection, and the fragment
    // shader reads sky params from the dedicated SkyUBO (binding 6).

    if (cmdState) cmdState->bindGraphicsPipeline(cmd, activePipeline);
    else vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, activePipeline);
    if (cmdState) cmdState->bindGraphicsDescriptorSets(cmd, activeLayout, 0, 1, &descriptorSet, 0, nullptr);
    else vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, activeLayout, 0, 1, &descriptorSet, 0, nullptr);

    // Explicitly set viewport/scissor because this pipeline relies on dynamic state
    VkExtent2D extent = app->getSwapchainExtent();
    VkViewport viewport{};
    viewport.x = 0.0f;
    viewport.y = 0.0f;
    viewport.width = static_cast<float>(extent.width);
    viewport.height = static_cast<float>(extent.height);
    viewport.minDepth = 0.0f;
    viewport.maxDepth = 1.0f;
    vkCmdSetViewport(cmd, 0, 1, &viewport);

    VkRect2D scissor{};
    scissor.offset = {0, 0};
    scissor.extent = extent;
    vkCmdSetScissor(cmd, 0, 1, &scissor);

    // Fullscreen triangle: 3 vertices, no vertex buffer, no index buffer.
    // The vertex shader generates positions from gl_VertexIndex and reconstructs
    // world-space position using invViewProjection — no sphere geometry needed.
    vkCmdDraw(cmd, 3, 1, 0, 0);
}

void SkyRenderer::cleanup(VulkanApp* app) {
    destroyStarMap(app);
    destroyMoonMaps(app);
    if (skySphere) {
        skySphere->cleanup();
        skySphere.reset();
    }
}

void SkyRenderer::init(VulkanApp* app, SkySettings &settings, VkDescriptorSet descriptorSet) {
    if (!app) return;
    // SkySphere owns the dedicated SkyUBO (binding 6); the on-screen and
    // offscreen passes are fullscreen triangles with no sphere geometry (the
    // sphere VBO and pipelines were removed with Solid360Renderer, perf
    // report 22 M9).
    if (descriptorSet != VK_NULL_HANDLE && !skySphere) {
        skySphere = std::make_unique<SkySphere>();
        skySphere->setStarMapAvailable(starMapAvailable());
        skySphere->setMoonTexturesAvailable(moonTexturesAvailable());
        if (pendingClouds) skySphere->setCloudSettings(pendingClouds);
        if (pendingAtmosphere) skySphere->setAtmosphereSettings(pendingAtmosphere);
        if (pendingSnow) skySphere->setSnowSettings(pendingSnow);
        skySphere->setCloudTime(pendingCloudTime);
        skySphere->setCloudWindDrift(pendingCloudWindDrift);
        if (hasPendingCloudsEnabled) skySphere->setCloudsEnabled(pendingCloudsEnabled);
        skySphere->init(app, settings, descriptorSet);
    } else if (descriptorSet != VK_NULL_HANDLE && skySphere) {
        // SkySphere already created — write its buffer to this additional descriptor set
        skySphere->writeDescriptorSet(app, descriptorSet);
    }
}

void SkyRenderer::setCloudSettings(CloudSettings* clouds) {
    pendingClouds = clouds;
    if (skySphere) skySphere->setCloudSettings(clouds);
}

void SkyRenderer::setAtmosphereSettings(AtmosphereSettings* atmosphere) {
    pendingAtmosphere = atmosphere;
    if (skySphere) skySphere->setAtmosphereSettings(atmosphere);
}

void SkyRenderer::setSnowSettings(weather::SnowSettings* snow) {
    pendingSnow = snow;
    if (skySphere) skySphere->setSnowSettings(snow);
}

void SkyRenderer::setCloudTime(float t) {
    pendingCloudTime = t;
    if (skySphere) skySphere->setCloudTime(t);
}

void SkyRenderer::setCloudWindDrift(const glm::vec2& drift) {
    pendingCloudWindDrift = drift;
    if (skySphere) skySphere->setCloudWindDrift(drift);
}

void SkyRenderer::setCloudsEnabled(bool e) {
    pendingCloudsEnabled = e;
    hasPendingCloudsEnabled = true;
    if (skySphere) skySphere->setCloudsEnabled(e);
}

void SkyRenderer::setRaycastPixelSize(int px) {
    if (skySphere) skySphere->setRaycastPixelSize(px);
}

void SkyRenderer::update(VulkanApp* app) {
    if (skySphere) skySphere->update(app);
}

Buffer SkyRenderer::getSkyUniformBuffer() const {
    if (skySphere) return skySphere->getBuffer();
    return {};
}

// ---------- Real all-sky photo (binding 29) ----------

void SkyRenderer::loadStarMap(VulkanApp* app) {
    if (!app || starMapView != VK_NULL_HANDLE) return;

    int width = 0;
    int height = 0;
    int channels = 0;
    stbi_uc* loaded = stbi_load("assets/textures/sky/milkyway.jpg", &width, &height, &channels, STBI_rgb_alpha);
    const bool fallback = (loaded == nullptr || width <= 0 || height <= 0);
    // A 1x1 black image keeps the binding valid even when the photo is missing:
    // the shader's star-map flag selects the procedural star field, but
    // the descriptor itself must always be bound (statically used sampler).
    stbi_uc blackPixel[4] = { 0u, 0u, 0u, 255u };
    stbi_uc* pixels = fallback ? blackPixel : loaded;
    if (fallback) {
        std::cerr << "[SkyRenderer] assets/textures/sky/milkyway.jpg not found — "
                     "falling back to the procedural star field" << std::endl;
        width = 1;
        height = 1;
    }
    const VkDeviceSize imageSize = static_cast<VkDeviceSize>(width) * static_cast<VkDeviceSize>(height) * 4ull;
    Buffer staging = app->createBuffer(imageSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (staging.buffer == VK_NULL_HANDLE || staging.mappedData == nullptr) {
        std::cerr << "[SkyRenderer] star map staging buffer allocation failed" << std::endl;
        if (loaded) stbi_image_free(loaded);
        return;
    }
    std::memcpy(staging.mappedData, pixels, static_cast<size_t>(imageSize));
    if (loaded) stbi_image_free(loaded);

    const uint32_t mipLevels = fallback ? 1u : static_cast<uint32_t>(
        std::floor(std::log2(static_cast<float>(std::max(width, height))))) + 1u;

    VkImageCreateInfo imageInfo{};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = static_cast<uint32_t>(width);
    imageInfo.extent.height = static_cast<uint32_t>(height);
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = mipLevels;
    imageInfo.arrayLayers = 1;
    // The panorama is authored in sRGB; hardware linearises it on sample so
    // the star radiance is added to the linear sky in the right space.
    imageInfo.format = VK_FORMAT_R8G8B8A8_SRGB;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                      VK_IMAGE_USAGE_SAMPLED_BIT;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    app->createImageWithVma(imageInfo, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                            starMapImage, starMapAllocation, starMapMemory,
                            "SkyRenderer: starMapImage");
    if (starMapImage == VK_NULL_HANDLE) {
        std::cerr << "[SkyRenderer] star map image allocation failed" << std::endl;
        app->destroyBuffer(staging);
        return;
    }

    app->transitionImageLayout(starMapImage, VK_FORMAT_R8G8B8A8_SRGB,
                               VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                               mipLevels);
    // Upload + mip chain on the graphics queue. (copyBufferToImage targets the
    // dedicated transfer queue; with exclusive sharing that would need a queue
    // family ownership transfer. Keeping the one-shot upload on graphics avoids
    // it and matches the image's later sample site.)
    app->runSingleTimeCommands([&](VkCommandBuffer cmd) {
        VkBufferImageCopy region{};
        region.bufferOffset = 0;
        region.bufferRowLength = 0;
        region.bufferImageHeight = 0;
        region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        region.imageSubresource.mipLevel = 0;
        region.imageSubresource.baseArrayLayer = 0;
        region.imageSubresource.layerCount = 1;
        region.imageOffset = { 0, 0, 0 };
        region.imageExtent = { static_cast<uint32_t>(width), static_cast<uint32_t>(height), 1 };
        vkCmdCopyBufferToImage(cmd, staging.buffer, starMapImage,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
        // Mip chain so a 6000-pixel panorama does not sparkle/alias when a
        // large field of view minifies it. The helper also records the final
        // SHADER_READ_ONLY transition for every level.
        app->recordGenerateMipmaps(cmd, starMapImage, VK_FORMAT_R8G8B8A8_SRGB,
                                   width, height, mipLevels);
    });
    app->destroyBuffer(staging);

    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = starMapImage;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = VK_FORMAT_R8G8B8A8_SRGB;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = mipLevels;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;
    if (vkCreateImageView(app->getDevice(), &viewInfo, nullptr, &starMapView) != VK_SUCCESS) {
        std::cerr << "[SkyRenderer] star map image view creation failed" << std::endl;
        starMapView = VK_NULL_HANDLE;
        app->destroyImageWithVma(starMapImage, starMapAllocation, starMapMemory);
        starMapImage = VK_NULL_HANDLE;
        starMapAllocation = VK_NULL_HANDLE;
        starMapMemory = VK_NULL_HANDLE;
        return;
    }
    app->resources.addImageView(starMapView, "SkyRenderer: starMapView");

    VkSamplerCreateInfo samplerInfo{};
    samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    samplerInfo.magFilter = VK_FILTER_LINEAR;
    samplerInfo.minFilter = VK_FILTER_LINEAR;
    // Longitude wraps around the full sphere; latitude clamps at the poles.
    samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VkPhysicalDeviceProperties deviceProps{};
    vkGetPhysicalDeviceProperties(app->getPhysicalDevice(), &deviceProps);
    const float maxAniso = deviceProps.limits.maxSamplerAnisotropy;
    samplerInfo.anisotropyEnable = (maxAniso > 1.0f) ? VK_TRUE : VK_FALSE;
    samplerInfo.maxAnisotropy = (maxAniso > 1.0f) ? std::min(16.0f, maxAniso) : 1.0f;
    samplerInfo.unnormalizedCoordinates = VK_FALSE;
    samplerInfo.compareEnable = VK_FALSE;
    samplerInfo.compareOp = VK_COMPARE_OP_ALWAYS;
    samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    samplerInfo.minLod = 0.0f;
    samplerInfo.maxLod = static_cast<float>(mipLevels - 1u);
    starMapSampler = app->createSampler(samplerInfo, "SkyRenderer: starMapSampler");

    starMapPlaceholder = fallback;
    if (!fallback) {
        std::cout << "[SkyRenderer] star map " << width << "x" << height
                  << " (" << mipLevels << " mips) loaded from assets/textures/sky/milkyway.jpg" << std::endl;
    }
}

void SkyRenderer::destroyStarMap(VulkanApp* app) {
    if (!app) {
        // Destruction is deferred/drained by VulkanApp's resource registry; drop
        // the handles here so the destructor never double-frees.
        starMapSampler = VK_NULL_HANDLE;
        starMapView = VK_NULL_HANDLE;
        starMapImage = VK_NULL_HANDLE;
        starMapAllocation = VK_NULL_HANDLE;
        starMapMemory = VK_NULL_HANDLE;
        starMapPlaceholder = false;
        return;
    }
    VkDevice device = app->getDevice();
    if (starMapSampler != VK_NULL_HANDLE) {
        VkSampler s = starMapSampler;
        app->deferDestroyUntilAllPending([device, s, app]() {
            if (app->resources.removeSampler(s)) vkDestroySampler(device, s, nullptr);
        });
        starMapSampler = VK_NULL_HANDLE;
    }
    if (starMapView != VK_NULL_HANDLE) {
        VkImageView v = starMapView;
        app->deferDestroyUntilAllPending([device, v, app]() {
            if (app->resources.removeImageView(v)) vkDestroyImageView(device, v, nullptr);
        });
        starMapView = VK_NULL_HANDLE;
    }
    if (starMapImage != VK_NULL_HANDLE) {
        VkImage img = starMapImage;
        VmaAllocation alloc = starMapAllocation;
        VkDeviceMemory mem = starMapMemory;
        app->deferDestroyUntilAllPending([img, alloc, mem, app]() {
            app->destroyImageWithVma(img, alloc, mem);
        });
        starMapImage = VK_NULL_HANDLE;
        starMapAllocation = VK_NULL_HANDLE;
        starMapMemory = VK_NULL_HANDLE;
    }
    starMapPlaceholder = false;
}

// ---------- Real lunar maps (bindings 30/31/32) ----------

bool SkyRenderer::loadSkyTexture(VulkanApp* app, const char* path, VkFormat format,
                                 const uint32_t fallbackRGBA[4],
                                 const char* debugName, SkyTexture& out) {
    if (!app) return false;
    if (out.view != VK_NULL_HANDLE) return !out.placeholder;

    int width = 0;
    int height = 0;
    int channels = 0;
    stbi_uc* loaded = stbi_load(path, &width, &height, &channels, STBI_rgb_alpha);
    const bool fallback = (loaded == nullptr || width <= 0 || height <= 0);
    stbi_uc fallbackPixels[4] = {
        static_cast<stbi_uc>(fallbackRGBA[0] & 0xFFu),
        static_cast<stbi_uc>(fallbackRGBA[1] & 0xFFu),
        static_cast<stbi_uc>(fallbackRGBA[2] & 0xFFu),
        static_cast<stbi_uc>(fallbackRGBA[3] & 0xFFu)
    };
    stbi_uc* pixels = fallback ? fallbackPixels : loaded;
    if (fallback) {
        std::cerr << "[SkyRenderer] " << path << " not found — using the 1x1 "
                     "fallback for " << debugName << std::endl;
        width = 1;
        height = 1;
    }

    const VkDeviceSize imageSize =
        static_cast<VkDeviceSize>(width) * static_cast<VkDeviceSize>(height) * 4ull;
    Buffer staging = app->createBuffer(imageSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (staging.buffer == VK_NULL_HANDLE || staging.mappedData == nullptr) {
        std::cerr << "[SkyRenderer] " << debugName << " staging allocation failed" << std::endl;
        if (loaded) stbi_image_free(loaded);
        return false;
    }
    std::memcpy(staging.mappedData, pixels, static_cast<size_t>(imageSize));
    if (loaded) stbi_image_free(loaded);

    const uint32_t mipLevels = fallback ? 1u : static_cast<uint32_t>(
        std::floor(std::log2(static_cast<float>(std::max(width, height))))) + 1u;

    VkImageCreateInfo imageInfo{};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = static_cast<uint32_t>(width);
    imageInfo.extent.height = static_cast<uint32_t>(height);
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = mipLevels;
    imageInfo.arrayLayers = 1;
    imageInfo.format = format;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                      VK_IMAGE_USAGE_SAMPLED_BIT;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    app->createImageWithVma(imageInfo, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                            out.image, out.allocation, out.memory, debugName);
    if (out.image == VK_NULL_HANDLE) {
        std::cerr << "[SkyRenderer] " << debugName << " image allocation failed" << std::endl;
        app->destroyBuffer(staging);
        return false;
    }

    app->transitionImageLayout(out.image, format, VK_IMAGE_LAYOUT_UNDEFINED,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, mipLevels);
    app->runSingleTimeCommands([&](VkCommandBuffer cmd) {
        VkBufferImageCopy region{};
        region.bufferOffset = 0;
        region.bufferRowLength = 0;
        region.bufferImageHeight = 0;
        region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        region.imageSubresource.mipLevel = 0;
        region.imageSubresource.baseArrayLayer = 0;
        region.imageSubresource.layerCount = 1;
        region.imageOffset = { 0, 0, 0 };
        region.imageExtent = { static_cast<uint32_t>(width), static_cast<uint32_t>(height), 1 };
        vkCmdCopyBufferToImage(cmd, staging.buffer, out.image,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
        app->recordGenerateMipmaps(cmd, out.image, format, width, height, mipLevels);
    });
    app->destroyBuffer(staging);

    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = out.image;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = format;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = mipLevels;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;
    if (vkCreateImageView(app->getDevice(), &viewInfo, nullptr, &out.view) != VK_SUCCESS) {
        std::cerr << "[SkyRenderer] " << debugName << " image view failed" << std::endl;
        out.view = VK_NULL_HANDLE;
        app->destroyImageWithVma(out.image, out.allocation, out.memory);
        out.image = VK_NULL_HANDLE;
        out.allocation = VK_NULL_HANDLE;
        out.memory = VK_NULL_HANDLE;
        return false;
    }
    app->resources.addImageView(out.view, debugName);

    VkSamplerCreateInfo samplerInfo{};
    samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    samplerInfo.magFilter = VK_FILTER_LINEAR;
    samplerInfo.minFilter = VK_FILTER_LINEAR;
    // Lunar longitude wraps; latitude clamps at the poles.
    samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VkPhysicalDeviceProperties deviceProps{};
    vkGetPhysicalDeviceProperties(app->getPhysicalDevice(), &deviceProps);
    const float maxAniso = deviceProps.limits.maxSamplerAnisotropy;
    samplerInfo.anisotropyEnable = (maxAniso > 1.0f) ? VK_TRUE : VK_FALSE;
    samplerInfo.maxAnisotropy = (maxAniso > 1.0f) ? std::min(16.0f, maxAniso) : 1.0f;
    samplerInfo.unnormalizedCoordinates = VK_FALSE;
    samplerInfo.compareEnable = VK_FALSE;
    samplerInfo.compareOp = VK_COMPARE_OP_ALWAYS;
    samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    samplerInfo.minLod = 0.0f;
    samplerInfo.maxLod = static_cast<float>(mipLevels - 1u);
    out.sampler = app->createSampler(samplerInfo, debugName);

    out.placeholder = fallback;
    if (!fallback) {
        std::cout << "[SkyRenderer] " << debugName << " " << width << "x" << height
                  << " (" << mipLevels << " mips) loaded from " << path << std::endl;
    }
    return !fallback;
}

void SkyRenderer::loadMoonMaps(VulkanApp* app) {
    if (!app) return;
    // Three 2048x1024 RGBA8 maps with full mip chains are ~32 MB of
    // device-local memory. They are load-once: the moon is a tiny disc, but
    // the same maps are sampled by the equirect probe and stay resident for
    // the session. Missing assets fall back to 1x1 neutral pixels and the
    // procedural disc.
    const uint32_t white[4] = {255u, 255u, 255u, 255u};
    const uint32_t flatNormal[4] = {128u, 128u, 255u, 255u};
    const uint32_t neutralSurface[4] = {230u, 255u, 128u, 255u};
    loadSkyTexture(app, "assets/textures/sky/moon/lroc_color_2k.jpg",
                   VK_FORMAT_R8G8B8A8_SRGB, white,
                   "SkyRenderer: moonAlbedo", moonAlbedo);
    loadSkyTexture(app, "assets/textures/sky/moon/moon_normal.png",
                   VK_FORMAT_R8G8B8A8_UNORM, flatNormal,
                   "SkyRenderer: moonNormal", moonNormal);
    loadSkyTexture(app, "assets/textures/sky/moon/moon_surface.png",
                   VK_FORMAT_R8G8B8A8_UNORM, neutralSurface,
                   "SkyRenderer: moonSurface", moonSurface);
}

void SkyRenderer::destroySkyTexture(VulkanApp* app, SkyTexture& texture,
                                    const char* debugName) {
    (void)debugName;
    if (!app) {
        texture.sampler = VK_NULL_HANDLE;
        texture.view = VK_NULL_HANDLE;
        texture.image = VK_NULL_HANDLE;
        texture.allocation = VK_NULL_HANDLE;
        texture.memory = VK_NULL_HANDLE;
        texture.placeholder = true;
        return;
    }
    VkDevice device = app->getDevice();
    if (texture.sampler != VK_NULL_HANDLE) {
        VkSampler s = texture.sampler;
        app->deferDestroyUntilAllPending([device, s, app]() {
            if (app->resources.removeSampler(s)) vkDestroySampler(device, s, nullptr);
        });
        texture.sampler = VK_NULL_HANDLE;
    }
    if (texture.view != VK_NULL_HANDLE) {
        VkImageView v = texture.view;
        app->deferDestroyUntilAllPending([device, v, app]() {
            if (app->resources.removeImageView(v)) vkDestroyImageView(device, v, nullptr);
        });
        texture.view = VK_NULL_HANDLE;
    }
    if (texture.image != VK_NULL_HANDLE) {
        VkImage img = texture.image;
        VmaAllocation alloc = texture.allocation;
        VkDeviceMemory mem = texture.memory;
        app->deferDestroyUntilAllPending([img, alloc, mem, app]() {
            app->destroyImageWithVma(img, alloc, mem);
        });
        texture.image = VK_NULL_HANDLE;
        texture.allocation = VK_NULL_HANDLE;
        texture.memory = VK_NULL_HANDLE;
    }
    texture.placeholder = true;
}

void SkyRenderer::destroyMoonMaps(VulkanApp* app) {
    destroySkyTexture(app, moonAlbedo, "SkyRenderer: moonAlbedo");
    destroySkyTexture(app, moonNormal, "SkyRenderer: moonNormal");
    destroySkyTexture(app, moonSurface, "SkyRenderer: moonSurface");
}

// ---------- Offscreen equirectangular sky rendering ----------

void SkyRenderer::createOffscreenTargets(VulkanApp* app) {
    // Use fixed equirectangular resolution (2:1 aspect for full sphere)
    offscreenWidth = 2048;
    offscreenHeight = 1024;
    VkDevice device = app->getDevice();

    // Helper: create image + memory + view
    auto createImage = [&](VkFormat format, VkImageUsageFlags usage, VkImageAspectFlags aspect,
                           uint32_t w, uint32_t h,
                           VkImage &image, VmaAllocation &allocation, VkDeviceMemory &memory, VkImageView &view) {
        RendererUtils::createImage2DWithVma(device, app, w, h, format, usage, aspect,
                                            "SkyRenderer: equirect image", image, allocation, memory, view);
    };

    // Remove render pass creation - using dynamic rendering
    VkFormat colorFormat = app->getSwapchainImageFormat();

    // --- Load equirect shaders ---
    skyEquirectVertModule = app->getOrCreateShaderModule("shaders/renderer/Fullscreen.vert.spv");
    skyEquirectFragModule = app->getOrCreateShaderModule("shaders/renderer/sky/SkyRendererEquirect.frag.spv");

    // --- Create equirect pipeline (fullscreen triangle, no vertex input, no depth) ---
    {
        std::vector<VkPipelineShaderStageCreateInfo> stages = {
            {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT,   skyEquirectVertModule, "main", nullptr},
            {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, skyEquirectFragModule, "main", nullptr},
        };

        // Push constant for resolution (vec2)
        VkPushConstantRange pushRange{};
        pushRange.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        pushRange.offset = 0;
        pushRange.size = sizeof(float) * 2;

        VkDescriptorSetLayout setLayout = app->getDescriptorSetLayout();
        VkPipelineLayoutCreateInfo layoutInfo{};
        layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        layoutInfo.setLayoutCount = 1;
        layoutInfo.pSetLayouts = &setLayout;
        layoutInfo.pushConstantRangeCount = 1;
        layoutInfo.pPushConstantRanges = &pushRange;

        if (vkCreatePipelineLayout(device, &layoutInfo, nullptr, &skyEquirectPipelineLayout) != VK_SUCCESS)
            throw std::runtime_error("Failed to create sky equirect pipeline layout!");
        app->resources.addPipelineLayout(skyEquirectPipelineLayout, "SkyRenderer: skyEquirectPipelineLayout");

        skyEquirectPipeline = RendererUtils::buildFullscreenPipeline(
            device, app, colorFormat, VK_FORMAT_UNDEFINED, skyEquirectPipelineLayout, stages,
            RendererUtils::FullscreenPipelineOpts{}, "SkyRenderer: skyEquirectPipeline");
    }

    // --- Per-frame color images (no depth, no framebuffers needed for dynamic rendering) ---
    for (uint32_t i = 0; i < SkyRenderer::SKY_FRAMES; ++i) {
        createImage(colorFormat,
                    VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                    VK_IMAGE_ASPECT_COLOR_BIT,
                    offscreenWidth, offscreenHeight,
                    skyColorImages[i], skyColorAllocations[i], skyColorMemories[i], skyColorImageViews[i]);
        skyColorLayouts[i] = VK_IMAGE_LAYOUT_UNDEFINED;
    }

    std::cerr << "[SkyRenderer] Created equirectangular sky targets " << offscreenWidth << "x" << offscreenHeight << std::endl;
}

void SkyRenderer::destroyOffscreenTargets(VulkanApp* app) {
    if (!app) return;
    VkDevice device = app->getDevice();
    for (uint32_t i = 0; i < SkyRenderer::SKY_FRAMES; ++i) {
        if (skyColorImageViews[i] != VK_NULL_HANDLE) {
            if (app->resources.removeImageView(skyColorImageViews[i]))
                vkDestroyImageView(device, skyColorImageViews[i], nullptr);
            skyColorImageViews[i] = VK_NULL_HANDLE;
        }
        app->destroyImageWithVma(skyColorImages[i], skyColorAllocations[i], skyColorMemories[i]);
        skyColorImages[i] = VK_NULL_HANDLE;
        skyColorAllocations[i] = VK_NULL_HANDLE;
        skyColorMemories[i] = VK_NULL_HANDLE;
        skyColorLayouts[i] = VK_IMAGE_LAYOUT_UNDEFINED;
    }
    skyEquirectPipeline = VK_NULL_HANDLE;
    skyEquirectPipelineLayout = VK_NULL_HANDLE;
    skyEquirectVertModule = VK_NULL_HANDLE;
    skyEquirectFragModule = VK_NULL_HANDLE;
}

void SkyRenderer::renderOffscreen(VulkanApp* app, VkCommandBuffer cmd, uint32_t frameIndex,
                                   VkDescriptorSet descriptorSet, Buffer &uniformBuffer,
                                   const UniformObject &ubo) {
    if (frameIndex >= skyColorImages.size() || skyColorImageViews[frameIndex] == VK_NULL_HANDLE)
        return;
    if (skyEquirectPipeline == VK_NULL_HANDLE || skyEquirectPipelineLayout == VK_NULL_HANDLE)
        return;

    // Update UBO so sky reads current lightDir, skyParams, etc.
    UniformObject skyUbo = ubo;
    skyUbo.tessellationEnabled = 0u;
    skyUbo.nearPlane = 0.0f;
    skyUbo.farPlane = 0.0f;
    app->updateUniformBuffer(uniformBuffer, &skyUbo, sizeof(UniformObject));

    // Guard against invalid image handles (pre-existing RADV issue)
    if (skyColorImages[frameIndex] == VK_NULL_HANDLE) return;

    // Transition color image: tracked layout → COLOR_ATTACHMENT_OPTIMAL
    {
        VkAccessFlags2 srcAccess;
        VkPipelineStageFlags2 srcStage;
        if (skyColorLayouts[frameIndex] == VK_IMAGE_LAYOUT_UNDEFINED) {
            srcAccess = 0;
            srcStage = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
        } else {
            srcAccess = VK_ACCESS_2_SHADER_READ_BIT;
            srcStage = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT |
                       VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT |
                       VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        }
        RendererUtils::transitionImageLayout(
            cmd, skyColorImages[frameIndex],
            skyColorLayouts[frameIndex], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            srcAccess, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
            srcStage, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT);
    }

    VkClearValue clear{};
    clear.color = {{0.0f, 0.0f, 0.0f, 1.0f}};

    VkRenderingAttachmentInfo colorAtt{};
    colorAtt.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    colorAtt.imageView = skyColorImageViews[frameIndex];
    colorAtt.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    colorAtt.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    colorAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    colorAtt.clearValue = clear;

    VkRenderingInfo renderingInfo{};
    renderingInfo.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
    renderingInfo.renderArea.offset = {0, 0};
    renderingInfo.renderArea.extent = {offscreenWidth, offscreenHeight};
    renderingInfo.layerCount = 1;
    renderingInfo.colorAttachmentCount = 1;
    renderingInfo.pColorAttachments = &colorAtt;

    vkCmdBeginRendering(cmd, &renderingInfo);

    if (cmdState) cmdState->bindGraphicsPipeline(cmd, skyEquirectPipeline);
    else vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, skyEquirectPipeline);
    if (cmdState) cmdState->bindGraphicsDescriptorSets(cmd, skyEquirectPipelineLayout, 0, 1, &descriptorSet, 0, nullptr);
    else vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, skyEquirectPipelineLayout,
                            0, 1, &descriptorSet, 0, nullptr);

    // Push resolution constant
    float resolution[2] = { static_cast<float>(offscreenWidth), static_cast<float>(offscreenHeight) };
    vkCmdPushConstants(cmd, skyEquirectPipelineLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(resolution), resolution);

    VkViewport viewport{0.0f, 0.0f, (float)offscreenWidth, (float)offscreenHeight, 0.0f, 1.0f};
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    VkRect2D scissor{{0, 0}, {offscreenWidth, offscreenHeight}};
    vkCmdSetScissor(cmd, 0, 1, &scissor);

    // Fullscreen triangle (3 vertices, no vertex buffer)
    vkCmdDraw(cmd, 3, 1, 0, 0);

    vkCmdEndRendering(cmd);

    // Transition color: COLOR_ATTACHMENT_OPTIMAL → SHADER_READ_ONLY_OPTIMAL
    {
        RendererUtils::transitionImageLayout(
            cmd, skyColorImages[frameIndex],
            VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_2_SHADER_READ_BIT,
            VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
            VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT |
            VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT |
            VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT);
    }
    skyColorLayouts[frameIndex] = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
}
