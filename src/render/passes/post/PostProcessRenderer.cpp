
#include "src/render/passes/post/PostProcessRenderer.hpp"
#include "src/render/scene/DescriptorAllocator.hpp"
#include "src/render/scene/DescriptorWriter.hpp"
#include "src/render/scene/RendererUtils.hpp"
#include "src/render/passes/water/WaterRenderer.hpp"   // WaterSettings
#include "src/render/gpu/ubo/WaterUBO.hpp"
#include "src/render/gpu/ubo/WindField.hpp" // sizeof(WindField) for binding-27 range
#include "src/render/gpu/ubo/SkyUniform.hpp" // sizeof(SkyUniform) for binding-21 range
#include "src/core/io/FileReader.hpp"
#include <algorithm>
#include <cassert>
#include <stdexcept>
#include <iostream>
#include <array>
#include <vector>
#include <cstring>

PostProcessRenderer::PostProcessRenderer() {}

PostProcessRenderer::~PostProcessRenderer() {}

void PostProcessRenderer::init(VulkanApp* app) {
    createSampler(app);

    // Create uniform buffer for post-process UBO BEFORE descriptors: the
    // descriptor-buffer path stores its device address (binding 5) once via
    // vkGetDescriptorEXT, so the buffer needs SHADER_DEVICE_ADDRESS_BIT and
    // must exist before createDescriptorBuffers().
    VkBufferUsageFlags uboUsage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
    if (app->useDescriptorBuffer())
        uboUsage |= VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    uniformBuffer = app->createBuffer(sizeof(WaterUBO),
        uboUsage,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    matrixFlareBuffer = app->createBuffer(sizeof(MatrixLensFlareUniform),
        uboUsage,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

    createPipeline(app);
    if (app->useDescriptorBuffer())
        createDescriptorBuffers(app);
    else
        createDescriptorSets(app);
}

void PostProcessRenderer::cleanup(VulkanApp* app) {
    destroyDescriptorBuffers(app);
    uniformBuffer = {};
    matrixFlareBuffer = {};
}

void PostProcessRenderer::setRenderSize(uint32_t width, uint32_t height) {
    renderWidth = width;
    renderHeight = height;
    // Offscreen views are recreated at the new size; force the per-slot
    // descriptor caches to rewrite even if a driver reuses a VkImageView
    // handle value, which would otherwise leave bindings pointing at the
    // destroyed target and make the layer composite as empty.
    for (auto& cached : descriptorWriteCache) cached.valid = false;
}

// ─── Sampler ──────────────────────────────────────────────────────────────────

void PostProcessRenderer::createSampler(VulkanApp* app) {
    linearSampler = app->createSamplerLinearClamp("PostProcessRenderer: linearSampler");
}

// ─── Pipeline ─────────────────────────────────────────────────────────────────

void PostProcessRenderer::createPipeline(VulkanApp* app) {
    VkDevice device = app->getDevice();

    // Descriptor set layout: the composite inputs (bindings 0-7, 9-21), the
    // shared wind field (27) and the atmospheric SDF surface resources
    // (34-41: scene UBO, albedo/normal/roughness/AO arrays, materials, brush
    // map and water params). The old brush back-face depth slot (binding 8)
    // was removed with the brush octree: the solid shader tests
    // brushDistance() directly instead of sampling a rasterized
    // front/back depth pair.
    std::array<VkDescriptorSetLayoutBinding, 34> bindings{};

    for (int i = 0; i < 6; ++i) {
        bindings[i].binding = i;
        bindings[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        bindings[i].descriptorCount = 1;
        bindings[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    }

    bindings[5].binding = 5;
    bindings[5].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    bindings[5].descriptorCount = 1;
    bindings[5].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    bindings[6].binding = 6;
    bindings[6].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[6].descriptorCount = 1;
    bindings[6].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    bindings[7].binding = 7;
    bindings[7].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[7].descriptorCount = 1;
    bindings[7].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    // Vegetation offscreen color + depth (decoupled from the solid pass)
    bindings[8].binding = 9;
    bindings[8].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[8].descriptorCount = 1;
    bindings[8].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    bindings[9].binding = 10;
    bindings[9].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[9].descriptorCount = 1;
    bindings[9].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    // SDF debug cubes offscreen color + depth (decoupled from the solid pass)
    bindings[10].binding = 11;
    bindings[10].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[10].descriptorCount = 1;
    bindings[10].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    bindings[11].binding = 12;
    bindings[11].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[11].descriptorCount = 1;
    bindings[11].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    // Mesh bounding boxes offscreen color + depth (decoupled from the solid pass)
    bindings[12].binding = 13;
    bindings[12].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[12].descriptorCount = 1;
    bindings[12].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    bindings[13].binding = 14;
    bindings[13].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[13].descriptorCount = 1;
    bindings[13].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    // Water refraction+tint body (RGB) + body weight (A) for the
    // depth-guided water blur.
    bindings[14].binding = 15;
    bindings[14].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[14].descriptorCount = 1;
    bindings[14].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    // Measured water depth (m, R16F): blur radius driver.
    bindings[15].binding = 16;
    bindings[15].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[15].descriptorCount = 1;
    bindings[15].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    // Generic SDF volume (fire/smoke/clouds) offscreen color + depth.
    // Owned by SdfRenderer; composited by depth like the debug SDF cubes.
    bindings[16].binding = 17;
    bindings[16].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[16].descriptorCount = 1;
    bindings[16].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    bindings[17].binding = 18;
    bindings[17].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[17].descriptorCount = 1;
    bindings[17].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    // Shared wind field (ambient + tornadoes) for the wind debug raymarch
    // overlay. Same block as the scene main set binding 27; owned and
    // streamed by VegetationRenderer, only the descriptor lives here.
    bindings[18].binding = 27;
    bindings[18].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    bindings[18].descriptorCount = 1;
    bindings[18].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    // Video layer offscreen color (rgb = video color, a = encoded blend mode)
    // and depth. Composited after water, so the per-material blend mode is
    // applied against the composed scene color.
    bindings[19].binding = 19;
    bindings[19].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[19].descriptorCount = 1;
    bindings[19].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    bindings[20].binding = 20;
    bindings[20].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[20].descriptorCount = 1;
    bindings[20].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    // Atmosphere: the canonical sky/cloud/atmosphere UBO (same VkBuffer as the
    // scene set's binding 6). Bound here because this pass has its own
    // descriptor set layout; the shader reads the identical block layout, so
    // there is exactly one upload per frame.
    bindings[21].binding = 21;
    bindings[21].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    bindings[21].descriptorCount = 1;
    bindings[21].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    // Atmospheric SDF surface shading resources. Dedicated post-process
    // bindings mirror the scene set's 0/1/2/12/13 sources, 5 materials,
    // 28 brush map and 7 water params. They are copied here instead of
    // binding the scene descriptor set because a pipeline layout cannot mix
    // descriptor-buffer and classic set layouts.
    bindings[22].binding = 34; // per-frame scene UBO
    bindings[22].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    bindings[22].descriptorCount = 1;
    bindings[22].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    for (uint32_t i = 0; i < 4; ++i) {
        bindings[23 + i].binding = 35u + i; // albedo, normal, roughness, AO
        bindings[23 + i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        bindings[23 + i].descriptorCount = 1;
        bindings[23 + i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    }
    for (uint32_t i = 0; i < 3; ++i) {
        bindings[27 + i].binding = 39u + i; // materials, brush map, water params
        bindings[27 + i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        bindings[27 + i].descriptorCount = 1;
        bindings[27 + i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    }
    // Volumetric sunlight result (shadow-aware in-scatter RGB + transmittance
    // A from the dedicated volumetric pass). Sampling is gated by the
    // volumetricParams push block so the disabled path is baseline-identical.
    bindings[30].binding = 22;
    bindings[30].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[30].descriptorCount = 1;
    bindings[30].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    // Matrix cinematic lens flare: sphere source-view block (42) and
    // sphere-only emissive source mask (43). Both are consumed by the optional
    // matrix post path inside this same composite pass.
    bindings[31].binding = 42;
    bindings[31].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    bindings[31].descriptorCount = 1;
    bindings[31].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    bindings[32].binding = 43;
    bindings[32].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[32].descriptorCount = 1;
    bindings[32].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    // Phase 9 terrain-aware fog map (binding 44): 64x64 RGBA32F map baked from
    // the Open World ClimateField; 1x1/constant fallback when no map is active.
    bindings[33].binding = 44;
    bindings[33].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[33].descriptorCount = 1;
    bindings[33].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    DescriptorAllocator descAlloc{device, app};
    // Descriptor-buffer path: the layout must carry DESCRIPTOR_BUFFER_BIT_EXT
    // (VUID-requires it for vkGetDescriptorSetLayoutSizeEXT /
    // vkGetDescriptorSetLayoutBindingOffsetEXT and for
    // vkCmdSetDescriptorBufferOffsetsEXT binds). It must NOT be combined with
    // UPDATE_AFTER_BIND_POOL_BIT (VUID-flags-08002); host-written descriptor
    // memory needs no update-after-bind. Classic fallback keeps the original
    // UPDATE_AFTER_BIND flag for in-flight vkUpdateDescriptorSets writes.
#ifndef VK_DESCRIPTOR_SET_LAYOUT_CREATE_DESCRIPTOR_BUFFER_BIT_EXT
#define VK_DESCRIPTOR_SET_LAYOUT_CREATE_DESCRIPTOR_BUFFER_BIT_EXT 0x00000010
#endif
    VkDescriptorSetLayoutCreateFlags layoutFlags =
        app->useDescriptorBuffer()
            ? VK_DESCRIPTOR_SET_LAYOUT_CREATE_DESCRIPTOR_BUFFER_BIT_EXT
            : VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT;
    descriptorSetLayout = descAlloc.createLayout(
        bindings.data(), static_cast<uint32_t>(bindings.size()),
        layoutFlags,
        nullptr,
        "PostProcessRenderer: descriptorSetLayout");

    // Pipeline layout (+ fragment push range carrying the wind debug clock,
    // atmosphere inputs and tree-emitter halo block). The atmospheric SDF
    // surface resources live in set 0 (bindings 34-41) so this layout stays
    // valid in both the classic and descriptor-buffer descriptor paths.
    VkPushConstantRange windPushRange{};
    windPushRange.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    windPushRange.offset = 0;
    windPushRange.size = 96; // windTime + atmosphere + emitter + precipitation + volumetric
    pipelineLayout = app->createPipelineLayout(
        &descriptorSetLayout, 1, &windPushRange, 1, 0,
        "PostProcessRenderer: pipelineLayout");
    if (pipelineLayout == VK_NULL_HANDLE) {
        throw std::runtime_error("Failed to create post-process pipeline layout!");
    }

    // Load shaders (cached by VulkanApp)
    VkShaderModule vertModule = app->getOrCreateShaderModule("shaders/renderer/Fullscreen.vert.spv");
    VkShaderModule fragModule = app->getOrCreateShaderModule("shaders/renderer/post/PostProcessRenderer.frag.spv");

    std::vector<VkPipelineShaderStageCreateInfo> stages = {
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT,   vertModule, "main", nullptr},
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, fragModule, "main", nullptr},
    };

    // No vertex input (fullscreen triangle generated in shader).
    // DB path: the pipeline must carry DESCRIPTOR_BUFFER_BIT_EXT, otherwise
    // vkCmdDraw with a bound descriptor buffer fails VUID-vkCmdDraw-None-08117.
    RendererUtils::FullscreenPipelineOpts pipeOpts{};
    pipeOpts.descriptorBuffer = app->useDescriptorBuffer();
    pipeline = RendererUtils::buildFullscreenPipeline(
        device, app, app->getSwapchainImageFormat(), VK_FORMAT_D32_SFLOAT, pipelineLayout, stages,
        pipeOpts, "PostProcessRenderer: pipeline");

    // Clear local shader module references; destruction handled by VulkanResourceManager
    vertModule = VK_NULL_HANDLE;
    fragModule = VK_NULL_HANDLE;
}

// ─── Descriptor Sets ──────────────────────────────────────────────────────────

void PostProcessRenderer::createDescriptorSets(VulkanApp* app) {
    if (descriptorSetLayout == VK_NULL_HANDLE) return;

    DescriptorAllocator descAlloc{app->getDevice(), app};

    VkDescriptorPoolSize poolSizesDesc[] = {
        {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 28 * FRAMES_IN_FLIGHT},
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 5 * FRAMES_IN_FLIGHT},
        {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 3 * FRAMES_IN_FLIGHT}
    };
    descriptorPool = descAlloc.createPool(
        poolSizesDesc, 3, FRAMES_IN_FLIGHT,
        VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT | VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT,
        "PostProcessRenderer: descriptorPool");

    descAlloc.allocateSets(descriptorPool, descriptorSetLayout,
                           FRAMES_IN_FLIGHT, reinterpret_cast<VkDescriptorSet*>(descriptorSets.data()),
                           "PostProcessRenderer: descriptorSet");
}

// ─── Descriptor Buffers (VK_EXT_descriptor_buffer, Phase 2) ────────────────
// 3 buffers (one per frame slot). Layout = descriptorSetLayout (30 bindings:
// 23 images + 4 UBOs + 3 storage buffers; binding 8 is absent). Static
// bindings 0-4, 6-7, 9-19, 27 and 34-41 are stable per frame slot; binding 5
// holds the UBO device address (written once — per-frame UBO contents stream
// via memcpy into uniformBuffer, no descriptor update).

void PostProcessRenderer::createDescriptorBuffers(VulkanApp* app) {
    destroyDescriptorBuffers(app);
    if (!app || !app->useDescriptorBuffer()) return;
    if (!app->fpGetDescriptorSetLayoutSizeEXT || !app->fpGetDescriptorSetLayoutBindingOffsetEXT ||
        !app->fpGetDescriptorEXT)
        return;
    if (descriptorSetLayout == VK_NULL_HANDLE) return;

    VkDevice device = app->getDevice();
    VkDeviceSize rawSize = 0;
    app->fpGetDescriptorSetLayoutSizeEXT(device, descriptorSetLayout, &rawSize);
    VkDeviceSize align = static_cast<VkDeviceSize>(app->descriptorBufferProps.descriptorBufferOffsetAlignment);
    if (align == 0) align = 1;
    VkDeviceSize setSize = (rawSize + align - 1) & ~(align - 1);
    if (setSize == 0) return;

    for (uint32_t i = 0; i < FRAMES_IN_FLIGHT; ++i) {
        Buffer b = app->createBuffer(setSize,
            VK_BUFFER_USAGE_RESOURCE_DESCRIPTOR_BUFFER_BIT_EXT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        if (b.buffer == VK_NULL_HANDLE || b.mappedData == nullptr) {
            destroyDescriptorBuffers(app);
            return;
        }
        VkBufferDeviceAddressInfo addrInfo{};
        addrInfo.sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO;
        addrInfo.buffer = b.buffer;
        VkDeviceAddress addr = vkGetBufferDeviceAddress(device, &addrInfo);
        if (addr == 0) {
            app->destroyBuffer(b);
            destroyDescriptorBuffers(app);
            return;
        }
        descBuffers_[i] = b;
        descAddresses_[i] = addr;
    }
    for (uint32_t binding = 0; binding < 22; ++binding) {
        if (binding == 8) continue; // removed brush back-face depth slot: no binding
        VkDeviceSize off = 0;
        app->fpGetDescriptorSetLayoutBindingOffsetEXT(device, descriptorSetLayout, binding, &off);
        descBindingOffsets_[binding] = off;
    }
    // Volumetric binding 22 lives past the dense 0..21 loop.
    {
        VkDeviceSize off = 0;
        app->fpGetDescriptorSetLayoutBindingOffsetEXT(device, descriptorSetLayout, 22, &off);
        descBindingOffsets_[22] = off;
    }
    // Binding 27 lives past the dense range; query it explicitly.
    {
        VkDeviceSize off = 0;
        app->fpGetDescriptorSetLayoutBindingOffsetEXT(device, descriptorSetLayout, 27, &off);
        descBindingOffsets_[27] = off;
    }
    // Atmospheric SDF surface resources past the dense range.
    for (uint32_t binding = 34; binding <= 41; ++binding) {
        VkDeviceSize off = 0;
        app->fpGetDescriptorSetLayoutBindingOffsetEXT(device, descriptorSetLayout, binding, &off);
        descBindingOffsets_[binding] = off;
    }
    // Matrix lens-flare block (42), source mask (43) and Phase 9 fog map (44).
    for (uint32_t binding = 42; binding <= 43; ++binding) {
        VkDeviceSize off = 0;
        app->fpGetDescriptorSetLayoutBindingOffsetEXT(device, descriptorSetLayout, binding, &off);
        descBindingOffsets_[binding] = off;
    }
    {
        VkDeviceSize off = 0;
        app->fpGetDescriptorSetLayoutBindingOffsetEXT(device, descriptorSetLayout, 44, &off);
        descBindingOffsets_[44] = off;
    }
    descSetSize_ = setSize;
    descReady_ = true;
    printf("[PostProcessRenderer] descriptor buffers: %u frames x %llu bytes\n",
           FRAMES_IN_FLIGHT, (unsigned long long)setSize);
}

void PostProcessRenderer::destroyDescriptorBuffers(VulkanApp* app) {
    bool any = false;
    for (auto& b : descBuffers_) {
        if (b.buffer != VK_NULL_HANDLE) { any = true; break; }
    }
    if (!any) {
        descAddresses_.fill(0);
        descBindingOffsets_.fill(0);
        descSetSize_ = 0;
        descReady_ = false;
        return;
    }
    if (app) {
        for (auto& b : descBuffers_) {
            if (b.buffer != VK_NULL_HANDLE) app->destroyBuffer(b);
            else b = {};
        }
    } else {
        for (auto& b : descBuffers_) b = {};
    }
    descAddresses_.fill(0);
    descBindingOffsets_.fill(0);
    descSetSize_ = 0;
    descReady_ = false;
}

bool PostProcessRenderer::writeSlotToDescriptorBuffer(VulkanApp* app, uint32_t slot,
                                    const std::array<VkDescriptorImageInfo, 22>& imageInfos,
                                    const VkDescriptorImageInfo& skyImageInfo,
                                    const VkDescriptorBufferInfo& bufferInfo,
                                    const VkDescriptorBufferInfo& windBufferInfo,
                                    const VkDescriptorBufferInfo& skyBufferInfo,
                                    const PostProcessSurfaceResources& surfaceResources,
                                    const VkDescriptorImageInfo& matrixMaskInfo,
                                    const VkDescriptorBufferInfo& matrixFlareInfo,
                                    const VkDescriptorImageInfo& fogMapInfo) {
    if (!app || !descReady_ || slot >= FRAMES_IN_FLIGHT) return false;
    if (!app->fpGetDescriptorEXT) return false;
    Buffer& dst = descBuffers_[slot];
    if (dst.buffer == VK_NULL_HANDLE || dst.mappedData == nullptr) return false;
    const auto& props = app->descriptorBufferProps;
    DescriptorBuffer view(app->getDevice(), app->fpGetDescriptorEXT,
                          dst.mappedData, static_cast<size_t>(descSetSize_));
    const size_t imgSize = props.combinedImageSamplerDescriptorSize;
    const size_t uboSize = props.uniformBufferDescriptorSize;
    bool ok = true;
    auto wImg = [&](uint32_t binding, const VkDescriptorImageInfo& info) {
        if (info.imageView == VK_NULL_HANDLE || info.sampler == VK_NULL_HANDLE) return;
        if (!view.writeImage(static_cast<size_t>(descBindingOffsets_[binding]),
                             imgSize, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                             info.sampler, info.imageView, info.imageLayout))
            ok = false;
    };
    // Static image bindings 0-4, 6-7, 9-18 (binding 6 = sky).
    for (uint32_t i = 0; i <= 4; ++i) wImg(i, imageInfos[i]);
    wImg(6, skyImageInfo);
    wImg(7, imageInfos[7]);
    wImg(9, imageInfos[9]);
    wImg(10, imageInfos[10]);
    wImg(11, imageInfos[11]);
    wImg(12, imageInfos[12]);
    wImg(13, imageInfos[13]);
    wImg(14, imageInfos[14]);
    wImg(15, imageInfos[15]);
    wImg(16, imageInfos[16]);
    wImg(17, imageInfos[17]);
    wImg(18, imageInfos[18]);
    wImg(19, imageInfos[19]);
    wImg(20, imageInfos[20]);
    wImg(22, imageInfos[21]); // volumetric result
    // Dynamic binding 5 (UBO): address written once per slot; contents stream
    // via memcpy. vkGetDescriptorEXT forbids VK_WHOLE_SIZE, so the exact range
    // is passed.
    if (bufferInfo.buffer != VK_NULL_HANDLE && bufferInfo.range != VK_WHOLE_SIZE && bufferInfo.range != 0) {
        if (!view.writeBuffer(static_cast<size_t>(descBindingOffsets_[5]),
                              uboSize, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                              bufferInfo.buffer, bufferInfo.offset, bufferInfo.range))
            ok = false;
    }
    // Atmosphere block (binding 21): the scene set's SkyUniform buffer.
    if (skyBufferInfo.buffer != VK_NULL_HANDLE && skyBufferInfo.range != VK_WHOLE_SIZE && skyBufferInfo.range != 0) {
        if (!view.writeBuffer(static_cast<size_t>(descBindingOffsets_[21]),
                              uboSize, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                              skyBufferInfo.buffer, skyBufferInfo.offset, skyBufferInfo.range))
            ok = false;
    }
    // Wind field UBO (binding 27): owned + streamed by VegetationRenderer;
    // only the descriptor address is written here, same exact-range rule.
    if (windBufferInfo.buffer != VK_NULL_HANDLE && windBufferInfo.range != VK_WHOLE_SIZE && windBufferInfo.range != 0) {
        if (!view.writeBuffer(static_cast<size_t>(descBindingOffsets_[27]),
                              uboSize, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                              windBufferInfo.buffer, windBufferInfo.offset, windBufferInfo.range))
            ok = false;
    }

    // Atmospheric SDF surface resources (34-41).
    if (surfaceResources.sceneUbo != VK_NULL_HANDLE &&
        surfaceResources.sceneUboSize > 0) {
        if (!view.writeBuffer(static_cast<size_t>(descBindingOffsets_[34]),
                              uboSize, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                              surfaceResources.sceneUbo, 0,
                              surfaceResources.sceneUboSize))
            ok = false;
    }
    const VkSampler surfaceSamplers[4] = {
        surfaceResources.albedoSampler, surfaceResources.normalSampler,
        surfaceResources.roughnessSampler, surfaceResources.aoSampler};
    const VkImageView surfaceViews[4] = {
        surfaceResources.albedoView, surfaceResources.normalView,
        surfaceResources.roughnessView, surfaceResources.aoView};
    for (uint32_t i = 0; i < 4; ++i) {
        if (surfaceSamplers[i] == VK_NULL_HANDLE ||
            surfaceViews[i] == VK_NULL_HANDLE) continue;
        VkDescriptorImageInfo info{};
        info.sampler = surfaceSamplers[i];
        info.imageView = surfaceViews[i];
        info.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        if (!view.writeImage(static_cast<size_t>(descBindingOffsets_[35 + i]),
                             imgSize, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                             info.sampler, info.imageView, info.imageLayout))
            ok = false;
    }
    const VkBuffer surfaceBuffers[3] = {
        surfaceResources.materials, surfaceResources.brushMap,
        surfaceResources.waterParams};
    const VkDeviceSize surfaceSizes[3] = {
        surfaceResources.materialsSize, surfaceResources.brushMapSize,
        surfaceResources.waterParamsSize};
    for (uint32_t i = 0; i < 3; ++i) {
        if (surfaceBuffers[i] == VK_NULL_HANDLE || surfaceSizes[i] == 0) continue;
        if (!view.writeBuffer(static_cast<size_t>(descBindingOffsets_[39 + i]),
                              props.storageBufferDescriptorSize,
                              VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                              surfaceBuffers[i], 0, surfaceSizes[i]))
            ok = false;
    }
    // Matrix lens-flare block (42) and sphere source mask (43).
    if (matrixFlareInfo.buffer != VK_NULL_HANDLE &&
        matrixFlareInfo.range != 0 && matrixFlareInfo.range != VK_WHOLE_SIZE) {
        if (!view.writeBuffer(static_cast<size_t>(descBindingOffsets_[42]),
                              uboSize, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                              matrixFlareInfo.buffer, matrixFlareInfo.offset,
                              matrixFlareInfo.range))
            ok = false;
    }
    wImg(43, matrixMaskInfo);
    wImg(44, fogMapInfo);
    return ok;
}

// ─── Render ───────────────────────────────────────────────────────────────────

void PostProcessRenderer::render(VulkanApp* app, VkCommandBuffer cmd,
                                   VkImageView sceneColorView, VkImageView sceneDepthView,
                                   VkImageView waterColorView,
                                   VkImageView waterBodyView, VkImageView waterColumnView,
                                   VkImageView brushColorView, VkImageView brushDepthView,
                                   VkImageView waterGeomDepthView,
                                   VkImageView vegColorView, VkImageView vegDepthView,
                                   VkImageView sdfColorView, VkImageView sdfDepthView,
                                   VkImageView bboxColorView, VkImageView bboxDepthView,
                                   VkImageView fireColorView, VkImageView fireDepthView,
                                   VkImageView videoColorView, VkImageView videoDepthView,
                                   float brushAlpha, float brushMode,
                                   const glm::mat4& viewProj, const glm::mat4& invViewProj,
                                   const glm::vec3& viewPos,
                                   uint32_t frameIdx,
                                   VkImageView skyView,
                                   bool waterBlurEnabled,
                                   bool vegetationScaled,
                                   VkBuffer windFieldBuffer,
                                   float windTime,
                                   VkBuffer skyBuffer,
                                   const PostProcessSurfaceResources& surfaceResources,
                                   const glm::vec3& sunDirection,
                                   float dayFactor,
                                   const glm::vec3& emitterPosition,
                                   const glm::vec3& emitterColor,
                                   float emitterIntensity,
                                   float emitterRadius,
                                   float rainIntensity,
                                   float snowIntensity,
                                   float lightningFlash,
                                   VkImageView volumetricView,
                                   bool volumetricActive,
                                   bool volumetricDebugView,
                                   const MatrixLensFlareUniform& matrixFlare,
                                   VkImageView matrixSourceMaskView,
                                   float lightningBoltWidth,
                                   VkImageView atmosphereFogMapView) {
    assert(skyView != VK_NULL_HANDLE);
    if (pipeline == VK_NULL_HANDLE) {
        std::cerr << "[PostProcessRenderer::render] pipeline is VK_NULL_HANDLE, skipping." << std::endl;
        return;
    }
    if (cmd == VK_NULL_HANDLE) {
        std::cerr << "[PostProcessRenderer::render] cmd is VK_NULL_HANDLE, skipping." << std::endl;
        return;
    }
    VkDevice device = app->getDevice();

    // Update water UBO
    WaterUBO ubo{};
    ubo.viewProjection = viewProj;
    ubo.invViewProjection = invViewProj;
    ubo.viewPosition = viewPos;
    ubo.screenSize = glm::vec2(renderWidth, renderHeight);
    ubo.invScreenSize = glm::vec2(1.0f / renderWidth, 1.0f / renderHeight);
    ubo.brushAlpha = brushAlpha;
    ubo.brushMode = brushMode;
    // H4: 0 when no water layer needs the final-pass blur; the composite then
    // skips the body/column fetches entirely.
    ubo.waterBlurEnabled = waterBlurEnabled ? 1.0f : 0.0f;
    // M12 (perf report 22): 1 when the vegetation offscreen targets are
    // downscaled; the composite then takes the closest of the 2x2 veg-depth
    // taps instead of one bilinear sample.
    ubo.vegetationScaled = vegetationScaled ? 1.0f : 0.0f;

    void* data;
    data = uniformBuffer.map(0);
    memcpy(data, &ubo, sizeof(WaterUBO));
    uniformBuffer.unmap(); // VMA persistent mapping
    if (matrixFlareBuffer.mappedData != nullptr) {
        memcpy(matrixFlareBuffer.mappedData, &matrixFlare,
               sizeof(MatrixLensFlareUniform));
        matrixFlareBuffer.unmap();
    }

    // Prepare image infos and only write descriptors for valid image views
    std::array<VkDescriptorImageInfo, 22> imageInfos{};
    {
        static bool diagPrinted = false;
        if (!diagPrinted) {
            diagPrinted = true;
            std::cerr << "[PostProcess DIAG] views: "
                << "0=" << (void*)sceneColorView
                << " 1=" << (void*)sceneDepthView
                << " 2=" << (void*)waterColorView
                << " 3=" << (void*)brushColorView
                << " 4=" << (void*)brushDepthView
                << " 7=" << (void*)waterGeomDepthView
                << " 9=" << (void*)vegColorView
                << " 10=" << (void*)vegDepthView
                << " 11=" << (void*)sdfColorView
                << " 12=" << (void*)sdfDepthView
                << " 13=" << (void*)bboxColorView
                << " 14=" << (void*)bboxDepthView
                << " sampler=" << (void*)linearSampler
                << std::endl;
        }
    }
    imageInfos[0] = {linearSampler, sceneColorView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    imageInfos[1] = {linearSampler, sceneDepthView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    imageInfos[2] = {linearSampler, waterColorView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    // Brush color and depth for deferred composition (depth-tested against scene+water)
    imageInfos[3] = {linearSampler, brushColorView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    imageInfos[4] = {linearSampler, brushDepthView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    // Water geometry depth buffer for accurate brush-vs-water occlusion
    imageInfos[7] = {linearSampler, waterGeomDepthView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    // Vegetation offscreen color + depth (decoupled from the solid pass)
    imageInfos[9] = {linearSampler, vegColorView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    imageInfos[10] = {linearSampler, vegDepthView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    // SDF debug cubes offscreen color + depth
    imageInfos[11] = {linearSampler, sdfColorView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    imageInfos[12] = {linearSampler, sdfDepthView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    // Mesh bounding boxes offscreen color + depth
    imageInfos[13] = {linearSampler, bboxColorView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    imageInfos[14] = {linearSampler, bboxDepthView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    // Water refraction+tint body (RGB + weight A) and column (R depth,
    // G per-material blur radius) for the depth-guided water blur.
    imageInfos[15] = {linearSampler, waterBodyView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    imageInfos[16] = {linearSampler, waterColumnView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    // Generic SDF volume (fire) offscreen color + depth.
    imageInfos[17] = {linearSampler, fireColorView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    imageInfos[18] = {linearSampler, fireDepthView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    // Video layer color (encoded blend mode in A) + depth.
    imageInfos[19] = {linearSampler, videoColorView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    imageInfos[20] = {linearSampler, videoDepthView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    // Volumetric sunlight output (binding 22).
    imageInfos[21] = {linearSampler, volumetricView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};

    VkDescriptorBufferInfo bufferInfo{uniformBuffer.buffer, 0, sizeof(WaterUBO)};
    // Wind field UBO (binding 27): owned + streamed by VegetationRenderer;
    // exact range (vkGetDescriptorEXT forbids WHOLE_SIZE), like binding 5.
    VkDescriptorBufferInfo windBufferInfo{windFieldBuffer, 0, sizeof(WindField)};
    // Atmosphere UBO (binding 21): the shared SkyUniform buffer. Range must be
    // the exact struct size (vkGetDescriptorEXT forbids WHOLE_SIZE).
    VkDescriptorBufferInfo skyBufferInfo{skyBuffer, 0, sizeof(SkyUniform)};

    // Atmospheric SDF surface bindings (34-41): same resources the scene set
    // exposes, copied into this pass's layout with exact buffer ranges.
    std::array<VkDescriptorImageInfo, 4> surfaceImageInfos{};
    surfaceImageInfos[0] = {surfaceResources.albedoSampler,
                            surfaceResources.albedoView,
                            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    surfaceImageInfos[1] = {surfaceResources.normalSampler,
                            surfaceResources.normalView,
                            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    surfaceImageInfos[2] = {surfaceResources.roughnessSampler,
                            surfaceResources.roughnessView,
                            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    surfaceImageInfos[3] = {surfaceResources.aoSampler,
                            surfaceResources.aoView,
                            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};

    // Sky color image info (binding 6) — sky offscreen targets are always
    // available (SceneRenderer::init creates them before PostProcess init).
    VkDescriptorImageInfo skyImageInfo{};
    skyImageInfo.sampler = linearSampler;
    skyImageInfo.imageView = skyView;
    skyImageInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    // Post binding 43: Matrix sphere-only lens-flare source mask. A non-matrix
    // frame binds sceneColorView as a valid unused fallback; the shader gates
    // sampling on matrixFlare.flareFlags.z.
    VkDescriptorImageInfo matrixMaskInfo{};
    matrixMaskInfo.sampler = linearSampler;
    matrixMaskInfo.imageView = matrixSourceMaskView != VK_NULL_HANDLE
        ? matrixSourceMaskView : sceneColorView;
    matrixMaskInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    VkDescriptorBufferInfo matrixFlareInfo{
        matrixFlareBuffer.buffer, 0, sizeof(MatrixLensFlareUniform)};
    // Phase 9 terrain-aware fog map (binding 44). Fall back to the sky view if
    // no climate map resource was supplied so the statically-used binding is
    // always valid.
    VkDescriptorImageInfo fogMapInfo{};
    fogMapInfo.sampler = linearSampler;
    fogMapInfo.imageView = atmosphereFogMapView != VK_NULL_HANDLE
        ? atmosphereFogMapView : skyView;
    fogMapInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    const uint32_t slot = frameIdx % FRAMES_IN_FLIGHT;
    const bool useDescBuf = app->useDescriptorBuffer() && descReady_;

    // Per-frame-slot signature: offscreen views are stable per slot, so writes
    // are skipped while every input matches — steady state issues 0 descriptor
    // updates. UBO contents stream via mapped memcpy above. `valid` starts
    // false, so the first frame always writes.
    FrameDescriptorSignature sig;
    for (int i = 0; i < 22; ++i) {
        if (i == 5) continue; // binding 5 is the UBO, stored separately below
        sig.samplers[i] = imageInfos[i].sampler;
        sig.views[i] = imageInfos[i].imageView;
        sig.layouts[i] = imageInfos[i].imageLayout;
    }
    sig.samplers[6] = skyImageInfo.sampler;
    sig.views[6] = skyImageInfo.imageView;
    sig.layouts[6] = skyImageInfo.imageLayout;
    sig.uboBuffer = bufferInfo.buffer;
    sig.uboOffset = bufferInfo.offset;
    sig.uboRange = bufferInfo.range;
    sig.windBuffer = windFieldBuffer;
    sig.skyBuffer = skyBuffer;
    sig.matrixMaskSampler = matrixMaskInfo.sampler;
    sig.matrixMaskView = matrixMaskInfo.imageView;
    sig.matrixMaskLayout = matrixMaskInfo.imageLayout;
    sig.fogMapSampler = fogMapInfo.sampler;
    sig.fogMapView = fogMapInfo.imageView;
    sig.fogMapLayout = fogMapInfo.imageLayout;
    for (int i = 0; i < 4; ++i) {
        sig.surfaceSamplers[i] = surfaceImageInfos[i].sampler;
        sig.surfaceViews[i] = surfaceImageInfos[i].imageView;
    }
    sig.surfaceSceneUbo = surfaceResources.sceneUbo;
    sig.surfaceSceneUboSize = surfaceResources.sceneUboSize;
    sig.surfaceMaterials = surfaceResources.materials;
    sig.surfaceMaterialsSize = surfaceResources.materialsSize;
    sig.surfaceBrushMap = surfaceResources.brushMap;
    sig.surfaceBrushMapSize = surfaceResources.brushMapSize;
    sig.surfaceWaterParams = surfaceResources.waterParams;
    sig.surfaceWaterParamsSize = surfaceResources.waterParamsSize;

    FrameDescriptorSignature& cached = descriptorWriteCache[slot];
    // Descriptor-buffer path: cache miss = host vkGetDescriptorEXT writes into
    // the slot's descriptor buffer (no vkUpdateDescriptorSets, no validation).
    // Static bindings 0-4, 6-19, 27 and 34-41 are stable per slot; binding 5
    // (UBO address) is written once and its contents stream via memcpy.
    if (useDescBuf) {
        if (!cached.valid || !cached.matches(sig)) {
            cached = sig;
            cached.valid = true;
            if (!writeSlotToDescriptorBuffer(app, slot, imageInfos, skyImageInfo,
                                             bufferInfo, windBufferInfo,
                                             skyBufferInfo, surfaceResources,
                                             matrixMaskInfo, matrixFlareInfo,
                                             fogMapInfo)) {
                std::cerr << "[PostProcessRenderer] descriptor-buffer write failed for slot "
                          << slot << std::endl;
            }
        }
    } else {
    VkDescriptorSet currentDs = descriptorSets[slot];
    if (!cached.valid || !cached.matches(sig)) {
        cached = sig;
        cached.valid = true;

        DescriptorWriter writer(device);
        for (int i = 0; i < 5; ++i) {
            if (imageInfos[i].imageView == VK_NULL_HANDLE || imageInfos[i].sampler == VK_NULL_HANDLE) {
                continue;
            }
            writer.writeImage(currentDs, i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                              imageInfos[i].sampler, imageInfos[i].imageView,
                              imageInfos[i].imageLayout);
        }

        if (bufferInfo.buffer != VK_NULL_HANDLE) {
            writer.writeBuffer(currentDs, 5, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                               bufferInfo.buffer, bufferInfo.offset, bufferInfo.range);
        } else {
            std::cerr << "[PostProcessRenderer] Skipping UBO binding: buffer is VK_NULL_HANDLE" << std::endl;
        }

        // Sky color texture (binding 6)
        if (skyImageInfo.imageView != VK_NULL_HANDLE && skyImageInfo.sampler != VK_NULL_HANDLE) {
            writer.writeImage(currentDs, 6, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                              skyImageInfo.sampler, skyImageInfo.imageView,
                              skyImageInfo.imageLayout);
        }

        // Water geometry depth (binding 7) — used for brush-vs-water occlusion
        if (imageInfos[7].imageView != VK_NULL_HANDLE && imageInfos[7].sampler != VK_NULL_HANDLE) {
            writer.writeImage(currentDs, 7, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                              imageInfos[7].sampler, imageInfos[7].imageView,
                              imageInfos[7].imageLayout);
        }

        // Vegetation offscreen color (binding 9) + depth (binding 10)
        if (imageInfos[9].imageView != VK_NULL_HANDLE && imageInfos[9].sampler != VK_NULL_HANDLE) {
            writer.writeImage(currentDs, 9, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                              imageInfos[9].sampler, imageInfos[9].imageView,
                              imageInfos[9].imageLayout);
        }
        if (imageInfos[10].imageView != VK_NULL_HANDLE && imageInfos[10].sampler != VK_NULL_HANDLE) {
            writer.writeImage(currentDs, 10, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                              imageInfos[10].sampler, imageInfos[10].imageView,
                              imageInfos[10].imageLayout);
        }
        // SDF debug cubes offscreen color (binding 11) + depth (binding 12)
        if (imageInfos[11].imageView != VK_NULL_HANDLE && imageInfos[11].sampler != VK_NULL_HANDLE) {
            writer.writeImage(currentDs, 11, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                              imageInfos[11].sampler, imageInfos[11].imageView,
                              imageInfos[11].imageLayout);
        }
        if (imageInfos[12].imageView != VK_NULL_HANDLE && imageInfos[12].sampler != VK_NULL_HANDLE) {
            writer.writeImage(currentDs, 12, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                              imageInfos[12].sampler, imageInfos[12].imageView,
                              imageInfos[12].imageLayout);
        }
        // Mesh bounding boxes offscreen color (binding 13) + depth (binding 14)
        if (imageInfos[13].imageView != VK_NULL_HANDLE && imageInfos[13].sampler != VK_NULL_HANDLE) {
            writer.writeImage(currentDs, 13, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                              imageInfos[13].sampler, imageInfos[13].imageView,
                              imageInfos[13].imageLayout);
        }
        if (imageInfos[14].imageView != VK_NULL_HANDLE && imageInfos[14].sampler != VK_NULL_HANDLE) {
            writer.writeImage(currentDs, 14, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                              imageInfos[14].sampler, imageInfos[14].imageView,
                              imageInfos[14].imageLayout);
        }
        // Water body (binding 15) — depth-guided water blur input
        if (imageInfos[15].imageView != VK_NULL_HANDLE && imageInfos[15].sampler != VK_NULL_HANDLE) {
            writer.writeImage(currentDs, 15, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                              imageInfos[15].sampler, imageInfos[15].imageView,
                              imageInfos[15].imageLayout);
        }
        // Water column depth (binding 16) — blur radius driver
        if (imageInfos[16].imageView != VK_NULL_HANDLE && imageInfos[16].sampler != VK_NULL_HANDLE) {
            writer.writeImage(currentDs, 16, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                              imageInfos[16].sampler, imageInfos[16].imageView,
                              imageInfos[16].imageLayout);
        }
        // Generic SDF volume fire (bindings 17/18)
        if (imageInfos[17].imageView != VK_NULL_HANDLE && imageInfos[17].sampler != VK_NULL_HANDLE) {
            writer.writeImage(currentDs, 17, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                              imageInfos[17].sampler, imageInfos[17].imageView,
                              imageInfos[17].imageLayout);
        }
        if (imageInfos[18].imageView != VK_NULL_HANDLE && imageInfos[18].sampler != VK_NULL_HANDLE) {
            writer.writeImage(currentDs, 18, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                              imageInfos[18].sampler, imageInfos[18].imageView,
                              imageInfos[18].imageLayout);
        }
        // Video layer color (binding 19) + depth (binding 20)
        if (imageInfos[19].imageView != VK_NULL_HANDLE && imageInfos[19].sampler != VK_NULL_HANDLE) {
            writer.writeImage(currentDs, 19, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                              imageInfos[19].sampler, imageInfos[19].imageView,
                              imageInfos[19].imageLayout);
        }
        if (imageInfos[20].imageView != VK_NULL_HANDLE && imageInfos[20].sampler != VK_NULL_HANDLE) {
            writer.writeImage(currentDs, 20, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                              imageInfos[20].sampler, imageInfos[20].imageView,
                              imageInfos[20].imageLayout);
        }
        // Atmosphere block (binding 21): the shared SkyUniform buffer.
        if (skyBuffer != VK_NULL_HANDLE) {
            writer.writeBuffer(currentDs, 21, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                               skyBuffer, 0, sizeof(SkyUniform));
        }
        // Volumetric sunlight result (binding 22).
        if (imageInfos[21].imageView != VK_NULL_HANDLE &&
            imageInfos[21].sampler != VK_NULL_HANDLE) {
            writer.writeImage(currentDs, 22,
                              VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                              imageInfos[21].sampler, imageInfos[21].imageView,
                              imageInfos[21].imageLayout);
        }
        // Shared wind field (binding 27) for the wind debug raymarch overlay.
        if (windFieldBuffer != VK_NULL_HANDLE) {
            writer.writeBuffer(currentDs, 27, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                               windFieldBuffer, 0, sizeof(WindField));
        }
        // Atmospheric SDF surface resources (bindings 34-41).
        if (surfaceResources.sceneUbo != VK_NULL_HANDLE &&
            surfaceResources.sceneUboSize > 0) {
            writer.writeBuffer(currentDs, 34, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                               surfaceResources.sceneUbo, 0,
                               surfaceResources.sceneUboSize);
        }
        for (uint32_t i = 0; i < 4; ++i) {
            if (surfaceImageInfos[i].imageView == VK_NULL_HANDLE ||
                surfaceImageInfos[i].sampler == VK_NULL_HANDLE) {
                continue;
            }
            writer.writeImage(currentDs, 35u + i,
                              VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                              surfaceImageInfos[i].sampler,
                              surfaceImageInfos[i].imageView,
                              surfaceImageInfos[i].imageLayout);
        }
        const VkBuffer surfaceBuffers[3] = {
            surfaceResources.materials, surfaceResources.brushMap,
            surfaceResources.waterParams};
        const VkDeviceSize surfaceSizes[3] = {
            surfaceResources.materialsSize, surfaceResources.brushMapSize,
            surfaceResources.waterParamsSize};
        for (uint32_t i = 0; i < 3; ++i) {
            if (surfaceBuffers[i] == VK_NULL_HANDLE || surfaceSizes[i] == 0) {
                continue;
            }
            writer.writeBuffer(currentDs, 39u + i,
                               VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                               surfaceBuffers[i], 0, surfaceSizes[i]);
        }
        // Matrix lens-flare block (42) + sphere-only source mask (43).
        if (matrixFlareInfo.buffer != VK_NULL_HANDLE) {
            writer.writeBuffer(currentDs, 42, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                               matrixFlareInfo.buffer, 0,
                               sizeof(MatrixLensFlareUniform));
        }
        if (matrixMaskInfo.imageView != VK_NULL_HANDLE &&
            matrixMaskInfo.sampler != VK_NULL_HANDLE) {
            writer.writeImage(currentDs, 43,
                              VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                              matrixMaskInfo.sampler, matrixMaskInfo.imageView,
                              matrixMaskInfo.imageLayout);
        }
        if (fogMapInfo.imageView != VK_NULL_HANDLE &&
            fogMapInfo.sampler != VK_NULL_HANDLE) {
            writer.writeImage(currentDs, 44,
                              VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                              fogMapInfo.sampler, fogMapInfo.imageView,
                              fogMapInfo.imageLayout);
        }

        writer.flush();
    }
    } // end classic fallback

    // Set viewport and scissor (safe to call inside already-open dynamic rendering scope)
    VkViewport viewport{};
    viewport.x = 0.0f;
    viewport.y = 0.0f;
    viewport.width = static_cast<float>(renderWidth);
    viewport.height = static_cast<float>(renderHeight);
    viewport.minDepth = 0.0f;
    viewport.maxDepth = 1.0f;
    vkCmdSetViewport(cmd, 0, 1, &viewport);

    VkRect2D scissor{};
    scissor.offset = {0, 0};
    scissor.extent = {renderWidth, renderHeight};
    vkCmdSetScissor(cmd, 0, 1, &scissor);

    // Bind pipeline and descriptors.
    // DB path: single vkCmdBindDescriptorBuffersEXT +
    // vkCmdSetDescriptorBufferOffsetsEXT per frame (no sets, no pool).
    // Classic path: vkCmdBindDescriptorSets with the per-slot set.
    if (cmdState) cmdState->bindGraphicsPipeline(cmd, pipeline);
    else vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
    if (useDescBuf) {
        // Documented barrier: descriptor-buffer host writes are host-visible +
        // coherent, and this bind runs on the same queue after the writes, so
        // no explicit barrier is needed (same serialization as the classic
        // writes this path mirrors, never concurrent with GPU reads of the
        // same slot: slot = frameIdx % FRAMES_IN_FLIGHT).
        VkDescriptorBufferBindingInfoEXT bindInfo{};
        bindInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_BUFFER_BINDING_INFO_EXT;
        bindInfo.address = descAddresses_[slot];
        bindInfo.usage = VK_BUFFER_USAGE_RESOURCE_DESCRIPTOR_BUFFER_BIT_EXT;
        app->fpCmdBindDescriptorBuffersEXT(cmd, 1, &bindInfo);
        const uint32_t bufferIndex = 0;
        const VkDeviceSize setOffset = 0;
        app->fpCmdSetDescriptorBufferOffsetsEXT(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                                pipelineLayout, 0, 1, &bufferIndex, &setOffset);
    } else {
        VkDescriptorSet currentDs = descriptorSets[slot];
        if (cmdState) cmdState->bindGraphicsDescriptorSets(cmd, pipelineLayout, 0, 1, &currentDs, 0, nullptr);
        else vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout,
                                0, 1, &currentDs, 0, nullptr);
    }

    // Fragment push block: wind debug clock + the two atmosphere inputs the
    // WaterUBO does not carry (sun direction toward the sun, day factor) +
    // the optional tree-emitter halo (world centre/radius, colour/intensity).
    // std140-compatible offsets: 0, 16, 28, 32, 48; 64 B total (matches the
    // shader's layout(push_constant) block and the pipeline range above).
    struct PostPush {
        float windTime;
        float pad0[3];
        glm::vec3 sunDirection;
        float dayFactor;
        glm::vec4 emitterPositionRadius;    // xyz world center, w halo radius
        glm::vec4 emitterColorIntensity;    // rgb color, w glow/intensity
        glm::vec4 precipitation;            // x rain, y snow, z lightning flash, w reserved
        glm::vec4 volumetricParams;         // x active, y debug output, zw reserved
    } push{};
    static_assert(sizeof(PostPush) == 96, "PostPush must match the 96 B shader push block");
    push.windTime = windTime;
    push.sunDirection = sunDirection;
    push.dayFactor = dayFactor;
    push.emitterPositionRadius =
        glm::vec4(emitterPosition, glm::max(emitterRadius, 0.0f));
    push.emitterColorIntensity =
        glm::vec4(glm::max(emitterColor, glm::vec3(0.0f)),
                  glm::max(emitterIntensity, 0.0f));
    push.precipitation = glm::vec4(
        std::clamp(rainIntensity, 0.0f, 4.0f),
        std::clamp(snowIntensity, 0.0f, 4.0f),
        std::clamp(lightningFlash, 0.0f, 4.0f),
        std::clamp(lightningBoltWidth, 0.2f, 4.0f));
    push.volumetricParams = glm::vec4(
        volumetricActive ? 1.0f : 0.0f,
        volumetricDebugView ? 1.0f : 0.0f,
        cinematicToneMappingEnabled_ ? 1.0f : 0.0f,
        cinematicToneMappingExposure_);
    vkCmdPushConstants(cmd, pipelineLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(PostPush), &push);

    // Draw fullscreen triangle (3 vertices, no vertex buffer needed)
    vkCmdDraw(cmd, 3, 1, 0, 0);
}
