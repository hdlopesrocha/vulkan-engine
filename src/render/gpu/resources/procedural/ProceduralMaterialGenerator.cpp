#include "src/render/gpu/resources/procedural/ProceduralMaterialGenerator.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>

#include <backends/imgui_impl_vulkan.h>

#include "src/geometry/procedural/ProceduralTextureCatalog.hpp"
#include "src/geometry/procedural/StadiumMaterialProfiles.hpp"
#include "src/geometry/procedural/ProceduralTextureFamily.hpp"
#include "src/render/gpu/core/PipelineCompileLock.hpp"
#include "src/render/gpu/core/VulkanApp.hpp"
#include "src/render/gpu/pipeline/ShaderStage.hpp"
#include "src/render/gpu/resources/MaterialManager.hpp"
#include "src/render/gpu/resources/TextureArrayManager.hpp"
#include "src/core/types/BrushMap.hpp"
#include "src/core/types/ImageType.hpp"
#include "src/geometry/materials/MaterialMixLibrary.hpp"
#include "src/core/types/BrushMode.hpp"

namespace {

using Clock = std::chrono::steady_clock;

float elapsedMs(Clock::time_point start) {
    return std::chrono::duration<float, std::milli>(Clock::now() - start).count();
}

VkImage arrayImageForMap(TextureArrayManager* textures, int map) {
    if (!textures) return VK_NULL_HANDLE;
    switch (map) {
        case 0: return textures->albedoArray.image;
        case 1: return textures->normalArray.image;
        case 2: return textures->bumpArray.image;
        case 3: return textures->roughnessArray.image;
        case 4: return textures->aoArray.image;
        default: return VK_NULL_HANDLE;
    }
}

VkImageView createStorageLayerView(VulkanApp* app, VkImage image, uint32_t layer) {
    if (!app || image == VK_NULL_HANDLE) return VK_NULL_HANDLE;
    VkImageViewCreateInfo vi{};
    vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vi.image = image;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = VK_FORMAT_R8G8B8A8_UNORM;
    vi.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    vi.subresourceRange.baseMipLevel = 0;
    vi.subresourceRange.levelCount = 1;
    vi.subresourceRange.baseArrayLayer = layer;
    vi.subresourceRange.layerCount = 1;
    VkImageView view = VK_NULL_HANDLE;
    if (vkCreateImageView(app->getDevice(), &vi, nullptr, &view) != VK_SUCCESS)
        throw std::runtime_error("ProceduralMaterialGenerator: failed to create layer view");
    app->resources.addImageView(view, "ProceduralMaterialGenerator: layer view");
    return view;
}

void destroyView(VulkanApp* app, VkImageView& view) {
    if (!app || view == VK_NULL_HANDLE) {
        view = VK_NULL_HANDLE;
        return;
    }
    const VkDevice device = app->getDevice();
    if (app->resources.removeImageView(view)) vkDestroyImageView(device, view, nullptr);
    view = VK_NULL_HANDLE;
}

#ifndef PROCEDURAL_MATERIAL_GENERATOR_TEST_SEAM
void storageBarrier(VkCommandBuffer cmd) {
    // Why: publish compute image writes before the next compute stage reads
    // the same intermediate / layer storage.
    VkMemoryBarrier2 mb{};
    mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
    mb.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    mb.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    mb.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    mb.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT |
                       VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    VkDependencyInfo dep{};
    dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dep.memoryBarrierCount = 1;
    dep.pMemoryBarriers = &mb;
    vkCmdPipelineBarrier2(cmd, &dep);
}
#endif

}  // namespace

uint32_t ProceduralMaterialGenerator::poolLayer(uint32_t slot) const {
    return slot < poolLayers_.size() ? poolLayers_[slot] : 0u;
}

ProceduralTextureSettings& ProceduralMaterialGenerator::settings(uint32_t base) {
    if (base >= settings_.size())
        throw std::out_of_range("ProceduralMaterialGenerator::settings");
    return settings_[base];
}

int ProceduralMaterialGenerator::slotForBase(uint32_t base) const {
    return base < baseToSlot_.size() ? baseToSlot_[base] : -1;
}

uint32_t ProceduralMaterialGenerator::layerForBase(uint32_t base) const {
    if (base >= baseCount_) return base;
    const int slot = slotForBase(base);
    return slot >= 0 ? poolLayer(static_cast<uint32_t>(slot)) : base;
}

bool ProceduralMaterialGenerator::isBaseGenerated(uint32_t base) const {
    const int slot = slotForBase(base);
    if (slot < 0 || slot >= static_cast<int>(slotGenerated_.size())) return false;
    return slotGenerated_[static_cast<size_t>(slot)] &&
           settingsEqual(settings_[base],
                         slotGeneratedSettings_[static_cast<size_t>(slot)]);
}

bool ProceduralMaterialGenerator::isBaseDirty(uint32_t base) const {
    if (base >= baseCount_) return false;
    return pending_[base] || !isBaseGenerated(base);
}

uint32_t ProceduralMaterialGenerator::generatedBaseCount() const {
    uint32_t n = 0;
    for (uint32_t base = 0; base < baseCount_; ++base)
        if (isBaseGenerated(base)) ++n;
    return n;
}

ProceduralTextureParamsGpu ProceduralMaterialGenerator::packParameters(
    uint32_t base, const ProceduralTextureSettings& s, uint32_t resolution,
    const ProceduralSdfSettings* quality) {
    return packProceduralTextureParameters(base, s, resolution, quality);
}

void ProceduralMaterialGenerator::setQuality(
    const ProceduralSdfSettings& quality) {
    const ProceduralSdfSettings& q = quality;
    const ProceduralSdfSettings& o = quality_;
    if (q.quality == o.quality && q.geometryDetail == o.geometryDetail &&
        q.shadingDetail == o.shadingDetail && q.noiseOctaves == o.noiseOctaves &&
        q.pebbleCandidateRadius == o.pebbleCandidateRadius &&
        q.lodFilter == o.lodFilter && q.evaluationBudget == o.evaluationBudget)
        return;
    quality_ = q;
    if (!initialized_) return;
    // Live shading/shadow/geometry reads the host-coherent scene table, so
    // repack immediately; baked preview slices and thumbnails refresh through
    // the normal throttled pending queue.
    syncAllSceneParams();
    for (uint32_t base = 0; base < baseCount_ && base < pending_.size(); ++base) {
        pending_[base] = true;
        if (base < pendingSince_.size()) pendingSince_[base] = ++useCounter_;
    }
    lastEditedBase_ = -1;
    if (thumbnailsRequested_) thumbnailRefreshPending_ = true;
    std::cout << "[ProceduralMaterials] quality="
              << proceduralSdfQualityName(quality_.quality)
              << " detail=" << quality_.geometryDetail
              << " shading=" << quality_.shadingDetail
              << " octaves=" << quality_.noiseOctaves
              << " candidates="
              << (quality_.pebbleCandidateRadius > 0 ? 27 : 1)
              << std::endl;
}

bool ProceduralMaterialGenerator::settingsEqual(
    const ProceduralTextureSettings& a, const ProceduralTextureSettings& b) {
    return proceduralTextureSettingsEqual(a, b);
}

void ProceduralMaterialGenerator::publishMapping(uint32_t base, uint32_t layer) {
    if (base >= baseCount_) return;
    const uint32_t index = kProceduralBrushMapOffset + base;
    const BrushImage image{ImageType::Image, layer};
    if (brushMap_ && index < brushMap_->size()) (*brushMap_)[index] = image;
    if (materialManager_ && app_ && index < materialManager_->brushMapEntryCount())
        materialManager_->updateBrushMap(index, image, app_);
    // Dedicated stadium material bases (199..252) are free low slots, so mirror
    // their cache layer there as a defensive fallback for shaders with a
    // bounded BrushMap view. Never touch low entries 113..198: those belong to
    // terrain mixers, paint/video/extra materials and texture-mixer brushes.
    if (StadiumMaterialProfiles::validMaterialBase(base)) {
        if (brushMap_ && base < brushMap_->size())
            (*brushMap_)[base] = image;
        if (materialManager_ && app_ && base < materialManager_->brushMapEntryCount())
            materialManager_->updateBrushMap(base, image, app_);
    }
}

namespace {
constexpr char kProcProfileMagic[8] = {'P','R','O','C','P','R','O','1'};
constexpr uint32_t kProcProfileVersion = 2; // v2 adds technique + quality
}  // namespace

bool ProceduralMaterialGenerator::saveProfiles(const std::string& path) const {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(kProcProfileMagic, sizeof(kProcProfileMagic));
    const uint32_t version = kProcProfileVersion;
    const uint32_t count = static_cast<uint32_t>(settings_.size());
    const uint32_t recordBytes = static_cast<uint32_t>(sizeof(ProceduralTextureSettings));
    out.write(reinterpret_cast<const char*>(&version), sizeof(version));
    out.write(reinterpret_cast<const char*>(&count), sizeof(count));
    out.write(reinterpret_cast<const char*>(&recordBytes), sizeof(recordBytes));
    out.write(reinterpret_cast<const char*>(&quality_),
              sizeof(ProceduralSdfSettings));
    if (count > 0)
        out.write(reinterpret_cast<const char*>(settings_.data()),
                  static_cast<std::streamsize>(count) * sizeof(ProceduralTextureSettings));
    return out.good();
}

bool ProceduralMaterialGenerator::loadProfiles(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    char magic[8]{};
    in.read(magic, sizeof(magic));
    if (!in || std::memcmp(magic, kProcProfileMagic, sizeof(magic)) != 0)
        return false;
    uint32_t version = 0, count = 0, recordBytes = 0;
    in.read(reinterpret_cast<char*>(&version), sizeof(version));
    in.read(reinterpret_cast<char*>(&count), sizeof(count));
    in.read(reinterpret_cast<char*>(&recordBytes), sizeof(recordBytes));
    if (!in || version > kProcProfileVersion ||
        recordBytes != sizeof(ProceduralTextureSettings))
        return false;
    ProceduralSdfSettings q = quality_;
    in.read(reinterpret_cast<char*>(&q), sizeof(q));
    if (!in) q = quality_;
    // Sanitize quality fields; unknown quality ids fall back to Balanced.
    if (static_cast<uint32_t>(q.quality) >= kProceduralSdfQualityCount)
        q = ProceduralSdfSettings::preset(ProceduralSdfQuality::Balanced);
    q.geometryDetail = std::clamp(q.geometryDetail, 0.25f, 1.5f);
    q.shadingDetail = std::clamp(q.shadingDetail, 0.0f, 1.25f);
    q.noiseOctaves = std::clamp(q.noiseOctaves, 1, 5);
    q.pebbleCandidateRadius = std::clamp(q.pebbleCandidateRadius, 0, 1);
    q.lodFilter = std::clamp(q.lodFilter, 0.0f, 1.0f);
    q.evaluationBudget = std::clamp(q.evaluationBudget, 1, 2);
    quality_ = q;
    const uint32_t n = std::min(count, static_cast<uint32_t>(settings_.size()));
    for (uint32_t i = 0; i < n; ++i) {
        ProceduralTextureSettings s{};
        in.read(reinterpret_cast<char*>(&s), sizeof(s));
        if (!in) break;
        if (static_cast<uint32_t>(s.technique) >=
            kProceduralCompositionTechniqueCount)
            s.technique = ProceduralCompositionTechnique::Union;
        if (!std::isfinite(s.sdfRelief) || s.sdfRelief < 0.0f) s.sdfRelief = 1.0f;
        settings_[i] = s;
    }
    if (!initialized_) return true;
    syncAllSceneParams();
    for (uint32_t base = 0; base < baseCount_ && base < pending_.size(); ++base) {
        pending_[base] = true;
        if (base < pendingSince_.size()) pendingSince_[base] = ++useCounter_;
    }
    if (thumbnailsRequested_) thumbnailRefreshPending_ = true;
    return true;
}

void ProceduralMaterialGenerator::syncSceneParam(uint32_t base) {
#ifdef PROCEDURAL_MATERIAL_GENERATOR_TEST_SEAM
    (void)base;
    return;
#else
    if (sceneParamsBuffer_.mappedData == nullptr ||
        sceneParamsSize_ < static_cast<VkDeviceSize>(kBaseMaterialCount) * sizeof(ProceduralTextureParamsGpu))
        return;
    if (base >= kBaseMaterialCount) return;
    ProceduralTextureParamsGpu packed{};
    if (base < baseCount_ && base < settings_.size())
        packed = packParameters(base, settings_[base], resWidth_, &quality_);
    std::memcpy(static_cast<std::uint8_t*>(sceneParamsBuffer_.mappedData) +
                    static_cast<size_t>(base) * sizeof(ProceduralTextureParamsGpu),
                &packed, sizeof(packed));
    ++sceneParamsRevision_;
#endif
}

void ProceduralMaterialGenerator::syncAllSceneParams() {
    if (sceneParamsBuffer_.mappedData == nullptr || sceneParamsSize_ == 0) return;
    std::memset(sceneParamsBuffer_.mappedData, 0,
                static_cast<size_t>(sceneParamsSize_));
    for (uint32_t base = 0; base < baseCount_; ++base) syncSceneParam(base);
}

void ProceduralMaterialGenerator::setActiveSceneBrushes(
    const std::vector<int32_t>& rawBrushes) {
    const uint64_t mixRevision = mixLibrary_ ? mixLibrary_->revision() : 0u;
    if (activeProceduralConfigured_ && activeRawBrushes_ == rawBrushes &&
        activeProceduralMixRevision_ == mixRevision)
        return;
    activeProceduralConfigured_ = true;
    activeRawBrushes_ = rawBrushes;
    refreshActiveProceduralBases();
}

void ProceduralMaterialGenerator::setActiveLabComposition(bool active,
                                                      float maxReliefMeters) {
    activeLab_ = active;
    activeLabMaxRelief_ = active
        ? std::clamp(maxReliefMeters, 0.0f, 64.0f) : 0.0f;
}

void ProceduralMaterialGenerator::refreshActiveProceduralBases() {
    activeProceduralBases_.clear();
    activeLabBrushInScene_ = false;
    activeProceduralMixRevision_ = mixLibrary_ ? mixLibrary_->revision() : 0u;
    activeUseFallbackAll_ = !activeProceduralConfigured_;
    if (!activeProceduralConfigured_ || activeRawBrushes_.empty()) return;
    bool unresolvedProcedural = false;
    for (int32_t raw : activeRawBrushes_) {
        if (isLabBrush(raw)) {
            activeLabBrushInScene_ = true;
            continue;
        }
        const int base = brushBaseIndex(raw);
        if (isProceduralBrush(raw)) {
            const size_t before = activeProceduralBases_.size();
            collectBrushMaterials(static_cast<uint32_t>(base),
                                  activeProceduralBases_);
            if (activeProceduralBases_.size() == before)
                unresolvedProcedural = true;
            continue;
        }
        if (!mixLibrary_) continue;
        const MaterialMixReference ref =
            mixLibrary_->resolve(static_cast<uint32_t>(base));
        if (ref.mode != MaterialMixMode::TextureMix ||
            ref.index >= mixLibrary_->textureMixerCount())
            continue;
        const TextureMaterialMixer& mixer = mixLibrary_->textureMixer(ref.index);
        for (const TextureMaterialMixer::Entry& entry : mixer.entries) {
            const int material = static_cast<int>(entry.material);
            if (!isProceduralBrush(material)) continue;
            const uint32_t materialBase = static_cast<uint32_t>(
                brushBaseIndex(material));
            if (materialBase < baseCount_)
                activeProceduralBases_.push_back(materialBase);
        }
    }
    std::sort(activeProceduralBases_.begin(), activeProceduralBases_.end());
    activeProceduralBases_.erase(
        std::unique(activeProceduralBases_.begin(), activeProceduralBases_.end()),
        activeProceduralBases_.end());
    // A procedural brush whose base cannot be resolved to any catalogue
    // material keeps the conservative all-profile fallback rather than
    // silently disabling its live SDF field.
    activeUseFallbackAll_ = unresolvedProcedural;
}

float ProceduralMaterialGenerator::maxSdfReliefMeters() const {
    float maximum = activeLab_ ? activeLabMaxRelief_ : 0.0f;
    if (activeUseFallbackAll_) {
        for (uint32_t base = 0; base < baseCount_ && base < settings_.size(); ++base) {
            const ProceduralTextureSettings& s = settings_[base];
            if (!s.sdfEnabled) continue;
            const float relief = std::clamp(s.sdfRelief, 0.0f, 8.0f) *
                                 std::clamp(s.relief, 0.0f, 2.0f) *
                                 std::clamp(s.bumpAmplitude, 0.0f, 2.0f);
            maximum = std::max(maximum, relief);
        }
        return maximum;
    }
    for (uint32_t base : activeProceduralBases_) {
        if (base >= baseCount_ || base >= settings_.size()) continue;
        const ProceduralTextureSettings& s = settings_[base];
        if (!s.sdfEnabled) continue;
        const float relief = std::clamp(s.sdfRelief, 0.0f, 8.0f) *
                             std::clamp(s.relief, 0.0f, 2.0f) *
                             std::clamp(s.bumpAmplitude, 0.0f, 2.0f);
        maximum = std::max(maximum, relief);
    }
    return maximum;
}

bool ProceduralMaterialGenerator::hasActiveProceduralMaterials() const {
    if (activeLab_) return true;
    if (activeUseFallbackAll_) {
        for (uint32_t base = 0; base < baseCount_ && base < settings_.size(); ++base)
            if (settings_[base].sdfEnabled) return true;
        return false;
    }
    for (uint32_t base : activeProceduralBases_) {
        if (base < baseCount_ && base < settings_.size() && settings_[base].sdfEnabled)
            return true;
    }
    return false;
}

bool ProceduralMaterialGenerator::hasActiveSdfMaterials() const {
    if (activeLab_ && activeLabMaxRelief_ > 1.0e-6f) return true;
    if (activeUseFallbackAll_) {
        for (uint32_t base = 0; base < baseCount_ && base < settings_.size(); ++base) {
            const ProceduralTextureSettings& s = settings_[base];
            if (s.sdfEnabled && s.sdfRelief > 0.0f && s.relief > 0.0f &&
                s.bumpAmplitude > 0.0f)
                return true;
        }
        return false;
    }
    for (uint32_t base : activeProceduralBases_) {
        if (base >= baseCount_ || base >= settings_.size()) continue;
        const ProceduralTextureSettings& s = settings_[base];
        if (s.sdfEnabled && s.sdfRelief > 0.0f && s.relief > 0.0f &&
            s.bumpAmplitude > 0.0f)
            return true;
    }
    return false;
}

void ProceduralMaterialGenerator::createPipelines(VulkanApp* app) {
    const VkDevice device = app->getDevice();
    VkDescriptorSetLayoutBinding bindings[8]{};
    for (uint32_t b = 0; b < 8; ++b) {
        bindings[b].binding = b;
        bindings[b].descriptorType = (b == 0) ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER
                                              : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        bindings[b].descriptorCount = 1;
        bindings[b].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    }
    (void)device;
    descriptorSetLayout_ = app->createDescriptorSetLayout(
        bindings, 8, 0, nullptr, "ProceduralMaterialGenerator: descriptor layout");
    if (descriptorSetLayout_ == VK_NULL_HANDLE)
        throw std::runtime_error("ProceduralMaterialGenerator: descriptor layout");

    pipelineLayout_ = app->createPipelineLayout(
        &descriptorSetLayout_, 1, nullptr, 0, 0,
        "ProceduralMaterialGenerator: pipeline layout");
    if (pipelineLayout_ == VK_NULL_HANDLE)
        throw std::runtime_error("ProceduralMaterialGenerator: pipeline layout");

    const char* paths[kStageCount] = {
        "shaders/computation/procedural/ProceduralTextureSurface.comp.spv",
        "shaders/computation/procedural/ProceduralTextureNormal.comp.spv",
    };
    for (uint32_t i = 0; i < kStageCount; ++i) {
        VkShaderModule module = app->getOrCreateShaderModule(paths[i]);
        if (module == VK_NULL_HANDLE)
            throw std::runtime_error(std::string("ProceduralMaterialGenerator: missing ") + paths[i]);
        ShaderStage stage(module, VK_SHADER_STAGE_COMPUTE_BIT);
        pipelines_[i] = app->createComputePipeline(
            stage.info, pipelineLayout_, 0,
            (std::string("ProceduralMaterialGenerator: pipeline ") + paths[i]).c_str());
        if (pipelines_[i] == VK_NULL_HANDLE)
            throw std::runtime_error(std::string("ProceduralMaterialGenerator: pipeline ") + paths[i]);
    }

    VkShaderModule previewModule = app->getOrCreateShaderModule(
        "shaders/computation/procedural/ProceduralTexturePreview.comp.spv");
    if (previewModule == VK_NULL_HANDLE)
        throw std::runtime_error("ProceduralMaterialGenerator: missing preview shader");
    ShaderStage previewStage(previewModule, VK_SHADER_STAGE_COMPUTE_BIT);
    previewPipeline_ = app->createComputePipeline(
        previewStage.info, pipelineLayout_, 0,
        "ProceduralMaterialGenerator: preview pipeline");
    if (previewPipeline_ == VK_NULL_HANDLE)
        throw std::runtime_error("ProceduralMaterialGenerator: preview pipeline");
}

void ProceduralMaterialGenerator::createDescriptorResources(VulkanApp* app) {
    const VkDevice device = app->getDevice();
    const uint32_t sets = static_cast<uint32_t>(poolLayers_.size());
    VkDescriptorPoolSize sizes[2]{};
    sizes[0].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    sizes[0].descriptorCount = sets;
    sizes[1].type = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    sizes[1].descriptorCount = sets * 7u;
    VkDescriptorPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.poolSizeCount = 2;
    poolInfo.pPoolSizes = sizes;
    poolInfo.maxSets = sets;
    if (vkCreateDescriptorPool(device, &poolInfo, nullptr, &descriptorPool_) != VK_SUCCESS)
        throw std::runtime_error("ProceduralMaterialGenerator: descriptor pool");
    app->resources.addDescriptorPool(descriptorPool_,
                                     "ProceduralMaterialGenerator: descriptor pool");
    descriptorSets_.resize(sets, VK_NULL_HANDLE);
    for (uint32_t slot = 0; slot < sets; ++slot) {
        VkDescriptorSetAllocateInfo ai{};
        ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        ai.descriptorPool = descriptorPool_;
        ai.descriptorSetCount = 1;
        ai.pSetLayouts = &descriptorSetLayout_;
        if (app->allocateDescriptorSetsThreadSafe(&ai, &descriptorSets_[slot]) != VK_SUCCESS)
            throw std::runtime_error("ProceduralMaterialGenerator: descriptor set");
        app->resources.addDescriptorSet(descriptorSets_[slot],
                                        "ProceduralMaterialGenerator: descriptor set");
    }
}

void ProceduralMaterialGenerator::createIntermediates(VulkanApp* app,
                                                      uint32_t width,
                                                      uint32_t height) {
    VkImageCreateInfo ii{};
    ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.extent = {width, height, 1};
    ii.mipLevels = 1;
    ii.arrayLayers = 1;
    ii.format = VK_FORMAT_R32G32B32A32_SFLOAT;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    ii.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    app->createImageWithVma(ii, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                            surfaceTex_.image, surfaceTex_.allocation,
                            surfaceTex_.memory, "ProceduralMaterialGenerator: surfaceTex");
    app->resources.setImageArrayLayers(surfaceTex_.image, 1);
    VkImageViewCreateInfo vi{};
    vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vi.image = surfaceTex_.image;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = VK_FORMAT_R32G32B32A32_SFLOAT;
    vi.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    vi.subresourceRange.baseMipLevel = 0;
    vi.subresourceRange.levelCount = 1;
    vi.subresourceRange.baseArrayLayer = 0;
    vi.subresourceRange.layerCount = 1;
    if (vkCreateImageView(app->getDevice(), &vi, nullptr, &surfaceTex_.view) != VK_SUCCESS) {
        app->destroyImageWithVma(surfaceTex_.image, surfaceTex_.allocation, surfaceTex_.memory);
        surfaceTex_ = TextureImage{};
        throw std::runtime_error("ProceduralMaterialGenerator: surfaceTex view");
    }
    app->resources.addImageView(surfaceTex_.view, "ProceduralMaterialGenerator: surfaceTex view");
    surfaceTex_.mipLevels = 1;
    app->transitionImageLayout(surfaceTex_.image, VK_FORMAT_R32G32B32A32_SFLOAT,
                               VK_IMAGE_LAYOUT_UNDEFINED,
                               VK_IMAGE_LAYOUT_GENERAL, 1, 1);
    resWidth_ = width;
    resHeight_ = height;
    updateMemoryStats();
}

void ProceduralMaterialGenerator::destroyIntermediates(VulkanApp* app) {
    if (!app) return;
    if (surfaceTex_.view != VK_NULL_HANDLE) destroyView(app, surfaceTex_.view);
    if (surfaceTex_.image != VK_NULL_HANDLE)
        app->destroyImageWithVma(surfaceTex_.image, surfaceTex_.allocation, surfaceTex_.memory);
    surfaceTex_ = TextureImage{};
}

void ProceduralMaterialGenerator::createOutputViews(VulkanApp* app) {
    const uint32_t slots = static_cast<uint32_t>(poolLayers_.size());
    outputViews_.assign(static_cast<size_t>(slots) * 5u, VK_NULL_HANDLE);
    if (!app || !textures_) return;
    for (uint32_t slot = 0; slot < slots; ++slot) {
        for (uint32_t map = 0; map < 5; ++map) {
            const uint32_t layer = poolLayers_[slot];
            if (layer >= textures_->layerAmount) continue;
            outputViews_[slot * 5u + map] = createStorageLayerView(
                app, arrayImageForMap(textures_, static_cast<int>(map)), layer);
        }
    }
}

void ProceduralMaterialGenerator::destroyOutputViews(VulkanApp* app) {
    if (!app) return;
    for (VkImageView& view : outputViews_) destroyView(app, view);
    outputViews_.clear();
}

void ProceduralMaterialGenerator::createPreviewImage(VulkanApp* app,
                                                     uint32_t width,
                                                     uint32_t height) {
    VkImageCreateInfo ii{};
    ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.extent = {width, height, 1};
    ii.mipLevels = 1;
    ii.arrayLayers = 1;
    ii.format = VK_FORMAT_R8G8B8A8_UNORM;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    ii.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
               VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    app->createImageWithVma(ii, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                            previewImage_.image, previewImage_.allocation,
                            previewImage_.memory, "ProceduralMaterialGenerator: preview");
    app->resources.setImageArrayLayers(previewImage_.image, 1);
    VkImageViewCreateInfo vi{};
    vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vi.image = previewImage_.image;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = VK_FORMAT_R8G8B8A8_UNORM;
    vi.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    vi.subresourceRange.baseMipLevel = 0;
    vi.subresourceRange.levelCount = 1;
    vi.subresourceRange.baseArrayLayer = 0;
    vi.subresourceRange.layerCount = 1;
    if (vkCreateImageView(app->getDevice(), &vi, nullptr, &previewImage_.view) != VK_SUCCESS) {
        app->destroyImageWithVma(previewImage_.image, previewImage_.allocation, previewImage_.memory);
        previewImage_ = TextureImage{};
        throw std::runtime_error("ProceduralMaterialGenerator: preview view");
    }
    app->resources.addImageView(previewImage_.view, "ProceduralMaterialGenerator: preview view");
    previewImage_.mipLevels = 1;
    app->transitionImageLayout(previewImage_.image, VK_FORMAT_R8G8B8A8_UNORM,
                               VK_IMAGE_LAYOUT_UNDEFINED,
                               VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 1);
    previewLayout_ = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    previewSet_ = VK_NULL_HANDLE;
    updateMemoryStats();
}

void ProceduralMaterialGenerator::destroyPreviewImage(VulkanApp* app) {
    if (!app) return;
    if (previewSet_ != VK_NULL_HANDLE) {
        if (ImGui::GetCurrentContext() != nullptr)
            ImGui_ImplVulkan_RemoveTexture(previewSet_);
        previewSet_ = VK_NULL_HANDLE;
    }
    if (previewImage_.view != VK_NULL_HANDLE) destroyView(app, previewImage_.view);
    if (previewImage_.image != VK_NULL_HANDLE)
        app->destroyImageWithVma(previewImage_.image, previewImage_.allocation,
                                 previewImage_.memory);
    previewImage_ = TextureImage{};
    previewLayout_ = VK_IMAGE_LAYOUT_UNDEFINED;
}

void ProceduralMaterialGenerator::createThumbnailResources(VulkanApp* app) {
    if (!app || !textures_ || baseCount_ == 0) return;
    const VkDevice device = app->getDevice();

    VkImageCreateInfo ii{};
    ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.extent = {kThumbnailSize, kThumbnailSize, 1};
    ii.mipLevels = 1;
    ii.arrayLayers = baseCount_;
    ii.format = VK_FORMAT_R8G8B8A8_UNORM;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    ii.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    app->createImageWithVma(ii, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                            thumbnailImage_.image, thumbnailImage_.allocation,
                            thumbnailImage_.memory,
                            "ProceduralMaterialGenerator: thumbnails");
    app->resources.setImageArrayLayers(thumbnailImage_.image, baseCount_);
    thumbnailImage_.mipLevels = 1;
    thumbnailLayout_ = VK_IMAGE_LAYOUT_UNDEFINED;

    // Full-array compute view and one sampled 2D view/descriptor per base.
    VkImageViewCreateInfo avi{};
    avi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    avi.image = thumbnailImage_.image;
    avi.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
    avi.format = VK_FORMAT_R8G8B8A8_UNORM;
    avi.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    avi.subresourceRange.baseMipLevel = 0;
    avi.subresourceRange.levelCount = 1;
    avi.subresourceRange.baseArrayLayer = 0;
    avi.subresourceRange.layerCount = baseCount_;
    if (vkCreateImageView(device, &avi, nullptr, &thumbnailArrayView_) != VK_SUCCESS)
        throw std::runtime_error("ProceduralMaterialGenerator: thumbnail array view");
    app->resources.addImageView(thumbnailArrayView_,
                                "ProceduralMaterialGenerator: thumbnail array view");

    thumbnailLayerViews_.assign(baseCount_, VK_NULL_HANDLE);
    thumbnailSets_.assign(baseCount_, VK_NULL_HANDLE);
    for (uint32_t base = 0; base < baseCount_; ++base)
        thumbnailLayerViews_[base] =
            createStorageLayerView(app, thumbnailImage_.image, base);

    // Thumbnail compute: binding 0 = all 113 scene profiles, binding 1 = the
    // thumbnail image2DArray.
    VkDescriptorSetLayoutBinding cb[2]{};
    cb[0].binding = 0;
    cb[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    cb[0].descriptorCount = 1;
    cb[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    cb[1].binding = 1;
    cb[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    cb[1].descriptorCount = 1;
    cb[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    (void)device;
    thumbnailComputeSetLayout_ = app->createDescriptorSetLayout(
        cb, 2, 0, nullptr,
        "ProceduralMaterialGenerator: thumbnail compute layout");
    if (thumbnailComputeSetLayout_ == VK_NULL_HANDLE)
        throw std::runtime_error("ProceduralMaterialGenerator: thumbnail compute layout");
    thumbnailPipelineLayout_ = app->createPipelineLayout(
        &thumbnailComputeSetLayout_, 1, nullptr, 0, 0,
        "ProceduralMaterialGenerator: thumbnail pipeline layout");
    if (thumbnailPipelineLayout_ == VK_NULL_HANDLE)
        throw std::runtime_error("ProceduralMaterialGenerator: thumbnail pipeline layout");

    VkShaderModule thumbModule = app->getOrCreateShaderModule(
        "shaders/computation/procedural/ProceduralTextureThumbnail.comp.spv");
    if (thumbModule == VK_NULL_HANDLE)
        throw std::runtime_error("ProceduralMaterialGenerator: missing thumbnail shader");
    ShaderStage thumbStage(thumbModule, VK_SHADER_STAGE_COMPUTE_BIT);
    thumbnailPipeline_ = app->createComputePipeline(
        thumbStage.info, thumbnailPipelineLayout_, 0,
        "ProceduralMaterialGenerator: thumbnail pipeline");
    if (thumbnailPipeline_ == VK_NULL_HANDLE)
        throw std::runtime_error("ProceduralMaterialGenerator: thumbnail pipeline");

    VkDescriptorPoolSize cps[2]{};
    cps[0].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    cps[0].descriptorCount = 1;
    cps[1].type = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    cps[1].descriptorCount = 1;
    VkDescriptorPoolCreateInfo cpi{};
    cpi.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    cpi.poolSizeCount = 2;
    cpi.pPoolSizes = cps;
    cpi.maxSets = 1;
    if (vkCreateDescriptorPool(device, &cpi, nullptr, &thumbnailComputePool_) != VK_SUCCESS)
        throw std::runtime_error("ProceduralMaterialGenerator: thumbnail compute pool");
    app->resources.addDescriptorPool(thumbnailComputePool_,
                                     "ProceduralMaterialGenerator: thumbnail compute pool");
    VkDescriptorSetAllocateInfo cai{};
    cai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    cai.descriptorPool = thumbnailComputePool_;
    cai.descriptorSetCount = 1;
    cai.pSetLayouts = &thumbnailComputeSetLayout_;
    if (app->allocateDescriptorSetsThreadSafe(&cai, &thumbnailComputeSet_) != VK_SUCCESS)
        throw std::runtime_error("ProceduralMaterialGenerator: thumbnail compute set");
    app->resources.addDescriptorSet(thumbnailComputeSet_,
                                    "ProceduralMaterialGenerator: thumbnail compute set");

    VkDescriptorBufferInfo bufferInfo{};
    bufferInfo.buffer = sceneParamsBuffer_.buffer;
    bufferInfo.offset = 0;
    bufferInfo.range = sceneParamsSize_;
    VkDescriptorImageInfo storageInfo{};
    storageInfo.sampler = VK_NULL_HANDLE;
    storageInfo.imageView = thumbnailArrayView_;
    storageInfo.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
    VkWriteDescriptorSet cw[2]{};
    cw[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    cw[0].dstSet = thumbnailComputeSet_;
    cw[0].dstBinding = 0;
    cw[0].descriptorCount = 1;
    cw[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    cw[0].pBufferInfo = &bufferInfo;
    cw[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    cw[1].dstSet = thumbnailComputeSet_;
    cw[1].dstBinding = 1;
    cw[1].descriptorCount = 1;
    cw[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    cw[1].pImageInfo = &storageInfo;
    vkUpdateDescriptorSets(device, 2, cw, 0, nullptr);
}

void ProceduralMaterialGenerator::destroyThumbnailResources(VulkanApp* app) {
    if (!app) return;
    if (ImGui::GetCurrentContext() != nullptr) {
        for (VkDescriptorSet& ds : thumbnailSets_) {
            if (ds != VK_NULL_HANDLE) {
                ImGui_ImplVulkan_RemoveTexture(ds);
                ds = VK_NULL_HANDLE;
            }
        }
    }
    thumbnailSets_.clear();
    for (VkImageView& view : thumbnailLayerViews_) destroyView(app, view);
    thumbnailLayerViews_.clear();
    if (thumbnailArrayView_ != VK_NULL_HANDLE) destroyView(app, thumbnailArrayView_);
    if (thumbnailImage_.image != VK_NULL_HANDLE)
        app->destroyImageWithVma(thumbnailImage_.image, thumbnailImage_.allocation,
                                 thumbnailImage_.memory);
    thumbnailImage_ = TextureImage{};
    thumbnailLayerViews_.clear();
    thumbnailLayout_ = VK_IMAGE_LAYOUT_UNDEFINED;
    thumbnailComputeSetLayout_ = VK_NULL_HANDLE;
    thumbnailComputePool_ = VK_NULL_HANDLE;
    thumbnailComputeSet_ = VK_NULL_HANDLE;
    thumbnailPipelineLayout_ = VK_NULL_HANDLE;
    thumbnailPipeline_ = VK_NULL_HANDLE;
    thumbnailsRequested_ = false;
    thumbnailsReady_ = false;
    thumbnailRefreshPending_ = true;
}

void ProceduralMaterialGenerator::invalidateImGuiDescriptors() {
    // The ImGui backend/pool is being recreated; drop cached handles without
    // freeing them. The getters lazily register new descriptors against the
    // new pool.
    previewSet_ = VK_NULL_HANDLE;
    std::fill(thumbnailSets_.begin(), thumbnailSets_.end(), VK_NULL_HANDLE);
}

void ProceduralMaterialGenerator::updateMemoryStats() {
    const uint64_t pixels = static_cast<uint64_t>(resWidth_) * resHeight_;
    stats_.width = resWidth_;
    stats_.height = resHeight_;
    stats_.poolSlots = static_cast<uint32_t>(poolLayers_.size());
    stats_.intermediateBytes = pixels * 16ull;  // single RGBA32F surface record
    stats_.previewBytes = pixels * 4ull;        // one shared RGBA8 combined preview
}

void ProceduralMaterialGenerator::writeDescriptors(VulkanApp* app) {
    if (!app || !textures_ || paramsBuffer_.buffer == VK_NULL_HANDLE ||
        surfaceTex_.view == VK_NULL_HANDLE || previewImage_.view == VK_NULL_HANDLE)
        return;
    const VkDevice device = app->getDevice();
    VkDescriptorBufferInfo bufferInfo{};
    bufferInfo.buffer = paramsBuffer_.buffer;
    bufferInfo.offset = 0;
    bufferInfo.range = sizeof(ProceduralTextureParamsGpu);
    for (uint32_t slot = 0; slot < descriptorSets_.size(); ++slot) {
        if (descriptorSets_[slot] == VK_NULL_HANDLE) continue;
        bool outputsReady = true;
        for (uint32_t map = 0; map < 5; ++map)
            outputsReady = outputsReady &&
                outputViews_[slot * 5u + map] != VK_NULL_HANDLE;
        if (!outputsReady) continue;
        const VkImageView views[7] = {
            surfaceTex_.view,
            outputViews_[slot * 5u + 0], outputViews_[slot * 5u + 1],
            outputViews_[slot * 5u + 2], outputViews_[slot * 5u + 3],
            outputViews_[slot * 5u + 4], previewImage_.view,
        };
        VkDescriptorImageInfo infos[7]{};
        for (uint32_t i = 0; i < 7; ++i) {
            infos[i].sampler = VK_NULL_HANDLE;
            infos[i].imageView = views[i];
            infos[i].imageLayout = VK_IMAGE_LAYOUT_GENERAL;
        }
        VkWriteDescriptorSet writes[8]{};
        for (uint32_t b = 0; b < 8; ++b) {
            writes[b].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[b].dstSet = descriptorSets_[slot];
            writes[b].dstBinding = b;
            writes[b].descriptorCount = 1;
            if (b == 0) {
                writes[b].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
                writes[b].pBufferInfo = &bufferInfo;
            } else {
                writes[b].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
                writes[b].pImageInfo = &infos[b - 1];
            }
        }
        vkUpdateDescriptorSets(device, 8, writes, 0, nullptr);
    }
}

bool ProceduralMaterialGenerator::initialize(
    VulkanApp* app, TextureArrayManager* textures,
    MaterialManager* materialManager, const MaterialMixLibrary* mixLibrary,
    BrushMap* brushMap, uint32_t sourceCount,
    const std::vector<uint32_t>& poolLayers) {
    if (!app || !textures || !materialManager || poolLayers.empty()) return false;
    if (initialized_) shutdown(app);
    app_ = app;
    textures_ = textures;
    materialManager_ = materialManager;
    mixLibrary_ = mixLibrary;
    brushMap_ = brushMap;
    sourceCount_ = sourceCount;
    baseCount_ = kBaseMaterialCount;
    poolLayers_ = poolLayers;
    activation_.clearAll();
    activation_.configureSlots(static_cast<uint32_t>(poolLayers_.size()));
    activatedGeneration_ = 0;
    activationReady_ = false;
    for (uint32_t layer : poolLayers_) {
        if (layer >= textures_->layerAmount) {
            std::fprintf(stderr, "[ProceduralMaterials] pool layer %u exceeds array count %u\n",
                         layer, textures_->layerAmount);
            return false;
        }
    }
    settings_.resize(baseCount_);
    for (uint32_t i = 0; i < baseCount_; ++i) {
        resetProceduralTextureSettings(i, settings_[i]);
        // Reserved material slots 113..198 belong to terrain mixers, paint,
        // video, extra and texture-mixer brushes, never to procedural profiles.
        if (i >= sourceCount_ &&
            !StadiumMaterialProfiles::validMaterialBase(i))
            settings_[i].sdfEnabled = false;
    }
    baseToSlot_.assign(baseCount_, -1);
    slotBase_.assign(poolLayers_.size(), -1);
    slotLastUse_.assign(poolLayers_.size(), 0);
    slotGenerated_.assign(poolLayers_.size(), false);
    slotGeneratedSettings_.resize(poolLayers_.size());
    pending_.assign(baseCount_, false);
    pendingSince_.assign(baseCount_, 0);
    previewBase_ = -1;
    previewDirty_ = false;
    lastEditedBase_ = -1;
    useCounter_ = 0;
    throttleTimer_ = 0.0f;
    settleTimer_ = 0.0f;
    stats_ = Stats{};
    activeRawBrushes_.clear();
    activeProceduralBases_.clear();
    activeProceduralMixRevision_ = mixLibrary_ ? mixLibrary_->revision() : 0u;
    activeProceduralConfigured_ = false;
    activeUseFallbackAll_ = true;
    thumbnailsRequested_ = false;
    thumbnailsReady_ = false;
    thumbnailRefreshPending_ = true;

    createPipelines(app);
    createDescriptorResources(app);
    paramsBuffer_ = app->createBuffer(
        sizeof(ProceduralTextureParamsGpu), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        false);
    // Scene-wide profile table (set 0 binding 45). All kBaseMaterialCount slots
    // are allocated so the binding is valid even when fewer source triples were
    // loaded; unused slots stay zero and are never referenced.
    sceneParamsSize_ = static_cast<VkDeviceSize>(kBaseMaterialCount) *
                       sizeof(ProceduralTextureParamsGpu);
    VkBufferUsageFlags sceneUsage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    if (app->useDescriptorBuffer())
        sceneUsage |= VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    sceneParamsBuffer_ = app->createBuffer(
        sceneParamsSize_, sceneUsage,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        true);
    syncAllSceneParams();
    createIntermediates(app, textures_->width, textures_->height);
    createOutputViews(app);
    createPreviewImage(app, textures_->width, textures_->height);
    createThumbnailResources(app);
    writeDescriptors(app);

    // Source bases start with their loaded layer as fallback; the dedicated
    // stadium material slots 199..252 have no source layer and start at layer
    // 0 until the scene warm-up assigns their procedural cache slots. The
    // reserved 113..198 material slots never receive a procedural mapping.
    for (uint32_t base = 0; base < baseCount_; ++base) {
        if (base >= sourceCount_ &&
            !StadiumMaterialProfiles::validMaterialBase(base))
            continue;
        const uint32_t fallbackLayer = base < sourceCount_ ? base : 0u;
        publishMapping(base, fallbackLayer);
    }

    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(app->getPhysicalDevice(), &props);
    uint32_t timestampValidBits = 0;
    uint32_t familyCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(app->getPhysicalDevice(), &familyCount, nullptr);
    std::vector<VkQueueFamilyProperties> families(familyCount);
    vkGetPhysicalDeviceQueueFamilyProperties(app->getPhysicalDevice(), &familyCount, families.data());
    for (const VkQueueFamilyProperties& family : families) {
        if ((family.queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0) {
            timestampValidBits = family.timestampValidBits;
            break;
        }
    }
    timestampPeriodMs_ = static_cast<float>(props.limits.timestampPeriod) * 1.0e-6f;
    timestampsSupported_ = props.limits.timestampPeriod > 0.0f && timestampValidBits > 0u;
    if (timestampsSupported_) {
        VkQueryPoolCreateInfo qp{};
        qp.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
        qp.queryType = VK_QUERY_TYPE_TIMESTAMP;
        qp.queryCount = 4;
        if (vkCreateQueryPool(app->getDevice(), &qp, nullptr, &timestampPool_) != VK_SUCCESS) {
            timestampPool_ = VK_NULL_HANDLE;
            timestampsSupported_ = false;
        }
    }
    stats_.timestampsSupported = timestampsSupported_;
    initialized_ = true;
    updateMemoryStats();

    // Default preview and initial cache resident for the widget.
    selectPreview(0);
    generateBaseNow(app, 0);

    std::cout << "[ProceduralMaterials] generator ready: " << baseCount_
              << " base textures, " << poolLayers_.size() << " cache layers"
              << " (MSB brush flag 0x80000000, map offset "
              << kProceduralBrushMapOffset << "), resolution "
              << resWidth_ << "x" << resHeight_
              << (timestampsSupported_ ? " (GPU timestamps)" : "") << std::endl;
    return true;
}

void ProceduralMaterialGenerator::shutdown(VulkanApp* app) {
    if (!initialized_) return;
    if (!app) app = app_;
    if (app) {
        destroyThumbnailResources(app);
        destroyPreviewImage(app);
        destroyOutputViews(app);
        destroyIntermediates(app);
        if (paramsBuffer_.buffer != VK_NULL_HANDLE) {
            app->destroyBuffer(paramsBuffer_);
            paramsBuffer_ = Buffer{};
        }
        if (sceneParamsBuffer_.buffer != VK_NULL_HANDLE) {
            app->destroyBuffer(sceneParamsBuffer_);
            sceneParamsBuffer_ = Buffer{};
        }
        if (timestampPool_ != VK_NULL_HANDLE) {
            vkDestroyQueryPool(app->getDevice(), timestampPool_, nullptr);
            timestampPool_ = VK_NULL_HANDLE;
        }
    }
    descriptorSetLayout_ = VK_NULL_HANDLE;
    pipelineLayout_ = VK_NULL_HANDLE;
    descriptorPool_ = VK_NULL_HANDLE;
    descriptorSets_.clear();
    pipelines_.fill(VK_NULL_HANDLE);
    previewPipeline_ = VK_NULL_HANDLE;
    previewSet_ = VK_NULL_HANDLE;
    surfaceTex_ = TextureImage{};
    previewImage_ = TextureImage{};
    outputViews_.clear();
    timestampsSupported_ = false;
    sceneParamsSize_ = 0;
    initialized_ = false;
    activeRawBrushes_.clear();
    activeProceduralBases_.clear();
    activeProceduralMixRevision_ = 0;
    activeProceduralConfigured_ = false;
    activeUseFallbackAll_ = true;
    activation_.clearAll();
    activatedGeneration_ = 0;
    activationReady_ = false;
    thumbnailsRequested_ = false;
    thumbnailsReady_ = false;
    thumbnailRefreshPending_ = true;
    app_ = nullptr;
    textures_ = nullptr;
    materialManager_ = nullptr;
    mixLibrary_ = nullptr;
    brushMap_ = nullptr;
}

bool ProceduralMaterialGenerator::onTextureArraysRecreated(
    VulkanApp* app, std::string* error) {
    if (error) error->clear();
    if (!initialized_ || !app) {
        if (error) {
            *error = !initialized_
                ? "procedural material generator is not initialized"
                : "missing Vulkan app for texture-array recreation";
        }
        return false;
    }
#ifdef PROCEDURAL_MATERIAL_GENERATOR_TEST_SEAM
    ++testSeamRecreateAttempts_;
    std::fill(slotGenerated_.begin(), slotGenerated_.end(), false);
    activationReady_ = false;
    for (uint32_t base = 0; base < baseCount_; ++base) {
        const int slot = slotForBase(base);
        if (slot >= 0) pending_[base] = true;
    }
    previewDirty_ = previewBase_ >= 0;
    if (testSeamRecreateFail_) {
        if (error) {
            *error = "injected texture-array recreation resource failure";
        }
        return false;
    }
    return true;
#else
    // Invalidate old generated layers before any early return or resource
    // touch: even a partial/failed rebuild must never leave old state ready.
    std::fill(slotGenerated_.begin(), slotGenerated_.end(), false);
    activationReady_ = false;
    for (uint32_t base = 0; base < baseCount_; ++base) {
        const int slot = slotForBase(base);
        if (slot >= 0) pending_[base] = true;
    }
    previewDirty_ = previewBase_ >= 0;
    if (!textures_) {
        if (error) *error = "missing texture array manager";
        return false;
    }
    app_ = app;

    std::string failure;
    try {
        destroyPreviewImage(app);
        destroyOutputViews(app);
        destroyIntermediates(app);
        createIntermediates(app, textures_->width, textures_->height);
        createOutputViews(app);
        createPreviewImage(app, textures_->width, textures_->height);
        writeDescriptors(app);
        updateMemoryStats();
    } catch (const std::exception& e) {
        failure = e.what();
    } catch (...) {
        failure = "unknown exception while rebuilding resources";
    }
    if (failure.empty()) {
        if (paramsBuffer_.buffer == VK_NULL_HANDLE ||
            paramsBuffer_.mappedData == nullptr) {
            failure = "parameter buffer is unavailable";
        } else if (surfaceTex_.image == VK_NULL_HANDLE ||
                   surfaceTex_.view == VK_NULL_HANDLE) {
            failure = "intermediate surface view is unavailable";
        } else if (previewImage_.image == VK_NULL_HANDLE ||
                   previewImage_.view == VK_NULL_HANDLE) {
            failure = "preview image/view is unavailable";
        } else if (descriptorSets_.size() < poolLayers_.size()) {
            failure = "compute descriptor sets are incomplete";
        } else if (outputViews_.size() < poolLayers_.size() * 5u) {
            failure = "procedural output views are incomplete";
        } else {
            for (uint32_t slot = 0; slot < poolLayers_.size(); ++slot) {
                if (descriptorSets_[slot] == VK_NULL_HANDLE) {
                    failure = "compute descriptor set " +
                              std::to_string(slot) + " is unavailable";
                    break;
                }
                for (uint32_t map = 0; map < 5; ++map) {
                    if (outputViews_[slot * 5u + map] == VK_NULL_HANDLE) {
                        failure = "output view for slot " +
                                  std::to_string(slot) + " map " +
                                  std::to_string(map) + " is unavailable";
                        break;
                    }
                }
                if (!failure.empty()) break;
            }
        }
    }
    if (!failure.empty()) {
        // Leave no partially rebuilt storage views/descriptors observable and
        // force a later generateBaseNow()/activation retry through the checked
        // recreation path by invalidating the cached resolution.
        destroyPreviewImage(app);
        destroyOutputViews(app);
        destroyIntermediates(app);
        resWidth_ = 0;
        resHeight_ = 0;
        previewLayout_ = VK_IMAGE_LAYOUT_UNDEFINED;
        if (error) {
            *error = "procedural texture-array recreation failed: " + failure;
        }
        return false;
    }
    return true;
#endif
}

int ProceduralMaterialGenerator::assignSlot(VulkanApp* app, uint32_t base) {
    if (base >= baseCount_) return -1;
    int slot = activation_.slotForBase(base);
    if (slot >= 0) {
        activation_.touchBase(base);
        slotLastUse_[static_cast<size_t>(slot)] = ++useCounter_;
        return slot;
    }
    uint32_t evictedBase = std::numeric_limits<uint32_t>::max();
    slot = activation_.assignBase(base, &evictedBase);
    if (slot < 0) return -1;
    if (evictedBase != std::numeric_limits<uint32_t>::max()) {
        const int oldBase = static_cast<int>(evictedBase);
        baseToSlot_[static_cast<size_t>(oldBase)] = -1;
        pending_[static_cast<size_t>(oldBase)] = false;
#ifndef PROCEDURAL_MATERIAL_GENERATOR_TEST_SEAM
        const uint32_t fallbackLayer =
            static_cast<uint32_t>(oldBase) < sourceCount_
                ? static_cast<uint32_t>(oldBase) : 0u;
        publishMapping(static_cast<uint32_t>(oldBase), fallbackLayer);
#endif
        ++stats_.cacheEvictions;
        if (mixLibrary_ && oldBase >= 0)
            std::cout << "[ProceduralMaterials] cache evicted base " << oldBase
                      << " for base " << base << " (slot " << slot << ")\n";
    }
    baseToSlot_[base] = slot;
    slotBase_[static_cast<size_t>(slot)] = static_cast<int>(base);
    slotLastUse_[static_cast<size_t>(slot)] = ++useCounter_;
    slotGenerated_[static_cast<size_t>(slot)] = false;
    pending_[base] = true;
    pendingSince_[base] = useCounter_;
#ifndef PROCEDURAL_MATERIAL_GENERATOR_TEST_SEAM
    publishMapping(base, poolLayer(static_cast<uint32_t>(slot)));
    if (textures_)
        textures_->setLayerInitialized(poolLayer(static_cast<uint32_t>(slot)),
                                       false);
#endif
    (void)app;
    return slot;
}

bool ProceduralMaterialGenerator::ensureBaseChecked(uint32_t base,
                                                   bool generateNow,
                                                   std::string* error) {
    if (error) error->clear();
    if (!initialized_ || app_ == nullptr) {
        if (error) *error =
            "procedural material generator is not initialized for base " +
            std::to_string(base);
        return false;
    }
    if (base >= baseCount_) {
        if (error) *error = "procedural base out of range: " +
                             std::to_string(base);
        return false;
    }
    const int slot = assignSlot(app_, base);
    if (slot < 0) {
        if (error) {
            *error = "procedural cache slot capacity exhausted for base " +
                     std::to_string(base) +
                     " (all slots assigned or pinned)";
        }
        return false;
    }
    if (!isBaseGenerated(base)) pending_[base] = true;
    if (generateNow) {
        std::string generationError;
        const BaseGenerationResult result =
            generateBaseNow(app_, base, &generationError);
        if (result == BaseGenerationResult::Failed) {
            if (error) {
                *error = "procedural base " + std::to_string(base) +
                         " generation failed: " +
                         (generationError.empty() ? "unknown error"
                                                  : generationError);
            }
            return false;
        }
        // AlreadyClean and Generated are both successful; the caller can now
        // rely on the base being valid for the current resources/settings.
        if (error) error->clear();
        return true;
    }
    // Deferred mode preserves the existing contract: the base is assigned and
    // pending if dirty; readiness is not implied by this return alone.
    if (error) error->clear();
    return true;
}

bool ProceduralMaterialGenerator::ensureBase(uint32_t base, bool generateNow,
                                             std::string* error) {
    return ensureBaseChecked(base, generateNow, error);
}

void ProceduralMaterialGenerator::collectBrushMaterials(
    uint32_t baseBrush, std::vector<uint32_t>& out) const {
#ifdef PROCEDURAL_MATERIAL_GENERATOR_TEST_SEAM
    if (baseBrush < baseCount_) out.push_back(baseBrush);
    return;
#else
    if (!mixLibrary_) {
        if (baseBrush < baseCount_) out.push_back(baseBrush);
        return;
    }
    auto append = [&](uint32_t material) {
        const uint32_t base = static_cast<uint32_t>(brushBaseIndex(static_cast<int>(material)));
        if (base < baseCount_) out.push_back(base);
    };
    const uint32_t rawBase = static_cast<uint32_t>(
        brushBaseIndex(static_cast<int>(baseBrush)));
    if (rawBase == static_cast<uint32_t>(LAND_BRUSH_INDEX)) {
        for (uint32_t g = 0; g < mixLibrary_->groupCount(); ++g) {
            const MaterialGroup& group = mixLibrary_->group(g);
            for (const MaterialVariation& v : group.variations)
                append(v.materialIndex);
        }
        return;
    }
    const MaterialMixReference ref = mixLibrary_->resolve(rawBase);
    if (ref.mode == MaterialMixMode::Direct) {
        append(ref.primary != 0u ? ref.primary : rawBase);
        return;
    }
    if (ref.mode == MaterialMixMode::Group) {
        if (ref.index < mixLibrary_->groupCount()) {
            const MaterialGroup& group = mixLibrary_->group(ref.index);
            for (const MaterialVariation& v : group.variations)
                append(v.materialIndex);
            if (group.variations.empty()) append(ref.primary);
        } else {
            append(ref.primary);
        }
        return;
    }
    if (ref.mode == MaterialMixMode::TextureMix) {
        if (ref.index < mixLibrary_->textureMixerCount()) {
            const TextureMaterialMixer& mixer = mixLibrary_->textureMixer(ref.index);
            for (const auto& e : mixer.entries) append(e.material);
            if (mixer.entries.empty()) append(ref.primary);
        } else {
            append(ref.primary);
        }
        return;
    }
    if (ref.mode == MaterialMixMode::TerrainMix) {
        if (ref.index < mixLibrary_->terrainMixerCount()) {
            const TerrainGroupMixer& mixer = mixLibrary_->terrainMixer(ref.index);
            for (const TerrainGroupEntry& ge : mixer.groups) {
                if (ge.group < mixLibrary_->groupCount()) {
                    const MaterialGroup& group = mixLibrary_->group(ge.group);
                    for (const MaterialVariation& v : group.variations)
                        append(v.materialIndex);
                }
                append(ge.primaryMaterial);
            }
            append(ref.primary);
        } else {
            append(ref.primary);
        }
    }
#endif
}

bool ProceduralMaterialGenerator::ensureBrush(int brush, bool generateNow,
                                              std::string* error) {
    if (!isProceduralBrush(brush)) {
        if (error) error->clear();
        return true;
    }
    std::vector<uint32_t> bases;
    const uint32_t rawBase = static_cast<uint32_t>(brushBaseIndex(brush));
    collectBrushMaterials(rawBase, bases);
    std::sort(bases.begin(), bases.end());
    bases.erase(std::unique(bases.begin(), bases.end()), bases.end());
    bool anyValid = false;
    for (uint32_t base : bases) {
        if (base >= baseCount_) continue;
        anyValid = true;
        if (!ensureBaseChecked(base, false, error)) return false;
    }
    if (!anyValid) {
        if (error) *error = "procedural brush expands to no catalogue base: " +
                             std::to_string(brush);
        return false;
    }
    if (generateNow) {
        for (uint32_t base : bases) {
            if (base >= baseCount_) continue;
            std::string generationError;
            const BaseGenerationResult result =
                generateBaseNow(app_, base, &generationError);
            if (result == BaseGenerationResult::Failed) {
                if (error) {
                    *error = "procedural base " + std::to_string(base) +
                             " generation failed: " +
                             (generationError.empty() ? "unknown error"
                                                      : generationError);
                }
                return false;
            }
        }
    }
    if (error) error->clear();
    return true;
}

bool ProceduralMaterialGenerator::requestBrushActivation(int rawBrush) {
    // Thread-safe: only touches the mutex-protected activation queue.
    return activation_.requestCurrentBrush(rawBrush);
}

bool ProceduralMaterialGenerator::requestBrushActivationForGeneration(
    uint64_t generation, int rawBrush) {
    return activation_.requestBrush(generation, rawBrush);
}

void ProceduralMaterialGenerator::beginActivationGeneration(
    uint64_t generation) {
    activation_.beginGeneration(generation);
    activatedGeneration_ = 0;
    activationReady_ = false;
}

void ProceduralMaterialGenerator::endActivationGeneration(
    uint64_t generation) {
    activation_.endGeneration(generation);
    if (activatedGeneration_ == generation) {
        activatedGeneration_ = 0;
        activationReady_ = false;
    }
}

bool ProceduralMaterialGenerator::ensureBrushForGeneration(
    int brush, uint64_t generation, bool generateNow, std::string* error) {
    if (generation == 0 || activation_.currentGeneration() != generation) {
        if (error) {
            *error = "obsolete procedural material activation generation " +
                     std::to_string(generation);
        }
        return false;
    }
    if (!isProceduralBrush(brush)) {
        if (error) error->clear();
        return true;
    }
    if (generateNow && (!initialized_ || app_ == nullptr)) {
        if (error) {
            *error = "procedural material generator is not initialized";
        }
        return false;
    }
    std::vector<uint32_t> bases;
    const uint32_t rawBase = static_cast<uint32_t>(brushBaseIndex(brush));
    collectBrushMaterials(rawBase, bases);
    std::sort(bases.begin(), bases.end());
    bases.erase(std::unique(bases.begin(), bases.end()), bases.end());
    bool anyValid = false;
    for (uint32_t base : bases) {
        if (base >= baseCount_) continue;
        anyValid = true;
        // Pin before assignment so assignSlot can never evict an active tree
        // base. Failure leaves existing mappings untouched.
        if (!activation_.pinBase(base, generation, error)) return false;
        if (!ensureBaseChecked(base, false, error)) return false;
    }
    if (!anyValid) {
        if (error) {
            *error = "procedural brush expands to no catalogue base: " +
                     std::to_string(brush);
        }
        return false;
    }
    if (generateNow) {
        for (uint32_t base : bases) {
            if (base >= baseCount_) continue;
            std::string generationError;
            const BaseGenerationResult result =
                generateBaseNow(app_, base, &generationError);
            if (result == BaseGenerationResult::Failed) {
                if (error) {
                    *error = "procedural base " + std::to_string(base) +
                             " generation failed: " +
                             (generationError.empty() ? "unknown error"
                                                      : generationError);
                }
                return false;
            }
        }
    }
    if (error) error->clear();
    return true;
}

bool ProceduralMaterialGenerator::activatePendingBrushes(
    std::string* error, std::vector<int>* activatedBrushes) {
    if (activatedBrushes) activatedBrushes->clear();
    if (error) error->clear();
    if (!initialized_ || app_ == nullptr) {
        if (error) *error = "procedural material generator is not initialized";
        return false;
    }
    const uint64_t generation = activation_.currentGeneration();
    if (generation == 0) {
        if (error) *error = "no active scene generation for activation";
        return false;
    }
    std::vector<int> requests;
    if (!activation_.takeRequests(generation, requests, error)) return false;
    if (requests.empty()) {
        // Empty queue is not proof of readiness: verify/regenerate every
        // assigned base (clean bases validate without dispatch; dirty bases
        // such as those invalidated by texture-array recreation regenerate).
        // Readiness is published only after the complete assigned set is clean
        // and every generation-pinned base has a valid clean slot.
        std::string regenError;
        if (!regenerateAssignedNow(app_, &regenError)) {
            activationReady_ = false;
            if (error) {
                *error = regenError.empty()
                    ? "assigned procedural base regeneration failed"
                    : regenError;
            }
            return false;
        }
        const auto pinned =
            activation_.pinnedBasesForGeneration(generation);
        for (uint32_t base : pinned) {
            const int slot = slotForBase(base);
            if (slot < 0 || !isBaseGenerated(base)) {
                activationReady_ = false;
                if (error) {
                    *error = "required procedural base " +
                             std::to_string(base) +
                             " is not cleanly assigned for generation " +
                             std::to_string(generation);
                }
                return false;
            }
        }
        activatedGeneration_ = generation;
        activationReady_ = true;
        if (error) error->clear();
        return true;
    }

    std::vector<int> completed;
    completed.reserve(requests.size());
    for (int brush : requests) {
        std::string brushError;
        if (!ensureBrushForGeneration(brush, generation, true, &brushError)) {
            // Preserve already-pinned bases/mappings (never evict active
            // material slots) and keep every requested brush pending for a
            // deterministic later retry; the scene stays gated until a full
            // activation succeeds.
            for (int pending : requests)
                (void)activation_.requestBrush(generation, pending);
            activatedGeneration_ = 0;
            activationReady_ = false;
            if (error) {
                *error = "procedural brush " + std::to_string(brush) +
                         " activation failed for generation " +
                         std::to_string(generation) + ": " +
                         (brushError.empty() ? "unknown error" : brushError);
            }
            return false;
        }
        completed.push_back(brush);
    }

    // Validate all assigned/required bases after processing the new requests
    // (clean requested bases are AlreadyClean; any dirty base — including a
    // previously pinned base invalidated by texture recreation — must finish
    // regeneration before readiness is published).
    std::string regenError;
    if (!regenerateAssignedNow(app_, &regenError)) {
        for (int pending : requests)
            (void)activation_.requestBrush(generation, pending);
        activatedGeneration_ = 0;
        activationReady_ = false;
        if (error) {
            *error = regenError.empty()
                ? "assigned procedural base regeneration failed"
                : regenError;
        }
        return false;
    }
    const auto pinned = activation_.pinnedBasesForGeneration(generation);
    for (uint32_t base : pinned) {
        const int slot = slotForBase(base);
        if (slot < 0 || !isBaseGenerated(base)) {
            for (int pending : requests)
                (void)activation_.requestBrush(generation, pending);
            activatedGeneration_ = 0;
            activationReady_ = false;
            if (error) {
                *error = "required procedural base " +
                         std::to_string(base) +
                         " is not cleanly assigned for generation " +
                         std::to_string(generation);
            }
            return false;
        }
    }
    if (activatedBrushes) *activatedBrushes = std::move(completed);
    activatedGeneration_ = generation;
    activationReady_ = true;
    if (error) error->clear();
    return true;
}

bool ProceduralMaterialGenerator::isActivationReady(uint64_t generation) const {
    if (generation == 0 || activatedGeneration_ != generation ||
        !activationReady_ || !initialized_ || app_ == nullptr ||
        activation_.currentGeneration() != generation) {
        return false;
    }
#ifdef PROCEDURAL_MATERIAL_GENERATOR_TEST_SEAM
    if (!testSeamActive_)
#endif
    if (!textures_) return false;
    auto slotReady = [&](uint32_t base) {
        const int slot = slotForBase(base);
        if (slot < 0 || slot >= static_cast<int>(slotBase_.size()) ||
            slotBase_[static_cast<size_t>(slot)] != static_cast<int>(base) ||
            !isBaseGenerated(base) || isBaseDirty(base)) {
            return false;
        }
        if (slot >= static_cast<int>(descriptorSets_.size()) ||
            descriptorSets_[static_cast<size_t>(slot)] == VK_NULL_HANDLE ||
            paramsBuffer_.mappedData == nullptr) {
            return false;
        }
        const size_t offset = static_cast<size_t>(slot) * 5u;
        if (offset + 5u > outputViews_.size()) return false;
        for (uint32_t map = 0; map < 5; ++map) {
            if (outputViews_[offset + map] == VK_NULL_HANDLE) return false;
        }
        return true;
    };
    // Every assigned base must be clean and backed by valid resources: dirty
    // assigned bases after texture recreation or profile edits also prevent
    // readiness, not only the currently pinned subset.
    for (int signedBase : slotBase_) {
        if (signedBase < 0) continue;
        const uint32_t base = static_cast<uint32_t>(signedBase);
        if (base >= baseCount_ || !slotReady(base)) return false;
    }
    for (uint32_t base :
         activation_.pinnedBasesForGeneration(generation)) {
        if (!slotReady(base)) return false;
    }
    return true;
}

uint64_t ProceduralMaterialGenerator::activationGeneration() const {
    return activation_.currentGeneration();
}

void ProceduralMaterialGenerator::resetActivationState() {
    activation_.clearAll();
    activatedGeneration_ = 0;
    activationReady_ = false;
}

void ProceduralMaterialGenerator::ensureAllGroupMaterials(bool generateNow) {
    std::vector<uint32_t> bases;
    if (mixLibrary_) {
        for (uint32_t g = 0; g < mixLibrary_->groupCount(); ++g) {
            const MaterialGroup& group = mixLibrary_->group(g);
            for (const MaterialVariation& v : group.variations) {
                const uint32_t base = static_cast<uint32_t>(
                    brushBaseIndex(static_cast<int>(v.materialIndex)));
                if (base < baseCount_) bases.push_back(base);
            }
        }
    }
    std::sort(bases.begin(), bases.end());
    bases.erase(std::unique(bases.begin(), bases.end()), bases.end());
    for (uint32_t base : bases) (void)assignSlot(app_, base);
    if (generateNow && app_ && initialized_) {
        for (uint32_t base : bases) generateBaseNow(app_, base);
    }
}

void ProceduralMaterialGenerator::resetBase(uint32_t base) {
    if (base >= baseCount_) return;
    resetProceduralTextureSettings(base, settings_[base]);
    ensureBase(base, false);
    notifyEdited(base);
}

void ProceduralMaterialGenerator::notifyEdited(uint32_t base) {
    if (base >= baseCount_) return;
    syncSceneParam(base);
    if (baseToSlot_[base] < 0) assignSlot(app_, base);
    pending_[base] = true;
    pendingSince_[base] = ++useCounter_;
    lastEditedBase_ = static_cast<int>(base);
    settleTimer_ = settleSeconds_;
    editStamp_ = Clock::now();
    thumbnailRefreshPending_ = true;
}

void ProceduralMaterialGenerator::requestThumbnails() {
    thumbnailsRequested_ = true;
}

VkDescriptorSet ProceduralMaterialGenerator::thumbnailDescriptorSet(
        uint32_t base) {
    if (!thumbnailsReady_ || base >= baseCount_ ||
        base >= thumbnailLayerViews_.size() ||
        thumbnailLayerViews_[base] == VK_NULL_HANDLE)
        return VK_NULL_HANDLE;
    if (thumbnailSets_.size() != baseCount_)
        thumbnailSets_.assign(baseCount_, VK_NULL_HANDLE);
    if (thumbnailSets_[base] == VK_NULL_HANDLE &&
        ImGui::GetCurrentContext() != nullptr) {
        thumbnailSets_[base] = ImGui_ImplVulkan_AddTexture(
            thumbnailLayerViews_[base],
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
    return thumbnailSets_[base];
}

bool ProceduralMaterialGenerator::generateThumbnailsNow(VulkanApp* app) {
    if (!initialized_ || !app || baseCount_ == 0) return false;
    if (thumbnailPipeline_ == VK_NULL_HANDLE ||
        thumbnailPipelineLayout_ == VK_NULL_HANDLE ||
        thumbnailComputeSet_ == VK_NULL_HANDLE ||
        thumbnailImage_.image == VK_NULL_HANDLE ||
        sceneParamsBuffer_.buffer == VK_NULL_HANDLE)
        return false;
    app->processPendingCommandBuffers();
    const auto start = Clock::now();
    const uint32_t groups = (kThumbnailSize + 7u) / 8u;
    app->runSingleTimeCommands([&](VkCommandBuffer cmd) {
        // The thumbnail image is sampled as SHADER_READ_ONLY between updates;
        // move all layers to GENERAL for the storage-image write, then publish
        // the compute writes back to the sampled layout in this submission.
        app->recordTransitionImageLayoutLayer(
            cmd, thumbnailImage_.image, VK_FORMAT_R8G8B8A8_UNORM,
            thumbnailLayout_, VK_IMAGE_LAYOUT_GENERAL, 1, 0, baseCount_);
        // Host-coherent scene profile table write -> compute read.
        VkMemoryBarrier2 mb{};
        mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
        mb.srcStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
        mb.srcAccessMask = VK_ACCESS_2_HOST_WRITE_BIT;
        mb.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        mb.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
        VkDependencyInfo dep{};
        dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        dep.memoryBarrierCount = 1;
        dep.pMemoryBarriers = &mb;
        vkCmdPipelineBarrier2(cmd, &dep);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, thumbnailPipeline_);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE,
                                thumbnailPipelineLayout_, 0, 1,
                                &thumbnailComputeSet_, 0, nullptr);
        vkCmdDispatch(cmd, groups, groups, baseCount_);
        app->recordTransitionImageLayoutLayer(
            cmd, thumbnailImage_.image, VK_FORMAT_R8G8B8A8_UNORM,
            VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            1, 0, baseCount_);
    });
    thumbnailLayout_ = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    thumbnailsReady_ = true;
    thumbnailRefreshPending_ = false;
    std::cout << "[ProceduralMaterials] thumbnails refreshed bases=" << baseCount_
              << " size=" << kThumbnailSize
              << " cpu=" << elapsedMs(start) << " ms" << std::endl;
    return true;
}

void ProceduralMaterialGenerator::selectPreview(uint32_t base) {
    if (base >= baseCount_) return;
    previewBase_ = static_cast<int>(base);
    const int slot = assignSlot(app_, base);
    if (slot < 0) return;
    if (isBaseGenerated(base)) {
        previewDirty_ = true;
    } else {
        pending_[base] = true;
    }
}

bool ProceduralMaterialGenerator::generatePreviewNow(VulkanApp* app,
                                                     uint32_t base) {
    if (!initialized_ || !app || !textures_ || base >= baseCount_) return false;
    const int slot = assignSlot(app, base);
    if (slot < 0 || slot >= static_cast<int>(slotGenerated_.size())) return false;
    if (!slotGenerated_[static_cast<size_t>(slot)]) return false;
    if (previewPipeline_ == VK_NULL_HANDLE || previewImage_.image == VK_NULL_HANDLE)
        return false;
    const uint32_t texW = textures_->width;
    const uint32_t texH = textures_->height;
    const uint32_t gx = (texW + 7u) / 8u;
    const uint32_t gy = (texH + 7u) / 8u;
    const uint32_t layer = poolLayer(static_cast<uint32_t>(slot));
    TextureImage* maps[5] = {
        &textures_->albedoArray, &textures_->normalArray,
        &textures_->bumpArray, &textures_->roughnessArray,
        &textures_->aoArray,
    };
    app->processPendingCommandBuffers();
    app->runSingleTimeCommands([&](VkCommandBuffer cmd) {
        // Why: the preview shader reads the generated layers through storage
        // image descriptors, which require GENERAL even for read-only accesses.
        for (uint32_t map = 0; map < 5; ++map) {
            app->recordTransitionImageLayoutLayer(
                cmd, maps[map]->image, VK_FORMAT_R8G8B8A8_UNORM,
                textures_->getLayerLayout(static_cast<int>(map), layer),
                VK_IMAGE_LAYOUT_GENERAL, maps[map]->mipLevels, layer, 1);
        }
        app->recordTransitionImageLayoutLayer(
            cmd, previewImage_.image, VK_FORMAT_R8G8B8A8_UNORM,
            previewLayout_, VK_IMAGE_LAYOUT_GENERAL, 1, 0, 1);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, previewPipeline_);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE,
                                pipelineLayout_, 0, 1,
                                &descriptorSets_[static_cast<size_t>(slot)], 0, nullptr);
        vkCmdDispatch(cmd, gx, gy, 1);
        app->recordTransitionImageLayoutLayer(
            cmd, previewImage_.image, VK_FORMAT_R8G8B8A8_UNORM,
            VK_IMAGE_LAYOUT_GENERAL,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 0, 1);
        for (uint32_t map = 0; map < 5; ++map) {
            app->recordTransitionImageLayoutLayer(
                cmd, maps[map]->image, VK_FORMAT_R8G8B8A8_UNORM,
                VK_IMAGE_LAYOUT_GENERAL,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                maps[map]->mipLevels, layer, 1);
        }
    });
    for (uint32_t map = 0; map < 5; ++map)
        textures_->setLayerLayout(static_cast<int>(map), layer,
                                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    previewLayout_ = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    previewBase_ = static_cast<int>(base);
    previewDirty_ = false;
    stats_.previewDispatches++;
    stats_.totalDispatches++;
    const ProceduralTextureInfo* info = proceduralTextureInfo(base);
    const char* stadiumName =
        StadiumMaterialProfiles::profileNameForMaterialBase(base);
    std::cout << "[ProceduralMaterials] preview refreshed base=" << base
              << " name=" << ((stadiumName && stadiumName[0])
                                  ? stadiumName : (info ? info->name : "?"))
              << " layer=" << layer << " dispatches=1" << std::endl;
    return true;
}

ProceduralMaterialGenerator::BaseGenerationResult
ProceduralMaterialGenerator::generateBaseNow(VulkanApp* app, uint32_t base,
                                             std::string* error) {
    if (error) error->clear();
    auto fail = [&](const std::string& message) {
        if (base < pending_.size()) pending_[base] = true;
        if (error) *error = message;
        return BaseGenerationResult::Failed;
    };

    if (!initialized_) {
        return fail("procedural material generator is not initialized");
    }
    if (!app) return fail("missing Vulkan app for procedural generation");
    if (base >= baseCount_) {
        return fail("procedural base out of range: " + std::to_string(base));
    }
#ifndef PROCEDURAL_MATERIAL_GENERATOR_TEST_SEAM
    if (!textures_) {
        return fail("missing texture array manager for procedural generation");
    }
    if (pipelines_[0] == VK_NULL_HANDLE || pipelines_[1] == VK_NULL_HANDLE ||
        previewPipeline_ == VK_NULL_HANDLE ||
        pipelineLayout_ == VK_NULL_HANDLE ||
        descriptorSetLayout_ == VK_NULL_HANDLE) {
        return fail("procedural compute pipelines/resources are not ready");
    }
    if (textures_->width != resWidth_ || textures_->height != resHeight_) {
        std::string recreateError;
        if (!onTextureArraysRecreated(app, &recreateError)) {
            return fail("texture-array recreation required for base " +
                        std::to_string(base) + " failed: " +
                        (recreateError.empty() ? "unknown error"
                                               : recreateError));
        }
    }
#endif
    syncSceneParam(base);
#ifndef PROCEDURAL_MATERIAL_GENERATOR_TEST_SEAM
    if (surfaceTex_.image == VK_NULL_HANDLE ||
        surfaceTex_.view == VK_NULL_HANDLE ||
        previewImage_.image == VK_NULL_HANDLE ||
        previewImage_.view == VK_NULL_HANDLE) {
        return fail("procedural intermediate/preview resources are not ready");
    }
#endif
    const int slot = assignSlot(app, base);
    if (slot < 0) {
        return fail("procedural cache slot capacity exhausted for base " +
                    std::to_string(base) + " (all slots assigned or pinned)");
    }
    if (slot >= static_cast<int>(descriptorSets_.size()) ||
        descriptorSets_[static_cast<size_t>(slot)] == VK_NULL_HANDLE ||
        paramsBuffer_.mappedData == nullptr) {
        return fail("procedural GPU resources are not ready for base " +
                    std::to_string(base));
    }
    if (slot * 5 >= static_cast<int>(outputViews_.size())) {
        return fail("procedural output views are not allocated for base " +
                    std::to_string(base));
    }
    bool missingView = false;
    for (uint32_t map = 0; map < 5; ++map) {
        if (static_cast<size_t>(slot) * 5u + map >= outputViews_.size() ||
            outputViews_[static_cast<size_t>(slot) * 5u + map] ==
                VK_NULL_HANDLE) {
            missingView = true;
            break;
        }
    }
    if (missingView) {
#ifndef PROCEDURAL_MATERIAL_GENERATOR_TEST_SEAM
        destroyOutputViews(app);
        createOutputViews(app);
        writeDescriptors(app);
#else
        return fail("procedural output views are unavailable for base " +
                    std::to_string(base));
#endif
    }
    bool allViews = outputViews_.size() >=
                    static_cast<size_t>(slot) * 5u + 5u;
    for (uint32_t map = 0; allViews && map < 5; ++map) {
        allViews = outputViews_[static_cast<size_t>(slot) * 5u + map] !=
                   VK_NULL_HANDLE;
    }
    if (!allViews) {
        return fail("procedural output views are unavailable for base " +
                    std::to_string(base));
    }

    const ProceduralTextureSettings& s = settings_[base];
    const bool stagesNeeded = !slotGenerated_[static_cast<size_t>(slot)] ||
        !settingsEqual(s, slotGeneratedSettings_[static_cast<size_t>(slot)]);
    const bool previewNeeded = (previewBase_ == static_cast<int>(base)) &&
                               (stagesNeeded || previewDirty_);
    if (!stagesNeeded && !previewNeeded) {
        pending_[base] = false;
        return BaseGenerationResult::AlreadyClean;
    }

#ifdef PROCEDURAL_MATERIAL_GENERATOR_TEST_SEAM
    ++testSeamTotalAttempts_;
    if (base >= testSeamAttempts_.size())
        testSeamAttempts_.resize(baseCount_, 0);
    ++testSeamAttempts_[base];
    if (base < testSeamFailBases_.size() && testSeamFailBases_[base]) {
        return fail("injected generation failure for base " +
                    std::to_string(base));
    }
    if (stagesNeeded) {
        slotGenerated_[static_cast<size_t>(slot)] = true;
        slotGeneratedSettings_[static_cast<size_t>(slot)] = s;
        ++stats_.generations;
        stats_.lastBase = base;
    }
    if (previewNeeded) {
        previewDirty_ = false;
        previewLayout_ = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        ++stats_.previewDispatches;
    }
    pending_[base] = false;
    return BaseGenerationResult::Generated;
#else
    if (stagesNeeded) {
        const ProceduralTextureParamsGpu gpu = packParameters(base, s, resWidth_, &quality_);
        std::memcpy(paramsBuffer_.mappedData, &gpu, sizeof(gpu));
    }

    const uint32_t layer = poolLayer(static_cast<uint32_t>(slot));
    const uint32_t texW = textures_->width;
    const uint32_t texH = textures_->height;
    const uint32_t gx = (texW + 7u) / 8u;
    const uint32_t gy = (texH + 7u) / 8u;
    TextureImage* maps[5] = {
        &textures_->albedoArray, &textures_->normalArray,
        &textures_->bumpArray, &textures_->roughnessArray,
        &textures_->aoArray,
    };

    const auto cpuStart = Clock::now();
    const uint32_t dispatches = (stagesNeeded ? 2u : 0u) +
                                (previewNeeded ? 1u : 0u);
    const uint32_t previewMsIndex = 3;
    try {
        app->processPendingCommandBuffers();
        app->runSingleTimeCommands([&](VkCommandBuffer cmd) {
            const bool useTs = timestampsSupported_ &&
                               timestampPool_ != VK_NULL_HANDLE;
            if (useTs) vkCmdResetQueryPool(cmd, timestampPool_, 0, 4);
            auto mark = [&](uint32_t index) {
                if (useTs)
                    vkCmdWriteTimestamp2(cmd,
                        VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                        timestampPool_, index);
            };
            auto bindDispatch = [&](VkPipeline pipe) {
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipe);
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE,
                                        pipelineLayout_, 0, 1,
                                        &descriptorSets_[static_cast<size_t>(slot)],
                                        0, nullptr);
                vkCmdDispatch(cmd, gx, gy, 1);
            };
            // Host-write -> compute-read visibility for the parameter SSBO.
            {
                VkMemoryBarrier2 mb{};
                mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
                mb.srcStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
                mb.srcAccessMask = VK_ACCESS_2_HOST_WRITE_BIT;
                mb.dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
                mb.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
                VkDependencyInfo dep{};
                dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
                dep.memoryBarrierCount = 1;
                dep.pMemoryBarriers = &mb;
                vkCmdPipelineBarrier2(cmd, &dep);
            }
            if (stagesNeeded || previewNeeded) {
                for (uint32_t map = 0; map < 5; ++map) {
                    app->recordTransitionImageLayoutLayer(
                        cmd, maps[map]->image, VK_FORMAT_R8G8B8A8_UNORM,
                        textures_->getLayerLayout(static_cast<int>(map), layer),
                        VK_IMAGE_LAYOUT_GENERAL, maps[map]->mipLevels, layer,
                        1);
                }
            }
            mark(0);
            if (stagesNeeded) {
                bindDispatch(pipelines_[0]);
                storageBarrier(cmd);
                mark(1);
                bindDispatch(pipelines_[1]);
                storageBarrier(cmd);
                mark(2);
            } else {
                mark(1);
                mark(2);
            }
            if (previewNeeded) {
                app->recordTransitionImageLayoutLayer(
                    cmd, previewImage_.image, VK_FORMAT_R8G8B8A8_UNORM,
                    previewLayout_, VK_IMAGE_LAYOUT_GENERAL, 1, 0, 1);
                bindDispatch(previewPipeline_);
                app->recordTransitionImageLayoutLayer(
                    cmd, previewImage_.image, VK_FORMAT_R8G8B8A8_UNORM,
                    VK_IMAGE_LAYOUT_GENERAL,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 0, 1);
            }
            mark(previewMsIndex);
            if (stagesNeeded) {
                for (uint32_t map = 0; map < 5; ++map) {
                    app->recordTransitionImageLayoutLayer(
                        cmd, maps[map]->image, VK_FORMAT_R8G8B8A8_UNORM,
                        VK_IMAGE_LAYOUT_GENERAL,
                        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                        maps[map]->mipLevels, layer, 1);
                }
                for (uint32_t map = 0; map < 5; ++map) {
                    if (maps[map]->mipLevels > 1) {
                        app->recordGenerateMipmaps(
                            cmd, maps[map]->image, VK_FORMAT_R8G8B8A8_UNORM,
                            static_cast<int32_t>(texW),
                            static_cast<int32_t>(texH),
                            maps[map]->mipLevels, 1, layer);
                    } else {
                        app->recordTransitionImageLayoutLayer(
                            cmd, maps[map]->image, VK_FORMAT_R8G8B8A8_UNORM,
                            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1,
                            layer, 1);
                    }
                }
            } else if (previewNeeded) {
                for (uint32_t map = 0; map < 5; ++map) {
                    app->recordTransitionImageLayoutLayer(
                        cmd, maps[map]->image, VK_FORMAT_R8G8B8A8_UNORM,
                        VK_IMAGE_LAYOUT_GENERAL,
                        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                        maps[map]->mipLevels, layer, 1);
                }
            }
        });
    } catch (const std::exception& e) {
        // Keep dirty/pending state; never mark the base generated on a
        // failed record/submit/wait path.
        return fail("procedural base " + std::to_string(base) +
                    " generation submission failed: " + e.what());
    } catch (...) {
        return fail("procedural base " + std::to_string(base) +
                    " generation submission failed: unknown exception");
    }

    const float cpuMs = elapsedMs(cpuStart);
    if (stagesNeeded) {
        textures_->setLayerInitialized(layer, true);
        for (uint32_t map = 0; map < 5; ++map)
            textures_->setLayerLayout(static_cast<int>(map), layer,
                                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        slotGenerated_[static_cast<size_t>(slot)] = true;
        slotGeneratedSettings_[static_cast<size_t>(slot)] = s;
    }
    if (previewNeeded) {
        if (!stagesNeeded) {
            for (uint32_t map = 0; map < 5; ++map)
                textures_->setLayerLayout(static_cast<int>(map), layer,
                                          VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        }
        previewLayout_ = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        previewDirty_ = false;
        stats_.previewDispatches++;
    }
    pending_[base] = false;

    stats_.lastStageMs[0] = stats_.lastStageMs[1] = 0.0f;
    stats_.lastPreviewMs = 0.0f;
    stats_.lastGpuTotalMs = 0.0f;
    if (timestampsSupported_ && timestampPool_ != VK_NULL_HANDLE) {
        uint64_t results[4] = {0, 0, 0, 0};
        const VkResult r = vkGetQueryPoolResults(
            app->getDevice(), timestampPool_, 0, 4, sizeof(results), results,
            sizeof(uint64_t), VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT);
        if (r == VK_SUCCESS) {
            float ms[4];
            for (int i = 0; i < 4; ++i)
                ms[i] = static_cast<float>(results[i]) * timestampPeriodMs_;
            auto delta = [&](int a, int b) {
                const float d = ms[b] - ms[a];
                return d > 0.0f && d < 1.0e6f ? d : 0.0f;
            };
            stats_.lastStageMs[0] = delta(0, 1);
            stats_.lastStageMs[1] = delta(1, 2);
            stats_.lastPreviewMs = delta(2, previewMsIndex);
            stats_.lastGpuTotalMs = stats_.lastStageMs[0] +
                                    stats_.lastStageMs[1] +
                                    stats_.lastPreviewMs;
        }
    }

    stats_.generations++;
    stats_.dispatches = dispatches;
    stats_.totalDispatches += dispatches;
    stats_.lastCpuMs = cpuMs;
    stats_.avgCpuMs = stats_.avgCpuMs == 0.0f
        ? cpuMs : (stats_.avgCpuMs * 0.8f + cpuMs * 0.2f);
    if (editStamp_.time_since_epoch().count() != 0)
        stats_.lastUpdateLatencyMs = elapsedMs(editStamp_);
    const ProceduralTextureInfo* info = proceduralTextureInfo(base);
    const ProceduralTextureEntry* stadium =
        StadiumMaterialProfiles::entryForMaterialBase(base);
    stats_.lastBase = base;
    stats_.lastFamily = stadium
        ? static_cast<uint32_t>(stadium->family)
        : (info ? static_cast<uint32_t>(info->family) : 0u);
    stats_.lastSubtype = s.subtype;
    stats_.assignedSlots = 0;
    for (int sb : slotBase_) if (sb >= 0) ++stats_.assignedSlots;
    stats_.generatedBases = generatedBaseCount();
    if (stagesNeeded || previewNeeded)
        logGeneration(base, static_cast<uint32_t>(slot), dispatches,
                      stats_.lastPreviewMs);
    return BaseGenerationResult::Generated;
#endif
}
void ProceduralMaterialGenerator::logGeneration(uint32_t base, uint32_t slot,
                                                uint32_t dispatches,
                                                float previewMs) const {
    const ProceduralTextureInfo* info = proceduralTextureInfo(base);
    const ProceduralTextureEntry* stadium =
        StadiumMaterialProfiles::entryForMaterialBase(base);
    const char* stadiumName =
        StadiumMaterialProfiles::profileNameForMaterialBase(base);
    const uint32_t family = stadium
        ? static_cast<uint32_t>(stadium->family)
        : (info ? static_cast<uint32_t>(info->family) : 0u);
    std::cout << "[ProceduralMaterials] generated base=" << base
              << " name=" << ((stadiumName && stadiumName[0])
                                  ? stadiumName : (info ? info->name : "?"))
              << " layer=" << poolLayer(slot)
              << " cacheSlot=" << slot
              << " family=" << family
              << " subtype=" << settings_[base].subtype
              << " stages=[" << stats_.lastStageMs[0] << " "
              << stats_.lastStageMs[1] << "] ms preview=" << previewMs
              << " ms gpu=" << stats_.lastGpuTotalMs
              << " cpu=" << stats_.lastCpuMs
              << " dispatches=" << dispatches << std::endl;
}

void ProceduralMaterialGenerator::update(VulkanApp* app, float deltaSeconds) {
    if (!initialized_ || !app) return;
    const float dt = std::max(0.0f, deltaSeconds);
    if (throttleTimer_ > 0.0f) throttleTimer_ = std::max(0.0f, throttleTimer_ - dt);
    if (settleTimer_ > 0.0f) settleTimer_ = std::max(0.0f, settleTimer_ - dt);

    // Refresh the selected combined preview when its generated layers changed
    // or selection moved to an already-generated base.
    if (previewBase_ >= 0 && previewDirty_ && previewBase_ < static_cast<int>(baseCount_) &&
        isBaseGenerated(static_cast<uint32_t>(previewBase_))) {
        generatePreviewNow(app, static_cast<uint32_t>(previewBase_));
    }

    if (throttleTimer_ > 0.0f || settleTimer_ > 0.0f) return;

    // Test Scene material-picker thumbnails: generated on first request and
    // refreshed after profile edits once the edit debounce settles. Skipped
    // entirely for scenes that never open the picker.
    if (thumbnailsRequested_ && thumbnailRefreshPending_)
        generateThumbnailsNow(app);

    int chosen = -1;
    auto consider = [&](int candidate) {
        if (chosen >= 0) return;
        if (candidate < 0 || candidate >= static_cast<int>(baseCount_)) return;
        if (pending_[static_cast<size_t>(candidate)] ||
            (baseToSlot_[static_cast<size_t>(candidate)] >= 0 &&
             !isBaseGenerated(static_cast<uint32_t>(candidate))))
            chosen = candidate;
    };
    consider(lastEditedBase_);
    consider(previewBase_);
    if (chosen < 0) {
        for (uint32_t base = 0; base < baseCount_; ++base) {
            if (base >= baseToSlot_.size() || baseToSlot_[base] < 0) continue;
            if (pending_[base]) { chosen = static_cast<int>(base); break; }
        }
    }
    if (chosen < 0) return;
    // The selected base generation also refreshes the combined preview.
    if (previewBase_ == chosen) previewDirty_ = false;
    generateBaseNow(app, static_cast<uint32_t>(chosen));
    throttleTimer_ = minIntervalSeconds_;
    settleTimer_ = settleSeconds_;
}

void ProceduralMaterialGenerator::flushAssignedNow(VulkanApp* app) {
    if (!initialized_ || !app) return;
    for (uint32_t base = 0; base < baseCount_; ++base) {
        if (base >= baseToSlot_.size() || baseToSlot_[base] < 0) continue;
        if (isBaseDirty(base)) generateBaseNow(app, base);
    }
}

bool ProceduralMaterialGenerator::regenerateAssignedNow(VulkanApp* app,
                                                        std::string* error) {
    if (error) error->clear();
    if (!initialized_ || !app) {
        if (error) {
            *error = !initialized_
                ? "procedural material generator is not initialized"
                : "missing Vulkan app for assigned-base regeneration";
        }
        return false;
    }
    bool allOk = true;
    std::string firstError;
    for (uint32_t slot = 0; slot < slotBase_.size(); ++slot) {
        const int signedBase = slotBase_[slot];
        if (signedBase < 0) continue;
        const uint32_t base = static_cast<uint32_t>(signedBase);
        std::string baseError;
        const BaseGenerationResult result =
            generateBaseNow(app, base, &baseError);
        if (result == BaseGenerationResult::Failed) {
            // Continue with the remaining assigned bases so healthy bases can
            // recover; the failed base remains pending/dirty for retry.
            if (allOk) {
                firstError = "assigned procedural base " +
                             std::to_string(base) +
                             " regeneration failed: " +
                             (baseError.empty() ? "unknown error"
                                                : baseError);
            }
            allOk = false;
        }
    }
    if (!allOk) {
        if (error) *error = firstError;
        return false;
    }
    if (error) error->clear();
    return true;
}

VkDescriptorSet ProceduralMaterialGenerator::previewDescriptorSet() {
    if (previewSet_ == VK_NULL_HANDLE &&
        previewImage_.view != VK_NULL_HANDLE &&
        ImGui::GetCurrentContext() != nullptr) {
        previewSet_ = ImGui_ImplVulkan_AddTexture(
            previewImage_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
    return previewSet_;
}

void ProceduralMaterialGenerator::logState(const char* tag, uint32_t base) const {
    if (base >= baseCount_) return;
    const int slot = slotForBase(base);
    const ProceduralTextureInfo* info = proceduralTextureInfo(base);
    const char* stadiumName =
        StadiumMaterialProfiles::profileNameForMaterialBase(base);
    std::cout << "[ProceduralMaterials] " << (tag ? tag : "state")
              << " base=" << base
              << " name=" << ((stadiumName && stadiumName[0])
                                  ? stadiumName : (info ? info->name : "?"))
              << " slot=" << slot
              << " layer=" << (slot >= 0 ? poolLayer(static_cast<uint32_t>(slot))
                                        : base)
              << " generated=" << (isBaseGenerated(base) ? 1 : 0)
              << " dirty=" << (isBaseDirty(base) ? 1 : 0)
              << " proceduralBrush=" << makeProceduralBrush(static_cast<int>(base))
              << " assigned=" << stats_.assignedSlots
              << " evictions=" << stats_.cacheEvictions
              << std::endl;
}

#ifdef PROCEDURAL_MATERIAL_GENERATOR_TEST_SEAM
void ProceduralMaterialGenerator::testSeamInitialize(uint32_t baseCount,
                                                     uint32_t slotCount) {
    initialized_ = false;
    app_ = nullptr;
    textures_ = nullptr;
    materialManager_ = nullptr;
    mixLibrary_ = nullptr;
    brushMap_ = nullptr;
    sourceCount_ = baseCount;
    baseCount_ = baseCount;
    poolLayers_.resize(slotCount);
    for (uint32_t i = 0; i < slotCount; ++i) poolLayers_[i] = 113u + i;
    settings_.assign(baseCount_, ProceduralTextureSettings{});
    descriptorSets_.assign(slotCount,
        reinterpret_cast<VkDescriptorSet>(static_cast<std::uintptr_t>(1)));
    outputViews_.assign(static_cast<size_t>(slotCount) * 5u,
        reinterpret_cast<VkImageView>(static_cast<std::uintptr_t>(1)));
    paramsBuffer_.mappedData = &testSeamDummyByte_;
    sceneParamsBuffer_ = Buffer{};
    sceneParamsSize_ = 0;
    baseToSlot_.assign(baseCount_, -1);
    slotBase_.assign(slotCount, -1);
    slotLastUse_.assign(slotCount, 0);
    slotGenerated_.assign(slotCount, false);
    slotGeneratedSettings_.assign(slotCount, ProceduralTextureSettings{});
    pending_.assign(baseCount_, false);
    pendingSince_.assign(baseCount_, 0);
    previewBase_ = -1;
    previewDirty_ = false;
    lastEditedBase_ = -1;
    useCounter_ = 0;
    throttleTimer_ = 0.0f;
    settleTimer_ = 0.0f;
    stats_ = Stats{};
    activation_.clearAll();
    activation_.configureSlots(slotCount);
    activatedGeneration_ = 0;
    activationReady_ = false;
    testSeamActive_ = true;
    testSeamRecreateFail_ = false;
    testSeamFailBases_.assign(baseCount_, false);
    testSeamAttempts_.assign(baseCount_, 0);
    testSeamTotalAttempts_ = 0;
    testSeamRecreateAttempts_ = 0;
    app_ = reinterpret_cast<VulkanApp*>(static_cast<std::uintptr_t>(1));
    initialized_ = true;
}
#endif
#ifdef PROCEDURAL_MATERIAL_GENERATOR_TEST_SEAM
void ProceduralMaterialGenerator::testSeamSetBaseFailure(uint32_t base,
                                                         bool fail) {
    if (base >= testSeamFailBases_.size()) return;
    testSeamFailBases_[base] = fail;
}

void ProceduralMaterialGenerator::testSeamSetRecreateFailure(bool fail) {
    testSeamRecreateFail_ = fail;
}

void ProceduralMaterialGenerator::testSeamSetParamsMapped(bool mapped) {
    paramsBuffer_.mappedData = mapped ? &testSeamDummyByte_ : nullptr;
}

void ProceduralMaterialGenerator::testSeamSetDescriptorMissing(
    uint32_t slot, bool missing) {
    if (slot >= descriptorSets_.size()) return;
    descriptorSets_[slot] = missing
        ? VK_NULL_HANDLE
        : reinterpret_cast<VkDescriptorSet>(static_cast<std::uintptr_t>(1));
}

void ProceduralMaterialGenerator::testSeamSetOutputViewMissing(
    uint32_t slot, uint32_t map, bool missing) {
    const size_t index = static_cast<size_t>(slot) * 5u + map;
    if (map >= 5u || index >= outputViews_.size()) return;
    outputViews_[index] = missing
        ? VK_NULL_HANDLE
        : reinterpret_cast<VkImageView>(static_cast<std::uintptr_t>(1));
}

uint32_t ProceduralMaterialGenerator::testSeamGenerationAttempts(
    uint32_t base) const {
    return base < testSeamAttempts_.size() ? testSeamAttempts_[base] : 0u;
}

uint64_t ProceduralMaterialGenerator::testSeamTotalGenerationAttempts() const {
    return testSeamTotalAttempts_;
}

uint64_t ProceduralMaterialGenerator::testSeamRecreateAttempts() const {
    return testSeamRecreateAttempts_;
}

uint32_t ProceduralMaterialGenerator::testSeamPinnedBaseCount() const {
    return activation_.pinnedBaseCount();
}

void ProceduralMaterialGenerator::testSeamResetGenerationAttempts() {
    std::fill(testSeamAttempts_.begin(), testSeamAttempts_.end(), 0u);
    testSeamTotalAttempts_ = 0;
}
#endif
