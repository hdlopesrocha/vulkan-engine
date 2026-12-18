#include "src/render/passes/brush/BrushSdfRenderer.hpp"
#include "src/render/scene/RendererUtils.hpp"
#include "src/render/scene/DescriptorWriter.hpp"
#include "src/render/scene/CommandBufferState.hpp"
#include "src/render/gpu/pipeline/ShaderStage.hpp"
#include <algorithm>
#include <cstddef>
#include <cstring>
#include <iostream>

BrushSdfRenderer::BrushSdfRenderer() {}
BrushSdfRenderer::~BrushSdfRenderer() {}

void BrushSdfRenderer::init(VulkanApp* app, uint32_t width, uint32_t height) {
    if (!app) return;

    createRenderTargets(app, width, height);

    // Per-frame params UBO + descriptor set (set=1 binding=0). The buffer is
    // host-visible and rewritten in place every frame (same pattern as the
    // main scene UBO) — no vkUpdateDescriptorSets in steady state.
    VkDescriptorSetLayout setLayout = app->getBrushParamsDescriptorSetLayout();
    for (uint32_t fi = 0; fi < BRUSH_FRAMES; ++fi) {
        paramsBuffers[fi] = app->createBuffer(
            sizeof(BrushSdfUBO), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        if (setLayout != VK_NULL_HANDLE) {
            paramsSets[fi] = app->createDescriptorSet(setLayout);
            if (paramsSets[fi] != VK_NULL_HANDLE && paramsBuffers[fi].buffer != VK_NULL_HANDLE) {
                DescriptorWriter(app->getDevice())
                    .writeBuffer(paramsSets[fi], 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                                 paramsBuffers[fi].buffer, 0, sizeof(BrushSdfUBO))
                    .flush();
            }
        }
    }

    // Compiled composite buffers (set=1 bindings 1..3). Fixed capacity means
    // the descriptor sets are written once at init and never rewritten while
    // frames are in flight; updates are in-place memcpy into coherent memory.
    for (uint32_t fi = 0; fi < BRUSH_FRAMES; ++fi) {
        const VkBufferUsageFlags storage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
        const VkMemoryPropertyFlags host =
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        compositeInstructions_[fi] = app->createBuffer(
            sizeof(CompositeInstruction) * kCompositeCapacity, storage, host);
        compositeParameters_[fi] = app->createBuffer(
            sizeof(glm::vec4) * kCompositeCapacity, storage, host);
        compositePrimitives_[fi] = app->createBuffer(
            sizeof(CompositePrimitiveGpu) * kCompositeCapacity, storage, host);
        if (paramsSets[fi] != VK_NULL_HANDLE) {
            DescriptorWriter(app->getDevice())
                .writeBuffer(paramsSets[fi], 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                             compositeInstructions_[fi].buffer, 0,
                             sizeof(CompositeInstruction) * kCompositeCapacity)
                .writeBuffer(paramsSets[fi], 2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                             compositeParameters_[fi].buffer, 0,
                             sizeof(glm::vec4) * kCompositeCapacity)
                .writeBuffer(paramsSets[fi], 3, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                             compositePrimitives_[fi].buffer, 0,
                             sizeof(CompositePrimitiveGpu) * kCompositeCapacity)
                .flush();
        }
        compositeInfo_[fi] = glm::uvec4(0u);
        compositeDirty_[fi] = false;
    }

    // Fullscreen raymarch pipeline. The brush pass owns its depth target
    // (front-surface hit) and writes gl_FragDepth for the composite's
    // obstacle test; hits are opaque, misses discard.
    try {
        ShaderStage vertStage(
            app->getOrCreateShaderModule("shaders/renderer/Fullscreen.vert.spv"),
            VK_SHADER_STAGE_VERTEX_BIT);
        ShaderStage fragStage(
            app->getOrCreateShaderModule("shaders/renderer/brush/BrushSdf.frag.spv"),
            VK_SHADER_STAGE_FRAGMENT_BIT);

        std::vector<VkDescriptorSetLayout> setLayouts;
        if (app->getDescriptorSetLayout() != VK_NULL_HANDLE)
            setLayouts.push_back(app->getDescriptorSetLayout());
        if (setLayout != VK_NULL_HANDLE)
            setLayouts.push_back(setLayout);

        GraphicsPipelineConfig cfg{};
        cfg.cullMode = VK_CULL_MODE_NONE;
        cfg.depthTestEnable = true;
        cfg.depthWriteEnable = true;
        cfg.depthCompareOp = VK_COMPARE_OP_LESS;
        cfg.colorFormats = { app->getSwapchainImageFormat() };
        cfg.depthFormat = VK_FORMAT_D32_SFLOAT;
        auto [pipe, layout] = app->createGraphicsPipeline(
            { vertStage.info, fragStage.info },
            std::vector<VkVertexInputBindingDescription>{},
            std::vector<VkVertexInputAttributeDescription>{},
            setLayouts, nullptr, cfg);
        pipeline = pipe;
        pipelineLayout = layout;
        vertStage.info.module = VK_NULL_HANDLE;
        fragStage.info.module = VK_NULL_HANDLE;
    } catch (const std::exception& e) {
        std::cerr << "[BrushSdfRenderer] shaders not available (" << e.what()
                  << "); brush preview disabled." << std::endl;
    }
}

void BrushSdfRenderer::cleanup(VulkanApp* app) {
    // Pipelines, layouts and buffers are registered with the app resource
    // manager at creation and destroyed by it at shutdown (same contract as
    // the other renderers). Only the offscreen targets are released here.
    destroyRenderTargets(app);
}

void BrushSdfRenderer::createRenderTargets(VulkanApp* app, uint32_t width, uint32_t height) {
    if (!app) return;
    width = (width == 0) ? 1u : width;
    height = (height == 0) ? 1u : height;
    VkDevice device = app->getDevice();
    auto createImage = [&](VkFormat format, VkImageUsageFlags usage, VkImageAspectFlags aspect,
                           VkImage& image, VmaAllocation& allocation, VkImageView& view) {
        VkDeviceMemory dummyMem = VK_NULL_HANDLE;
        RendererUtils::createImage2DWithVma(device, app, width, height, format, usage, aspect,
                                            "BrushSdfRenderer: brush", image, allocation, dummyMem, view);
    };
    VkFormat colorFormat = app->getSwapchainImageFormat();
    for (uint32_t i = 0; i < BRUSH_FRAMES; ++i) {
        createImage(colorFormat,
                    VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                    VK_IMAGE_ASPECT_COLOR_BIT,
                    colorImages[i], colorAllocations[i], colorImageViews[i]);
        createImage(VK_FORMAT_D32_SFLOAT,
                    VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                    VK_IMAGE_ASPECT_DEPTH_BIT,
                    depthImages[i], depthAllocations[i], depthImageViews[i]);
    }
    // Fresh images start UNDEFINED; the first barrier transitions explicitly.
    colorLayouts.fill(VK_IMAGE_LAYOUT_UNDEFINED);
    depthLayouts.fill(VK_IMAGE_LAYOUT_UNDEFINED);
}

void BrushSdfRenderer::destroyRenderTargets(VulkanApp* app) {
    if (!app) return;
    VkDevice device = app->getDevice();
    for (uint32_t i = 0; i < BRUSH_FRAMES; ++i) {
        if (colorImageViews[i] != VK_NULL_HANDLE) {
            if (app->resources.removeImageView(colorImageViews[i]))
                vkDestroyImageView(device, colorImageViews[i], nullptr);
            colorImageViews[i] = VK_NULL_HANDLE;
        }
        if (colorImages[i] != VK_NULL_HANDLE) {
            app->destroyImageWithVma(colorImages[i], colorAllocations[i], VK_NULL_HANDLE);
            colorImages[i] = VK_NULL_HANDLE;
            colorAllocations[i] = VK_NULL_HANDLE;
        }
        if (depthImageViews[i] != VK_NULL_HANDLE) {
            if (app->resources.removeImageView(depthImageViews[i]))
                vkDestroyImageView(device, depthImageViews[i], nullptr);
            depthImageViews[i] = VK_NULL_HANDLE;
        }
        if (depthImages[i] != VK_NULL_HANDLE) {
            app->destroyImageWithVma(depthImages[i], depthAllocations[i], VK_NULL_HANDLE);
            depthImages[i] = VK_NULL_HANDLE;
            depthAllocations[i] = VK_NULL_HANDLE;
        }
    }
    colorLayouts.fill(VK_IMAGE_LAYOUT_UNDEFINED);
    depthLayouts.fill(VK_IMAGE_LAYOUT_UNDEFINED);
}

void BrushSdfRenderer::onSwapchainResized(VulkanApp* app, uint32_t width, uint32_t height) {
    if (!app) return;
    destroyRenderTargets(app);
    createRenderTargets(app, width, height);
}

void BrushSdfRenderer::updateParams(uint32_t frameIndex, const BrushEntry& entry,
                                    const glm::vec3& sweepStart,
                                    const glm::vec3& boundsCenter, float boundsRadius,
                                    uint32_t width, uint32_t height,
                                    const glm::vec3& targetSweepStart) {
    const uint32_t fi = frameIndex % BRUSH_FRAMES;
    if (paramsBuffers[fi].mappedData == nullptr) return;

    BrushSdfUBO u{};
    // Same sampling-scale edge bevel as the CPU TetrahedronDistanceFunction:
    // one octree leaf cell, capped at 15% of the smallest model scale.
    // The preview and the applied octree field must agree, otherwise the
    // brush appears sharp while the painted result is beveled (or vice versa).
    auto tetraBevel = [](const glm::vec3& scale, float minSize) {
        const glm::vec3 a = glm::abs(scale);
        const float minScale = glm::min(glm::min(a.x, a.y), a.z);
        const float sampleSize = brushSdfSampleMinSize(11, scale, minSize);
        return glm::min(glm::max(sampleSize, 0.0f), 0.15f * minScale);
    };
    u.translate = glm::vec4(entry.translate, 1.0f);
    u.scale = glm::vec4(entry.scale, 0.0f);
    u.rotation = glm::vec4(entry.rot.x, entry.rot.y, entry.rot.z, entry.rot.w);

    // Primitive parameter packing, matching the CPU constructor arguments
    // (see src/geometry/sdf/BrushSdfFactory-style conventions in the *DistanceFunction
    // classes; documented in shaders/includes/brush/BrushSdf.glsl).
    switch (entry.sdfType) {
        case 2:  // Capsule
            u.params0 = glm::vec4(entry.capsuleA, entry.capsuleRadius);
            u.params1 = glm::vec4(entry.capsuleB, 0.0f);
            break;
        case 5:  // Torus
            u.params0 = glm::vec4(entry.torusRadii, 0.0f, 0.0f);
            break;
        case 8:  // Tapered cylinder
            u.params0 = glm::vec4(entry.taperedCylinderRadii, 0.0f, 0.0f);
            break;
        case 9:  // Tapered capsule
            u.params0 = glm::vec4(entry.capsuleA, entry.taperedCapsuleRadii.x);
            u.params1 = glm::vec4(entry.capsuleB, entry.taperedCapsuleRadii.y);
            break;
        case 12: // Prism
            u.params0 = glm::vec4(static_cast<float>(entry.prismSides),
                                  entry.prismRadius, entry.prismHalfDepth, 0.0f);
            break;
        default:
            break;
    }

    u.effect0 = glm::vec4(entry.effectAmplitude, entry.effectFrequency,
                          entry.effectThreshold, entry.effectCellSize);
    u.effect1 = glm::vec4(entry.effectBrightness, entry.effectContrast, 0.0f, 0.0f);
    u.sweepStart = glm::vec4(sweepStart, 1.0f);
    u.bounds = glm::vec4(boundsCenter, boundsRadius);
    u.flags = glm::uvec4(
        static_cast<uint32_t>(std::clamp(entry.sdfType, 0, 12)),
        entry.useEffect ? static_cast<uint32_t>(std::clamp(entry.effectType, 0, 5)) + 1u : 0u,
        static_cast<uint32_t>(entry.materialIndex < 0 ? 0 : entry.materialIndex),
        entry.sweepMode ? 1u : 0u);
    u.hsv = glm::vec4(entry.hsv, 1.0f);
    u.viewport = glm::vec4(static_cast<float>(width), static_cast<float>(height), 0.0f, 0.0f);

    // Target SDF for the two-SDF interpolation. Target effects are ignored;
    // only the primitive/transform/sweep are needed by the shader.
    const BrushSdfTarget& target = entry.interpolationTarget;
    u.interp = glm::vec4(entry.interpolationFactor,
                         entry.useInterpolation ? 1.0f : 0.0f, 0.0f, 0.0f);
    u.targetTranslate = glm::vec4(target.translate, 1.0f);
    u.targetScale = glm::vec4(target.scale, 0.0f);
    u.targetRotation = glm::vec4(target.rot.x, target.rot.y, target.rot.z, target.rot.w);
    switch (target.sdfType) {
        case 2:  // Capsule
            u.targetParams0 = glm::vec4(target.capsuleA, target.capsuleRadius);
            u.targetParams1 = glm::vec4(target.capsuleB, 0.0f);
            break;
        case 5:  // Torus
            u.targetParams0 = glm::vec4(target.torusRadii, 0.0f, 0.0f);
            break;
        case 8:  // Tapered cylinder
            u.targetParams0 = glm::vec4(target.taperedCylinderRadii, 0.0f, 0.0f);
            break;
        case 9:  // Tapered capsule
            u.targetParams0 = glm::vec4(target.capsuleA, target.taperedCapsuleRadii.x);
            u.targetParams1 = glm::vec4(target.capsuleB, target.taperedCapsuleRadii.y);
            break;
        case 12: // Prism
            u.targetParams0 = glm::vec4(static_cast<float>(target.prismSides),
                                        target.prismRadius, target.prismHalfDepth, 0.0f);
            break;
        default:
            break;
    }
    u.targetSweepStart = glm::vec4(target.sweepMode ? targetSweepStart : target.translate, 1.0f);
    u.targetFlags = glm::uvec4(
        static_cast<uint32_t>(std::clamp(target.sdfType, 0, 12)), 0u, 0u,
        target.sweepMode ? 1u : 0u);
    u.bevel = glm::vec4(tetraBevel(entry.scale, entry.minSize),
                        tetraBevel(target.scale, target.minSize), 0.0f, 0.0f);

    u.composite = compositeInfo_[fi];
    memcpy(paramsBuffers[fi].mappedData, &u, sizeof(u));
}

void BrushSdfRenderer::setCompositeProgram(uint32_t frameIndex,
                                           const CompiledCompositeBrush* program) {
    const uint32_t fi = frameIndex % BRUSH_FRAMES;
    glm::uvec4 info(0u);
    if (program && program->valid) {
        const size_t instructionCount = program->instructions.size();
        const size_t parameterCount = program->parameters.size();
        const size_t primitiveCount = program->primitives.size();
        if (instructionCount <= kCompositeCapacity &&
            parameterCount <= kCompositeCapacity &&
            primitiveCount <= kCompositeCapacity) {
            if (!program->instructions.empty()) {
                memcpy(compositeInstructions_[fi].mappedData, program->instructions.data(),
                       instructionCount * sizeof(CompositeInstruction));
            }
            if (parameterCount > 0) {
                memcpy(compositeParameters_[fi].mappedData, program->parameters.data(),
                       parameterCount * sizeof(glm::vec4));
            }
            if (primitiveCount > 0) {
                memcpy(compositePrimitives_[fi].mappedData, program->primitives.data(),
                       primitiveCount * sizeof(CompositePrimitiveGpu));
            }
            info = glm::uvec4(1u, static_cast<uint32_t>(instructionCount),
                              program->resultSlot, static_cast<uint32_t>(parameterCount));
            compositeDirty_[fi] = true;
        }
    }
    compositeInfo_[fi] = info;
    if (paramsBuffers[fi].mappedData != nullptr) {
        auto* word = reinterpret_cast<glm::uvec4*>(
            static_cast<uint8_t*>(paramsBuffers[fi].mappedData) + offsetof(BrushSdfUBO, composite));
        *word = info;
    }
}

void BrushSdfRenderer::recordPass(VulkanApp* app, VkCommandBuffer cmd, uint32_t frameIndex,
                                  VkDescriptorSet mainDs, VkBuffer mainUboBuffer) {
    if (!app || cmd == VK_NULL_HANDLE) return;
    const uint32_t fi = frameIndex % BRUSH_FRAMES;
    VkImage colorImg = colorImages[fi];
    VkImage depthImg = depthImages[fi];
    if (colorImg == VK_NULL_HANDLE || depthImg == VK_NULL_HANDLE) return;

    const uint32_t width = app->getWidth();
    const uint32_t height = app->getHeight();

    // ── Layout transitions: previous sampling -> attachments ──
    if (colorLayouts[fi] != VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL) {
        VkAccessFlags2 srcAccess = 0;
        VkPipelineStageFlags2 srcStage = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
        if (colorLayouts[fi] == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
            srcAccess = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
            srcStage = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        }
        RendererUtils::transitionImageLayout(cmd, colorImg,
            colorLayouts[fi], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            srcAccess, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
            srcStage, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT);
        colorLayouts[fi] = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    }
    if (depthLayouts[fi] != VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL) {
        VkAccessFlags2 srcAccess = 0;
        VkPipelineStageFlags2 srcStage = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
        if (depthLayouts[fi] == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
            srcAccess = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
            srcStage = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        }
        RendererUtils::transitionImageLayout(cmd, depthImg,
            depthLayouts[fi], VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
            srcAccess, VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
            srcStage, VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT,
            VK_IMAGE_ASPECT_DEPTH_BIT);
        depthLayouts[fi] = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    }

    if (pipeline == VK_NULL_HANDLE || pipelineLayout == VK_NULL_HANDLE) {
        // No pipeline (shaders missing): still transition the targets to the
        // sampled layout so the composite reads defined (cleared-next-frame)
        // content instead of an attachment-layout image.
        RendererUtils::transitionImageLayout(cmd, colorImg,
            VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            0, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
            VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT);
        colorLayouts[fi] = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        RendererUtils::transitionImageLayout(cmd, depthImg,
            VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            0, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
            VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
            VK_IMAGE_ASPECT_DEPTH_BIT);
        depthLayouts[fi] = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        return;
    }

    VkClearValue colorClear{};
    colorClear.color = {{0.0f, 0.0f, 0.0f, 0.0f}};
    VkClearValue depthClear{};
    depthClear.depthStencil = {1.0f, 0};

    // HOST->shader visibility for the two host-written UBOs this pass reads:
    // the main-scene UBO (camera rays) and the brush params (brush transform).
    // Both are memcpy'd on the recording thread just before this call; without
    // these barriers the fullscreen raymarch may sample last frame's camera
    // and the preview lags behind camera motion.
    {
        VkBufferMemoryBarrier2 barriers[5]{};
        uint32_t barrierCount = 0;
        if (mainUboBuffer != VK_NULL_HANDLE) {
            barriers[barrierCount].sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2;
            barriers[barrierCount].srcStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
            barriers[barrierCount].srcAccessMask = VK_ACCESS_2_HOST_WRITE_BIT;
            barriers[barrierCount].dstStageMask = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT |
                                                  VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
            barriers[barrierCount].dstAccessMask = VK_ACCESS_2_UNIFORM_READ_BIT;
            barriers[barrierCount].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barriers[barrierCount].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barriers[barrierCount].buffer = mainUboBuffer;
            barriers[barrierCount].offset = 0;
            barriers[barrierCount].size = VK_WHOLE_SIZE;
            ++barrierCount;
        }
        if (paramsBuffers[fi].buffer != VK_NULL_HANDLE) {
            barriers[barrierCount].sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2;
            barriers[barrierCount].srcStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
            barriers[barrierCount].srcAccessMask = VK_ACCESS_2_HOST_WRITE_BIT;
            barriers[barrierCount].dstStageMask = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT |
                                                  VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
            barriers[barrierCount].dstAccessMask = VK_ACCESS_2_UNIFORM_READ_BIT;
            barriers[barrierCount].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barriers[barrierCount].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barriers[barrierCount].buffer = paramsBuffers[fi].buffer;
            barriers[barrierCount].offset = 0;
            barriers[barrierCount].size = VK_WHOLE_SIZE;
            ++barrierCount;
        }
        // Compiled composition buffers are also host-written. Mark them
        // visible to fragment/compute shader reads once per upload; steady
        // frames skip these barriers entirely.
        if (compositeDirty_[fi]) {
            const Buffer* buffers[3] = {
                &compositeInstructions_[fi], &compositeParameters_[fi], &compositePrimitives_[fi]
            };
            for (const Buffer* buffer : buffers) {
                if (buffer->buffer == VK_NULL_HANDLE) continue;
                VkBufferMemoryBarrier2& barrier = barriers[barrierCount++];
                barrier = {};
                barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2;
                barrier.srcStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
                barrier.srcAccessMask = VK_ACCESS_2_HOST_WRITE_BIT;
                barrier.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT |
                                       VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
                barrier.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT;
                barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                barrier.buffer = buffer->buffer;
                barrier.offset = 0;
                barrier.size = VK_WHOLE_SIZE;
            }
        }
        if (barrierCount > 0) {
            VkDependencyInfo depInfo{};
            depInfo.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
            depInfo.bufferMemoryBarrierCount = barrierCount;
            depInfo.pBufferMemoryBarriers = barriers;
            vkCmdPipelineBarrier2(cmd, &depInfo);
        }
        compositeDirty_[fi] = false;
    }

    RendererUtils::beginColorDepthPass(cmd, colorImageViews[fi], depthImageViews[fi],
                                       width, height, colorClear, depthClear);

    if (cmdState) cmdState->bindGraphicsPipeline(cmd, pipeline);
    else vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);

    VkDescriptorSet sets[2] = { mainDs, paramsSets[fi] };
    uint32_t setCount = (sets[1] != VK_NULL_HANDLE) ? 2u : 1u;
    if (cmdState) cmdState->bindGraphicsDescriptorSets(cmd, pipelineLayout, 0, setCount, sets, 0, nullptr);
    else vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout, 0, setCount, sets, 0, nullptr);

    vkCmdDraw(cmd, 3, 1, 0, 0);
    vkCmdEndRendering(cmd);

    // ── Back to SHADER_READ_ONLY for the composite / debug views ──
    RendererUtils::transitionImageLayout(cmd, colorImg,
        VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
        VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT);
    colorLayouts[fi] = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    RendererUtils::transitionImageLayout(cmd, depthImg,
        VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
        VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT, VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
        VK_IMAGE_ASPECT_DEPTH_BIT);
    depthLayouts[fi] = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
}
