#include "src/render/passes/debug/DebugSDFRenderer.hpp"
#include "src/render/passes/indirect/IndirectRenderer.hpp"
#include "src/render/scene/DescriptorAllocator.hpp"
#include "src/render/scene/DescriptorWriter.hpp"
#include "src/render/scene/RendererUtils.hpp"
#include "src/render/gpu/pipeline/ShaderStage.hpp"
#include "src/core/io/FileReader.hpp"
#include "src/core/math/geometry/Geometry.hpp"
#include <glm/gtc/matrix_transform.hpp>
#include <cstring>
#include <iostream>
#include <cmath>
#include <utility>
#include <algorithm>
#include <vulkan/vulkan_core.h>
#include "src/render/gpu/includes/shader/locations.hpp"

// A storage buffer binding may not exceed VkPhysicalDeviceLimits::maxStorageBufferRange
DebugSDFRenderer::DebugSDFRenderer() {}

DebugSDFRenderer::~DebugSDFRenderer() { cleanup(nullptr); }

void DebugSDFRenderer::init(VulkanApp* app) {
    createCubeBuffers(app);
    createDescriptorSet(app);

    vertModule = app->getOrCreateShaderModule("shaders/renderer/debug/DebugSDFRenderer.vert.spv");
    fragModule = app->getOrCreateShaderModule("shaders/renderer/debug/DebugSDFRenderer.frag.spv");

    createCullResources(app);

    ShaderStage vertStage(vertModule, VK_SHADER_STAGE_VERTEX_BIT);
    ShaderStage fragStage(fragModule, VK_SHADER_STAGE_FRAGMENT_BIT);

    std::vector<VkDescriptorSetLayout> setLayouts = {
        app->getDescriptorSetLayout(),
        descriptorSetLayout
    };

    GraphicsPipelineConfig cfg{};
    cfg.cullMode = VK_CULL_MODE_NONE;
    cfg.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    auto [pipelineHandle, layoutHandle] = app->createGraphicsPipeline(
        { vertStage.info, fragStage.info },
        std::vector<VkVertexInputBindingDescription>{
            VkVertexInputBindingDescription{0, sizeof(CubeVertex), VK_VERTEX_INPUT_RATE_VERTEX}
        },
        {
            VkVertexInputAttributeDescription{ATTR_POS, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(CubeVertex, position)},
            VkVertexInputAttributeDescription{ATTR_COLOR, 0, VK_FORMAT_R32_UINT, offsetof(CubeVertex, cornerIndex)}
        },
        setLayouts,
        nullptr,
        cfg
    );

    pipeline = pipelineHandle;
    pipelineLayout = layoutHandle;
}

void DebugSDFRenderer::createCubeBuffers(VulkanApp* app) {
    const std::vector<CubeVertex> vertices = {
        {{0.0f, 0.0f, 0.0f}, 0}, {{0.0f, 0.0f, 1.0f}, 1}, {{0.0f, 1.0f, 1.0f}, 3}, {{0.0f, 1.0f, 0.0f}, 2},
        {{1.0f, 0.0f, 0.0f}, 4}, {{1.0f, 1.0f, 0.0f}, 6}, {{1.0f, 1.0f, 1.0f}, 7}, {{1.0f, 0.0f, 1.0f}, 5},
        {{0.0f, 0.0f, 0.0f}, 0}, {{1.0f, 0.0f, 0.0f}, 4}, {{1.0f, 0.0f, 1.0f}, 5}, {{0.0f, 0.0f, 1.0f}, 1},
        {{0.0f, 1.0f, 0.0f}, 2}, {{0.0f, 1.0f, 1.0f}, 3}, {{1.0f, 1.0f, 1.0f}, 7}, {{1.0f, 1.0f, 0.0f}, 6},
        {{0.0f, 0.0f, 0.0f}, 0}, {{0.0f, 1.0f, 0.0f}, 2}, {{1.0f, 1.0f, 0.0f}, 6}, {{1.0f, 0.0f, 0.0f}, 4},
        {{0.0f, 0.0f, 1.0f}, 1}, {{1.0f, 0.0f, 1.0f}, 5}, {{1.0f, 1.0f, 1.0f}, 7}, {{0.0f, 1.0f, 1.0f}, 3}
    };

    std::vector<uint32_t> indices;
    appendCubeQuadIndices(indices);

    // Upload via the async transfer path (graphics-family transfer queue when
    // available, else main graphics queue). The completion semaphore is
    // registered so drawFrame waits for the copy before the buffers are first
    // consumed. A dedicated transfer-family queue is deliberately not used
    // (documented RADV/RENOIR GPUVM-instability safety net in VulkanApp.cpp).
    vertexBuffer = app->createDeviceLocalBufferAsync(vertices.data(),
        vertices.size() * sizeof(CubeVertex),
        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, nullptr);
    indexBuffer = app->createDeviceLocalBufferAsync(indices.data(),
        indices.size() * sizeof(uint32_t),
        VK_BUFFER_USAGE_INDEX_BUFFER_BIT, nullptr);
    indexCount = static_cast<uint32_t>(indices.size());
}

void DebugSDFRenderer::createDescriptorSet(VulkanApp* app) {
    DescriptorAllocator descAlloc{app->getDevice(), app};

    VkDescriptorSetLayoutBinding instanceBinding{};
    instanceBinding.binding = 0;
    instanceBinding.descriptorCount = 1;
    instanceBinding.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    instanceBinding.pImmutableSamplers = nullptr;
    instanceBinding.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;

    // Binding 0 carries UPDATE_AFTER_BIND_BIT so a set can be (re)written when its
    // instance buffer is (re)allocated without tripping the "in use by pending CB"
    // rule. In practice each set is written only on (re)allocation, not per-frame.
    VkDescriptorBindingFlags instanceBindingFlags[] = {VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT};

    descriptorSetLayout = descAlloc.createLayout(
        &instanceBinding, 1,
        VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT,
        instanceBindingFlags,
        "DebugSDFRenderer: descriptorSetLayout");

    VkDescriptorPoolSize poolSize = {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SDF_CULL_FRAMES};
    descriptorPool = descAlloc.createPool(
        &poolSize, 1, SDF_CULL_FRAMES,
        VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT | VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT,
        "DebugSDFRenderer: descriptorPool");

    // One set per cull frame; each is written in ensureCullCapacity() to point at
    // that cull frame's instance buffer.
    descAlloc.allocateSets(descriptorPool, descriptorSetLayout, SDF_CULL_FRAMES, sdfInstanceSets.data(),
        "DebugSDFRenderer: sdfInstanceSet");
}

void DebugSDFRenderer::createCullResources(VulkanApp* app) {
    cullApp_ = app;
    // vkCmdDrawIndexedIndirectCount is core since Vulkan 1.2 — called
    // directly (see VulkanApp::createLogicalDevice drawIndirectCount check).
}

void DebugSDFRenderer::ensureCullCapacity(uint32_t frame, uint32_t cubeCount) {
    CullFrame& cf = cullFrames[frame];
    if (cubeCount <= cf.capacity) return;

    // Grow with headroom; destroy old buffers (deferred to frame fence by app).
    uint32_t newCap = cubeCount + cubeCount / 4 + 64;
    // The instance buffer is bound with VK_WHOLE_SIZE, which must not exceed
    // maxStorageBufferRange. Clamp so the descriptor write stays valid.
    const size_t maxFit = static_cast<size_t>(cullApp_->getMaxStorageBufferRange()) / sizeof(InstanceData);
    if (newCap > maxFit) newCap = static_cast<uint32_t>(maxFit);
    VulkanApp* app = nullptr; // not needed; use stored device via resources
    (void)app;

    auto makeBuf = [&](VkDeviceSize bytes, VkBufferUsageFlags usage) -> Buffer {
        // app pointer is captured lazily; ensureCullCapacity is only called from
        // prepareCull which has the command buffer but not the app. We stash the
        // app in createCullResources via a member.
        return cullApp_->createBuffer(bytes, usage,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    };

    if (cf.instance.buffer != VK_NULL_HANDLE) cullApp_->resources.removeBufferVma(cf.instance.buffer, cf.instance.allocation);

    cf.instance = makeBuf(newCap * sizeof(InstanceData),
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    cf.capacity = newCap;

    // Point this cull frame's dedicated instance descriptor set at the new buffer.
    // Done only on (re)allocation, never per-frame, so it can't race with an
    // in-flight command buffer that references a different cull frame's set.
    DescriptorWriter writer(cullApp_->getDevice());
    writer.writeBuffer(sdfInstanceSets[frame], 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                       cf.instance.buffer, 0, VK_WHOLE_SIZE);
    writer.flush();
}

void DebugSDFRenderer::writeCullFrameData(uint32_t frame, uint32_t cubeCount) {
    CullFrame& cf = cullFrames[frame];
    if (cf.capacity == 0 || cf.instance.mappedData == nullptr)
        return;

    auto* inst = static_cast<InstanceData*>(cf.instance.mappedData);

    const uint32_t n = std::min(cubeCount, cf.capacity);
    for (uint32_t i = 0; i < n; i++) {
        const CubeSDF& cube = activeCubes[i];

        glm::vec3 minp = cube.cube.getMin();
        glm::vec3 len = cube.cube.getLength();

        inst[i].model = glm::translate(glm::mat4(1.0f), minp) * glm::scale(glm::mat4(1.0f), len);
        inst[i].sdf0 = glm::vec4(cube.sdf[0], cube.sdf[1], cube.sdf[2], cube.sdf[3]);
        inst[i].sdf1 = glm::vec4(cube.sdf[4], cube.sdf[5], cube.sdf[6], cube.sdf[7]);
        inst[i].meta = glm::vec4(static_cast<float>(cube.brushIndex), 0.0f, 0.0f, 0.0f);
    }
}

void DebugSDFRenderer::prepareCull(VkCommandBuffer cmd) {
    // NOTE: the SDF cube frustum cull + compaction is performed by the SOLID
    // IndirectRenderer's prepareCull (IndirectRenderer.comp) in the SAME dispatch as the
    // terrain. Here we only upload the per-cube instance payload (model + sdf
    // values) so the SDF vertex shader can read instances[localIdx]; the visible
    // DrawCmd stream + count live in the terrain IR's SDF output buffers.
    if (pipeline == VK_NULL_HANDLE) return;

    // activeCubes was assembled in registerToIndirect() from the SAME snapshot that
    // feeds the terrain IR's SDF cull dispatch this frame, so its order/count
    // already exactly match the indirect draw's firstInstance indices. Do NOT
    // re-snapshot nodeDebugSDFCubes here: a concurrent chunk update between the two
    // calls would reshuffle the unordered_map and desync instance index -> cube.

    if (activeCubes.empty()) {
        hasCubes_ = false;
        return;
    }
    hasCubes_ = true;

    const uint32_t f = currentCullFrame % SDF_CULL_FRAMES;
    const uint32_t count = static_cast<uint32_t>(activeCubes.size());
    ensureCullCapacity(f, count);
    writeCullFrameData(f, count); // writes cf.instance (indexed by cube order == SDF-local index)

    CullFrame& cf = cullFrames[f];

    // HOST writes (instance payload) → VERTEX reads.
    VkBufferMemoryBarrier2 b{};
    b.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2;
    b.srcStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    b.srcAccessMask = VK_ACCESS_2_HOST_WRITE_BIT;
    b.dstStageMask = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT;
    b.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.buffer = cf.instance.buffer;
    b.offset = 0;
    b.size = VK_WHOLE_SIZE;
    VkDependencyInfo dep{};
    dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dep.bufferMemoryBarrierCount = 1;
    dep.pBufferMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &dep);
}

void DebugSDFRenderer::render(VulkanApp* app, VkCommandBuffer& cmd, VkDescriptorSet mainDescriptorSet, uint32_t frameIdx, bool enabled) {
    if (pipeline == VK_NULL_HANDLE || pipelineLayout == VK_NULL_HANDLE) return;

    VkImageView colorView = getSdfColorView(frameIdx);
    VkImageView depthView = getSdfDepthView(frameIdx);
    if (colorView == VK_NULL_HANDLE || depthView == VK_NULL_HANDLE) return;

    VkImage colorImg = getSdfColorImage(frameIdx);
    VkImage depthImg = getSdfDepthImage(frameIdx);
    VkImageLayout colorOld = getSdfColorLayout(frameIdx);
    VkImageLayout depthOld = getSdfDepthLayout(frameIdx);
    app->recordTransitionImageLayoutLayer(cmd, colorImg, app->getSwapchainImageFormat(), colorOld, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, 1, 0, 1);
    app->recordTransitionImageLayoutLayer(cmd, depthImg, VK_FORMAT_D32_SFLOAT, depthOld, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, 1, 0, 1);
    setSdfColorLayout(frameIdx, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    setSdfDepthLayout(frameIdx, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);

    const uint32_t w = static_cast<uint32_t>(app->getWidth());
    const uint32_t h = static_cast<uint32_t>(app->getHeight());

    VkClearValue sdfColorClear{}; sdfColorClear.color = {{0.0f, 0.0f, 0.0f, 0.0f}};
    VkClearValue sdfDepthClear{}; sdfDepthClear.depthStencil = {1.0f, 0};
    RendererUtils::beginColorDepthPass(cmd, colorView, depthView, w, h, sdfColorClear, sdfDepthClear);

    // Nothing to draw (disabled, no cubes, or missing buffers): clear only, then resolve to SRO.
    if (!enabled || !hasCubes_ || vertexBuffer.buffer == VK_NULL_HANDLE ||
        indexBuffer.buffer == VK_NULL_HANDLE || indexCount == 0) {
        vkCmdEndRendering(cmd);
        app->recordTransitionImageLayoutLayer(cmd, colorImg, app->getSwapchainImageFormat(), VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 0, 1);
        app->recordTransitionImageLayoutLayer(cmd, depthImg, VK_FORMAT_D32_SFLOAT, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 0, 1);
        setSdfColorLayout(frameIdx, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        setSdfDepthLayout(frameIdx, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        return;
    }

    const uint32_t f = currentCullFrame % SDF_CULL_FRAMES;
    CullFrame& cf = cullFrames[f];
    // The visible SDF DrawCmd stream + count are produced by the solid
    // IndirectRenderer's merged IndirectRenderer.comp dispatch (folded into the terrain cull).
    VkBuffer sdfCompact = VK_NULL_HANDLE;
    VkBuffer sdfCount = VK_NULL_HANDLE;
    if (terrainIR_) {
        sdfCompact = terrainIR_->getSdfCompactBuffer(f);
        sdfCount = terrainIR_->getSdfCountBuffer(f);
    }
    if (sdfCompact == VK_NULL_HANDLE || sdfCount == VK_NULL_HANDLE ||
        cf.instance.buffer == VK_NULL_HANDLE) {
        vkCmdEndRendering(cmd);
        app->recordTransitionImageLayoutLayer(cmd, colorImg, app->getSwapchainImageFormat(), VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 0, 1);
        app->recordTransitionImageLayoutLayer(cmd, depthImg, VK_FORMAT_D32_SFLOAT, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 0, 1);
        setSdfColorLayout(frameIdx, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        setSdfDepthLayout(frameIdx, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        return;
    }

    if (cmdState) cmdState->bindGraphicsPipeline(cmd, pipeline);
    else vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);

    // Bind this cull frame's dedicated instance descriptor set (written once in
    // ensureCullCapacity when its instance buffer was allocated).
    VkDescriptorSet descriptorSets[] = {mainDescriptorSet, sdfInstanceSets[f]};
    if (cmdState) cmdState->bindGraphicsDescriptorSets(cmd, pipelineLayout, 0, 2, descriptorSets, 0, nullptr);
    else vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout,
        0, 2, descriptorSets, 0, nullptr);

    const VkBuffer vertexBuffers[] = {vertexBuffer.buffer};
    const VkDeviceSize offsets[] = {0};
    vkCmdBindVertexBuffers(cmd, 0, 1, vertexBuffers, offsets);
    vkCmdBindIndexBuffer(cmd, indexBuffer.buffer, 0, VK_INDEX_TYPE_UINT32);

    // HOST writes (instance payload, uploaded in prepareCull on the cull command
    // buffer) -> VERTEX reads in this command buffer. prepareCull records its own
    // host barrier but that lives on the cull CB; make the writes visible here too
    // since this CB may be on a different queue and starts after the cull CB via
    // semaphore. Without it the draw can read pre-upload (garbage) instance state.
    VkBufferMemoryBarrier2 hostBarrier{};
    hostBarrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2;
    hostBarrier.srcStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    hostBarrier.srcAccessMask = VK_ACCESS_2_HOST_WRITE_BIT;
    hostBarrier.dstStageMask = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT;
    hostBarrier.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT;
    hostBarrier.buffer = cf.instance.buffer;
    hostBarrier.offset = 0;
    hostBarrier.size = VK_WHOLE_SIZE;

    // Indirect-count draw: only the cubes that survived the GPU frustum cull
    // (written into the terrain IR's SDF stream by IndirectRenderer.comp, count in sdfCount) are drawn.
    // maxDrawCount must bound the SDF *command* buffer (sdfCompactBuf, capacity MAX_SDF_CUBES),
    // NOT the instance buffer capacity (cf.capacity, which holds every AABB and can be larger).
    // NOTE: vkCmdDrawIndexedIndirectCount is core since Vulkan 1.2 (required
    // at device creation); no null-pointer skip path.
    // maxDrawCount bounds the SDF *command* buffer (capacity MAX_SDF_CUBES), not the
    // instance buffer (cf.capacity, which holds every AABB and may be larger).
    const uint32_t maxSdfDraws = terrainIR_ ? terrainIR_->getMaxSdfCommands() : 8192u;
    const uint32_t maxDrawCount = std::min(cf.capacity, maxSdfDraws);

    // The SDF command + count buffers were written by the terrain IndirectRenderer's
    // IndirectRenderer.comp dispatch in the (separate) cull command buffer for THIS frame's
    // cull slot. Make those compute-shader writes visible to the indirect draw and to
    // the vertex shader (which reads the per-instance AABBs) before consuming them —
    // without this barrier the draw can race the dispatch and intermittently read
    // pre-dispatch (zero/garbage) state, causing the cubes to flicker.
    VkBufferMemoryBarrier2 sdfBarriers[2] = {};
    auto setupBarrier = [&](VkBufferMemoryBarrier2& b, VkBuffer buf) {
        b.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2;
        b.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        b.srcAccessMask = VK_ACCESS_2_SHADER_WRITE_BIT;
        b.dstStageMask = VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT;
        b.dstAccessMask = VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT | VK_ACCESS_2_SHADER_READ_BIT;
        b.buffer = buf;
        b.offset = 0;
        b.size = VK_WHOLE_SIZE;
    };
    setupBarrier(sdfBarriers[0], sdfCompact);
    setupBarrier(sdfBarriers[1], sdfCount);
    VkDependencyInfo dep{};
    dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dep.bufferMemoryBarrierCount = 2;
    dep.pBufferMemoryBarriers = sdfBarriers;
    // The instance host->vertex barrier is folded into the same dependency info.
    std::array<VkBufferMemoryBarrier2, 3> allBarriers{};
    allBarriers[0] = sdfBarriers[0];
    allBarriers[1] = sdfBarriers[1];
    allBarriers[2] = hostBarrier;
    dep.bufferMemoryBarrierCount = 3;
    dep.pBufferMemoryBarriers = allBarriers.data();
    vkCmdPipelineBarrier2(cmd, &dep);

    vkCmdDrawIndexedIndirectCount(cmd, sdfCompact, 0, sdfCount, 0,
                                maxDrawCount, sizeof(VkDrawIndexedIndirectCommand));

    vkCmdEndRendering(cmd);
    app->recordTransitionImageLayoutLayer(cmd, colorImg, app->getSwapchainImageFormat(), VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 0, 1);
    app->recordTransitionImageLayoutLayer(cmd, depthImg, VK_FORMAT_D32_SFLOAT, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 0, 1);
    setSdfColorLayout(frameIdx, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    setSdfDepthLayout(frameIdx, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

void DebugSDFRenderer::cleanup(VulkanApp* app) {
    (void)app;
    vertexBuffer = {};
    indexBuffer = {};
    indexCount = 0;
    activeCubes.clear();
    for (auto& cf : cullFrames) {
        cf.instance = {};
        cf.capacity = 0;
    }
    hasCubes_ = false;
}

void DebugSDFRenderer::createRenderTargets(VulkanApp* app, uint32_t width, uint32_t height) {
    if (sdfRenderWidth == width && sdfRenderHeight == height && sdfColorImages[0] != VK_NULL_HANDLE) {
        return; // Already created at this size
    }

    destroyRenderTargets(app);

    sdfRenderWidth = width;
    sdfRenderHeight = height;

    VkDevice device = app->getDevice();

    auto createImage = [&](VkFormat format, VkImageUsageFlags usage, VkImageAspectFlags aspect,
                           VkImage& image, VmaAllocation& allocation, VkDeviceMemory& memory, VkImageView& view) {
        RendererUtils::createImage2DWithVma(device, app, width, height, format, usage, aspect,
                                            "DebugSDFRenderer: offscreen", image, allocation, memory, view);
    };

    for (uint32_t i = 0; i < SDF_FRAMES; ++i) {
        createImage(app->getSwapchainImageFormat(),
                    VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                    VK_IMAGE_ASPECT_COLOR_BIT,
                    sdfColorImages[i], sdfColorAllocations[i], sdfColorMemories[i], sdfColorImageViews[i]);
        if (sdfColorImages[i] != VK_NULL_HANDLE && app) {
            app->transitionImageLayoutLayer(sdfColorImages[i], app->getSwapchainImageFormat(),
                VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 0, 1);
            app->setImageLayoutTracked(sdfColorImages[i], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, 1);
            sdfColorImageLayouts[i] = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        }

        createImage(VK_FORMAT_D32_SFLOAT,
                    VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                    VK_IMAGE_ASPECT_DEPTH_BIT,
                    sdfDepthImages[i], sdfDepthAllocations[i], sdfDepthMemories[i], sdfDepthImageViews[i]);
        if (sdfDepthImages[i] != VK_NULL_HANDLE && app) {
            app->transitionImageLayoutLayer(sdfDepthImages[i], VK_FORMAT_D32_SFLOAT,
                VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, 1, 0, 1);
            app->setImageLayoutTracked(sdfDepthImages[i], VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, 0, 1);
            sdfDepthImageLayouts[i] = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        }
    }

    // The composite samples the debug-SDF colour/depth targets every frame, even
    // when the debug-SDF task is elided (idle/disabled). Clear freshly created
    // targets once and leave them in SHADER_READ_ONLY so an elided first frame
    // never samples undefined image memory.
    app->runSingleTimeCommands([&](VkCommandBuffer cmd) {
        for (uint32_t i = 0; i < SDF_FRAMES; ++i) {
            if (sdfColorImages[i] == VK_NULL_HANDLE || sdfDepthImages[i] == VK_NULL_HANDLE) continue;
            app->recordTransitionImageLayoutLayer(cmd, sdfColorImages[i],
                app->getSwapchainImageFormat(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, 1, 0, 1);
            VkRenderingAttachmentInfo color{};
            color.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
            color.imageView = sdfColorImageViews[i];
            color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
            color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            color.clearValue.color = {{0.0f, 0.0f, 0.0f, 0.0f}};
            VkRenderingAttachmentInfo depth{};
            depth.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
            depth.imageView = sdfDepthImageViews[i];
            depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
            depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
            depth.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            depth.clearValue.depthStencil = {1.0f, 0};
            VkRenderingInfo info{};
            info.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
            info.renderArea.offset = {0, 0};
            info.renderArea.extent = {width, height};
            info.layerCount = 1;
            info.colorAttachmentCount = 1;
            info.pColorAttachments = &color;
            info.pDepthAttachment = &depth;
            vkCmdBeginRendering(cmd, &info);
            vkCmdEndRendering(cmd);
            app->recordTransitionImageLayoutLayer(cmd, sdfColorImages[i],
                app->getSwapchainImageFormat(), VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 0, 1);
            app->recordTransitionImageLayoutLayer(cmd, sdfDepthImages[i],
                VK_FORMAT_D32_SFLOAT, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 0, 1);
            sdfColorImageLayouts[i] = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            sdfDepthImageLayouts[i] = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        }
    });

    std::cout << "[DebugSDFRenderer] Created offscreen render targets " << width << "x" << height << std::endl;
}

void DebugSDFRenderer::destroyRenderTargets(VulkanApp* app) {
    (void)app;
    for (uint32_t i = 0; i < SDF_FRAMES; ++i) {
        sdfColorImages[i] = VK_NULL_HANDLE;
        sdfColorAllocations[i] = VK_NULL_HANDLE;
        sdfColorMemories[i] = VK_NULL_HANDLE;
        sdfColorImageViews[i] = VK_NULL_HANDLE;
        sdfDepthImages[i] = VK_NULL_HANDLE;
        sdfDepthAllocations[i] = VK_NULL_HANDLE;
        sdfDepthMemories[i] = VK_NULL_HANDLE;
        sdfDepthImageViews[i] = VK_NULL_HANDLE;
    }
}

void DebugSDFRenderer::setEnabled(bool enabled) {
    const bool was = enabled_.exchange(enabled, std::memory_order_relaxed);
    // H3: toggling off releases the retained records immediately. A collection
    // already in flight cannot re-add them (updateCubesForChunk re-checks the
    // bit under cubesMutex), and nothing consumes them while the overlay is off
    // (the draw path is gated by Settings::showSDFDebug).
    if (was && !enabled) clearCubes();
}

void DebugSDFRenderer::updateCubesForChunk(NodeID nid, const std::vector<CubeSDF>& cubes) {
    std::lock_guard<std::recursive_mutex> lock(cubesMutex);
    // H3: drop writes while disabled so a walk that started before a toggle-off
    // cannot repopulate the map (and so nothing is retained with the overlay off).
    if (!isEnabled()) {
        nodeDebugSDFCubes.erase(nid);
        return;
    }
    if (cubes.empty()) {
        nodeDebugSDFCubes.erase(nid);
    } else {
        nodeDebugSDFCubes[nid] = cubes;
    }
}

void DebugSDFRenderer::removeCubesForNode(NodeID id) {
    std::lock_guard<std::recursive_mutex> lock(cubesMutex);
    nodeDebugSDFCubes.erase(id);
}

void DebugSDFRenderer::clearCubes() {
    std::lock_guard<std::recursive_mutex> lock(cubesMutex);
    nodeDebugSDFCubes.clear();
    // Drop the flattened per-frame snapshot too: registerToIndirect() rebuilds
    // it from the map on the next enabled frame, and it is a second full copy of
    // the cube set (~the same size as the map).
    activeCubes.clear();
    hasCubes_ = false;
}

void DebugSDFRenderer::registerToIndirect() {
    std::lock_guard<std::recursive_mutex> lock(cubesMutex);
    std::vector<SdfCube> sdf;
    std::vector<CubeSDF> cubes;
    size_t total = 0;
    for (const auto& entry : nodeDebugSDFCubes) total += entry.second.size();
    sdf.reserve(total);
    cubes.reserve(total);
    for (const auto& entry : nodeDebugSDFCubes) {
        for (const auto& c : entry.second) {
            sdf.push_back({glm::vec3(c.cube.getMin()), glm::vec3(c.cube.getMax()),
                           c.cellSize, c.level, c.base});
            // Keep the SAME ordered snapshot as the cull input so the vertex
            // shader's instances[local] (local = SDF input index from the dispatch)
            // lines up with sdfCubes_. A second, later snapshot in prepareCull would
            // let a concurrent chunk update reshuffle the unordered_map and desync
            // instance index -> drawn cube (random flicker).
            cubes.push_back(c);
        }
    }
    activeCubes = std::move(cubes);
    if (terrainIR_) terrainIR_->setSdfCubes(sdf);
}
