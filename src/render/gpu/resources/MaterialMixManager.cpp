#include "src/render/gpu/resources/MaterialMixManager.hpp"

#include <algorithm>
#include <cstring>
#include <stdexcept>

#include "src/render/gpu/core/VulkanApp.hpp"

namespace {

GroupMixerGpu toGpu(const GroupMixerSettings& s) {
    GroupMixerGpu g{};
    g.noise = glm::vec4(static_cast<float>(s.noiseLayer), s.noiseScale,
                        s.noiseOffset.x, s.noiseOffset.y);
    g.blend = glm::vec4(s.blendIntensity, s.blendContrast, s.blendWidth,
                        static_cast<float>(s.octaves));
    g.height = glm::vec4(s.heightInfluence, s.heightMin, s.heightMax,
                         s.persistence);
    g.flags = glm::uvec4(s.active() ? 1u : 0u,
                         static_cast<uint32_t>(s.noiseType),
                         static_cast<uint32_t>(s.blendMode), 0u);
    g.voronoi = glm::vec4(s.voronoiCellScale, s.voronoiJitter,
                          s.voronoiBorder, static_cast<float>(s.voronoiMetric));
    g.region = glm::vec4(s.regionCenter, s.regionWidth, s.bumpInfluence, 0.0f);
    return g;
}

} // namespace

void MaterialMixManager::initialize(VulkanApp* app, const MaterialMixLibrary& library) {
    if (!app) throw std::runtime_error("MaterialMixManager::initialize: app is null");

    noise_.init(app, NoiseTextureLibrary::kDefaultResolution,
                NoiseTextureLibrary::kDefaultSliceCount);

    ensureCapacity(app, library.groupCount(), library.terrainMixerCount(),
                   library.brushCount(), library.textureMixerCount());
    ready_ = true;
    uploadedRevision_ = 0;
    uploadIfDirty(app, library);
}

void MaterialMixManager::uploadIfDirty(VulkanApp* app,
                                       const MaterialMixLibrary& library) {
    if (!app || !ready_) return;
    if (uploadedRevision_ == library.revision()) return;
    if (library.groupCount() > groupCount_ ||
        library.terrainMixerCount() > terrainMixerCount_ ||
        library.brushCount() > mixRefCount_ ||
        library.textureMixerCount() > textureMixerCount_) {
        ensureCapacity(app, library.groupCount(), library.terrainMixerCount(),
                       library.brushCount(), library.textureMixerCount());
    }
    buildAndUpload(app, library);
    uploadedRevision_ = library.revision();
}

void MaterialMixManager::ensureCapacity(VulkanApp* app, size_t groups,
                                        size_t terrainMixers, size_t refs, size_t textureMixers) {
    textureMixers = std::max<size_t>(textureMixers, 1u);
    // Grow-only: a mixer edit (the common case) writes into the existing
    // buffers; only adding groups/mixers reallocates.
    groups = std::max<size_t>(groups, 1u);
    terrainMixers = std::max<size_t>(terrainMixers, 1u);
    refs = std::max<size_t>(refs, 1u);

    auto needs = [](size_t current, size_t wanted) {
        return current == 0 || current < wanted;
    };
    const VkMemoryPropertyFlags host = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                       VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;

    if (needs(groupCount_, groups)) {
        const size_t bytes = sizeof(MaterialGroupGpu) * groups;
        VkBufferUsageFlags usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
        if (app->useDescriptorBuffer()) usage |= VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
        groupBuffer_ = app->createBuffer(bytes, usage, host);
        groupBufferSize_ = bytes;
        groupCount_ = groups;
    }
    if (needs(terrainMixerCount_, terrainMixers)) {
        const size_t bytes = sizeof(TerrainMixerGpu) * terrainMixers;
        VkBufferUsageFlags usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
        if (app->useDescriptorBuffer()) usage |= VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
        terrainMixerBuffer_ = app->createBuffer(bytes, usage, host);
        terrainMixerBufferSize_ = bytes;
        terrainMixerCount_ = terrainMixers;
    }
    if (needs(mixRefCount_, refs)) {
        const size_t bytes = sizeof(MaterialMixRefGpu) * refs;
        VkBufferUsageFlags usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
        if (app->useDescriptorBuffer()) usage |= VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
        mixRefBuffer_ = app->createBuffer(bytes, usage, host);
        mixRefBufferSize_ = bytes;
        mixRefCount_ = refs;
    }
    if (needs(textureMixerCount_, textureMixers)) {
        const size_t bytes = sizeof(TextureMixerGpu) * textureMixers;
        VkBufferUsageFlags usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
        if (app->useDescriptorBuffer()) usage |= VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
        textureMixerBuffer_ = app->createBuffer(bytes, usage, host);
        textureMixerBufferSize_ = bytes;
        textureMixerCount_ = textureMixers;
    }
}

void MaterialMixManager::buildAndUpload(VulkanApp* app,
                                        const MaterialMixLibrary& library) {
    // Local staging vectors keep the packing code testable and avoid writing
    // the mapped buffer while it is only partially filled.
    std::vector<MaterialGroupGpu> groups(groupCount_);
    for (size_t i = 0; i < library.groupCount(); ++i) {
        const MaterialGroup& src = library.group(i);
        MaterialGroupGpu& dst = groups[i];
        dst.mixer = toGpu(src.mixer);
        dst.counts = glm::uvec4(
            static_cast<uint32_t>(std::min<size_t>(
                src.variations.size(), MaterialGroup::kMaxVariations)),
            0u, 0u, 0u);
        dst.params = glm::vec4(src.variationInfluence, src.textureScale, 0.0f, 0.0f);
        dst.vegetation = src.vegetationDensity;
        dst.vegetationTint = src.vegetationTint;
        for (size_t v = 0; v < MaterialGroup::kMaxVariations; ++v) {
            MaterialVariationGpu& gv = dst.variations[v];
            if (v < src.variations.size()) {
                const MaterialVariation& sv = src.variations[v];
                gv.materialIndex = sv.materialIndex;
                gv.weight = sv.weight;
                gv.bias = sv.bias;
                gv.flags = sv.flags;
            }
        }
    }

    std::vector<TerrainMixerGpu> mixers(terrainMixerCount_);
    for (size_t i = 0; i < library.terrainMixerCount(); ++i) {
        const TerrainGroupMixer& src = library.terrainMixer(i);
        TerrainMixerGpu& dst = mixers[i];
        dst.mixer = toGpu(src.mixer);
        dst.counts = glm::uvec4(
            static_cast<uint32_t>(std::min<size_t>(
                src.groups.size(), TerrainGroupMixer::kMaxGroups)),
            0u, 0u, 0u);
        for (size_t g = 0; g < TerrainGroupMixer::kMaxGroups; ++g) {
            TerrainGroupEntryGpu& ge = dst.groups[g];
            if (g < src.groups.size()) {
                const TerrainGroupEntry& sg = src.groups[g];
                ge.group = sg.group;
                ge.primaryMaterial = sg.primaryMaterial;
                ge.weight = sg.weight;
                ge.flags = sg.flags;
            }
        }
    }

    std::vector<MaterialMixRefGpu> refs(mixRefCount_);
    for (size_t i = 0; i < library.brushCount() && i < mixRefCount_; ++i) {
        const MaterialMixReference r = library.resolve(static_cast<uint32_t>(i));
        refs[i].mode = static_cast<uint32_t>(r.mode);
        refs[i].index = r.index;
        refs[i].primary = r.primary;
        refs[i].flags = r.flags;
    }
    for (size_t i = library.brushCount(); i < mixRefCount_; ++i) {
        refs[i].mode = static_cast<uint32_t>(MaterialMixMode::Direct);
        refs[i].index = 0;
        refs[i].primary = static_cast<uint32_t>(i);
        refs[i].flags = 0;
    }

    std::vector<TextureMixerGpu> textureMixers(textureMixerCount_);
    for (size_t i = 0; i < library.textureMixerCount(); ++i) {
        const TextureMaterialMixer& src = library.textureMixer(i);
        TextureMixerGpu& dst = textureMixers[i];
        dst.counts = glm::uvec4(
            static_cast<uint32_t>(std::min<size_t>(
                src.entries.size(), TextureMaterialMixer::kMaxContributions)), 0u, 0u, 0u);
        for (size_t e = 0; e < TextureMaterialMixer::kMaxContributions; ++e) {
            TextureMixerEntryGpu& ge = dst.entries[e];
            if (e < src.entries.size()) {
                const TextureMaterialMixer::Entry& se = src.entries[e];
                ge.material = se.material;
                ge.weight = se.weight;
                ge.group = se.group;
                ge.flags = se.flags;
                ge.vegetation = se.vegetation;
                ge.tintCanopy = se.tintCanopy;
            }
        }
    }

    if (groupBuffer_.mappedData)
        std::memcpy(groupBuffer_.mappedData, groups.data(),
                    sizeof(MaterialGroupGpu) * groups.size());
    if (terrainMixerBuffer_.mappedData)
        std::memcpy(terrainMixerBuffer_.mappedData, mixers.data(),
                    sizeof(TerrainMixerGpu) * mixers.size());
    if (mixRefBuffer_.mappedData)
        std::memcpy(mixRefBuffer_.mappedData, refs.data(),
                    sizeof(MaterialMixRefGpu) * refs.size());
    if (textureMixerBuffer_.mappedData)
        std::memcpy(textureMixerBuffer_.mappedData, textureMixers.data(),
                    sizeof(TextureMixerGpu) * textureMixers.size());
}
