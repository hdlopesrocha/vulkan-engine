#include "src/render/passes/volumetric/VolumetricSunlightRenderer.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <vector>

#include "src/render/gpu/ubo/VolumetricSunlightUniform.hpp"
#include "src/render/passes/octree/OctreeRaymarchRenderer.hpp"
#include "src/render/scene/CommandBufferState.hpp"
#include "src/render/scene/DescriptorAllocator.hpp"
#include "src/render/scene/DescriptorWriter.hpp"
#include "src/render/scene/RendererUtils.hpp"

namespace {

constexpr VkFormat kColorFormat = VK_FORMAT_R16G16B16A16_SFLOAT;
constexpr VkFormat kHistoryDepthFormat = VK_FORMAT_R32_SFLOAT;

constexpr float kSunHistoryResetAngle = 0.35f;
constexpr float kSunHistoryDecay = 30.0f;

float safeAcos(float x) {
    return std::acos(std::clamp(x, -1.0f, 1.0f));
}

} // namespace

VolumetricSunlightRenderer::VolumetricSunlightRenderer() = default;

VolumetricSunlightRenderer::~VolumetricSunlightRenderer() = default;

void VolumetricSunlightRenderer::init(
        VulkanApp* app, uint32_t solidWidth, uint32_t solidHeight,
        VkDescriptorSetLayout octreeSetLayout,
        const std::array<VkImageView, FRAMES>& depthViews) {
    if (!app) return;
    if (app->getDescriptorSetLayout() == VK_NULL_HANDLE ||
        octreeSetLayout == VK_NULL_HANDLE) {
        std::cerr << "[VolumetricSunlightRenderer] required descriptor set "
                     "layouts unavailable; volumetric sunlight disabled."
                  << std::endl;
        return;
    }
    octreeLayout_ = octreeSetLayout;
    resolutionScale_ = 0.5f;
    width_ = std::max(1u, static_cast<uint32_t>(
        std::lround(static_cast<float>(solidWidth) * resolutionScale_)));
    height_ = std::max(1u, static_cast<uint32_t>(
        std::lround(static_cast<float>(solidHeight) * resolutionScale_)));
    try {
        createResources(app);
        createPipeline(app);
        if (!createTargets(app)) {
            std::cerr << "[VolumetricSunlightRenderer] target creation "
                         "failed; volumetric sunlight disabled." << std::endl;
            ready_ = false;
            return;
        }
        writeDescriptors(app, depthViews);
        ready_ = pipeline_ != VK_NULL_HANDLE;
    } catch (const std::exception& e) {
        std::cerr << "[VolumetricSunlightRenderer] init failed ("
                  << e.what() << "); volumetric sunlight disabled." << std::endl;
        ready_ = false;
    }
}

void VolumetricSunlightRenderer::createResources(VulkanApp* app) {
    VkDevice device = app->getDevice();
    sampler_ = app->createSamplerLinearClamp(
        "VolumetricSunlightRenderer: linear sampler");

    for (Buffer& b : ubos_) {
        b = app->createBuffer(
            sizeof(VolumetricSunlightUniform),
            VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            true);
        if (b.buffer == VK_NULL_HANDLE || b.mappedData == nullptr)
            throw std::runtime_error("volumetric UBO allocation failed");
    }
    // Zeroed dummy SSBOs keep the shared RayVisibility declarations valid in
    // set 3 while the volumetric pass clears visibility flags and never reads
    // or writes the per-pixel visibility map.
    visibilityDummy_ = app->createBuffer(
        256u * sizeof(uint32_t), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
            VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        true);
    if (visibilityDummy_.buffer == VK_NULL_HANDLE)
        throw std::runtime_error("visibility dummy buffer allocation failed");

    VkDescriptorSetLayoutBinding bindings[6]{};
    for (uint32_t i = 0; i < 6; ++i) {
        bindings[i].binding = i;
        bindings[i].descriptorCount = 1;
        bindings[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    }
    bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[2].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[3].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    bindings[4].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    bindings[5].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;

    DescriptorAllocator alloc{device, app};
    setLayout_ = alloc.createLayout(
        bindings, 6, 0, nullptr,
        "VolumetricSunlightRenderer: set layout");

    VkDescriptorPoolSize poolSizes[3]{};
    poolSizes[0].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    poolSizes[0].descriptorCount = 3u * FRAMES;
    poolSizes[1].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    poolSizes[1].descriptorCount = 2u * FRAMES;
    poolSizes[2].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    poolSizes[2].descriptorCount = FRAMES;
    descriptorPool_ = alloc.createPool(
        poolSizes, 3, FRAMES, 0,
        "VolumetricSunlightRenderer: descriptor pool");

    VkDescriptorSet raw[FRAMES]{};
    alloc.allocateSets(descriptorPool_, setLayout_, FRAMES, raw,
                       "VolumetricSunlightRenderer: descriptor set");
    for (uint32_t i = 0; i < FRAMES; ++i) sets_[i] = raw[i];
}

void VolumetricSunlightRenderer::createPipeline(VulkanApp* app) {
    if (!app || setLayout_ == VK_NULL_HANDLE || octreeLayout_ == VK_NULL_HANDLE)
        return;
    // Set 1 is statically unused by VolumetricSunlight.frag (the shared
    // RaymarchPrelude brush bindings are unreferenced), so bind the shared
    // empty layout instead of the brush-params layout.
    emptySetLayout_ = app->createDescriptorSetLayout(
        nullptr, 0, 0, nullptr,
        "VolumetricSunlightRenderer: empty set 1");
    VkDescriptorSetLayout setLayouts[4] = {
        app->getDescriptorSetLayout(),
        emptySetLayout_,
        octreeLayout_,
        setLayout_};
    for (VkDescriptorSetLayout layout : setLayouts) {
        if (layout == VK_NULL_HANDLE) return;
    }

    VkPushConstantRange pushRange{};
    pushRange.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    pushRange.offset = 0;
    pushRange.size = OctreeRaymarchRenderer::kBasePushSize;
    pipelineLayout_ = app->createPipelineLayout(
        setLayouts, 4, &pushRange, 1, 0,
        "VolumetricSunlightRenderer: pipeline layout");
    if (pipelineLayout_ == VK_NULL_HANDLE) {
        std::cerr << "[VolumetricSunlightRenderer] failed to create pipeline "
                     "layout." << std::endl;
        return;
    }

    VkShaderModule vert = app->getOrCreateShaderModule(
        "shaders/renderer/Fullscreen.vert.spv");
    VkShaderModule frag = app->getOrCreateShaderModule(
        "shaders/renderer/volumetric/VolumetricSunlight.frag.spv");
    if (vert == VK_NULL_HANDLE || frag == VK_NULL_HANDLE) {
        std::cerr << "[VolumetricSunlightRenderer] missing shader module ("
                  << (vert == VK_NULL_HANDLE ? "Fullscreen.vert.spv" :
                                                 "VolumetricSunlight.frag.spv")
                  << "); volumetric sunlight disabled." << std::endl;
        return;
    }
    std::vector<VkPipelineShaderStageCreateInfo> stages = {
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0,
         VK_SHADER_STAGE_VERTEX_BIT, vert, "main", nullptr},
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0,
         VK_SHADER_STAGE_FRAGMENT_BIT, frag, "main", nullptr},
    };
    RendererUtils::FullscreenPipelineOpts opts{};
    opts.cullMode = VK_CULL_MODE_NONE;
    opts.colorAttachmentCount = 2;
    opts.colorFormats = {kColorFormat, kHistoryDepthFormat};
    opts.depthTestEnable = false;
    opts.depthWriteEnable = false;
    opts.blendEnable = false;
    try {
        pipeline_ = RendererUtils::buildFullscreenPipeline(
            app->getDevice(), app, kColorFormat, VK_FORMAT_UNDEFINED,
            pipelineLayout_, stages, opts,
            "VolumetricSunlightRenderer: pipeline");
    } catch (const std::exception& e) {
        std::cerr << "[VolumetricSunlightRenderer] pipeline creation failed ("
                  << e.what() << "); volumetric sunlight disabled." << std::endl;
        pipeline_ = VK_NULL_HANDLE;
    }
}

bool VolumetricSunlightRenderer::createTargets(VulkanApp* app) {
    if (!app) return false;
    destroyTargets(app);
    if (width_ == 0 || height_ == 0) return false;
    VkDevice device = app->getDevice();
    for (uint32_t i = 0; i < FRAMES; ++i) {
        SlotTarget& t = targets_[i];
        try {
            RendererUtils::createImage2DWithVma(
                device, app, width_, height_, kColorFormat,
                VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                    VK_IMAGE_USAGE_SAMPLED_BIT,
                VK_IMAGE_ASPECT_COLOR_BIT,
                "VolumetricSunlightRenderer: colour target",
                t.colorImage, t.colorAllocation, t.colorMemory, t.colorView);
            RendererUtils::createImage2DWithVma(
                device, app, width_, height_, kHistoryDepthFormat,
                VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                    VK_IMAGE_USAGE_SAMPLED_BIT,
                VK_IMAGE_ASPECT_COLOR_BIT,
                "VolumetricSunlightRenderer: history depth target",
                t.depthImage, t.depthAllocation, t.depthMemory, t.depthView);
        } catch (const std::exception& e) {
            std::cerr << "[VolumetricSunlightRenderer] target creation failed: "
                      << e.what() << std::endl;
            destroyTargets(app);
            return false;
        }
        // Publish initial shader-readable layouts (the first record transitions
        // to colour-attachment and back).
        try {
            app->transitionImageLayoutLayerForce(
                t.colorImage, kColorFormat, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 0, 1);
            app->transitionImageLayoutLayerForce(
                t.depthImage, kHistoryDepthFormat, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 0, 1);
        } catch (const std::exception& e) {
            std::cerr << "[VolumetricSunlightRenderer] initial layout "
                         "transition failed: " << e.what() << std::endl;
            destroyTargets(app);
            return false;
        }
    }
    return true;
}

void VolumetricSunlightRenderer::destroyTargets(VulkanApp* app) {
    if (!app) return;
    VkDevice device = app->getDevice();
    for (SlotTarget& t : targets_) {
        if (t.colorView != VK_NULL_HANDLE) {
            if (app->resources.removeImageView(t.colorView))
                vkDestroyImageView(device, t.colorView, nullptr);
            t.colorView = VK_NULL_HANDLE;
        }
        if (t.colorImage != VK_NULL_HANDLE) {
            app->destroyImageWithVma(t.colorImage, t.colorAllocation,
                                     t.colorMemory);
            t.colorImage = VK_NULL_HANDLE;
        }
        t.colorAllocation = VK_NULL_HANDLE;
        t.colorMemory = VK_NULL_HANDLE;
        if (t.depthView != VK_NULL_HANDLE) {
            if (app->resources.removeImageView(t.depthView))
                vkDestroyImageView(device, t.depthView, nullptr);
            t.depthView = VK_NULL_HANDLE;
        }
        if (t.depthImage != VK_NULL_HANDLE) {
            app->destroyImageWithVma(t.depthImage, t.depthAllocation,
                                     t.depthMemory);
            t.depthImage = VK_NULL_HANDLE;
        }
        t.depthAllocation = VK_NULL_HANDLE;
        t.depthMemory = VK_NULL_HANDLE;
    }
}

void VolumetricSunlightRenderer::writeDescriptors(
        VulkanApp* app,
        const std::array<VkImageView, FRAMES>& depthViews) {
    if (!app || setLayout_ == VK_NULL_HANDLE) return;
    for (uint32_t slot = 0; slot < FRAMES; ++slot) {
        const uint32_t prev = (slot + FRAMES - 1u) % FRAMES;
        const SlotTarget& cur = targets_[slot];
        const SlotTarget& hist = targets_[prev];
        VkImageView depthView = depthViews[slot];
        if (sets_[slot] == VK_NULL_HANDLE || depthView == VK_NULL_HANDLE ||
            cur.colorView == VK_NULL_HANDLE || hist.colorView == VK_NULL_HANDLE ||
            hist.depthView == VK_NULL_HANDLE || ubos_[slot].buffer == VK_NULL_HANDLE ||
            visibilityDummy_.buffer == VK_NULL_HANDLE)
            continue;
        DescriptorWriter writer(app->getDevice());
        writer.writeImage(sets_[slot], 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                          sampler_, depthView,
                          VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
              .writeImage(sets_[slot], 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                          sampler_, hist.colorView,
                          VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
              .writeImage(sets_[slot], 2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                          sampler_, hist.depthView,
                          VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
              .writeBuffer(sets_[slot], 3, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                           visibilityDummy_.buffer, 0,
                           app->getClampedWholeSizeRange(visibilityDummy_.buffer))
              .writeBuffer(sets_[slot], 4, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                           visibilityDummy_.buffer, 0,
                           app->getClampedWholeSizeRange(visibilityDummy_.buffer))
              .writeBuffer(sets_[slot], 5, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                           ubos_[slot].buffer, 0,
                           sizeof(VolumetricSunlightUniform))
              .flush();
    }
}

void VolumetricSunlightRenderer::recreateTargets(
        VulkanApp* app, uint32_t solidWidth, uint32_t solidHeight,
        float resolutionScale,
        const std::array<VkImageView, FRAMES>& depthViews) {
    if (!app) return;
    resolutionScale_ = std::clamp(resolutionScale, 0.25f, 1.0f);
    width_ = std::max(1u, static_cast<uint32_t>(
        std::lround(static_cast<float>(solidWidth) * resolutionScale_)));
    height_ = std::max(1u, static_cast<uint32_t>(
        std::lround(static_cast<float>(solidHeight) * resolutionScale_)));
    if (!createTargets(app)) {
        ready_ = false;
        active_ = false;
        return;
    }
    writeDescriptors(app, depthViews);
    historyAvailable_ = false;
    historyValidNext_ = false;
    ready_ = pipeline_ != VK_NULL_HANDLE;
    active_ = false;
}

void VolumetricSunlightRenderer::onSwapchainResized(
        VulkanApp* app, uint32_t solidWidth, uint32_t solidHeight,
        const std::array<VkImageView, FRAMES>& depthViews) {
    recreateTargets(app, solidWidth, solidHeight, resolutionScale_, depthViews);
}

void VolumetricSunlightRenderer::prepareFrame(
        VulkanApp* app, uint32_t frameIndex,
        const VolumetricSunlightSettings& settings,
        const glm::mat4& viewProjection, const glm::vec3& viewPosition,
        const glm::vec3& sunDirection, const glm::vec3& sunColor,
        float dayFactor) {
    VolumetricSunlightSettings s = settings;
    sanitizeVolumetricSunlightSettings(s);

    const uint32_t slot = frameIndex % FRAMES;
    const uint64_t signature = volumetricSunlightSettingsSignature(s);
    if (!app || !ready_ || !s.enabled) {
        active_ = false;
        wasEnabled_ = false;
        historyAvailable_ = false;
        historyValidNext_ = false;
        lastSettingsSignature_ = signature;
        return;
    }
    if (ubos_[slot].buffer == VK_NULL_HANDLE ||
        ubos_[slot].mappedData == nullptr) {
        active_ = false;
        return;
    }

    const float sunLen = glm::length(sunDirection);
    glm::vec3 sunDir = (sunLen > 1.0e-6f) ? sunDirection / sunLen
                                          : glm::vec3(0.0f, 1.0f, 0.0f);

    bool reset = !wasEnabled_ || !historyAvailable_ ||
                 signature != lastSettingsSignature_;
    if (wasEnabled_ && sunLen > 1.0e-6f) {
        const float prevLen = glm::length(lastSunDirection_);
        if (prevLen > 1.0e-6f) {
            const float c = glm::dot(sunDir, lastSunDirection_ / prevLen);
            const float delta = safeAcos(c);
            if (delta > kSunHistoryResetAngle) reset = true;
            if (!reset && delta > 1.0e-6f && s.temporalEnabled) {
                s.temporalHistory *= std::exp(-delta * kSunHistoryDecay);
            }
        }
    }
    if (s.debugView != VolumetricDebugView::Off) reset = true;

    VolumetricSunlightUniform u{};
    u.prevViewProjection = lastViewProjection_;
    u.prevViewPosition = glm::vec4(lastViewPosition_, 0.0f);
    u.sunDirectionDay = glm::vec4(sunDir, std::clamp(dayFactor, 0.0f, 1.0f));
    u.sunColor = glm::vec4(glm::max(sunColor, glm::vec3(0.0f)),
                           std::max(s.sunScattering, 0.0f));
    u.phase = glm::vec4(s.rayleigh, s.mie, s.mieAnisotropy,
                        s.forwardScattering);
    u.phase2 = glm::vec4(s.backwardScattering, s.shaftAnisotropy,
                         s.shaftIntensity, s.shaftContrast);
    u.medium0 = glm::vec4(s.density, s.homogeneousFog, s.scaleHeight,
                          s.referenceAltitude);
    u.medium1 = glm::vec4(s.localDensity, s.localRange, s.intensity,
                          s.scattering);
    u.rangeParams = glm::vec4(s.maxDistance, s.earlyOutTransmittance,
                              static_cast<float>(s.samples),
                              s.crepuscular ? 1.0f : 0.0f);
    u.shadowParams = glm::vec4(s.sunShadows ? 1.0f : 0.0f,
                               s.shadowMaxDistance, s.shadowSoftness,
                               static_cast<float>(s.shadowSteps));
    u.shadowParams2 = glm::vec4(s.shadowCellSize,
                                s.cloudShadows ? 1.0f : 0.0f,
                                s.cloudShadowStrength,
                                s.temporalEnabled ? 1.0f : 0.0f);
    u.temporalParams = glm::vec4(
        s.temporalHistory, s.depthRejection,
        (!reset && wasEnabled_ && historyAvailable_) ? 1.0f : 0.0f,
        static_cast<float>(frameIndex));
    u.debugParams = glm::vec4(
        static_cast<float>(static_cast<int>(s.debugView)), 1.0f, 0.0f, 0.0f);
    u.scatteringColor = glm::vec4(s.color, 0.0f);

    std::memcpy(ubos_[slot].mappedData, &u, sizeof(u));

    lastViewProjection_ = viewProjection;
    lastViewPosition_ = viewPosition;
    lastSunDirection_ = sunDir;
    lastSettingsSignature_ = signature;
    wasEnabled_ = true;
    active_ = true;
    // History availability is published by recordPass only after the pass
    // actually renders this slot (a skipped frame must never let the next
    // frame sample an unwritten target). Debug views write diagnostic colour
    // instead of radiance, so they must never become history.
    historyValidNext_ = s.debugView == VolumetricDebugView::Off;
}

bool VolumetricSunlightRenderer::recordPass(
        VkCommandBuffer cmd, uint32_t frameIndex, uint32_t solidWidth,
        uint32_t solidHeight, VkDescriptorSet mainSet,
        OctreeRaymarchRenderer& octree) {
    (void)solidWidth;
    (void)solidHeight;
    if (!active_ || cmd == VK_NULL_HANDLE) return false;
    auto fail = [this](const char* reason) {
        // Publish failure to the main thread (which reads isActive() when
        // recording the composite after joining this task) so the post pass
        // falls back to its analytic atmosphere path this frame.
        active_ = false;
        historyAvailable_ = false;
        historyValidNext_ = false;
        if (!loggedRecordSkip_) {
            loggedRecordSkip_ = true;
            std::cerr << "[VolumetricSunlightRenderer] pass skipped: "
                      << reason << std::endl;
        }
        return false;
    };
    if (pipeline_ == VK_NULL_HANDLE || pipelineLayout_ == VK_NULL_HANDLE ||
        width_ == 0 || height_ == 0)
        return fail("pipeline or target extent unavailable");
    const uint32_t fi = frameIndex % FRAMES;
    const SlotTarget& t = targets_[fi];
    if (t.colorImage == VK_NULL_HANDLE || t.depthImage == VK_NULL_HANDLE ||
        sets_[fi] == VK_NULL_HANDLE || mainSet == VK_NULL_HANDLE)
        return fail("missing target, descriptor set or main set");
    VkDescriptorSet octreeSet = octree.octreeDescriptorSet(frameIndex);
    if (octreeSet == VK_NULL_HANDLE) return fail("missing octree set");
    OctreeRaymarchRenderer::PushConstants pc{};
    if (!octree.buildAuxiliaryPushConstants(frameIndex, width_, height_, pc)) {
        if (!loggedRecordSkip_) {
            loggedRecordSkip_ = true;
            std::cerr << "[VolumetricSunlightRenderer] pass skipped: no "
                         "published octree revision for slot "
                      << fi << " (frame " << frameIndex << ")"
                      << std::endl;
        }
        active_ = false;
        historyAvailable_ = false;
        historyValidNext_ = false;
        return false;
    }
    if (!loggedFirstPass_) {
        loggedFirstPass_ = true;
        std::cout << "[VolumetricSunlightRenderer] pass active "
                  << width_ << "x" << height_ << " (shadow roots="
                  << pc.rootCount << ")" << std::endl;
    }

    // Publish the previous use's shader-read layout to colour attachments.
    RendererUtils::transitionImageLayout(
        cmd, t.colorImage, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
        VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
        VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
        VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT);
    RendererUtils::transitionImageLayout(
        cmd, t.depthImage, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
        VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
        VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
        VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT);

    VkClearValue clears[2]{};
    clears[0].color = {{0.0f, 0.0f, 0.0f, 1.0f}};
    clears[1].color = {{0.0f, 0.0f, 0.0f, 0.0f}};
    VkRenderingAttachmentInfo colorAtts[2]{};
    for (int a = 0; a < 2; ++a) {
        colorAtts[a].sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        colorAtts[a].imageView = a == 0 ? t.colorView : t.depthView;
        colorAtts[a].imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        colorAtts[a].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        colorAtts[a].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        colorAtts[a].clearValue = clears[a];
    }
    VkRenderingInfo ri{};
    ri.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
    ri.renderArea.offset = {0, 0};
    ri.renderArea.extent = {width_, height_};
    ri.layerCount = 1;
    ri.colorAttachmentCount = 2;
    ri.pColorAttachments = colorAtts;

    vkCmdBeginRendering(cmd, &ri);

    if (cmdState) cmdState->bindGraphicsPipeline(cmd, pipeline_);
    else vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);

    // Set 1 is never read by the shader (empty layout), so bind the used
    // ranges 0 and 2..3 separately and leave set 1 unbound.
    VkDescriptorSet mainSets[1] = {mainSet};
    if (cmdState) {
        cmdState->bindGraphicsDescriptorSets(cmd, pipelineLayout_, 0, 1,
                                             mainSets);
    } else {
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                pipelineLayout_, 0, 1, mainSets, 0, nullptr);
    }
    VkDescriptorSet tailSets[2] = {octreeSet, sets_[fi]};
    if (cmdState) {
        cmdState->bindGraphicsDescriptorSets(cmd, pipelineLayout_, 2, 2,
                                             tailSets);
    } else {
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                pipelineLayout_, 2, 2, tailSets, 0, nullptr);
    }
    vkCmdPushConstants(cmd, pipelineLayout_, VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                       OctreeRaymarchRenderer::kBasePushSize, &pc);

    VkViewport viewport{};
    viewport.x = 0.0f;
    viewport.y = 0.0f;
    viewport.width = static_cast<float>(width_);
    viewport.height = static_cast<float>(height_);
    viewport.minDepth = 0.0f;
    viewport.maxDepth = 1.0f;
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    VkRect2D scissor{};
    scissor.offset = {0, 0};
    scissor.extent = {width_, height_};
    vkCmdSetScissor(cmd, 0, 1, &scissor);
    vkCmdDraw(cmd, 3, 1, 0, 0);

    vkCmdEndRendering(cmd);

    // Publish the volumetric result and history targets to the composite and
    // the next frame's history sampler.
    RendererUtils::transitionImageLayout(
        cmd, t.colorImage, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
        VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
        VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
        VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT);
    RendererUtils::transitionImageLayout(
        cmd, t.depthImage, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
        VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
        VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
        VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT);
    historyAvailable_ = historyValidNext_;
    return true;
}

VkImageView VolumetricSunlightRenderer::outputView(uint32_t frameIndex) const {
    return targets_[frameIndex % FRAMES].colorView;
}

void VolumetricSunlightRenderer::cleanup(VulkanApp* app) {
    destroyTargets(app);
    if (app) {
        for (Buffer& b : ubos_) {
            if (b.buffer != VK_NULL_HANDLE) app->destroyBuffer(b);
            b = {};
        }
        if (visibilityDummy_.buffer != VK_NULL_HANDLE) {
            app->destroyBuffer(visibilityDummy_);
            visibilityDummy_ = {};
        }
    } else {
        for (Buffer& b : ubos_) b = {};
        visibilityDummy_ = {};
    }
    sets_.fill(VK_NULL_HANDLE);
    if (app && emptySetLayout_ != VK_NULL_HANDLE)
        app->releaseDescriptorSetLayout(emptySetLayout_);
    emptySetLayout_ = VK_NULL_HANDLE;
    setLayout_ = VK_NULL_HANDLE;
    octreeLayout_ = VK_NULL_HANDLE;
    descriptorPool_ = VK_NULL_HANDLE;
    pipelineLayout_ = VK_NULL_HANDLE;
    pipeline_ = VK_NULL_HANDLE;
    sampler_ = VK_NULL_HANDLE;
    width_ = 0;
    height_ = 0;
    ready_ = false;
    active_ = false;
    wasEnabled_ = false;
    historyAvailable_ = false;
    historyValidNext_ = false;
}
