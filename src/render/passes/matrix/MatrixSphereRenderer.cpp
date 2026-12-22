#include "src/render/passes/matrix/MatrixSphereRenderer.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>

#include "src/render/gpu/core/VulkanApp.hpp"
#include "src/render/scene/DescriptorAllocator.hpp"
#include "src/render/scene/RendererUtils.hpp"

namespace {

struct MatrixPush {
    int32_t mode = 0;
    int32_t faceIndex = 0;
    int32_t pad0 = 0;
    int32_t pad1 = 0;
};
static_assert(sizeof(MatrixPush) == 16, "Matrix push block must be 16 bytes");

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

}  // namespace

MatrixSphereRenderer::MatrixSphereRenderer() = default;
MatrixSphereRenderer::~MatrixSphereRenderer() = default;

void MatrixSphereRenderer::init(VulkanApp* app) {
    if (initialized_) return;
    if (!app) return;
    app_ = app;

    VkSamplerCreateInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    si.magFilter = VK_FILTER_NEAREST;
    si.minFilter = VK_FILTER_NEAREST;
    si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    si.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    si.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    si.maxLod = 0.0f;
    if (vkCreateSampler(app->getDevice(), &si, nullptr, &sampler_) != VK_SUCCESS)
        throw std::runtime_error("MatrixSphereRenderer: shadow sampler creation failed");
    app->resources.addSampler(sampler_, "MatrixSphereRenderer: shadow sampler");

    createDescriptors(app);
    createPipelines(app);

    for (Slot& slot : slots_) {
        slot.ubo = app->createBuffer(
            sizeof(MatrixSphereUniform), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            true);
        slot.streams = app->createBuffer(
            static_cast<VkDeviceSize>(kMaxStreams) * sizeof(MatrixSphereRain::Stream),
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            true);
        if (slot.ubo.buffer == VK_NULL_HANDLE || slot.ubo.mappedData == nullptr ||
            slot.streams.buffer == VK_NULL_HANDLE ||
            slot.streams.mappedData == nullptr)
            throw std::runtime_error("MatrixSphereRenderer: per-frame buffer allocation failed");
    }

    initialized_ = true;
    ready_ = sourceMaskPipeline_ != VK_NULL_HANDLE &&
             shadowPipeline_ != VK_NULL_HANDLE &&
             shellBackPipeline_ != VK_NULL_HANDLE &&
             glyphPipeline_ != VK_NULL_HANDLE &&
             shellFrontPipeline_ != VK_NULL_HANDLE &&
             layout_ != VK_NULL_HANDLE && setLayout_ != VK_NULL_HANDLE;
}

void MatrixSphereRenderer::createDescriptors(VulkanApp* app) {
    VkDevice device = app->getDevice();
    VkDescriptorSetLayoutBinding bindings[3]{};
    bindings[0].binding = 0;
    bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    bindings[0].descriptorCount = 1;
    bindings[0].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    bindings[1].binding = 1;
    bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    bindings[1].descriptorCount = 1;
    bindings[1].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    bindings[2].binding = 2;
    bindings[2].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[2].descriptorCount = 1;
    bindings[2].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    DescriptorAllocator alloc{device, app};
    setLayout_ = alloc.createLayout(bindings, 3, 0, nullptr,
                                    "MatrixSphereRenderer: set layout");
    if (setLayout_ == VK_NULL_HANDLE)
        throw std::runtime_error("MatrixSphereRenderer: descriptor set layout failed");

    VkDescriptorPoolSize poolSizes[3]{};
    poolSizes[0].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    poolSizes[0].descriptorCount = FRAMES;
    poolSizes[1].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    poolSizes[1].descriptorCount = FRAMES;
    poolSizes[2].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    poolSizes[2].descriptorCount = FRAMES;
    descriptorPool_ = alloc.createPool(poolSizes, 3, FRAMES, 0,
                                       "MatrixSphereRenderer: pool");
    if (descriptorPool_ == VK_NULL_HANDLE)
        throw std::runtime_error("MatrixSphereRenderer: descriptor pool failed");

    VkDescriptorSet raw[FRAMES]{};
    alloc.allocateSets(descriptorPool_, setLayout_, FRAMES, raw,
                       "MatrixSphereRenderer: descriptor set");
    for (uint32_t i = 0; i < FRAMES; ++i) slots_[i].set = raw[i];

    VkPushConstantRange pcr{};
    pcr.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    pcr.offset = 0;
    pcr.size = sizeof(MatrixPush);
    layout_ = app->createPipelineLayout(&setLayout_, 1, &pcr, 1, 0,
                                        "MatrixSphereRenderer: layout");
    if (layout_ == VK_NULL_HANDLE)
        throw std::runtime_error("MatrixSphereRenderer: pipeline layout failed");
}

void MatrixSphereRenderer::createPipelines(VulkanApp* app) {
    const VkFormat solidFormat = app->getSwapchainImageFormat();
    VkShaderModule fullVert = app->getOrCreateShaderModule("shaders/renderer/Fullscreen.vert.spv");
    VkShaderModule sphereFrag = app->getOrCreateShaderModule(
        "shaders/renderer/matrix/MatrixSphere.frag.spv");
    VkShaderModule maskFrag = app->getOrCreateShaderModule(
        "shaders/renderer/matrix/MatrixSourceMask.frag.spv");
    VkShaderModule glyphVert = app->getOrCreateShaderModule(
        "shaders/renderer/matrix/MatrixGlyph.vert.spv");
    VkShaderModule glyphFrag = app->getOrCreateShaderModule(
        "shaders/renderer/matrix/MatrixGlyph.frag.spv");
    VkShaderModule shadowVert = app->getOrCreateShaderModule(
        "shaders/renderer/matrix/MatrixGlyphShadow.vert.spv");
    VkShaderModule shadowFrag = app->getOrCreateShaderModule(
        "shaders/renderer/matrix/MatrixGlyphShadow.frag.spv");

    auto stages = [](VkShaderModule vs, VkShaderModule fs) {
        std::array<VkPipelineShaderStageCreateInfo, 2> s{};
        s[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        s[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        s[0].module = vs;
        s[0].pName = "main";
        s[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        s[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        s[1].module = fs;
        s[1].pName = "main";
        return s;
    };

    VkPushConstantRange pcr{};
    pcr.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    pcr.offset = 0;
    pcr.size = sizeof(MatrixPush);

    {
        auto s = stages(fullVert, maskFrag);
        GraphicsPipelineConfig cfg{};
        cfg.cullMode = VK_CULL_MODE_NONE;
        cfg.depthTestEnable = false;
        cfg.depthWriteEnable = false;
        cfg.colorFormats = {kSourceMaskFormat};
        cfg.depthFormat = VK_FORMAT_UNDEFINED;
        cfg.blendEnable = false;
        sourceMaskPipeline_ = app->createGraphicsPipelineWithLayout(
            {s[0], s[1]}, {}, {}, {setLayout_}, &pcr, cfg, layout_);
    }
    {
        auto s = stages(shadowVert, shadowFrag);
        GraphicsPipelineConfig cfg{};
        cfg.cullMode = VK_CULL_MODE_NONE;
        cfg.depthTestEnable = true;
        cfg.depthWriteEnable = true;
        cfg.depthCompareOp = VK_COMPARE_OP_LESS;
        cfg.colorFormats = {};
        cfg.depthFormat = VK_FORMAT_D32_SFLOAT;
        cfg.noColorAttachment = true;
        cfg.blendEnable = false;
        shadowPipeline_ = app->createGraphicsPipelineWithLayout(
            {s[0], s[1]}, {}, {}, {setLayout_}, &pcr, cfg, layout_);
    }
    {
        auto s = stages(fullVert, sphereFrag);
        GraphicsPipelineConfig cfg{};
        cfg.cullMode = VK_CULL_MODE_NONE;
        cfg.depthTestEnable = true;
        cfg.depthWriteEnable = true;
        cfg.depthCompareOp = VK_COMPARE_OP_ALWAYS;
        cfg.colorFormats = {solidFormat};
        cfg.depthFormat = VK_FORMAT_D32_SFLOAT;
        cfg.blendEnable = false;
        shellBackPipeline_ = app->createGraphicsPipelineWithLayout(
            {s[0], s[1]}, {}, {}, {setLayout_}, &pcr, cfg, layout_);
    }
    {
        auto s = stages(glyphVert, glyphFrag);
        GraphicsPipelineConfig cfg{};
        cfg.cullMode = VK_CULL_MODE_NONE;
        cfg.depthTestEnable = true;
        cfg.depthWriteEnable = false;
        cfg.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
        cfg.colorFormats = {solidFormat};
        cfg.depthFormat = VK_FORMAT_D32_SFLOAT;
        cfg.blendEnable = true;
        // Additive emission; fragment alpha stays 0 so the solid target
        // remains opaque.
        cfg.blendSrcColorFactor = VK_BLEND_FACTOR_ONE;
        cfg.blendDstColorFactor = VK_BLEND_FACTOR_ONE;
        cfg.blendSrcAlphaFactor = VK_BLEND_FACTOR_ONE;
        cfg.blendDstAlphaFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        glyphPipeline_ = app->createGraphicsPipelineWithLayout(
            {s[0], s[1]}, {}, {}, {setLayout_}, &pcr, cfg, layout_);
    }
    {
        auto s = stages(fullVert, sphereFrag);
        GraphicsPipelineConfig cfg{};
        cfg.cullMode = VK_CULL_MODE_NONE;
        cfg.depthTestEnable = false;
        cfg.depthWriteEnable = false;
        cfg.depthCompareOp = VK_COMPARE_OP_ALWAYS;
        cfg.colorFormats = {solidFormat};
        cfg.depthFormat = VK_FORMAT_D32_SFLOAT;
        cfg.blendEnable = true;
        cfg.blendSrcColorFactor = VK_BLEND_FACTOR_ONE;
        cfg.blendDstColorFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        cfg.blendSrcAlphaFactor = VK_BLEND_FACTOR_ONE;
        cfg.blendDstAlphaFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        shellFrontPipeline_ = app->createGraphicsPipelineWithLayout(
            {s[0], s[1]}, {}, {}, {setLayout_}, &pcr, cfg, layout_);
    }
}

void MatrixSphereRenderer::releaseImageView(VulkanApp* app, VkImageView& view) {
    if (view == VK_NULL_HANDLE) return;
    if (app) {
        if (app->resources.removeImageView(view))
            vkDestroyImageView(app->getDevice(), view, nullptr);
    }
    view = VK_NULL_HANDLE;
}

void MatrixSphereRenderer::destroyTargets(VulkanApp* app) {
    if (!app) return;
    for (Slot& slot : slots_) {
        for (VkImageView& v : slot.shadowLayerViews) releaseImageView(app, v);
        releaseImageView(app, slot.shadowArrayView);
        if (slot.shadowImage != VK_NULL_HANDLE) {
            app->destroyImageWithVma(slot.shadowImage, slot.shadowAllocation,
                                     slot.shadowMemory);
            slot.shadowImage = VK_NULL_HANDLE;
        }
        slot.shadowAllocation = VK_NULL_HANDLE;
        slot.shadowMemory = VK_NULL_HANDLE;

        releaseImageView(app, slot.maskView);
        if (slot.maskImage != VK_NULL_HANDLE) {
            app->destroyImageWithVma(slot.maskImage, slot.maskAllocation,
                                     slot.maskMemory);
            slot.maskImage = VK_NULL_HANDLE;
        }
        slot.maskAllocation = VK_NULL_HANDLE;
        slot.maskMemory = VK_NULL_HANDLE;
        slot.shadowLayoutInitialized = false;
        slot.maskLayoutInitialized = false;
    }
    width_ = 0;
    height_ = 0;
    shadowResolution_ = 0;
}

void MatrixSphereRenderer::createTargets(VulkanApp* app, uint32_t width,
                                         uint32_t height,
                                         uint32_t shadowResolution) {
    VkDevice device = app->getDevice();
    const uint32_t res = std::clamp(shadowResolution, 64u, 2048u);
    for (Slot& slot : slots_) {
        VkImageCreateInfo ii{};
        ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        ii.imageType = VK_IMAGE_TYPE_2D;
        ii.format = VK_FORMAT_D32_SFLOAT;
        ii.extent = {res, res, 1};
        ii.mipLevels = 1;
        ii.arrayLayers = kShadowFaces;
        ii.samples = VK_SAMPLE_COUNT_1_BIT;
        ii.tiling = VK_IMAGE_TILING_OPTIMAL;
        ii.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        app->createImageWithVma(ii, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                                slot.shadowImage, slot.shadowAllocation,
                                slot.shadowMemory,
                                "MatrixSphereRenderer: glyph shadow map");

        VkImageViewCreateInfo arrayView{};
        arrayView.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        arrayView.image = slot.shadowImage;
        arrayView.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
        arrayView.format = VK_FORMAT_D32_SFLOAT;
        arrayView.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0,
                                      kShadowFaces};
        if (vkCreateImageView(device, &arrayView, nullptr,
                              &slot.shadowArrayView) != VK_SUCCESS)
            throw std::runtime_error("MatrixSphereRenderer: shadow array view failed");
        app->resources.addImageView(slot.shadowArrayView,
                                    "MatrixSphereRenderer: shadow array view");

        for (uint32_t f = 0; f < kShadowFaces; ++f) {
            VkImageViewCreateInfo layerView{};
            layerView.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
            layerView.image = slot.shadowImage;
            layerView.viewType = VK_IMAGE_VIEW_TYPE_2D;
            layerView.format = VK_FORMAT_D32_SFLOAT;
            layerView.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, f, 1};
            if (vkCreateImageView(device, &layerView, nullptr,
                                  &slot.shadowLayerViews[f]) != VK_SUCCESS)
                throw std::runtime_error("MatrixSphereRenderer: shadow layer view failed");
            app->resources.addImageView(slot.shadowLayerViews[f],
                                        "MatrixSphereRenderer: shadow layer view");
        }

        RendererUtils::createImage2DWithVma(
            device, app, width, height, kSourceMaskFormat,
            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
            VK_IMAGE_ASPECT_COLOR_BIT,
            "MatrixSphereRenderer: sphere source mask",
            slot.maskImage, slot.maskAllocation, slot.maskMemory,
            slot.maskView);
    }
    width_ = width;
    height_ = height;
    shadowResolution_ = res;
    for (uint32_t slot = 0; slot < FRAMES; ++slot) writeSet(app, slot);
    const uint64_t shadowBytes =
        static_cast<uint64_t>(res) * res * kShadowFaces * 4ull * FRAMES;
    const uint64_t maskBytes =
        static_cast<uint64_t>(width) * height * 4ull * FRAMES;
    std::cout << "[MatrixSphereRenderer] targets: shadow=" << res << "x" << res
              << "x" << kShadowFaces << " D32F x" << FRAMES
              << " sourceMask=" << width << "x" << height << " RGBA8 x"
              << FRAMES << " vramBytes=" << (shadowBytes + maskBytes)
              << " (" << shadowBytes << " shadow + " << maskBytes
              << " mask)" << std::endl;
}

void MatrixSphereRenderer::writeSet(VulkanApp* app, uint32_t slotIndex) {
    if (!app || slotIndex >= FRAMES) return;
    Slot& slot = slots_[slotIndex];
    if (slot.set == VK_NULL_HANDLE || slot.ubo.buffer == VK_NULL_HANDLE ||
        slot.streams.buffer == VK_NULL_HANDLE ||
        slot.shadowArrayView == VK_NULL_HANDLE || sampler_ == VK_NULL_HANDLE)
        return;
    VkDescriptorBufferInfo uboInfo{slot.ubo.buffer, 0, sizeof(MatrixSphereUniform)};
    VkDescriptorBufferInfo streamInfo{
        slot.streams.buffer, 0,
        static_cast<VkDeviceSize>(kMaxStreams) * sizeof(MatrixSphereRain::Stream)};
    VkDescriptorImageInfo shadowInfo{
        sampler_, slot.shadowArrayView,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet writes[3]{};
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
    writes[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    writes[1].pBufferInfo = &streamInfo;
    writes[2].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[2].dstSet = slot.set;
    writes[2].dstBinding = 2;
    writes[2].descriptorCount = 1;
    writes[2].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    writes[2].pImageInfo = &shadowInfo;
    vkUpdateDescriptorSets(app->getDevice(), 3, writes, 0, nullptr);
}

void MatrixSphereRenderer::prepareFrame(
        VulkanApp* app, uint32_t frameIndex,
        const MatrixSphereSettings& settings, const MatrixSphereRain& rain,
        const glm::mat4& viewProjection, const glm::mat4& invViewProjection,
        const glm::vec3& cameraPosition, float timeSeconds,
        uint32_t width, uint32_t height) {
    if (!app || !initialized_ || !ready_) return;
    settings_ = settings;
    settings_.clamp();
    width = std::max(width, 1u);
    height = std::max(height, 1u);
    const uint32_t wantedRes = static_cast<uint32_t>(
        std::clamp(settings_.glyphShadowResolution, 64, 2048));

    if (width != width_ || height != height_ ||
        wantedRes != shadowResolution_ ||
        slots_[0].shadowImage == VK_NULL_HANDLE ||
        slots_[0].maskImage == VK_NULL_HANDLE) {
        if (width_ != 0 || shadowResolution_ != 0) {
            (void)app->deviceWaitIdle();
            destroyTargets(app);
        }
        try {
            createTargets(app, width, height, wantedRes);
        } catch (const std::exception& e) {
            std::cerr << "[MatrixSphereRenderer] target creation failed: "
                      << e.what() << std::endl;
            ready_ = false;
            return;
        }
    }

    const uint32_t slotIndex = frameIndex % FRAMES;
    Slot& slot = slots_[slotIndex];
    if (slot.ubo.mappedData == nullptr || slot.streams.mappedData == nullptr)
        return;

    MatrixSphereUniform u{};
    u.viewProjection = viewProjection;
    u.invViewProjection = invViewProjection;
    u.cameraPosTime = glm::vec4(cameraPosition, timeSeconds);
    u.viewportSize = glm::vec4(static_cast<float>(width), static_cast<float>(height),
                               1.0f / static_cast<float>(width),
                               1.0f / static_cast<float>(height));
    const glm::vec3 center(0.0f);
    const float radius = settings_.sphereRadius;
    u.sphereCenterRadius = glm::vec4(center, radius);
    u.sphereBaseParams = glm::vec4(settings_.sphereColor,
                                   settings_.sphereTransparency);
    u.emissionParams = glm::vec4(settings_.sphereEmissionColor,
                                 settings_.sphereEmissionIntensity);
    u.internalParams = glm::vec4(settings_.sphereInternalIllumination,
                                 settings_.sphereRimIntensity, 1.0f,
                                 settings_.rainBrightness);
    u.rainParams = glm::vec4(settings_.rainTrailIntensity,
                             settings_.rainGlyphSize,
                             static_cast<float>(rain.charsPerStream()),
                             static_cast<float>(rain.streamCount()));
    u.shadowParams0 = glm::vec4(settings_.glyphShadowsEnabled ? 1.0f : 0.0f,
                                settings_.glyphShadowIntensity,
                                settings_.glyphShadowSoftness,
                                settings_.glyphShadowBias);
    u.shadowParams1 = glm::vec4(settings_.glyphShadowOpacity,
                                settings_.glyphShadowDistance,
                                settings_.glyphShadowReceiverStrength,
                                settings_.glyphShadowOnShell ? 1.0f : 0.0f);
    const float shadowFar = std::max(radius * 2.5f, radius + 1.0f);
    u.shadowFlags = glm::vec4(settings_.glyphShadowBetweenSymbols ? 1.0f : 0.0f,
                              shadowFar, static_cast<float>(wantedRes), 0.0f);

    const glm::vec3 faceDirs[6] = {
        glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(-1.0f, 0.0f, 0.0f),
        glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f),
        glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(0.0f, 0.0f, -1.0f)};
    const glm::vec3 faceUps[6] = {
        glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f),
        glm::vec3(0.0f, 0.0f, -1.0f), glm::vec3(0.0f, 0.0f, -1.0f),
        glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f)};
    glm::mat4 faceProj = glm::perspective(glm::radians(90.0f), 1.0f,
                                          0.05f, shadowFar);
    faceProj[1][1] *= -1.0f;
    for (int f = 0; f < 6; ++f) {
        const glm::mat4 view = glm::lookAt(center, center + faceDirs[f],
                                           faceUps[f]);
        u.faceViewProjection[f] = faceProj * view;
    }
    std::memcpy(slot.ubo.mappedData, &u, sizeof(u));

    if (!slot.streamUploaded || slot.streamRevision != rain.revision()) {
        const size_t count = std::min<size_t>(rain.streams().size(), kMaxStreams);
        if (count > 0)
            std::memcpy(slot.streams.mappedData, rain.streams().data(),
                        count * sizeof(MatrixSphereRain::Stream));
        slot.streamRevision = rain.revision();
        slot.streamUploaded = true;
    }
    slot.glyphInstances = rain.glyphCount();
}

void MatrixSphereRenderer::recordPrepass(VkCommandBuffer cmd,
                                         uint32_t frameIndex,
                                         uint32_t width, uint32_t height) {
    if (!initialized_ || !ready_ || cmd == VK_NULL_HANDLE) return;
    const uint32_t res = shadowResolution_;
    const uint32_t slotIndex = frameIndex % FRAMES;
    Slot& slot = slots_[slotIndex];
    if (slot.shadowImage == VK_NULL_HANDLE || slot.maskImage == VK_NULL_HANDLE ||
        slot.set == VK_NULL_HANDLE)
        return;

    // Host writes to the per-frame UBO/stream buffers become visible to the
    // vertex/fragment stages before either prepass or scene draw reads them.
    {
        VkMemoryBarrier2 mb{};
        mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
        mb.srcStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
        mb.srcAccessMask = VK_ACCESS_2_HOST_WRITE_BIT;
        mb.dstStageMask = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT |
                          VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        mb.dstAccessMask = VK_ACCESS_2_UNIFORM_READ_BIT |
                           VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
        VkDependencyInfo dep{};
        dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        dep.memoryBarrierCount = 1;
        dep.pMemoryBarriers = &mb;
        vkCmdPipelineBarrier2(cmd, &dep);
    }

    if (settings_.glyphShadowsEnabled && shadowPipeline_ != VK_NULL_HANDLE) {
        const VkImageLayout oldLayout = slot.shadowLayoutInitialized
            ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
            : VK_IMAGE_LAYOUT_UNDEFINED;
        RendererUtils::transitionImageLayout(
            cmd, slot.shadowImage, oldLayout,
            VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
            slot.shadowLayoutInitialized ? VK_ACCESS_2_SHADER_SAMPLED_READ_BIT : 0,
            VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT |
                VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT,
            slot.shadowLayoutInitialized
                ? VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT
                : VK_PIPELINE_STAGE_2_NONE,
            VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT,
            VK_IMAGE_ASPECT_DEPTH_BIT, 0, kShadowFaces);

        for (uint32_t face = 0; face < kShadowFaces; ++face) {
            RendererUtils::beginDepthOnlyPass(cmd, slot.shadowLayerViews[face],
                                              res, res, 1.0f);
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                              shadowPipeline_);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                    layout_, 0, 1, &slot.set, 0, nullptr);
            MatrixPush pc{};
            pc.mode = 0;
            pc.faceIndex = static_cast<int32_t>(face);
            vkCmdPushConstants(cmd, layout_,
                               VK_SHADER_STAGE_VERTEX_BIT |
                                   VK_SHADER_STAGE_FRAGMENT_BIT,
                               0, sizeof(pc), &pc);
            if (slot.glyphInstances > 0)
                vkCmdDraw(cmd, 6, slot.glyphInstances, 0, 0);
            RendererUtils::endDepthOnlyPass(cmd);
        }

        RendererUtils::transitionImageLayout(
            cmd, slot.shadowImage,
            VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
            VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
            VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT |
                VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT,
            VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
            VK_IMAGE_ASPECT_DEPTH_BIT, 0, kShadowFaces);
        slot.shadowLayoutInitialized = true;
    } else if (!slot.shadowLayoutInitialized && slot.shadowImage != VK_NULL_HANDLE) {
        // Shadows disabled on the first use of this slot: still publish the
        // shadow map in SHADER_READ_ONLY_OPTIMAL so the bound descriptor layout
        // matches the image layout. Contents stay undefined but the shader's
        // shadow function is gated off by shadowParams0.x.
        RendererUtils::transitionImageLayout(
            cmd, slot.shadowImage, VK_IMAGE_LAYOUT_UNDEFINED,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            0, 0, VK_PIPELINE_STAGE_2_NONE,
            VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
            VK_IMAGE_ASPECT_DEPTH_BIT, 0, kShadowFaces);
        slot.shadowLayoutInitialized = true;
    }

    // Sphere-only emissive source mask (glyphs never contribute).
    if (sourceMaskPipeline_ != VK_NULL_HANDLE && slot.maskView != VK_NULL_HANDLE) {
        RendererUtils::transitionImageLayout(
            cmd, slot.maskImage,
            slot.maskLayoutInitialized
                ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
                : VK_IMAGE_LAYOUT_UNDEFINED,
            VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            slot.maskLayoutInitialized ? VK_ACCESS_2_SHADER_SAMPLED_READ_BIT : 0,
            VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
            slot.maskLayoutInitialized
                ? VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT
                : VK_PIPELINE_STAGE_2_NONE,
            VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
            VK_IMAGE_ASPECT_COLOR_BIT, 0, 1);

        VkClearValue clear{};
        clear.color = {{0.0f, 0.0f, 0.0f, 1.0f}};
        VkRenderingAttachmentInfo colorAtt{};
        colorAtt.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        colorAtt.imageView = slot.maskView;
        colorAtt.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        colorAtt.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        colorAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        colorAtt.clearValue = clear;
        VkRenderingInfo ri{};
        ri.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
        ri.renderArea.offset = {0, 0};
        ri.renderArea.extent = {std::max(width, 1u), std::max(height, 1u)};
        ri.layerCount = 1;
        ri.colorAttachmentCount = 1;
        ri.pColorAttachments = &colorAtt;
        vkCmdBeginRendering(cmd, &ri);
        setFullViewport(cmd, width, height);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                          sourceMaskPipeline_);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_,
                                0, 1, &slot.set, 0, nullptr);
        MatrixPush pc{};
        pc.mode = 2;
        vkCmdPushConstants(cmd, layout_,
                           VK_SHADER_STAGE_VERTEX_BIT |
                               VK_SHADER_STAGE_FRAGMENT_BIT,
                           0, sizeof(pc), &pc);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRendering(cmd);

        RendererUtils::transitionImageLayout(
            cmd, slot.maskImage, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
            VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
            VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
            VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
            VK_IMAGE_ASPECT_COLOR_BIT, 0, 1);
        slot.maskLayoutInitialized = true;
    }
}

void MatrixSphereRenderer::drawScene(VkCommandBuffer cmd, uint32_t frameIndex,
                                     uint32_t width, uint32_t height) {
    if (!initialized_ || !ready_ || cmd == VK_NULL_HANDLE) return;
    const uint32_t slotIndex = frameIndex % FRAMES;
    Slot& slot = slots_[slotIndex];
    if (slot.set == VK_NULL_HANDLE) return;

    setFullViewport(cmd, width, height);
    auto bindAndPush = [&](VkPipeline pipeline, int32_t mode) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_,
                                0, 1, &slot.set, 0, nullptr);
        MatrixPush pc{};
        pc.mode = mode;
        vkCmdPushConstants(cmd, layout_,
                           VK_SHADER_STAGE_VERTEX_BIT |
                               VK_SHADER_STAGE_FRAGMENT_BIT,
                           0, sizeof(pc), &pc);
    };

    bindAndPush(shellBackPipeline_, 0);
    vkCmdDraw(cmd, 3, 1, 0, 0);

    bindAndPush(glyphPipeline_, 1);
    if (slot.glyphInstances > 0)
        vkCmdDraw(cmd, 6, slot.glyphInstances, 0, 0);

    bindAndPush(shellFrontPipeline_, 1);
    vkCmdDraw(cmd, 3, 1, 0, 0);
}

VkImageView MatrixSphereRenderer::sourceMaskView(uint32_t frameIndex) const {
    if (!initialized_ || !ready_) return VK_NULL_HANDLE;
    const Slot& slot = slots_[frameIndex % FRAMES];
    return slot.maskView;
}

void MatrixSphereRenderer::cleanup(VulkanApp* app) {
    if (app) destroyTargets(app);
    for (Slot& slot : slots_) {
        if (app) {
            if (slot.ubo.buffer != VK_NULL_HANDLE) {
                app->destroyBuffer(slot.ubo);
                slot.ubo = {};
            }
            if (slot.streams.buffer != VK_NULL_HANDLE) {
                app->destroyBuffer(slot.streams);
                slot.streams = {};
            }
        } else {
            slot.ubo = {};
            slot.streams = {};
        }
        slot.set = VK_NULL_HANDLE;
        slot.streamRevision = 0;
        slot.streamUploaded = false;
        slot.glyphInstances = 0;
        slot.shadowLayoutInitialized = false;
        slot.maskLayoutInitialized = false;
    }
    setLayout_ = VK_NULL_HANDLE;
    descriptorPool_ = VK_NULL_HANDLE;
    layout_ = VK_NULL_HANDLE;
    sampler_ = VK_NULL_HANDLE;
    sourceMaskPipeline_ = VK_NULL_HANDLE;
    shadowPipeline_ = VK_NULL_HANDLE;
    shellBackPipeline_ = VK_NULL_HANDLE;
    glyphPipeline_ = VK_NULL_HANDLE;
    shellFrontPipeline_ = VK_NULL_HANDLE;
    initialized_ = false;
    ready_ = false;
    app_ = nullptr;
    width_ = 0;
    height_ = 0;
    shadowResolution_ = 0;
}
