#include "src/render/passes/sky/SkyRenderer.hpp"
#include "src/render/scene/RendererUtils.hpp"

#include "src/core/io/FileReader.hpp"
#include "src/world/weather/AuroraSettings.hpp"
#include "src/world/weather/DustSettings.hpp"
#include "src/world/weather/AtmosphereQualityProfile.hpp"
#include "src/render/gpu/core/PipelineCompileLock.hpp"
#include "src/render/scene/DescriptorWriter.hpp"
#include <glm/gtc/matrix_transform.hpp>

#include <stb/stb_image.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>
#include <iostream>
#include <stdexcept>
#include <string>

#include "src/render/gpu/includes/shader/locations.hpp"
#include "src/render/gpu/includes/shader/vertex_layouts.hpp"

namespace {

// Push constants shared by AuroraAccumulate.comp and AuroraResolve.comp
// (std430 scalar layout: 12 x 4 bytes = 48 bytes).
struct AuroraPushConstants {
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t iterations = 0;
    uint32_t burnIn = 0;
    float twist = 0.0f;
    float time = 0.0f;
    float coverage = 0.0f;
    float glow = 0.0f;
    uint32_t frameLayer = 0;
    uint32_t pad0 = 0;
    uint32_t pad1 = 0;
    uint32_t pad2 = 0;
};
static_assert(sizeof(AuroraPushConstants) == 48,
              "AuroraPushConstants must match the 48-byte compute push block");
static_assert(VulkanApp::MAX_FRAMES_IN_FLIGHT == 3,
              "Aurora shaders expect AURORA_LAYERS = 3");

} // namespace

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
    // GPU IFS aurora density texture (binding 33) + compute pipelines.
    // Created here so SceneRenderer can write binding 33 right after the
    // async init group joins.
    createAuroraResources(app);
    // Phase 9 compact atmospheric LUTs (bindings 49/50) and the terrain fog
    // map fallback (post binding 44). Created with default LUT settings;
    // update() re-bakes/updates in place when AtmosphereSettings change.
    createAtmosphereLutResources(app);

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
        VkPipelineLayout fsLayout = app->createPipelineLayout(
            setLayouts.data(), static_cast<uint32_t>(setLayouts.size()),
            nullptr, 0, 0, "SkyRenderer: fullscreenGradientPipelineLayout");
        if (fsLayout == VK_NULL_HANDLE)
            throw std::runtime_error("Failed to create sky fullscreen pipeline layout!");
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
        VkPipelineLayout fsGridLayout = app->createPipelineLayout(
            setLayouts.data(), static_cast<uint32_t>(setLayouts.size()),
            nullptr, 0, 0, "SkyRenderer: fullscreenGridPipelineLayout");
        if (fsGridLayout == VK_NULL_HANDLE)
            throw std::runtime_error("Failed to create sky fullscreen grid pipeline layout!");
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

    // Explicitly set viewport/scissor because this pipeline relies on dynamic state.
    // Use the active render extent (offline render override or swapchain).
    VkExtent2D extent = app->getRenderExtent();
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
    destroyAtmosphereLutResources(app);
    destroyAuroraResources(app);
    destroyStarMap(app);
    destroyMoonMaps(app);
    skySettings_ = nullptr;
    if (skySphere) {
        skySphere->cleanup();
        skySphere.reset();
    }
}

void SkyRenderer::init(VulkanApp* app, SkySettings &settings, VkDescriptorSet descriptorSet) {
    if (!app) return;
    // Remember the live SkySettings (owned by SceneRenderer) so the per-frame
    // aurora compute pass reads the current aurora block.
    skySettings_ = &settings;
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
        skySphere->setClimateRenderSettings(pendingClimateRender);
        if (pendingDust) skySphere->setDustSettings(pendingDust);
        if (pendingPrecipitation || pendingLightning)
            skySphere->setWeatherEffects(pendingPrecipitation, pendingLightning);
        skySphere->setSurfaceWaterParams(pendingSurfaceWaterGrid,
                                         pendingSurfaceWaterLayout,
                                         pendingSurfaceWaterVisual,
                                         pendingSurfaceWaterWeather);
        skySphere->setAtmosphereFogMap(fogMap_.valid() ? &fogMap_ : nullptr);
        skySphere->setCloudTime(pendingCloudTime);
        skySphere->setCloudWindDrift(pendingCloudWindDrift);
        skySphere->setDustWindDrift(pendingDustWindDrift);
        if (hasPendingCloudsEnabled) skySphere->setCloudsEnabled(pendingCloudsEnabled);
        if (hasPendingMoonRuntime) skySphere->setMoonRuntime(pendingMoonRuntime);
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

void SkyRenderer::setAtmosphereFogMap(const AtmosphereFogMap& map) {
    fogMap_ = map;
    fogMapDirty_ = true;
    if (skySphere)
        skySphere->setAtmosphereFogMap(fogMap_.valid() ? &fogMap_ : nullptr);
}

void SkyRenderer::setSnowSettings(weather::SnowSettings* snow) {
    pendingSnow = snow;
    if (skySphere) skySphere->setSnowSettings(snow);
}

void SkyRenderer::setClimateRenderSettings(
    const ClimateRenderSettings& settings) {
    pendingClimateRender = settings;
    if (skySphere) skySphere->setClimateRenderSettings(settings);
}

void SkyRenderer::setDustSettings(weather::DustSettings* dust) {
    pendingDust = dust;
    if (skySphere) skySphere->setDustSettings(dust);
}

void SkyRenderer::setDustWindDrift(const glm::vec2& drift) {
    pendingDustWindDrift = drift;
    if (skySphere) skySphere->setDustWindDrift(drift);
}

void SkyRenderer::setWeatherEffects(const weather::PrecipitationSettings* precip,
                                    const weather::LightningRuntime* lightning) {
    pendingPrecipitation = precip;
    pendingLightning = lightning;
    if (skySphere) skySphere->setWeatherEffects(precip, lightning);
}

void SkyRenderer::setSurfaceWaterParams(const glm::vec4& grid,
                                        const glm::vec4& layout,
                                        const glm::vec4& visual,
                                        const glm::vec4& weather) {
    pendingSurfaceWaterGrid = grid;
    pendingSurfaceWaterLayout = layout;
    pendingSurfaceWaterVisual = visual;
    pendingSurfaceWaterWeather = weather;
    if (skySphere)
        skySphere->setSurfaceWaterParams(grid, layout, visual, weather);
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
    if (app && transmittanceLut_.view != VK_NULL_HANDLE && skyLut_.view != VK_NULL_HANDLE) {
        const AtmosphereSettings fallbackSettings{};
        const AtmosphereSettings& active =
            pendingAtmosphere ? *pendingAtmosphere : fallbackSettings;
        const uint64_t sig = atmosphereLutSignature(active);
        if (!lutBaked_ || sig != lutSignature_) {
            atmosphereLut_.bake(active, active.quality);
            uploadAtmosphereLutTextures(app);
            lutSignature_ = sig;
            lutBaked_ = true;
            std::cout << "[Atmosphere] LUT baked quality="
                      << AtmosphereQualityProfile::name(active.quality)
                      << " effective=" << atmosphereLut_.effectiveSkyWidth()
                      << "x" << atmosphereLut_.effectiveSkyHeight() << "x"
                      << atmosphereLut_.effectiveSkyDepth()
                      << " steps=" << atmosphereLut_.integrationSteps()
                      << " memory=" << atmosphereLut_.memoryBytes() << " B"
                      << std::endl;
        }
        if (fogMapDirty_) {
            uploadFogMapTexture(app);
            fogMapDirty_ = false;
            if (skySphere)
                skySphere->setAtmosphereFogMap(fogMap_.valid() ? &fogMap_ : nullptr);
            if (fogMap_.valid()) {
                std::cout << "[Atmosphere] terrain fog map "
                          << fogMap_.width() << "x" << fogMap_.height()
                          << " origin=(" << fogMap_.originX() << ","
                          << fogMap_.originZ() << ") size=(" << fogMap_.sizeX()
                          << "," << fogMap_.sizeZ() << ") memory="
                          << fogMap_.memoryBytes() << " B" << std::endl;
            }
        }
    }
    if (skySphere) skySphere->update(app);
}

void SkyRenderer::setMoonRuntime(const weather::MoonRuntime& runtime) {
    pendingMoonRuntime = runtime;
    hasPendingMoonRuntime = true;
    if (skySphere) skySphere->setMoonRuntime(runtime);
}

Buffer SkyRenderer::getSkyUniformBuffer() const {
    if (skySphere) return skySphere->getBuffer();
    return {};
}

Buffer SkyRenderer::getSkyUniformBufferForFrame(uint32_t frame) const {
    if (skySphere) return skySphere->getBufferForFrame(frame);
    return {};
}

void SkyRenderer::writeSkyDescriptorSetForFrame(VulkanApp* app,
                                                VkDescriptorSet descriptorSet,
                                                uint32_t frame) {
    if (skySphere)
        skySphere->writeDescriptorSetForFrame(app, descriptorSet, frame);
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

// ---------- GPU IFS aurora density (binding 33) ----------

void SkyRenderer::createAuroraResources(VulkanApp* app) {
    if (!app || auroraView != VK_NULL_HANDLE) return;
    const VkDevice device = app->getDevice();

    // RGBA32F 2D array, 256x256, one layer per frame in flight. The same view
    // serves as the sampled texture (binding 33) and as the resolve pass
    // storage image; the image stays in GENERAL layout for the whole session.
    VkImageCreateInfo imageInfo{};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = kAuroraWidth;
    imageInfo.extent.height = kAuroraHeight;
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = kAuroraLayers;
    imageInfo.format = VK_FORMAT_R32G32B32A32_SFLOAT;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                      VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    app->createImageWithVma(imageInfo, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                            auroraImage, auroraAllocation, auroraMemory,
                            "SkyRenderer: auroraImage");
    if (auroraImage == VK_NULL_HANDLE)
        throw std::runtime_error("SkyRenderer: aurora image allocation failed");

    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = auroraImage;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
    viewInfo.format = VK_FORMAT_R32G32B32A32_SFLOAT;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = kAuroraLayers;
    if (vkCreateImageView(device, &viewInfo, nullptr, &auroraView) != VK_SUCCESS) {
        auroraView = VK_NULL_HANDLE;
        app->destroyImageWithVma(auroraImage, auroraAllocation, auroraMemory);
        auroraImage = VK_NULL_HANDLE;
        auroraAllocation = VK_NULL_HANDLE;
        auroraMemory = VK_NULL_HANDLE;
        throw std::runtime_error("SkyRenderer: aurora image view creation failed");
    }
    app->resources.addImageView(auroraView, "SkyRenderer: auroraView");

    // One-time initialization: transition every layer UNDEFINED -> GENERAL,
    // clear to transparent black, then publish the clear to the compute
    // resolve writes and the fragment sky samples. The image never leaves
    // GENERAL afterwards: the storage image descriptor and the binding-33
    // sampled descriptor both pin GENERAL, and the resolve pass rewrites the
    // current frame's layer in place each frame (no per-frame layout barrier).
    app->runSingleTimeCommands([&](VkCommandBuffer cmd) {
        VkImageMemoryBarrier2 toGeneral{};
        toGeneral.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
        toGeneral.srcStageMask = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
        toGeneral.srcAccessMask = 0;
        // TRANSFER is in the destination scope so the clear below is ordered
        // after the layout transition.
        toGeneral.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT |
                                 VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT |
                                 VK_PIPELINE_STAGE_2_TRANSFER_BIT;
        toGeneral.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT |
                                  VK_ACCESS_2_SHADER_WRITE_BIT |
                                  VK_ACCESS_2_TRANSFER_WRITE_BIT;
        toGeneral.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        toGeneral.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        toGeneral.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toGeneral.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toGeneral.image = auroraImage;
        toGeneral.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, kAuroraLayers };
        VkDependencyInfo toGeneralDep{};
        toGeneralDep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        toGeneralDep.imageMemoryBarrierCount = 1;
        toGeneralDep.pImageMemoryBarriers = &toGeneral;
        vkCmdPipelineBarrier2(cmd, &toGeneralDep);

        VkClearColorValue clearValue{};
        clearValue.float32[0] = 0.0f;
        clearValue.float32[1] = 0.0f;
        clearValue.float32[2] = 0.0f;
        clearValue.float32[3] = 0.0f;
        VkImageSubresourceRange clearRange{};
        clearRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        clearRange.baseMipLevel = 0;
        clearRange.levelCount = 1;
        clearRange.baseArrayLayer = 0;
        clearRange.layerCount = kAuroraLayers;
        vkCmdClearColorImage(cmd, auroraImage, VK_IMAGE_LAYOUT_GENERAL,
                             &clearValue, 1, &clearRange);

        // Why: make the cleared layers visible to both the compute resolve
        // (storage writes) and the fragment sky shaders (sampled reads).
        VkImageMemoryBarrier2 cleared{};
        cleared.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
        cleared.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
        cleared.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        cleared.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT |
                               VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        cleared.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT |
                                VK_ACCESS_2_SHADER_WRITE_BIT;
        cleared.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
        cleared.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        cleared.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        cleared.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        cleared.image = auroraImage;
        cleared.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, kAuroraLayers };
        VkDependencyInfo clearedDep{};
        clearedDep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        clearedDep.imageMemoryBarrierCount = 1;
        clearedDep.pImageMemoryBarriers = &cleared;
        vkCmdPipelineBarrier2(cmd, &clearedDep);
    });

    auroraSampler = app->createSamplerLinearClamp("SkyRenderer: auroraSampler");

    // 8-byte bins {density, address}, one per 256x256 texel. TRANSFER_DST is
    // required for the per-frame vkCmdFillBuffer reset before accumulation.
    auroraBins = app->createBuffer(
        kAuroraBinsBytes,
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (auroraBins.buffer == VK_NULL_HANDLE)
        throw std::runtime_error("SkyRenderer: aurora bins buffer creation failed");

    // Compute descriptor set layout: binding 0 bins SSBO, binding 1 storage
    // image (the 3-layer aurora view, GENERAL layout).
    VkDescriptorSetLayoutBinding bindings[2]{};
    bindings[0].binding = 0;
    bindings[0].descriptorCount = 1;
    bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    bindings[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    bindings[1].binding = 1;
    bindings[1].descriptorCount = 1;
    bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    bindings[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    (void)device;
    auroraDescriptorSetLayout = app->createDescriptorSetLayout(
        bindings, 2, 0, nullptr, "SkyRenderer: auroraDescriptorSetLayout");
    if (auroraDescriptorSetLayout == VK_NULL_HANDLE)
        throw std::runtime_error("SkyRenderer: failed to create aurora descriptor set layout");

    VkPushConstantRange pcr{};
    pcr.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    pcr.offset = 0;
    pcr.size = sizeof(AuroraPushConstants);
    auroraPipelineLayout = app->createPipelineLayout(
        &auroraDescriptorSetLayout, 1, &pcr, 1, 0,
        "SkyRenderer: auroraPipelineLayout");
    if (auroraPipelineLayout == VK_NULL_HANDLE)
        throw std::runtime_error("SkyRenderer: failed to create aurora pipeline layout");

    auto createPipeline = [&](const char* path, const char* name, VkPipeline& outPipeline) {
        VkShaderModule module = app->getOrCreateShaderModule(path);
        if (module == VK_NULL_HANDLE)
            throw std::runtime_error(std::string("SkyRenderer: failed to load shader ") + path);
        VkPipelineShaderStageCreateInfo stage{};
        stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        stage.module = module;
        stage.pName = "main";
        outPipeline = app->createComputePipeline(
            stage, auroraPipelineLayout, 0, name);
        if (outPipeline == VK_NULL_HANDLE)
            throw std::runtime_error(std::string("SkyRenderer: failed to create ") + name);
    };
    createPipeline("shaders/computation/weather/AuroraAccumulate.comp.spv",
                   "SkyRenderer: auroraAccumulatePipeline", auroraAccumulatePipeline);
    createPipeline("shaders/computation/weather/AuroraResolve.comp.spv",
                   "SkyRenderer: auroraResolvePipeline", auroraResolvePipeline);

    // Descriptor pool + single static set (bins SSBO + storage image view).
    VkDescriptorPoolSize poolSizes[2]{};
    poolSizes[0].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    poolSizes[0].descriptorCount = 1;
    poolSizes[1].type = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    poolSizes[1].descriptorCount = 1;
    VkDescriptorPoolCreateInfo dpi{};
    dpi.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    dpi.poolSizeCount = 2;
    dpi.pPoolSizes = poolSizes;
    dpi.maxSets = 1;
    if (vkCreateDescriptorPool(device, &dpi, nullptr, &auroraDescriptorPool) != VK_SUCCESS)
        throw std::runtime_error("SkyRenderer: failed to create aurora descriptor pool");
    app->resources.addDescriptorPool(auroraDescriptorPool, "SkyRenderer: auroraDescriptorPool");

    VkDescriptorSetAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    ai.descriptorPool = auroraDescriptorPool;
    ai.descriptorSetCount = 1;
    ai.pSetLayouts = &auroraDescriptorSetLayout;
    if (app->allocateDescriptorSetsThreadSafe(&ai, &auroraDescriptorSet) != VK_SUCCESS)
        throw std::runtime_error("SkyRenderer: failed to allocate aurora descriptor set");
    app->resources.addDescriptorSet(auroraDescriptorSet, "SkyRenderer: auroraDescriptorSet");

    DescriptorWriter(device)
        .writeBuffer(auroraDescriptorSet, 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                     auroraBins.buffer, 0, VK_WHOLE_SIZE)
        .writeImage(auroraDescriptorSet, 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,
                    VK_NULL_HANDLE, auroraView, VK_IMAGE_LAYOUT_GENERAL)
        .flush();
}

void SkyRenderer::destroyAuroraResources(VulkanApp* app) {
    // Pipelines, layouts, pools and descriptor sets are registered with the
    // VulkanResourceManager; drop the local handles so they are never used
    // after cleanup and let the manager destroy them at device teardown.
    auroraAccumulatePipeline = VK_NULL_HANDLE;
    auroraResolvePipeline = VK_NULL_HANDLE;
    auroraPipelineLayout = VK_NULL_HANDLE;
    auroraDescriptorSet = VK_NULL_HANDLE;
    auroraDescriptorPool = VK_NULL_HANDLE;
    auroraDescriptorSetLayout = VK_NULL_HANDLE;

    if (!app) {
        auroraSampler = VK_NULL_HANDLE;
        auroraView = VK_NULL_HANDLE;
        auroraImage = VK_NULL_HANDLE;
        auroraAllocation = VK_NULL_HANDLE;
        auroraMemory = VK_NULL_HANDLE;
        auroraBins = {};
        return;
    }
    VkDevice device = app->getDevice();
    if (auroraSampler != VK_NULL_HANDLE) {
        VkSampler s = auroraSampler;
        app->deferDestroyUntilAllPending([device, s, app]() {
            if (app->resources.removeSampler(s)) vkDestroySampler(device, s, nullptr);
        });
        auroraSampler = VK_NULL_HANDLE;
    }
    if (auroraView != VK_NULL_HANDLE) {
        VkImageView v = auroraView;
        app->deferDestroyUntilAllPending([device, v, app]() {
            if (app->resources.removeImageView(v)) vkDestroyImageView(device, v, nullptr);
        });
        auroraView = VK_NULL_HANDLE;
    }
    if (auroraImage != VK_NULL_HANDLE) {
        VkImage img = auroraImage;
        VmaAllocation alloc = auroraAllocation;
        VkDeviceMemory mem = auroraMemory;
        app->deferDestroyUntilAllPending([img, alloc, mem, app]() {
            app->destroyImageWithVma(img, alloc, mem);
        });
        auroraImage = VK_NULL_HANDLE;
        auroraAllocation = VK_NULL_HANDLE;
        auroraMemory = VK_NULL_HANDLE;
    }
    if (auroraBins.buffer != VK_NULL_HANDLE)
        app->destroyBuffer(auroraBins);
    auroraBins = {};
}

// ---------- Phase 9 atmosphere LUT / fog-map resources (bindings 49/50, post 44) ----------

uint64_t SkyRenderer::atmosphereLutSignature(const AtmosphereSettings& s) const {
    uint64_t h = 1469598103934665603ull;
    auto mix = [&](float v) {
        uint32_t bits = 0;
        std::memcpy(&bits, &v, sizeof(bits));
        h ^= static_cast<uint64_t>(bits);
        h *= 1099511628211ull;
    };
    mix(static_cast<float>(static_cast<int>(s.model)));
    mix(static_cast<float>(static_cast<int>(s.quality)));
    mix(s.absorption);
    mix(s.multiScattering);
    mix(s.skyExposure);
    mix(s.scatteringScale);
    mix(s.rayleigh.x); mix(s.rayleigh.y); mix(s.rayleigh.z);
    mix(s.mie.x); mix(s.mie.y); mix(s.mie.z);
    mix(s.mieAnisotropy);
    mix(s.atmosphereHeight);
    mix(static_cast<float>(static_cast<int>(s.scaleMode)));
    mix(s.planetRadiusKm);
    mix(s.atmosphereThicknessKm);
    mix(s.aerosolDensity);
    mix(s.visibilityKm);
    mix(s.cloudAtmosphereAttenuation);
    return h;
}

void SkyRenderer::createAtmosphereLutResources(VulkanApp* app) {
    if (!app || transmittanceLut_.view != VK_NULL_HANDLE ||
        skyLut_.view != VK_NULL_HANDLE || fogMapTexture_.view != VK_NULL_HANDLE)
        return;

    auto createTexture = [&](AtmosphereLutTexture& tex, uint32_t width,
                             uint32_t height, uint32_t depth, bool is3D,
                             bool wrapU, const char* name) {
        VkImageCreateInfo imageInfo{};
        imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        imageInfo.imageType = is3D ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D;
        imageInfo.extent = { width, height, depth };
        imageInfo.mipLevels = 1;
        imageInfo.arrayLayers = 1;
        imageInfo.format = VK_FORMAT_R32G32B32A32_SFLOAT;
        imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
        imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        imageInfo.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                          VK_IMAGE_USAGE_SAMPLED_BIT;
        imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
        imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        app->createImageWithVma(imageInfo, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                                tex.image, tex.allocation, tex.memory, name);
        if (tex.image == VK_NULL_HANDLE)
            throw std::runtime_error(std::string("SkyRenderer: failed to allocate ") + name + " image");

        VkImageViewCreateInfo viewInfo{};
        viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        viewInfo.image = tex.image;
        viewInfo.viewType = is3D ? VK_IMAGE_VIEW_TYPE_3D : VK_IMAGE_VIEW_TYPE_2D;
        viewInfo.format = VK_FORMAT_R32G32B32A32_SFLOAT;
        viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        viewInfo.subresourceRange.baseMipLevel = 0;
        viewInfo.subresourceRange.levelCount = 1;
        viewInfo.subresourceRange.baseArrayLayer = 0;
        viewInfo.subresourceRange.layerCount = 1;
        if (vkCreateImageView(app->getDevice(), &viewInfo, nullptr, &tex.view) != VK_SUCCESS) {
            tex.view = VK_NULL_HANDLE;
            app->destroyImageWithVma(tex.image, tex.allocation, tex.memory);
            tex.image = VK_NULL_HANDLE;
            tex.allocation = VK_NULL_HANDLE;
            tex.memory = VK_NULL_HANDLE;
            throw std::runtime_error(std::string("SkyRenderer: failed to create ") + name + " image view");
        }
        app->resources.addImageView(tex.view, name);

        VkSamplerCreateInfo samplerInfo{};
        samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        samplerInfo.magFilter = VK_FILTER_LINEAR;
        samplerInfo.minFilter = VK_FILTER_LINEAR;
        samplerInfo.addressModeU = wrapU ? VK_SAMPLER_ADDRESS_MODE_REPEAT
                                         : VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        samplerInfo.anisotropyEnable = VK_FALSE;
        samplerInfo.maxAnisotropy = 1.0f;
        samplerInfo.unnormalizedCoordinates = VK_FALSE;
        samplerInfo.compareEnable = VK_FALSE;
        samplerInfo.compareOp = VK_COMPARE_OP_ALWAYS;
        samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        samplerInfo.minLod = 0.0f;
        samplerInfo.maxLod = 0.0f;
        tex.sampler = app->createSampler(samplerInfo, name);
        if (tex.sampler == VK_NULL_HANDLE)
            throw std::runtime_error(std::string("SkyRenderer: failed to create ") + name + " sampler");
    };

    createTexture(transmittanceLut_, AtmosphereLut::kTransmittanceStorageWidth,
                  AtmosphereLut::kTransmittanceStorageHeight, 1, false, false,
                  "SkyRenderer: atmosphereTransmittanceLut");
    createTexture(skyLut_, AtmosphereLut::kSkyStorageWidth,
                  AtmosphereLut::kSkyStorageHeight, AtmosphereLut::kSkyStorageDepth,
                  true, true, "SkyRenderer: atmosphereSkyLut");
    createTexture(fogMapTexture_, AtmosphereFogMap::kDefaultResolution,
                  AtmosphereFogMap::kDefaultResolution, 1, false, false,
                  "SkyRenderer: atmosphereFogMap");

    // Initial default bake (Medium tier). update() re-bakes when the live
    // AtmosphereSettings differ; the images/views never need recreation.
    AtmosphereSettings defaults{};
    atmosphereLut_.bake(defaults, defaults.quality);
    uploadAtmosphereLutTextures(app);
    lutSignature_ = atmosphereLutSignature(defaults);
    lutBaked_ = true;
    fogMapDirty_ = true;
    uploadFogMapTexture(app);
    fogMapDirty_ = false;
}

void SkyRenderer::uploadAtmosphereLutTextures(VulkanApp* app) {
    if (!app || !atmosphereLut_.valid()) return;
    auto upload = [&](AtmosphereLutTexture& tex, const std::vector<float>& rgba,
                      uint32_t width, uint32_t height, uint32_t depth,
                      const char* name) {
        if (tex.image == VK_NULL_HANDLE) return;
        const size_t floats = static_cast<size_t>(width) * static_cast<size_t>(height) *
                              static_cast<size_t>(depth) * 4u;
        if (rgba.size() < floats) return;
        const VkDeviceSize bytes = static_cast<VkDeviceSize>(floats) * sizeof(float);
        Buffer staging = app->createBuffer(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        if (staging.buffer == VK_NULL_HANDLE || staging.mappedData == nullptr) {
            std::cerr << "[SkyRenderer] " << name << " staging allocation failed" << std::endl;
            return;
        }
        std::memcpy(staging.mappedData, rgba.data(), static_cast<size_t>(bytes));
        const VkImageLayout oldLayout = tex.uploaded
            ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
            : VK_IMAGE_LAYOUT_UNDEFINED;
        // Why: the LUT is rewritten in place only when settings change; the
        // one-shot command buffer orders the transfer write before fragment
        // sampling without adding a per-frame barrier or command buffer.
        app->runSingleTimeCommands([&](VkCommandBuffer cmd) {
            VkImageMemoryBarrier2 toTransfer{};
            toTransfer.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
            toTransfer.srcStageMask = tex.uploaded
                ? VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT
                : VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
            toTransfer.srcAccessMask = tex.uploaded
                ? VK_ACCESS_2_SHADER_READ_BIT : 0;
            toTransfer.dstStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
            toTransfer.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
            toTransfer.oldLayout = oldLayout;
            toTransfer.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            toTransfer.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            toTransfer.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            toTransfer.image = tex.image;
            toTransfer.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
            VkDependencyInfo toTransferDep{};
            toTransferDep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
            toTransferDep.imageMemoryBarrierCount = 1;
            toTransferDep.pImageMemoryBarriers = &toTransfer;
            vkCmdPipelineBarrier2(cmd, &toTransferDep);

            VkBufferImageCopy region{};
            region.bufferOffset = 0;
            region.bufferRowLength = 0;
            region.bufferImageHeight = 0;
            region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            region.imageSubresource.mipLevel = 0;
            region.imageSubresource.baseArrayLayer = 0;
            region.imageSubresource.layerCount = 1;
            region.imageOffset = { 0, 0, 0 };
            region.imageExtent = { width, height, depth };
            vkCmdCopyBufferToImage(cmd, staging.buffer, tex.image,
                                   VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                   1, &region);

            VkImageMemoryBarrier2 toSample{};
            toSample.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
            toSample.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
            toSample.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
            toSample.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
            toSample.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT;
            toSample.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            toSample.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            toSample.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            toSample.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            toSample.image = tex.image;
            toSample.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
            VkDependencyInfo toSampleDep{};
            toSampleDep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
            toSampleDep.imageMemoryBarrierCount = 1;
            toSampleDep.pImageMemoryBarriers = &toSample;
            vkCmdPipelineBarrier2(cmd, &toSampleDep);
        });
        app->destroyBuffer(staging);
        tex.uploaded = true;
    };

    upload(transmittanceLut_, atmosphereLut_.transmittanceRGBA(),
           AtmosphereLut::kTransmittanceStorageWidth,
           AtmosphereLut::kTransmittanceStorageHeight, 1,
           "SkyRenderer: atmosphereTransmittanceLut");
    upload(skyLut_, atmosphereLut_.skyRGBA(),
           AtmosphereLut::kSkyStorageWidth, AtmosphereLut::kSkyStorageHeight,
           AtmosphereLut::kSkyStorageDepth, "SkyRenderer: atmosphereSkyLut");
}

void SkyRenderer::uploadFogMapTexture(VulkanApp* app) {
    if (!app || fogMapTexture_.image == VK_NULL_HANDLE) return;
    const int w = AtmosphereFogMap::kDefaultResolution;
    const int h = AtmosphereFogMap::kDefaultResolution;
    std::vector<float> data(static_cast<size_t>(w) * static_cast<size_t>(h) * 4u, 0.0f);
    if (fogMap_.valid()) {
        if (fogMap_.width() == w && fogMap_.height() == h &&
            fogMap_.rgba().size() == data.size()) {
            data = fogMap_.rgba();
        } else {
            for (int y = 0; y < h; ++y) {
                const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(h);
                const float wz = fogMap_.originZ() + v * fogMap_.sizeZ();
                for (int x = 0; x < w; ++x) {
                    const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(w);
                    const float wx = fogMap_.originX() + u * fogMap_.sizeX();
                    const glm::vec4 c = fogMap_.sample(wx, wz);
                    const size_t idx = (static_cast<size_t>(y) * static_cast<size_t>(w) +
                                        static_cast<size_t>(x)) * 4u;
                    data[idx] = c.x; data[idx + 1] = c.y;
                    data[idx + 2] = c.z; data[idx + 3] = c.w;
                }
            }
        }
    }
    const VkDeviceSize bytes = static_cast<VkDeviceSize>(data.size()) * sizeof(float);
    Buffer staging = app->createBuffer(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (staging.buffer == VK_NULL_HANDLE || staging.mappedData == nullptr) return;
    std::memcpy(staging.mappedData, data.data(), static_cast<size_t>(bytes));
    const VkImageLayout oldLayout = fogMapTexture_.uploaded
        ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
        : VK_IMAGE_LAYOUT_UNDEFINED;
    app->runSingleTimeCommands([&](VkCommandBuffer cmd) {
        VkImageMemoryBarrier2 toTransfer{};
        toTransfer.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
        toTransfer.srcStageMask = fogMapTexture_.uploaded
            ? VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT
            : VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
        toTransfer.srcAccessMask = fogMapTexture_.uploaded
            ? VK_ACCESS_2_SHADER_READ_BIT : 0;
        toTransfer.dstStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
        toTransfer.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        toTransfer.oldLayout = oldLayout;
        toTransfer.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        toTransfer.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toTransfer.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toTransfer.image = fogMapTexture_.image;
        toTransfer.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        VkDependencyInfo dep{};
        dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        dep.imageMemoryBarrierCount = 1;
        dep.pImageMemoryBarriers = &toTransfer;
        vkCmdPipelineBarrier2(cmd, &dep);

        VkBufferImageCopy region{};
        region.bufferOffset = 0;
        region.bufferRowLength = 0;
        region.bufferImageHeight = 0;
        region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        region.imageSubresource.mipLevel = 0;
        region.imageSubresource.baseArrayLayer = 0;
        region.imageSubresource.layerCount = 1;
        region.imageOffset = { 0, 0, 0 };
        region.imageExtent = { static_cast<uint32_t>(w), static_cast<uint32_t>(h), 1 };
        vkCmdCopyBufferToImage(cmd, staging.buffer, fogMapTexture_.image,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

        VkImageMemoryBarrier2 toSample{};
        toSample.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
        toSample.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
        toSample.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        toSample.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        toSample.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT;
        toSample.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        toSample.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        toSample.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toSample.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toSample.image = fogMapTexture_.image;
        toSample.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        VkDependencyInfo dep2{};
        dep2.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        dep2.imageMemoryBarrierCount = 1;
        dep2.pImageMemoryBarriers = &toSample;
        vkCmdPipelineBarrier2(cmd, &dep2);
    });
    app->destroyBuffer(staging);
    fogMapTexture_.uploaded = true;
}

void SkyRenderer::destroyAtmosphereLutResources(VulkanApp* app) {
    auto destroy = [&](AtmosphereLutTexture& tex) {
        if (!app) {
            tex.sampler = VK_NULL_HANDLE;
            tex.view = VK_NULL_HANDLE;
            tex.image = VK_NULL_HANDLE;
            tex.allocation = VK_NULL_HANDLE;
            tex.memory = VK_NULL_HANDLE;
            tex.uploaded = false;
            return;
        }
        VkDevice device = app->getDevice();
        if (tex.sampler != VK_NULL_HANDLE) {
            VkSampler s = tex.sampler;
            app->deferDestroyUntilAllPending([device, s, app]() {
                if (app->resources.removeSampler(s)) vkDestroySampler(device, s, nullptr);
            });
            tex.sampler = VK_NULL_HANDLE;
        }
        if (tex.view != VK_NULL_HANDLE) {
            VkImageView v = tex.view;
            app->deferDestroyUntilAllPending([device, v, app]() {
                if (app->resources.removeImageView(v)) vkDestroyImageView(device, v, nullptr);
            });
            tex.view = VK_NULL_HANDLE;
        }
        if (tex.image != VK_NULL_HANDLE) {
            VkImage img = tex.image;
            VmaAllocation alloc = tex.allocation;
            VkDeviceMemory mem = tex.memory;
            app->deferDestroyUntilAllPending([img, alloc, mem, app]() {
                app->destroyImageWithVma(img, alloc, mem);
            });
            tex.image = VK_NULL_HANDLE;
            tex.allocation = VK_NULL_HANDLE;
            tex.memory = VK_NULL_HANDLE;
        }
        tex.uploaded = false;
    };
    destroy(transmittanceLut_);
    destroy(skyLut_);
    destroy(fogMapTexture_);
    fogMap_.clear();
    fogMapDirty_ = false;
    lutBaked_ = false;
    lutSignature_ = 0;
}

void SkyRenderer::recordAuroraCompute(VulkanApp* app, VkCommandBuffer cmd, uint32_t frameIndex) {
    if (!app || cmd == VK_NULL_HANDLE || !skySettings_) return;
    if (auroraAccumulatePipeline == VK_NULL_HANDLE || auroraResolvePipeline == VK_NULL_HANDLE ||
        auroraPipelineLayout == VK_NULL_HANDLE || auroraDescriptorSet == VK_NULL_HANDLE ||
        auroraBins.buffer == VK_NULL_HANDLE)
        return;
    const AuroraSettings& a = skySettings_->aurora;
    // Only the IFS pattern accumulates the texture array; types 1..4 are
    // evaluated procedurally in shaders/includes/weather/Aurora.glsl.
    if (!a.enabled || a.intensity <= 0.0f || a.type != AuroraType::Ifs) return;

    const uint32_t iterations = static_cast<uint32_t>(
        std::clamp(a.iterations, 8, static_cast<int>(kAuroraMaxIterations)));
    const uint32_t burnIn = std::max(1u, iterations / 4u);
    AuroraPushConstants pc{};
    pc.width = kAuroraWidth;
    pc.height = kAuroraHeight;
    pc.iterations = iterations;
    pc.burnIn = burnIn;
    pc.twist = std::clamp(a.twist, 0.0f, 4.0f);
    pc.time = pendingCloudTime * std::max(a.speed, 0.0f);
    pc.coverage = std::clamp(a.coverage, 0.0f, 1.0f);
    pc.glow = std::clamp(a.glow, 0.0f, 1.0f);
    pc.frameLayer = frameIndex % kAuroraLayers;
    static_assert(sizeof(pc) == 48, "Aurora push constants must be 48 bytes");

    // Reset the bins SSBO before accumulation. The fill runs in the transfer
    // stage; the barrier below makes the zeroed bins visible to the accumulate
    // compute shader's storage reads/writes.
    vkCmdFillBuffer(cmd, auroraBins.buffer, 0, kAuroraBinsBytes, 0u);
    {
        VkMemoryBarrier2 fillBarrier{};
        fillBarrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
        fillBarrier.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
        fillBarrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        fillBarrier.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        fillBarrier.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT |
                                    VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        VkDependencyInfo dep{};
        dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        dep.memoryBarrierCount = 1;
        dep.pMemoryBarriers = &fillBarrier;
        vkCmdPipelineBarrier2(cmd, &dep);
    }

    // Accumulate: 4 chaos-game sample chains per bin (64 threads per group).
    const uint32_t accumThreads = kAuroraWidth * kAuroraHeight * kAuroraChainsPerBin;
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, auroraAccumulatePipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, auroraPipelineLayout,
                            0, 1, &auroraDescriptorSet, 0, nullptr);
    vkCmdPushConstants(cmd, auroraPipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT,
                       0, sizeof(pc), &pc);
    vkCmdDispatch(cmd, (accumThreads + 63u) / 64u, 1, 1);

    // Why: the resolve pass reads the bins the accumulate pass just wrote
    // (compute -> compute storage-buffer dependency).
    {
        VkMemoryBarrier2 accumBarrier{};
        accumBarrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
        accumBarrier.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        accumBarrier.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        accumBarrier.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        accumBarrier.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
        VkDependencyInfo dep{};
        dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        dep.memoryBarrierCount = 1;
        dep.pMemoryBarriers = &accumBarrier;
        vkCmdPipelineBarrier2(cmd, &dep);
    }

    // Resolve: 16x16 thread groups, 3x3 density smoothing + 5x5 glow resolve
    // into the current frame's layer of the RGBA32F storage image.
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, auroraResolvePipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, auroraPipelineLayout,
                            0, 1, &auroraDescriptorSet, 0, nullptr);
    vkCmdPushConstants(cmd, auroraPipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT,
                       0, sizeof(pc), &pc);
    vkCmdDispatch(cmd, (kAuroraWidth + 15u) / 16u, (kAuroraHeight + 15u) / 16u, 1);

    // Why: publish the resolve's storage-image writes to the fragment sky
    // shaders (equirect probe + on-screen sky) that sample binding 33 after
    // this command buffer's timeline signal. The image stays in GENERAL, so
    // no layout transition is needed.
    {
        VkMemoryBarrier2 imageBarrier{};
        imageBarrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
        imageBarrier.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        imageBarrier.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        imageBarrier.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        imageBarrier.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT |
                                     VK_ACCESS_2_SHADER_READ_BIT;
        VkDependencyInfo dep{};
        dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        dep.memoryBarrierCount = 1;
        dep.pMemoryBarriers = &imageBarrier;
        vkCmdPipelineBarrier2(cmd, &dep);
    }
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
        (void)device;
        skyEquirectPipelineLayout = app->createPipelineLayout(
            &setLayout, 1, &pushRange, 1, 0,
            "SkyRenderer: skyEquirectPipelineLayout");
        if (skyEquirectPipelineLayout == VK_NULL_HANDLE)
            throw std::runtime_error("Failed to create sky equirect pipeline layout!");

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
                                   VkDescriptorSet descriptorSet) {
    if (frameIndex >= skyColorImages.size() || skyColorImageViews[frameIndex] == VK_NULL_HANDLE)
        return;
    if (skyEquirectPipeline == VK_NULL_HANDLE || skyEquirectPipelineLayout == VK_NULL_HANDLE)
        return;

    // The equirect shader reads only lightDirection, lightElevation,
    // lightColor, viewPosition and debugMode from the bound scene UBO (set 0
    // binding 0). It runs asynchronously on the sky queue while the main
    // command buffer shades the same frame, so it must read that UBO
    // read-only: never overwrite the shared per-frame mainUniformBuffer with a
    // sky-specific copy here. Doing so raced the main pass and clobbered
    // farPlane/nearPlane/tessellationEnabled mid-frame (farPlane=0 collapsed
    // the SDF shadow ray bound to 1 m, dropping cast shadows).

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
