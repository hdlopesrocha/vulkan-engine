#include "SceneViewRenderer.hpp"

#include <cstring>
#include <iostream>
#include <stdexcept>

#include <glm/gtc/matrix_inverse.hpp>

#include "../../renderer/DescriptorWriter.hpp"
#include "../../renderer/FullscreenPipelineOpts.hpp"
#include "../../renderer/RendererUtils.hpp"
#include "../../renderer/SceneDescriptorLayout.hpp"
#include "../../ubo/UniformObject.hpp"

namespace {
struct ViewCompositeUbo {
    glm::mat4 invViewProjection{1.0f};
    glm::vec4 viewPosition{0.0f};
    glm::vec4 screenSize{1.0f, 1.0f, 0.0f, 0.0f};
};
static_assert(sizeof(ViewCompositeUbo) == 96,
              "SceneViewComposite UBO layout must match the shader block");

void beginCompositePass(VkCommandBuffer cmd, VkImageView colorView,
                        uint32_t width, uint32_t height) {
    VkRenderingAttachmentInfo color{};
    color.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    color.imageView = colorView;
    color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color.clearValue.color = {{0.0f, 0.0f, 0.0f, 1.0f}};

    VkRenderingInfo info{};
    info.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
    info.renderArea.offset = {0, 0};
    info.renderArea.extent = {width, height};
    info.layerCount = 1;
    info.colorAttachmentCount = 1;
    info.pColorAttachments = &color;
    vkCmdBeginRendering(cmd, &info);
}
} // namespace

void SceneViewRenderer::init(VulkanApp* app, SceneDescriptorLayout* sceneLayout) {
    app_ = app;
    sceneLayout_ = sceneLayout;
    if (!app_ || !sceneLayout_) return;

    colorFormat_ = app_->getSwapchainImageFormat();

    raymarch_ = std::make_unique<OctreeRaymarchRenderer>();
    raymarch_->init(app_);

    for (uint32_t i = 0; i < FRAMES; ++i) {
        VkBufferUsageFlags usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT |
                                   VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        mainUbos_[i] = app_->createBuffer(sizeof(UniformObject), usage,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        compositeUbos_[i] = app_->createBuffer(sizeof(ViewCompositeUbo), usage,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    }

    createMainDescriptorSets(app_);
    createCompositeResources(app_);

    VkSamplerCreateInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    si.magFilter = VK_FILTER_LINEAR;
    si.minFilter = VK_FILTER_LINEAR;
    si.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    si.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    si.maxLod = 0.0f;
    if (vkCreateSampler(app_->getDevice(), &si, nullptr, &sampler_) != VK_SUCCESS)
        throw std::runtime_error("SceneViewRenderer: vkCreateSampler failed");
    app_->resources.addSampler(sampler_, "SceneViewRenderer: sampler");
}

void SceneViewRenderer::createMainDescriptorSets(VulkanApp* app) {
    if (!app || !sceneLayout_) return;
    const VkDescriptorSetLayout layout = sceneLayout_->descriptorSetLayout();
    if (layout == VK_NULL_HANDLE) return;

    if (mainPool_ == VK_NULL_HANDLE) {
        VkDescriptorPoolSize sizes[] = {
            {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 16},
            {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 64},
            // FRAMES sets, each with every static storage-buffer binding
            // (materials, water, brush map, material-mix tables 15..18).
            {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 64},
        };
        VkDescriptorPoolCreateInfo pci{};
        pci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        pci.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT |
                    VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT;
        pci.maxSets = FRAMES;
        pci.poolSizeCount = static_cast<uint32_t>(std::size(sizes));
        pci.pPoolSizes = sizes;
        if (vkCreateDescriptorPool(app->getDevice(), &pci, nullptr, &mainPool_) != VK_SUCCESS) {
            std::cerr << "[SceneViewRenderer] main descriptor pool creation failed\n";
            return;
        }
        app->resources.addDescriptorPool(mainPool_, "SceneViewRenderer: mainPool");
    }

    VkDescriptorSetLayout layouts[FRAMES] = {layout, layout, layout};
    VkDescriptorSetAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    ai.descriptorPool = mainPool_;
    ai.descriptorSetCount = FRAMES;
    ai.pSetLayouts = layouts;
    if (vkAllocateDescriptorSets(app->getDevice(), &ai, mainSets_.data()) != VK_SUCCESS) {
        std::cerr << "[SceneViewRenderer] main descriptor set allocation failed\n";
        mainSets_.fill(VK_NULL_HANDLE);
        return;
    }

    // Copy the static scene bindings from the application set. Binding 0 and
    // the SSR sources 19/20 are redirected below.
    // Include binding 18: the explicit Texture Mixer table used by materials
    // whose brush resolves to a weighted texture blend (e.g. Grass/Sand).
    const uint32_t copiedBindings[] = {1, 2, 3, 5, 6, 7, 10, 12, 13, 14, 15, 16, 17, 18,
                                       19, 20, 27, 28, 42, 43, 44, 45};
    VkCopyDescriptorSet copies[FRAMES][std::size(copiedBindings)]{};
    uint32_t copyCount = 0;
    for (uint32_t fi = 0; fi < FRAMES; ++fi) {
        VkDescriptorSet source = app->getMainDescriptorSetForFrame(fi);
        if (source == VK_NULL_HANDLE || mainSets_[fi] == VK_NULL_HANDLE) continue;
        for (uint32_t b = 0; b < std::size(copiedBindings); ++b) {
            VkCopyDescriptorSet& c = copies[fi][b];
            c.sType = VK_STRUCTURE_TYPE_COPY_DESCRIPTOR_SET;
            c.srcSet = source;
            c.srcBinding = copiedBindings[b];
            c.dstSet = mainSets_[fi];
            c.dstBinding = copiedBindings[b];
            c.descriptorCount = 1;
            ++copyCount;
        }
        DescriptorWriter writer(app->getDevice());
        writer.writeBuffer(mainSets_[fi], 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                           mainUbos_[fi].buffer, 0, sizeof(UniformObject));
        writer.flush();
    }
    if (copyCount > 0) {
        std::vector<VkCopyDescriptorSet> flat;
        flat.reserve(copyCount);
        for (uint32_t fi = 0; fi < FRAMES; ++fi)
            for (uint32_t b = 0; b < std::size(copiedBindings); ++b)
                if (copies[fi][b].srcSet != VK_NULL_HANDLE) flat.push_back(copies[fi][b]);
        vkUpdateDescriptorSets(app->getDevice(), 0, nullptr,
                               static_cast<uint32_t>(flat.size()), flat.data());
    }
}

void SceneViewRenderer::refreshSceneBindings(VulkanApp* app) {
    if (!app || mainPool_ == VK_NULL_HANDLE) return;
    // Do NOT vkFreeDescriptorSets here: a scene-view command buffer may still
    // reference the old sets (the caller's device idle covers submitted work,
    // but a recorded/pending buffer can outlive it). Retire the whole pool and
    // allocate a fresh one; the old pool is destroyed only after every pending
    // command buffer has completed.
    VkDescriptorPool oldPool = mainPool_;
    mainPool_ = VK_NULL_HANDLE;
    mainSets_.fill(VK_NULL_HANDLE);
    createMainDescriptorSets(app);
    if (oldPool != VK_NULL_HANDLE) {
        app->resources.removeDescriptorPool(oldPool);
        app->deferDestroyUntilAllPending(
            [dev = app->getDevice(), oldPool]() {
                if (oldPool != VK_NULL_HANDLE)
                    vkDestroyDescriptorPool(dev, oldPool, nullptr);
            });
    }
    // SSR bindings follow the new target images.
    if (width_ > 0 && height_ > 0) {
        for (uint32_t fi = 0; fi < FRAMES; ++fi) {
            const uint32_t prev = (fi + FRAMES - 1) % FRAMES;
            DescriptorWriter writer(app->getDevice());
            writer.writeImage(mainSets_[fi], 19, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                              sampler_, targets_[prev].colorView,
                              VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            writer.writeImage(mainSets_[fi], 20, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                              sampler_, targets_[prev].depthView,
                              VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            writer.flush();
        }
    }
}

void SceneViewRenderer::createCompositeResources(VulkanApp* app) {
    VkDescriptorSetLayoutBinding bindings[3]{};
    bindings[0].binding = 0;
    bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[0].descriptorCount = 1;
    bindings[0].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    bindings[1].binding = 1;
    bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[1].descriptorCount = 1;
    bindings[1].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    bindings[2].binding = 2;
    bindings[2].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    bindings[2].descriptorCount = 1;
    bindings[2].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    VkDescriptorSetLayoutCreateInfo layoutInfo{};
    layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layoutInfo.bindingCount = 3;
    layoutInfo.pBindings = bindings;
    if (vkCreateDescriptorSetLayout(app->getDevice(), &layoutInfo, nullptr,
                                    &compositeLayout_) != VK_SUCCESS)
        throw std::runtime_error("SceneViewRenderer: composite set layout failed");
    app->resources.addDescriptorSetLayout(compositeLayout_,
                                          "SceneViewRenderer: compositeLayout");

    VkPipelineLayoutCreateInfo pli{};
    pli.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pli.setLayoutCount = 1;
    pli.pSetLayouts = &compositeLayout_;
    if (vkCreatePipelineLayout(app->getDevice(), &pli, nullptr,
                               &compositePipelineLayout_) != VK_SUCCESS)
        throw std::runtime_error("SceneViewRenderer: composite pipeline layout failed");
    app->resources.addPipelineLayout(compositePipelineLayout_,
                                     "SceneViewRenderer: compositePipelineLayout");

    VkDescriptorPoolSize sizes[] = {
        {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2 * FRAMES},
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, FRAMES},
    };
    VkDescriptorPoolCreateInfo pci{};
    pci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pci.maxSets = FRAMES;
    pci.poolSizeCount = static_cast<uint32_t>(std::size(sizes));
    pci.pPoolSizes = sizes;
    if (vkCreateDescriptorPool(app->getDevice(), &pci, nullptr, &compositePool_) != VK_SUCCESS)
        throw std::runtime_error("SceneViewRenderer: composite pool failed");
    app->resources.addDescriptorPool(compositePool_, "SceneViewRenderer: compositePool");

    VkDescriptorSetLayout layouts[FRAMES] = {compositeLayout_, compositeLayout_,
                                             compositeLayout_};
    VkDescriptorSetAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    ai.descriptorPool = compositePool_;
    ai.descriptorSetCount = FRAMES;
    ai.pSetLayouts = layouts;
    if (vkAllocateDescriptorSets(app->getDevice(), &ai, compositeSets_.data()) != VK_SUCCESS)
        throw std::runtime_error("SceneViewRenderer: composite set allocation failed");

    VkShaderModule vert = app->getOrCreateShaderModule("shaders/renderer/Fullscreen.vert.spv");
    VkShaderModule frag = app->getOrCreateShaderModule(
        "shaders/renderer/sceneview/SceneViewComposite.frag.spv");
    std::vector<VkPipelineShaderStageCreateInfo> stages = {
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0,
         VK_SHADER_STAGE_VERTEX_BIT, vert, "main", nullptr},
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0,
         VK_SHADER_STAGE_FRAGMENT_BIT, frag, "main", nullptr},
    };
    RendererUtils::FullscreenPipelineOpts opts{};
    opts.descriptorBuffer = false;
    compositePipeline_ = RendererUtils::buildFullscreenPipeline(
        app->getDevice(), app, colorFormat_, VK_FORMAT_UNDEFINED,
        compositePipelineLayout_, stages, opts, "SceneViewRenderer: compositePipeline");
    vert = VK_NULL_HANDLE;
    frag = VK_NULL_HANDLE;
}

void SceneViewRenderer::destroyImages(VulkanApp* app, TargetSet& t) {
    if (!app) return;
    VkDevice device = app->getDevice();
    auto drop = [&](VkImageView view, VkImage image, VmaAllocation alloc) {
        if (view != VK_NULL_HANDLE) {
            vkDestroyImageView(device, view, nullptr);
            app->resources.removeImageView(view);
        }
        if (image != VK_NULL_HANDLE) {
            vmaDestroyImage(app->getVmaAllocator(), image, alloc);
            app->resources.removeImage(image);
        }
    };
    drop(t.colorView, t.color, t.colorAlloc);
    drop(t.depthView, t.depth, t.depthAlloc);
    drop(t.finalView, t.final, t.finalAlloc);
    t = TargetSet{};
}

void SceneViewRenderer::destroyTargets(VulkanApp* app) {
    for (TargetSet& t : targets_) destroyImages(app, t);
}

void SceneViewRenderer::resize(VulkanApp* app, uint32_t width, uint32_t height) {
    if (!app || !raymarch_) return;
    if (width == width_ && height == height_ && targets_[0].color != VK_NULL_HANDLE)
        return;
    if (width < 16 || height < 16) return;

    app->deviceWaitIdle();
    destroyTargets(app);
    width_ = width;
    height_ = height;
    colorFormat_ = app->getSwapchainImageFormat();
    // The per-pane raymarch renderer owns per-frame hit-record and visibility
    // maps at the pane extent; the main renderer's swapchain resize never
    // reaches a scene window, so publish the pane size here while idle.
    if (raymarch_) raymarch_->onSwapchainResized(app, width, height);

    for (TargetSet& t : targets_) {
        RendererUtils::createImage2DWithVma(
            app->getDevice(), app, width, height, colorFormat_,
            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
            VK_IMAGE_ASPECT_COLOR_BIT, "SceneView: color", t.color,
            t.colorAlloc, t.colorMemory, t.colorView);
        RendererUtils::createImage2DWithVma(
            app->getDevice(), app, width, height, VK_FORMAT_D32_SFLOAT,
            VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
            VK_IMAGE_ASPECT_DEPTH_BIT, "SceneView: depth", t.depth,
            t.depthAlloc, t.depthMemory, t.depthView);
        RendererUtils::createImage2DWithVma(
            app->getDevice(), app, width, height, colorFormat_,
            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
            VK_IMAGE_ASPECT_COLOR_BIT, "SceneView: final", t.final,
            t.finalAlloc, t.finalMemory, t.finalView);
    }

    // Seed every target in SHADER_READ_ONLY so the first SSR sample has a valid
    // layout (contents are irrelevant for the first frame).
    app->runSingleTimeCommands([&](VkCommandBuffer cmd) {
        for (TargetSet& t : targets_) {
            app->recordTransitionImageLayoutLayer(
                cmd, t.color, colorFormat_, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 0, 1);
            app->recordTransitionImageLayoutLayer(
                cmd, t.depth, VK_FORMAT_D32_SFLOAT, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 0, 1);
            app->recordTransitionImageLayoutLayer(
                cmd, t.final, colorFormat_, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 0, 1);
        }
    });

    for (uint32_t fi = 0; fi < FRAMES; ++fi) {
        if (mainSets_[fi] == VK_NULL_HANDLE) continue;
        const uint32_t prev = (fi + FRAMES - 1) % FRAMES;
        DescriptorWriter writer(app->getDevice());
        writer.writeImage(mainSets_[fi], 19, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                          sampler_, targets_[prev].colorView,
                          VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        writer.writeImage(mainSets_[fi], 20, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                          sampler_, targets_[prev].depthView,
                          VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        writer.flush();
    }
}

void SceneViewRenderer::setTable(std::shared_ptr<const OctreeRaymarchTable> table,
                               uint64_t version) {
    table_ = std::move(table);
    tableVersion_ = version;
    hasTable_ = table_ && !table_->nodes.empty() && !table_->layerRoots.empty();
}

void SceneViewRenderer::uploadTable(uint32_t frameIndex) {
    if (!raymarch_ || !hasTable_ || !table_) return;
    raymarch_->upload(frameIndex, *table_);
}

void SceneViewRenderer::writeFrameUbo(uint32_t frameIndex, const UniformObject& base,
                                      const glm::mat4& viewProjection,
                                      const glm::vec3& viewPosition) {
    const uint32_t fi = frameIndex % FRAMES;
    debugMode_ = base.debugMode;
    if (mainUbos_[fi].mappedData) {
        UniformObject u = base;
        u.viewProjection = viewProjection;
        u.invViewProjection = glm::inverse(viewProjection);
        u.viewPosition = viewPosition;
        std::memcpy(mainUbos_[fi].mappedData, &u, sizeof(UniformObject));
    }
    if (compositeUbos_[fi].mappedData) {
        ViewCompositeUbo u{};
        u.invViewProjection = glm::inverse(viewProjection);
        u.viewPosition = glm::vec4(viewPosition, 1.0f);
        u.screenSize = glm::vec4(static_cast<float>(width_),
                                 static_cast<float>(height_), 0.0f, 0.0f);
        std::memcpy(compositeUbos_[fi].mappedData, &u, sizeof(ViewCompositeUbo));
    }
}

void SceneViewRenderer::updateCompositeDescriptor(uint32_t frameIndex,
                                                  VkImageView skyView) {
    if (!app_ || compositeSets_[frameIndex] == VK_NULL_HANDLE) return;
    const uint32_t fi = frameIndex % FRAMES;
    DescriptorWriter writer(app_->getDevice());
    writer.writeImage(compositeSets_[fi], 0,
                      VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, sampler_,
                      targets_[fi].colorView,
                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    writer.writeImage(compositeSets_[fi], 1,
                      VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, sampler_,
                      skyView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    writer.writeBuffer(compositeSets_[fi], 2, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                       compositeUbos_[fi].buffer, 0, sizeof(ViewCompositeUbo));
    writer.flush();
}

void SceneViewRenderer::transitionTargetsToRead(VulkanApp* app,
                                                uint32_t frameIndex) {
    const uint32_t fi = frameIndex % FRAMES;
    TargetSet& t = targets_[fi];
    // Color/depth were just written; final is about to be written.
    (void)t;
}

void SceneViewRenderer::record(VkCommandBuffer cmd, VulkanApp* app,
                               uint32_t frameIndex, VkImageView skyView,
                               VkDescriptorSet brushSet) {
    if (!app || cmd == VK_NULL_HANDLE || width_ == 0 || height_ == 0) return;
    const uint32_t fi = frameIndex % FRAMES;
    TargetSet& t = targets_[fi];
    if (t.colorView == VK_NULL_HANDLE || t.finalView == VK_NULL_HANDLE) return;

    updateCompositeDescriptor(fi, skyView);

    const bool raymarchReady =
        raymarch_ && hasTable_ && mainSets_[fi] != VK_NULL_HANDLE;
    if (raymarchReady) {
        raymarch_->recordDerive(cmd, fi);
    }

    app->recordTransitionImageLayoutLayer(
        cmd, t.color, colorFormat_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, 1, 0, 1);
    app->recordTransitionImageLayoutLayer(
        cmd, t.depth, VK_FORMAT_D32_SFLOAT,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, 1, 0, 1);

    const bool telemetry =
        OctreeRaymarchRenderer::needsMarchTelemetry(debugMode_);
    bool split = false;
    if (raymarchReady && !telemetry) {
        split = raymarch_->recordTraversalPass(
            cmd, app, fi, width_, height_, t.depthView, mainSets_[fi], brushSet,
            debugMode_);
    }

    VkClearValue colorClear{};
    colorClear.color = {{0.0f, 0.0f, 0.0f, 0.0f}};
    VkClearValue depthClear{};
    depthClear.depthStencil = {1.0f, 0};
    if (split) {
        RendererUtils::beginColorDepthPassLoadDepth(
            cmd, t.colorView, t.depthView, width_, height_, colorClear);
    } else {
        RendererUtils::beginColorDepthPass(cmd, t.colorView, t.depthView,
                                            width_, height_, colorClear, depthClear);
    }
    if (split) {
        raymarch_->drawShading(cmd, app, fi, width_, height_, mainSets_[fi], brushSet);
    } else if (raymarchReady && telemetry) {
        raymarch_->drawTelemetry(cmd, app, fi, width_, height_, mainSets_[fi],
                                 brushSet, debugMode_);
    }
    // If neither path ran (normal split unavailable), the renderer already
    // logged once; leave the cleared colour/depth so the composite fills sky.
    vkCmdEndRendering(cmd);

    app->recordTransitionImageLayoutLayer(
        cmd, t.color, colorFormat_, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 0, 1);
    app->recordTransitionImageLayoutLayer(
        cmd, t.depth, VK_FORMAT_D32_SFLOAT,
        VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 0, 1);

    app->recordTransitionImageLayoutLayer(
        cmd, t.final, colorFormat_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, 1, 0, 1);
    beginCompositePass(cmd, t.finalView, width_, height_);

    VkViewport vp{};
    vp.width = static_cast<float>(width_);
    vp.height = static_cast<float>(height_);
    vp.maxDepth = 1.0f;
    vkCmdSetViewport(cmd, 0, 1, &vp);
    VkRect2D scissor{};
    scissor.extent = {width_, height_};
    vkCmdSetScissor(cmd, 0, 1, &scissor);

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, compositePipeline_);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                            compositePipelineLayout_, 0, 1,
                            &compositeSets_[fi], 0, nullptr);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    vkCmdEndRendering(cmd);

    app->recordTransitionImageLayoutLayer(
        cmd, t.final, colorFormat_, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 0, 1);
}

VkImageView SceneViewRenderer::finalView(uint32_t frameIndex) const {
    return targets_[frameIndex % FRAMES].finalView;
}

void SceneViewRenderer::cleanup(VulkanApp* app) {
    if (!app) return;
    app->waitForFrameFences();
    app->waitForAllPendingCommandBuffers();
    destroyTargets(app);
    if (raymarch_) {
        raymarch_->cleanup(app);
        raymarch_.reset();
    }
    if (mainPool_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(app->getDevice(), mainPool_, nullptr);
        app->resources.removeDescriptorPool(mainPool_);
        mainPool_ = VK_NULL_HANDLE;
        mainSets_.fill(VK_NULL_HANDLE);
    }
    for (Buffer& b : mainUbos_) {
        if (b.buffer != VK_NULL_HANDLE) app->destroyBuffer(b);
    }
    for (Buffer& b : compositeUbos_) {
        if (b.buffer != VK_NULL_HANDLE) app->destroyBuffer(b);
    }
    if (compositePool_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(app->getDevice(), compositePool_, nullptr);
        app->resources.removeDescriptorPool(compositePool_);
        compositePool_ = VK_NULL_HANDLE;
        compositeSets_.fill(VK_NULL_HANDLE);
    }
    if (compositePipeline_ != VK_NULL_HANDLE) {
        vkDestroyPipeline(app->getDevice(), compositePipeline_, nullptr);
        app->resources.removePipeline(compositePipeline_);
        compositePipeline_ = VK_NULL_HANDLE;
    }
    if (compositePipelineLayout_ != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(app->getDevice(), compositePipelineLayout_, nullptr);
        app->resources.removePipelineLayout(compositePipelineLayout_);
        compositePipelineLayout_ = VK_NULL_HANDLE;
    }
    if (compositeLayout_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(app->getDevice(), compositeLayout_, nullptr);
        app->resources.removeDescriptorSetLayout(compositeLayout_);
        compositeLayout_ = VK_NULL_HANDLE;
    }
    if (sampler_ != VK_NULL_HANDLE) {
        vkDestroySampler(app->getDevice(), sampler_, nullptr);
        app->resources.removeSampler(sampler_);
        sampler_ = VK_NULL_HANDLE;
    }
}
