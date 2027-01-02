#include "src/render/passes/earth/EarthGlobeRenderer.hpp"

#include <algorithm>
#include <cstring>
#include <iostream>
#include <stdexcept>

#include <glm/gtx/quaternion.hpp>

#include "src/render/gpu/core/VulkanApp.hpp"
#include "src/render/gpu/ubo/EarthGlobeUniform.hpp"
#include "src/render/scene/DescriptorAllocator.hpp"
#include "src/render/scene/RendererUtils.hpp"

namespace {

void setFullViewport(VkCommandBuffer cmd, uint32_t width, uint32_t height) {
    VkViewport viewport{};
    viewport.x = 0.0f;
    viewport.y = 0.0f;
    viewport.width = static_cast<float>(std::max(width, 1u));
    viewport.height = static_cast<float>(std::max(height, 1u));
    viewport.minDepth = 0.0f;
    viewport.maxDepth = 1.0f;
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    VkRect2D scissor{};
    scissor.offset = {0, 0};
    scissor.extent = {std::max(width, 1u), std::max(height, 1u)};
    vkCmdSetScissor(cmd, 0, 1, &scissor);
}

} // namespace

EarthGlobeRenderer::EarthGlobeRenderer() = default;
EarthGlobeRenderer::~EarthGlobeRenderer() = default;

void EarthGlobeRenderer::init(VulkanApp* app) {
    if (initialized_ || !app) return;
    app_ = app;

    VkSamplerCreateInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    si.magFilter = VK_FILTER_LINEAR;
    si.minFilter = VK_FILTER_LINEAR;
    si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    // Longitude wraps; latitude clamps at the poles.
    si.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    si.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    si.maxLod = 0.0f;
    if (vkCreateSampler(app->getDevice(), &si, nullptr, &sampler_) != VK_SUCCESS)
        throw std::runtime_error("EarthGlobeRenderer: sampler creation failed");
    app->resources.addSampler(sampler_, "EarthGlobeRenderer: sampler");

    createDescriptors(app);
    createPipelines(app);

    for (Slot& slot : slots_) {
        slot.ubo = app->createBuffer(
            sizeof(EarthGlobeUniform), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            true);
        if (slot.ubo.buffer == VK_NULL_HANDLE || slot.ubo.mappedData == nullptr)
            throw std::runtime_error("EarthGlobeRenderer: UBO allocation failed");
    }

    // 1x1 fallback global map so descriptor sets are always valid before the
    // first Earth scene frame uploads its real map.
    const std::vector<glm::vec4> fallback = {
        glm::vec4(0.0f, 0.0f, 0.0f, 0.5f)};
    uploadMap(app, fallback, 1, 1, 0);

    initialized_ = true;
    ready_ = pipeline_ != VK_NULL_HANDLE && layout_ != VK_NULL_HANDLE &&
             setLayout_ != VK_NULL_HANDLE && map_.view != VK_NULL_HANDLE;
    std::cout << "[EarthGlobeRenderer] initialized: global map pass ready="
              << (ready_ ? 1 : 0) << std::endl;
}

void EarthGlobeRenderer::createDescriptors(VulkanApp* app) {
    VkDevice device = app->getDevice();
    VkDescriptorSetLayoutBinding bindings[2]{};
    bindings[0].binding = 0;
    bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    bindings[0].descriptorCount = 1;
    bindings[0].stageFlags = VK_SHADER_STAGE_VERTEX_BIT |
                             VK_SHADER_STAGE_FRAGMENT_BIT;
    bindings[1].binding = 1;
    bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[1].descriptorCount = 1;
    bindings[1].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    DescriptorAllocator alloc{device, app};
    setLayout_ = alloc.createLayout(bindings, 2, 0, nullptr,
                                    "EarthGlobeRenderer: set layout");
    if (setLayout_ == VK_NULL_HANDLE)
        throw std::runtime_error("EarthGlobeRenderer: descriptor set layout failed");

    VkDescriptorPoolSize poolSizes[2]{};
    poolSizes[0].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    poolSizes[0].descriptorCount = FRAMES;
    poolSizes[1].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    poolSizes[1].descriptorCount = FRAMES;
    descriptorPool_ = alloc.createPool(poolSizes, 2, FRAMES, 0,
                                       "EarthGlobeRenderer: pool");
    if (descriptorPool_ == VK_NULL_HANDLE)
        throw std::runtime_error("EarthGlobeRenderer: descriptor pool failed");

    VkDescriptorSet raw[FRAMES]{};
    alloc.allocateSets(descriptorPool_, setLayout_, FRAMES, raw,
                       "EarthGlobeRenderer: descriptor set");
    for (uint32_t i = 0; i < FRAMES; ++i) slots_[i].set = raw[i];

    layout_ = app->createPipelineLayout(&setLayout_, 1, nullptr, 0, 0,
                                        "EarthGlobeRenderer: layout");
    if (layout_ == VK_NULL_HANDLE)
        throw std::runtime_error("EarthGlobeRenderer: pipeline layout failed");
}

void EarthGlobeRenderer::createPipelines(VulkanApp* app) {
    const VkFormat solidFormat = app->getSwapchainImageFormat();
    VkShaderModule fullVert = app->getOrCreateShaderModule(
        "shaders/renderer/Fullscreen.vert.spv");
    VkShaderModule globeFrag = app->getOrCreateShaderModule(
        "shaders/renderer/earth/EarthGlobe.frag.spv");

    std::array<VkPipelineShaderStageCreateInfo, 2> stages{};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = fullVert;
    stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = globeFrag;
    stages[1].pName = "main";

    GraphicsPipelineConfig cfg{};
    cfg.cullMode = VK_CULL_MODE_NONE;
    cfg.depthTestEnable = true;
    cfg.depthWriteEnable = true;
    cfg.depthCompareOp = VK_COMPARE_OP_LESS;
    cfg.colorFormats = {solidFormat};
    cfg.depthFormat = VK_FORMAT_D32_SFLOAT;
    cfg.blendEnable = false;
    pipeline_ = app->createGraphicsPipelineWithLayout(
        {stages[0], stages[1]}, {}, {}, {setLayout_}, nullptr, cfg, layout_);
    if (pipeline_ == VK_NULL_HANDLE)
        std::cerr << "[EarthGlobeRenderer] pipeline creation failed\n";
}

void EarthGlobeRenderer::writeSet(VulkanApp* app, uint32_t slotIndex) {
    if (!app || slotIndex >= FRAMES) return;
    Slot& slot = slots_[slotIndex];
    if (slot.set == VK_NULL_HANDLE || slot.ubo.buffer == VK_NULL_HANDLE ||
        map_.view == VK_NULL_HANDLE || sampler_ == VK_NULL_HANDLE)
        return;
    VkDescriptorBufferInfo uboInfo{slot.ubo.buffer, 0,
                                   sizeof(EarthGlobeUniform)};
    VkDescriptorImageInfo mapInfo{sampler_, map_.view,
                                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet writes[2]{};
    writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[0].dstSet = slot.set;
    writes[0].dstBinding = 0;
    writes[0].descriptorCount = 1;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    writes[0].pBufferInfo = &uboInfo;
    writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[1].dstSet = slot.set;
    writes[1].dstBinding = 1;
    writes[1].descriptorCount = 1;
    writes[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    writes[1].pImageInfo = &mapInfo;
    vkUpdateDescriptorSets(app->getDevice(), 2, writes, 0, nullptr);
}

void EarthGlobeRenderer::destroyMap(VulkanApp* app) {
    if (!app) {
        map_ = MapTexture{};
        gpuMapBytes_ = 0;
        return;
    }
    VkDevice device = app->getDevice();
    if (map_.view != VK_NULL_HANDLE) {
        VkImageView view = map_.view;
        app->deferDestroyUntilAllPending([device, view, app]() {
            if (app->resources.removeImageView(view))
                vkDestroyImageView(device, view, nullptr);
        });
        map_.view = VK_NULL_HANDLE;
    }
    if (map_.image != VK_NULL_HANDLE) {
        VkImage image = map_.image;
        VmaAllocation allocation = map_.allocation;
        VkDeviceMemory memory = map_.memory;
        app->deferDestroyUntilAllPending([image, allocation, memory, app]() {
            app->destroyImageWithVma(image, allocation, memory);
        });
        map_.image = VK_NULL_HANDLE;
        map_.allocation = VK_NULL_HANDLE;
        map_.memory = VK_NULL_HANDLE;
    }
    map_.width = 0;
    map_.height = 0;
    map_.revision = 0;
    map_.valid = false;
    gpuMapBytes_ = 0;
}

void EarthGlobeRenderer::uploadMap(VulkanApp* app,
                                   const std::vector<glm::vec4>& pixels,
                                   int width, int height,
                                   uint64_t revision) {
    if (!app || pixels.empty() || width <= 0 || height <= 0) return;
    const size_t expected =
        static_cast<size_t>(width) * static_cast<size_t>(height);
    if (pixels.size() < expected) return;

    if (map_.valid && map_.width == width && map_.height == height &&
        map_.revision == revision)
        return;
    if (map_.valid) {
        (void)app->deviceWaitIdle();
        destroyMap(app);
    }

    const VkDeviceSize imageSize =
        static_cast<VkDeviceSize>(expected) * sizeof(glm::vec4);
    Buffer staging = app->createBuffer(
        imageSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
            VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (staging.buffer == VK_NULL_HANDLE || staging.mappedData == nullptr) {
        std::cerr << "[EarthGlobeRenderer] staging allocation failed\n";
        return;
    }
    std::memcpy(staging.mappedData, pixels.data(),
                static_cast<size_t>(imageSize));

    VkImageCreateInfo ii{};
    ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.format = VK_FORMAT_R32G32B32A32_SFLOAT;
    ii.extent = {static_cast<uint32_t>(width), static_cast<uint32_t>(height),
                 1};
    ii.mipLevels = 1;
    ii.arrayLayers = 1;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    app->createImageWithVma(ii, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                            map_.image, map_.allocation, map_.memory,
                            "EarthGlobeRenderer: global Earth map");
    if (map_.image == VK_NULL_HANDLE) {
        std::cerr << "[EarthGlobeRenderer] global map image allocation failed\n";
        app->destroyBuffer(staging);
        return;
    }

    app->transitionImageLayout(map_.image, VK_FORMAT_R32G32B32A32_SFLOAT,
                               VK_IMAGE_LAYOUT_UNDEFINED,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1);
    app->runSingleTimeCommands([&](VkCommandBuffer cmd) {
        VkBufferImageCopy region{};
        region.bufferOffset = 0;
        region.bufferRowLength = 0;
        region.bufferImageHeight = 0;
        region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        region.imageSubresource.mipLevel = 0;
        region.imageSubresource.baseArrayLayer = 0;
        region.imageSubresource.layerCount = 1;
        region.imageOffset = {0, 0, 0};
        region.imageExtent = {static_cast<uint32_t>(width),
                              static_cast<uint32_t>(height), 1};
        vkCmdCopyBufferToImage(cmd, staging.buffer, map_.image,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                               &region);
    });
    app->destroyBuffer(staging);
    app->transitionImageLayout(map_.image, VK_FORMAT_R32G32B32A32_SFLOAT,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                               VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1);

    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = map_.image;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = VK_FORMAT_R32G32B32A32_SFLOAT;
    viewInfo.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    if (vkCreateImageView(app->getDevice(), &viewInfo, nullptr, &map_.view) !=
        VK_SUCCESS) {
        std::cerr << "[EarthGlobeRenderer] global map view creation failed\n";
        app->destroyImageWithVma(map_.image, map_.allocation, map_.memory);
        map_ = MapTexture{};
        return;
    }
    app->resources.addImageView(map_.view, "EarthGlobeRenderer: global map");
    map_.width = width;
    map_.height = height;
    map_.revision = revision;
    map_.valid = true;
    gpuMapBytes_ = static_cast<uint64_t>(imageSize);
    ++uploadCount_;
    for (uint32_t slot = 0; slot < FRAMES; ++slot) writeSet(app, slot);
    std::cout << "[EarthGlobeRenderer] uploaded global Earth map "
              << width << "x" << height << " RGBA32F (" << gpuMapBytes_
              << " bytes, revision=" << revision
              << ", uploads=" << uploadCount_ << ")" << std::endl;
}

void EarthGlobeRenderer::prepareFrame(VulkanApp* app, uint32_t frameIndex,
                                      const FrameParams& params) {
    if (!app || !initialized_ || !ready_) return;
    if (params.mapPixels != nullptr && params.mapWidth > 0 &&
        params.mapHeight > 0) {
        uploadMap(app, *params.mapPixels, params.mapWidth, params.mapHeight,
                  params.dataRevision);
    }
    if (!map_.valid) return;
    const uint32_t slotIndex = frameIndex % FRAMES;
    Slot& slot = slots_[slotIndex];
    if (slot.ubo.mappedData == nullptr) return;

    const uint32_t width = std::max(params.width, 1u);
    const uint32_t height = std::max(params.height, 1u);
    EarthGlobeUniform u{};
    u.viewProjection = params.viewProjection;
    u.invViewProjection = params.invViewProjection;
    u.cameraPosTime = glm::vec4(params.cameraPosition, params.timeSeconds);
    u.viewportSize = glm::vec4(
        static_cast<float>(width), static_cast<float>(height),
        1.0f / static_cast<float>(width), 1.0f / static_cast<float>(height));
    u.planetCenterRadius = glm::vec4(params.planetCentreLocal,
                                     std::max(params.referenceRadiusMeters,
                                              1.0f));
    u.reliefParams = glm::vec4(
        std::max(params.maxReliefMeters, 1.0f), params.seaLevelMeters,
        static_cast<float>(map_.width), static_cast<float>(map_.height));
    const glm::vec3 sunDir = glm::length(params.sunDirectionTowardSun) > 1.0e-5f
        ? glm::normalize(params.sunDirectionTowardSun)
        : glm::vec3(0.0f, 1.0f, 0.0f);
    u.sunDirectionIntensity =
        glm::vec4(sunDir, std::max(params.sunIntensity, 0.0f));
    u.sunColor = glm::vec4(params.sunColor,
                           std::clamp(params.ambientStrength, 0.0f, 1.0f));
    const glm::quat q = (params.planetFixedToLocal.w * params.planetFixedToLocal.w +
                         params.planetFixedToLocal.x * params.planetFixedToLocal.x +
                         params.planetFixedToLocal.y * params.planetFixedToLocal.y +
                         params.planetFixedToLocal.z * params.planetFixedToLocal.z) > 1.0e-12f
        ? glm::normalize(params.planetFixedToLocal)
        : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    u.orientation = glm::vec4(q.x, q.y, q.z, q.w);
    const int refinedCount = std::clamp(params.refinedRegionCount, 0, 8);
    for (int i = 0; i < 8; ++i) {
        u.refinedTerrainRegions[static_cast<std::size_t>(i)] =
            i < refinedCount ? params.refinedTerrainRegions[static_cast<std::size_t>(i)]
                             : glm::vec4(0.0f);
    }
    u.renderParams = glm::vec4(1.0f, 192.0f, 0.0f,
                               static_cast<float>(refinedCount));
    const glm::vec3 cameraForward = glm::length(params.cameraForward) > 1.0e-6f
        ? glm::normalize(params.cameraForward) : glm::vec3(0.0f, 0.0f, -1.0f);
    const glm::vec3 cameraRight = glm::length(params.cameraRight) > 1.0e-6f
        ? glm::normalize(params.cameraRight) : glm::vec3(1.0f, 0.0f, 0.0f);
    const glm::vec3 cameraUp = glm::length(params.cameraUp) > 1.0e-6f
        ? glm::normalize(params.cameraUp) : glm::vec3(0.0f, 1.0f, 0.0f);
    u.cameraForwardTanY = glm::vec4(cameraForward,
        std::max(params.tanHalfFovY, 0.01f));
    u.cameraRightTanX = glm::vec4(cameraRight,
        std::max(params.tanHalfFovX, 0.01f));
    u.cameraUp = glm::vec4(cameraUp, 0.0f);

    // ── Spherical atmosphere + volumetric clouds ──────────────────────────
    const EarthAtmosphereFrame& frame = params.atmosphere;
    const double radius = frame.planetRadiusMeters > 1.0
        ? frame.planetRadiusMeters
        : static_cast<double>(std::max(params.referenceRadiusMeters, 1.0f));
    const double topAltitude = std::max(frame.atmosphereTopAltitudeMeters, 1000.0);
    glm::dvec3 cameraPlanetFixed;
    if (params.hasCameraPlanetFixedDouble) {
        cameraPlanetFixed = params.cameraPlanetFixedDouble;
    } else {
        const glm::dquat qd(q.w, q.x, q.y, q.z);
        const glm::dvec3 localCamera(params.cameraPosition);
        const glm::dvec3 centre(params.planetCentreLocal);
        const glm::dvec3 rel = localCamera - centre;
        const glm::dquat inv(-qd.x, -qd.y, -qd.z, qd.w);
        cameraPlanetFixed = glm::rotate(inv, rel);
    }
    const glm::dvec3 hiD = glm::dvec3(
        static_cast<double>(static_cast<float>(cameraPlanetFixed.x)),
        static_cast<double>(static_cast<float>(cameraPlanetFixed.y)),
        static_cast<double>(static_cast<float>(cameraPlanetFixed.z)));
    const glm::dvec3 loD = cameraPlanetFixed - hiD;
    u.cameraPlanetHi = glm::vec4(
        static_cast<float>(hiD.x), static_cast<float>(hiD.y),
        static_cast<float>(hiD.z),
        static_cast<float>(glm::length(cameraPlanetFixed) - radius));
    u.cameraPlanetLo = glm::vec4(static_cast<float>(loD.x),
                                 static_cast<float>(loD.y),
                                 static_cast<float>(loD.z), 0.0f);
    u.atmosphereShape = glm::vec4(
        static_cast<float>(radius), static_cast<float>(topAltitude),
        std::max(frame.rayleighScaleHeightMeters, 1.0f),
        std::max(frame.mieScaleHeightMeters, 1.0f));
    u.atmosphereShape2 = glm::vec4(
        frame.ozoneCenterAltitudeMeters, frame.ozoneHalfWidthMeters,
        frame.mieAnisotropy, std::max(frame.multipleScattering, 0.0f));
    u.atmosphereBetaR = glm::vec4(frame.rayleighCoefficient,
                                  std::max(frame.skyExposure, 0.0f));
    u.atmosphereBetaM = glm::vec4(frame.mieCoefficient,
                                  std::max(frame.absorptionScale, 0.0f));
    u.atmosphereBetaO = glm::vec4(frame.ozoneCoefficient, frame.visibilityKm);
    u.atmosphereHaze = glm::vec4(frame.hazeCoefficient,
                                 frame.cloudAtmosphereAttenuation);
    u.atmosphereDensity = glm::vec4(
        frame.atmosphereDensityScale, std::max(frame.ambientScale, 0.0f),
        std::max(frame.sunIntensity, 0.0f), 0.0f);
    u.earthCloudTime = glm::vec4(
        frame.cloudTimeSeconds, frame.cloudTimeScale, frame.cloudWindResponse,
        frame.cloudDetailStrength);
    u.earthCloudLightA = glm::vec4(
        frame.cloudDensityScale, frame.cloudExposure,
        frame.cloudShadowStrength, frame.cloudAmbientBoost);
    u.earthCloudLightB = glm::vec4(
        frame.cloudSilverLining, frame.cloudSunForwardG,
        frame.cloudMultipleScattering, frame.cloudInternalLightAttenuation);
    u.earthCloudLightC = glm::vec4(
        frame.cloudDensityLightingResponse, frame.cloudAmbientSkyContribution,
        frame.cloudMoonlightContribution, frame.cloudShadowOpticalDepth);
    u.earthCloudShadow = glm::vec4(
        frame.cloudShadowOverlapFloor, frame.weatherProfile.storminess,
        frame.weatherProfile.precipitation,
        static_cast<float>(static_cast<int>(frame.weatherState)));
    u.earthCloudWeather = glm::vec4(
        frame.weatherProfile.storminess, frame.weatherProfile.precipitation,
        frame.weatherProfile.windScale, 0.0f);
    auto packLayer = [](const EarthCloudLayerParameters& layer,
                        glm::vec4& a, glm::vec4& b) {
        a = glm::vec4(layer.baseAltitudeMeters, layer.thicknessMeters,
                      layer.coverage, layer.density);
        b = glm::vec4(layer.scale, layer.windMultiplier,
                      layer.verticalDevelopment, layer.extinctionPerMeter);
    };
    packLayer(frame.layers[0], u.cloudLayerLowA, u.cloudLayerLowB);
    packLayer(frame.layers[1], u.cloudLayerMidA, u.cloudLayerMidB);
    packLayer(frame.layers[2], u.cloudLayerHighA, u.cloudLayerHighB);
    const CloudDynamicsSettings& dyn = frame.dynamics;
    u.cloudDynamicsA = glm::vec4(dyn.enabled ? 1.0f : 0.0f, dyn.time,
                                 dyn.humidity, dyn.temperatureC);
    u.cloudDynamicsB = glm::vec4(dyn.pressureHpa, dyn.stability,
                                 dyn.verticalMotion, dyn.convection);
    u.cloudDynamicsC = glm::vec4(dyn.cloudDevelopment, dyn.cloudWater,
                                 dyn.stormIntensity,
                                 dyn.precipitationPotential);
    u.cloudDynamicsD = glm::vec4(dyn.precipitationRate, dyn.windShear,
                                 dyn.windX, dyn.windZ);
    u.cloudDynamicsE = glm::vec4(dyn.frontDirX, dyn.frontDirZ,
                                 dyn.frontPositionKm, dyn.frontWidthKm);
    u.cloudDynamicsF = glm::vec4(dyn.frontStrength, dyn.stormCenterXKm,
                                 dyn.stormCenterZKm, dyn.stormRadiusKm);
    u.cloudDynamicsG = glm::vec4(dyn.developmentStage, dyn.visibilityKm,
                                 dyn.surfaceWetness,
                                 dyn.evaporationPotential);
    const glm::vec3 moonDir = glm::length(params.moonDirectionLocal) > 1.0e-5f
        ? glm::normalize(params.moonDirectionLocal)
        : glm::vec3(0.0f, 0.0f, 1.0f);
    u.moonDirectionRadius = glm::vec4(
        moonDir, std::max(params.moonAngularRadiusRad, 0.0f));
    u.moonTintBrightness = glm::vec4(
        params.moonTint, std::max(params.moonBrightness, 0.0f));
    u.renderDiagnostics = glm::vec4(
        frame.cloudStepsLow, frame.cloudStepsMid, frame.cloudStepsHigh,
        frame.cloudLightSteps);
    u.renderDiagnostics2 = glm::vec4(
        frame.atmosphereViewSteps, frame.atmosphereSunSteps,
        frame.cloudOctavesFar, frame.cloudOctavesNear);
    u.cloudTint = glm::vec4(frame.cloudTint,
                            frame.cloudsEnabled ? 1.0f : 0.0f);
    std::memcpy(slot.ubo.mappedData, &u, sizeof(u));
    if (!loggedAtmosphere_) {
        loggedAtmosphere_ = true;
        const double altitude = glm::length(cameraPlanetFixed) - radius;
        std::cout << "[EarthGlobeRenderer] atmosphere: radius=" << radius
                  << " m top=" << topAltitude << " m cameraAlt=" << altitude
                  << " m sunDir=" << sunDir.x << "," << sunDir.y << ","
                  << sunDir.z << " sunIntensity=" << frame.sunIntensity
                  << " betaR=" << frame.rayleighCoefficient.x << ","
                  << frame.rayleighCoefficient.y << ","
                  << frame.rayleighCoefficient.z
                  << " visibilityKm=" << frame.visibilityKm
                  << " multiScatter=" << frame.multipleScattering
                  << " clouds=" << (frame.cloudsEnabled ? 1 : 0)
                  << " weather=" << static_cast<int>(frame.weatherState)
                  << " layers=" << frame.layers[0].coverage << "/"
                  << frame.layers[1].coverage << "/"
                  << frame.layers[2].coverage
                  << " stepsAtm=" << frame.atmosphereViewSteps
                  << "/" << frame.atmosphereSunSteps
                  << " stepsCloud=" << frame.cloudStepsLow << "/"
                  << frame.cloudStepsMid << "/" << frame.cloudStepsHigh
                  << " light=" << frame.cloudLightSteps
                  << " uboBytes=" << sizeof(EarthGlobeUniform)
                  << " gpuMapBytes=" << gpuMapBytes_ << std::endl;
    }
}

void EarthGlobeRenderer::draw(VkCommandBuffer cmd, uint32_t frameIndex,
                              uint32_t width, uint32_t height) {
    if (!initialized_ || !ready_ || cmd == VK_NULL_HANDLE || !map_.valid)
        return;
    const uint32_t slotIndex = frameIndex % FRAMES;
    Slot& slot = slots_[slotIndex];
    if (slot.set == VK_NULL_HANDLE || slot.ubo.mappedData == nullptr) return;
    if (!loggedFirstDraw_) {
        loggedFirstDraw_ = true;
        std::cout << "[EarthGlobeRenderer] first draw: frame=" << frameIndex
                  << " viewport=" << width << "x" << height
                  << " map=" << map_.width << "x" << map_.height
                  << " gpuMapBytes=" << gpuMapBytes_ << std::endl;
    }
    setFullViewport(cmd, width, height);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0,
                            1, &slot.set, 0, nullptr);
    vkCmdDraw(cmd, 3, 1, 0, 0);
}

void EarthGlobeRenderer::cleanup(VulkanApp* app) {
    if (app) {
        destroyMap(app);
        for (Slot& slot : slots_) {
            if (slot.ubo.buffer != VK_NULL_HANDLE) {
                app->destroyBuffer(slot.ubo);
                slot.ubo = {};
            }
            slot.set = VK_NULL_HANDLE;
        }
        // Pipelines are owned/destroyed by PipelineManager and the sampler is
        // registered with the app resource manager (same ownership pattern as
        // MatrixSphereRenderer); only clear the local handles here.
        pipeline_ = VK_NULL_HANDLE;
        sampler_ = VK_NULL_HANDLE;
    } else {
        for (Slot& slot : slots_) slot = Slot{};
        map_ = MapTexture{};
        pipeline_ = VK_NULL_HANDLE;
        sampler_ = VK_NULL_HANDLE;
    }
    setLayout_ = VK_NULL_HANDLE;
    descriptorPool_ = VK_NULL_HANDLE;
    layout_ = VK_NULL_HANDLE;
    initialized_ = false;
    ready_ = false;
    app_ = nullptr;
    gpuMapBytes_ = 0;
}
