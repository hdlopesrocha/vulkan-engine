#include "src/render/gpu/core/PipelineCompileLock.hpp"
#include "src/render/passes/weather/SurfaceWaterSim.hpp"

#include <algorithm>
#include <cstring>
#include <iostream>
#include <stdexcept>

#include "src/render/gpu/core/VulkanApp.hpp"
#include "src/render/gpu/ubo/WindField.hpp"
#include "src/render/scene/DescriptorWriter.hpp"

namespace {

constexpr uint32_t kLocalSize = 64;

uint32_t groupsFor(uint64_t items, uint32_t local) {
    if (items == 0) return 0;
    return static_cast<uint32_t>((items + local - 1u) / local);
}

uint32_t activeRainHost(const SurfaceWaterParams& p) {
    const float intensity = std::clamp(p.weather.x, 0.0f, 4.0f);
    const float density = std::clamp(p.weather.y, 0.0f, 1.5f);
    const float amount = std::clamp(intensity * 0.75f, 0.0f, 1.5f) * density * 0.85f;
    const float fraction = std::clamp(amount, 0.0f, 1.0f);
    return static_cast<uint32_t>(kSurfaceWaterMaxRainParticles * fraction);
}

} // namespace

void SurfaceWaterSim::init(VulkanApp* vkApp) {
    if (initialized_) return;
    app_ = vkApp;
    createDescriptorLayout();
    createPipelines();
    spare_ = app_->createBuffer(16, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, true);
    initialized_ = true;
}

void SurfaceWaterSim::destroy(VulkanApp* vkApp) {
    if (vkApp == nullptr) return;
    (void)vkApp->deviceWaitIdle();
    // Point every descriptor at the tiny spare buffer before destroying the
    // SSBOs so validation never sees a live descriptor referencing them.
    if (descSet_ != VK_NULL_HANDLE && spare_.buffer != VK_NULL_HANDLE) {
        DescriptorWriter writer(vkApp->getDevice());
        const uint32_t storageBindings[11] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
        for (uint32_t b : storageBindings)
            writer.writeBuffer(descSet_, b, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                               spare_.buffer, 0, 16);
        VkBuffer windBuf = dummyWind_.buffer != VK_NULL_HANDLE ? dummyWind_.buffer
                                                              : spare_.buffer;
        if (dummyWind_.buffer != VK_NULL_HANDLE) {
            writer.writeBuffer(descSet_, 27, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                               windBuf, 0, sizeof(WindField));
        }
        writer.flush();
    }
    destroyCellBuffers(vkApp);
    if (rain_.buffer != VK_NULL_HANDLE) vkApp->destroyBuffer(rain_);
    rain_ = {};
    if (stats_.buffer != VK_NULL_HANDLE) vkApp->destroyBuffer(stats_);
    stats_ = {};
    if (dummyWind_.buffer != VK_NULL_HANDLE) vkApp->destroyBuffer(dummyWind_);
    dummyWind_ = {};
    if (spare_.buffer != VK_NULL_HANDLE) vkApp->destroyBuffer(spare_);
    spare_ = {};
    if (bSdf0_.buffer != VK_NULL_HANDLE) vkApp->destroyBuffer(bSdf0_);
    if (bSdf1_.buffer != VK_NULL_HANDLE) vkApp->destroyBuffer(bSdf1_);
    if (bCube_.buffer != VK_NULL_HANDLE) vkApp->destroyBuffer(bCube_);
    if (bMeta_.buffer != VK_NULL_HANDLE) vkApp->destroyBuffer(bMeta_);
    if (bChild03_.buffer != VK_NULL_HANDLE) vkApp->destroyBuffer(bChild03_);
    if (bChild47_.buffer != VK_NULL_HANDLE) vkApp->destroyBuffer(bChild47_);
    bSdf0_ = bSdf1_ = bCube_ = bMeta_ = bChild03_ = bChild47_ = {};
    nodeCap_ = 0;
    groundPipeline_ = VK_NULL_HANDLE;
    rainPipeline_ = VK_NULL_HANDLE;
    accumulatePipeline_ = VK_NULL_HANDLE;
    redistributePipeline_ = VK_NULL_HANDLE;
    pipelineLayout_ = VK_NULL_HANDLE;
    descLayout_ = VK_NULL_HANDLE;
    descPool_ = VK_NULL_HANDLE;
    descSet_ = VK_NULL_HANDLE;
    boundWind_ = VK_NULL_HANDLE;
    initialized_ = false;
    buffersReady_ = false;
}

void SurfaceWaterSim::createDescriptorLayout() {
    VkDevice device = app_->getDevice();
    std::array<VkDescriptorSetLayoutBinding, 12> bindings{};
    uint32_t bi = 0;
    // 0 = main surface-water SSBO, 1 = scratch, 2 = rain particles,
    // 3 = impacts, 4..9 = flattened world-SDF tables, 10 = stats.
    const uint32_t storageBindings[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
    for (uint32_t b : storageBindings) {
        VkDescriptorSetLayoutBinding& e = bindings[bi++];
        e.binding = b;
        e.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        e.descriptorCount = 1;
        e.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    }
    // 27 = shared WindFieldBlock UBO.
    {
        VkDescriptorSetLayoutBinding& e = bindings[bi++];
        e.binding = 27;
        e.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        e.descriptorCount = 1;
        e.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    }
    descLayout_ = app_->createDescriptorSetLayout(
        bindings.data(), bi, 0, nullptr,
        "SurfaceWaterSim: descriptor set layout");
    if (descLayout_ == VK_NULL_HANDLE)
        throw std::runtime_error("SurfaceWaterSim: descriptor set layout");

    pipelineLayout_ = app_->createPipelineLayout(
        &descLayout_, 1, nullptr, 0, 0, "SurfaceWaterSim: pipeline layout");
    if (pipelineLayout_ == VK_NULL_HANDLE)
        throw std::runtime_error("SurfaceWaterSim: pipeline layout");

    VkDescriptorPoolSize poolSizes[2]{};
    poolSizes[0].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    poolSizes[0].descriptorCount = 11;
    poolSizes[1].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    poolSizes[1].descriptorCount = 1;
    VkDescriptorPoolCreateInfo dpi{};
    dpi.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    dpi.poolSizeCount = 2;
    dpi.pPoolSizes = poolSizes;
    dpi.maxSets = 1;
    if (vkCreateDescriptorPool(device, &dpi, nullptr, &descPool_) != VK_SUCCESS)
        throw std::runtime_error("SurfaceWaterSim: descriptor pool");
    app_->resources.addDescriptorPool(descPool_, "SurfaceWaterSim: descPool");

    VkDescriptorSetAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    ai.descriptorPool = descPool_;
    ai.descriptorSetCount = 1;
    ai.pSetLayouts = &descLayout_;
    if (vkAllocateDescriptorSets(device, &ai, &descSet_) != VK_SUCCESS)
        throw std::runtime_error("SurfaceWaterSim: descriptor set");
    app_->resources.addDescriptorSet(descSet_, "SurfaceWaterSim: descSet");
}

void SurfaceWaterSim::createPipelines() {
    auto makePipeline = [this](const char* spvPath, const char* name) -> VkPipeline {
        VkShaderModule module = app_->getOrCreateShaderModule(spvPath);
        if (module == VK_NULL_HANDLE) {
            std::cerr << "[SurfaceWaterSim] missing shader module " << spvPath
                      << std::endl;
            return VK_NULL_HANDLE;
        }
        VkPipelineShaderStageCreateInfo stage{};
        stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        stage.module = module;
        stage.pName = "main";
        return app_->createComputePipeline(stage, pipelineLayout_, 0, name);
    };
    groundPipeline_ = makePipeline(
        "shaders/computation/weather/SurfaceWaterGround.comp.spv",
        "SurfaceWaterSim: ground pipeline");
    rainPipeline_ = makePipeline(
        "shaders/computation/weather/RainParticles.comp.spv",
        "SurfaceWaterSim: rain pipeline");
    accumulatePipeline_ = makePipeline(
        "shaders/computation/weather/SurfaceWaterAccumulate.comp.spv",
        "SurfaceWaterSim: accumulate pipeline");
    redistributePipeline_ = makePipeline(
        "shaders/computation/weather/SurfaceWaterRedistribute.comp.spv",
        "SurfaceWaterSim: redistribute pipeline");
}

void SurfaceWaterSim::destroyCellBuffers(VulkanApp* vkApp) {
    if (!vkApp) return;
    for (Buffer* b : {&main_, &scratch_, &impacts_}) {
        if (b->buffer != VK_NULL_HANDLE) vkApp->destroyBuffer(*b);
        *b = {};
    }
    buffersReady_ = false;
}

void SurfaceWaterSim::allocateCellBuffers() {
    const uint32_t tileCount = poolTilesX_ * poolTilesZ_;
    cellsWordOffset_ = kSurfaceWaterHeaderWords + tileCount * kSurfaceWaterTileWords;
    cellCount_ = tileCount * tileCells_ * tileCells_;
    mainBytes_ = static_cast<VkDeviceSize>(cellsWordOffset_ + cellCount_ * kSurfaceWaterCellWords) * 4u;
    // Scratch mirrors the main buffer word layout (params+tiles header area is
    // unused but keeps the cell word offset identical on both buffers).
    scratchBytes_ = mainBytes_;
    impactsBytes_ = static_cast<VkDeviceSize>(cellCount_) * sizeof(SurfaceWaterImpact);

    const VkMemoryPropertyFlags deviceLocal = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    const VkBufferUsageFlags storage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;

    main_ = app_->createBuffer(
        mainBytes_,
        storage | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        deviceLocal, true);
    scratch_ = app_->createBuffer(scratchBytes_, storage, deviceLocal, true);
    impacts_ = app_->createBuffer(
        impactsBytes_,
        storage | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
        deviceLocal, true);

    if (rain_.buffer == VK_NULL_HANDLE) {
        rain_ = app_->createBuffer(
            kSurfaceWaterMaxRainParticles * sizeof(RainParticle),
            storage, deviceLocal, true);
    }
    if (stats_.buffer == VK_NULL_HANDLE) {
        stats_ = app_->createBuffer(16, storage, deviceLocal, true);
    }
    if (dummyWind_.buffer == VK_NULL_HANDLE) {
        dummyWind_ = app_->createBuffer(
            sizeof(WindField), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            true);
    }
    buffersReady_ = true;
}

bool SurfaceWaterSim::configure(uint32_t poolTilesX, uint32_t poolTilesZ,
                                uint32_t tileCells) {
    poolTilesX = std::clamp(poolTilesX, 1u, 48u);
    poolTilesZ = std::clamp(poolTilesZ, 1u, 48u);
    tileCells = std::clamp(tileCells, 8u, 32u);
    if (buffersReady_ && poolTilesX == poolTilesX_ && poolTilesZ == poolTilesZ_ &&
        tileCells == tileCells_) {
        return false;
    }
    if (buffersReady_) (void)app_->deviceWaitIdle();
    Buffer oldMain = main_;
    Buffer oldScratch = scratch_;
    Buffer oldImpacts = impacts_;
    main_ = scratch_ = impacts_ = {};
    poolTilesX_ = poolTilesX;
    poolTilesZ_ = poolTilesZ;
    tileCells_ = tileCells;
    allocateCellBuffers();
    writeDescriptors();
    if (oldMain.buffer != VK_NULL_HANDLE) app_->destroyBuffer(oldMain);
    if (oldScratch.buffer != VK_NULL_HANDLE) app_->destroyBuffer(oldScratch);
    if (oldImpacts.buffer != VK_NULL_HANDLE) app_->destroyBuffer(oldImpacts);
    return true;
}

void SurfaceWaterSim::ensureSdfTables(size_t nodeCount) {
    const size_t cap = std::max<size_t>(nodeCount, 1024u);
    if (cap <= nodeCap_ && bSdf0_.buffer != VK_NULL_HANDLE) return;
    if (nodeCap_ > 0 && descSet_ != VK_NULL_HANDLE) (void)app_->deviceWaitIdle();
    const VkMemoryPropertyFlags host =
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    const VkBufferUsageFlags usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    Buffer newSdf0 = app_->createBuffer(cap * sizeof(glm::vec4), usage, host, true);
    Buffer newSdf1 = app_->createBuffer(cap * sizeof(glm::vec4), usage, host, true);
    Buffer newCube = app_->createBuffer(cap * sizeof(glm::vec4), usage, host, true);
    Buffer newMeta = app_->createBuffer(cap * sizeof(glm::ivec4), usage, host, true);
    Buffer newC03 = app_->createBuffer(cap * sizeof(glm::ivec4), usage, host, true);
    Buffer newC47 = app_->createBuffer(cap * sizeof(glm::ivec4), usage, host, true);
    Buffer oldSdf0 = bSdf0_, oldSdf1 = bSdf1_, oldCube = bCube_;
    Buffer oldMeta = bMeta_, oldC03 = bChild03_, oldC47 = bChild47_;
    bSdf0_ = newSdf0; bSdf1_ = newSdf1; bCube_ = newCube;
    bMeta_ = newMeta; bChild03_ = newC03; bChild47_ = newC47;
    nodeCap_ = cap;
    writeDescriptors();
    if (oldSdf0.buffer != VK_NULL_HANDLE) app_->destroyBuffer(oldSdf0);
    if (oldSdf1.buffer != VK_NULL_HANDLE) app_->destroyBuffer(oldSdf1);
    if (oldCube.buffer != VK_NULL_HANDLE) app_->destroyBuffer(oldCube);
    if (oldMeta.buffer != VK_NULL_HANDLE) app_->destroyBuffer(oldMeta);
    if (oldC03.buffer != VK_NULL_HANDLE) app_->destroyBuffer(oldC03);
    if (oldC47.buffer != VK_NULL_HANDLE) app_->destroyBuffer(oldC47);
}

void SurfaceWaterSim::uploadRegion(const std::vector<OctreeGpuNode>& nodes) {
    if (!initialized_) return;
    const size_t count = std::min(nodes.size(), kMaxRegionNodes);
    ensureSdfTables(count);
    auto* sdf0 = static_cast<glm::vec4*>(bSdf0_.mappedData);
    auto* sdf1 = static_cast<glm::vec4*>(bSdf1_.mappedData);
    auto* cube = static_cast<glm::vec4*>(bCube_.mappedData);
    auto* meta = static_cast<glm::ivec4*>(bMeta_.mappedData);
    auto* c03 = static_cast<glm::ivec4*>(bChild03_.mappedData);
    auto* c47 = static_cast<glm::ivec4*>(bChild47_.mappedData);
    if (!sdf0 || !sdf1 || !cube || !meta || !c03 || !c47) return;
    std::memset(sdf0, 0, nodeCap_ * sizeof(glm::vec4));
    std::memset(sdf1, 0, nodeCap_ * sizeof(glm::vec4));
    std::memset(cube, 0, nodeCap_ * sizeof(glm::vec4));
    std::memset(meta, 0, nodeCap_ * sizeof(glm::ivec4));
    std::memset(c03, 0, nodeCap_ * sizeof(glm::ivec4));
    std::memset(c47, 0, nodeCap_ * sizeof(glm::ivec4));
    for (size_t i = 0; i < count; ++i) {
        const OctreeGpuNode& n = nodes[i];
        sdf0[i] = glm::vec4(n.sdf[0], n.sdf[1], n.sdf[2], n.sdf[3]);
        sdf1[i] = glm::vec4(n.sdf[4], n.sdf[5], n.sdf[6], n.sdf[7]);
        cube[i] = glm::vec4(n.cubeMin, n.cubeSize);
        meta[i] = glm::ivec4(n.lod, n.type, n.brushIndex, n.flags);
        c03[i] = glm::ivec4(n.children[0], n.children[1], n.children[2], n.children[3]);
        c47[i] = glm::ivec4(n.children[4], n.children[5], n.children[6], n.children[7]);
    }
}

void SurfaceWaterSim::writeDescriptors() {
    if (descSet_ == VK_NULL_HANDLE || app_ == nullptr) return;
    VkBuffer bufs[11] = {
        main_.buffer, scratch_.buffer, rain_.buffer, impacts_.buffer,
        bSdf0_.buffer, bSdf1_.buffer, bCube_.buffer, bMeta_.buffer,
        bChild03_.buffer, bChild47_.buffer, stats_.buffer};
    VkBuffer fallback = main_.buffer != VK_NULL_HANDLE ? main_.buffer
        : (spare_.buffer != VK_NULL_HANDLE ? spare_.buffer
        : (rain_.buffer != VK_NULL_HANDLE ? rain_.buffer : VK_NULL_HANDLE));
    if (fallback == VK_NULL_HANDLE) return;
    const uint32_t bindings[11] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
    VkBuffer windBuf = boundWind_ != VK_NULL_HANDLE
        ? boundWind_ : dummyWind_.buffer;
    if (windBuf == VK_NULL_HANDLE) windBuf = fallback;

    DescriptorWriter writer(app_->getDevice());
    for (int i = 0; i < 11; ++i) {
        VkBuffer b = bufs[i] != VK_NULL_HANDLE ? bufs[i] : fallback;
        writer.writeBuffer(descSet_, bindings[i],
                           VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, b, 0,
                           app_->getClampedWholeSizeRange(b));
    }
    writer.writeBuffer(descSet_, 27, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                       windBuf, 0, sizeof(WindField));
    writer.flush();
}

void SurfaceWaterSim::computeBarrier(VkCommandBuffer cmd) const {
    VkMemoryBarrier2 mb{};
    mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
    mb.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    mb.srcAccessMask = VK_ACCESS_2_SHADER_WRITE_BIT;
    mb.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    mb.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT;
    VkDependencyInfo dep{};
    dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dep.memoryBarrierCount = 1;
    dep.pMemoryBarriers = &mb;
    vkCmdPipelineBarrier2(cmd, &dep);
}

void SurfaceWaterSim::transferToComputeBarrier(VkCommandBuffer cmd) {
    // Host/transfer writes (vkCmdUpdateBuffer params/tiles and vkCmdFillBuffer
    // impact clear) must be visible to the compute passes reading them.
    VkMemoryBarrier2 mb{};
    mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
    mb.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
    mb.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    mb.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    mb.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_SHADER_WRITE_BIT;
    VkDependencyInfo dep{};
    dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dep.memoryBarrierCount = 1;
    dep.pMemoryBarriers = &mb;
    vkCmdPipelineBarrier2(cmd, &dep);
}

void SurfaceWaterSim::computeToFragmentBarrier(VkCommandBuffer cmd) {
    // Compute writes the shading buffer; the octree fragment shading pass
    // (set 2 binding 6) reads it in the same command buffer submission.
    VkMemoryBarrier2 mb{};
    mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
    mb.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    mb.srcAccessMask = VK_ACCESS_2_SHADER_WRITE_BIT;
    mb.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
    mb.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT;
    VkDependencyInfo dep{};
    dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dep.memoryBarrierCount = 1;
    dep.pMemoryBarriers = &mb;
    vkCmdPipelineBarrier2(cmd, &dep);
}

void SurfaceWaterSim::dispatch(VkCommandBuffer cmd, const FrameConfig& cfg) {
    if (!initialized_ || !buffersReady_ || cmd == VK_NULL_HANDLE) return;
    if (!cfg.enabled || cfg.tiles.empty()) return;
    if (cfg.tiles.size() != static_cast<size_t>(poolTilesX_ * poolTilesZ_)) return;

    // Bind the shared wind field once it becomes available.
    if (cfg.windBuffer != VK_NULL_HANDLE && cfg.windBuffer != boundWind_) {
        boundWind_ = cfg.windBuffer;
        writeDescriptors();
    }

    SurfaceWaterParams params = cfg.params;
    // offsets.x / offsets.y are raw uint words in the SSBO (cells base word
    // offset and cell count), not floats.
    uint32_t* raw = reinterpret_cast<uint32_t*>(&params);
    raw[28] = cellsWordOffset_;
    raw[29] = cellCount_;

    // GPU-timeline uploads avoid host/GPU races on the persistent buffer.
    vkCmdUpdateBuffer(cmd, main_.buffer, 0, sizeof(SurfaceWaterParams), &params);
    if (cfg.tilesDirty) {
        const VkDeviceSize tileBytes =
            static_cast<VkDeviceSize>(cfg.tiles.size()) * sizeof(SurfaceWaterTile);
        vkCmdUpdateBuffer(cmd, main_.buffer,
                          sizeof(SurfaceWaterParams), tileBytes,
                          cfg.tiles.data());
    }
    // Clear per-cell impact counters before the rain collision pass.
    vkCmdFillBuffer(cmd, impacts_.buffer, 0, impactsBytes_, 0u);
    transferToComputeBarrier(cmd);

    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipelineLayout_,
                            0, 1, &descSet_, 0, nullptr);

    const auto& ts = cfg.timestamps;
    auto markTop = [&](uint32_t slot) {
        if (ts.markTop) ts.markTop(ts.context, cmd, slot);
    };
    auto markBottom = [&](uint32_t slot) {
        if (ts.markBottom) ts.markBottom(ts.context, cmd, slot);
    };

    const uint64_t totalCells = static_cast<uint64_t>(cellCount_);
    if (cfg.groundBake && groundPipeline_ != VK_NULL_HANDLE) {
        markTop(32);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, groundPipeline_);
        vkCmdDispatch(cmd, groupsFor(totalCells, kLocalSize), 1, 1);
        markBottom(33);
        computeBarrier(cmd);
    }

    const uint32_t activeRain = activeRainHost(params);
    if (activeRain > 0 && cfg.dt > 0.0f && rainPipeline_ != VK_NULL_HANDLE) {
        markTop(34);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, rainPipeline_);
        vkCmdDispatch(cmd, groupsFor(activeRain, kLocalSize), 1, 1);
        markBottom(35);
        computeBarrier(cmd);
    }

    if (accumulatePipeline_ != VK_NULL_HANDLE && cfg.dt > 0.0f) {
        markTop(36);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, accumulatePipeline_);
        vkCmdDispatch(cmd, groupsFor(totalCells, kLocalSize), 1, 1);
        markBottom(37);
        computeBarrier(cmd);
    }
    if (redistributePipeline_ != VK_NULL_HANDLE && cfg.dt > 0.0f) {
        markTop(38);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, redistributePipeline_);
        vkCmdDispatch(cmd, groupsFor(totalCells, kLocalSize), 1, 1);
        markBottom(39);
        computeBarrier(cmd);
    }
    computeToFragmentBarrier(cmd);
}
