#include "src/geometry/materials/SurfaceEffectGpuPack.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

uint32_t packMaterialIndex(int index) {
    return index >= 0 ? static_cast<uint32_t>(index) : 0xFFFFFFFFu;
}

bool layerIncluded(const SurfaceEffectStack& stack, size_t index,
                   const SurfaceEffectLayer& layer) {
    if (stack.previewBypass) return false;
    if (stack.previewOnlyLayer >= 0 &&
        stack.previewOnlyLayer != static_cast<int>(index))
        return false;
    if (stack.previewOnlyLayer < 0 && !layer.enabled) return false;
    if (stack.previewDisableGeometry && layer.isGeometric()) return false;
    if (stack.previewMaskOnly && layer.isGeometric()) return false;
    return true;
}

} // namespace

bool SurfaceEffectGpuPack::packLayer(const SurfaceEffectLayer& layer,
                                     SurfaceEffectLayerGpu& out,
                                     std::string* error) {
    std::string layerError;
    if (!layer.validate(&layerError)) {
        if (error) *error = layerError;
        return false;
    }
    SurfaceEffectLayerGpu g{};
    const uint32_t flags =
        (static_cast<uint32_t>(layer.maskType) & 0xffu) |
        ((static_cast<uint32_t>(layer.blendMode) & 0xfu) << 8u) |
        ((static_cast<uint32_t>(layer.geometryOperation) & 0xfu) << 12u) |
        ((static_cast<uint32_t>(layer.space) & 0x3u) << 16u) |
        (layer.graphEntryTable ? (1u << 18u) : 0u);
    g.info = glm::uvec4(static_cast<uint32_t>(layer.type),
                        static_cast<uint32_t>(layer.mode),
                        layer.seed, flags);
    g.spatial = glm::vec4(layer.spatialScale, layer.frequency);
    g.params = glm::vec4(layer.intensity, layer.threshold, layer.edgeWidth,
                         layer.blendAmount);
    g.direction = glm::vec4(layer.direction, layer.maskVariation);
    g.orientation = glm::vec4(layer.orientation, layer.maskWarp);
    g.maskShape = glm::vec4(layer.maskRadius, layer.maskLength,
                            layer.maskWidth, layer.maskHeight);
    g.maskParams = glm::vec4(layer.maskRepeat, layer.maskDensity,
                             layer.maskThreshold, layer.maskEdge);
    g.maskExtra = glm::vec4(layer.maskVariation, layer.maskWarp,
                            layer.lodScale, layer.lodBias);
    g.sources = glm::vec4(static_cast<float>(layer.materialIndex),
                          static_cast<float>(layer.graphIndex),
                          static_cast<float>(layer.maskGraphIndex), 0.0f);
    g.geometry = glm::vec4(layer.depth, layer.maxBound, layer.wavelength,
                           layer.lipschitz);
    g.geometry2 = glm::vec4(layer.smoothness, layer.heightScale, 0.0f, 0.0f);
    g.channelsA = glm::vec4(layer.channels.albedo.intensity,
                            layer.channels.normal.intensity,
                            layer.channels.roughness.intensity,
                            layer.channels.metallic.intensity);
    g.channelsB = glm::vec4(layer.channels.ao.intensity,
                            layer.channels.height.intensity,
                            layer.channels.emissive.intensity,
                            layer.channels.wetness.intensity);
    g.coverageA = glm::vec4(layer.channels.albedo.coverage,
                            layer.channels.normal.coverage,
                            layer.channels.roughness.coverage,
                            layer.channels.metallic.coverage);
    g.coverageB = glm::vec4(layer.channels.ao.coverage,
                            layer.channels.height.coverage,
                            layer.channels.emissive.coverage,
                            layer.channels.wetness.coverage);
    g.scaleA = glm::vec4(layer.channels.albedo.scale,
                         layer.channels.normal.scale,
                         layer.channels.roughness.scale,
                         layer.channels.metallic.scale);
    g.scaleB = glm::vec4(layer.channels.ao.scale,
                         layer.channels.height.scale,
                         layer.channels.emissive.scale,
                         layer.channels.wetness.scale);
    uint32_t enableMask = 0u;
    uint32_t packedBlend = 0u;
    for (uint32_t i = 0; i < 8; ++i) {
        const auto& ch = layer.channels.at(static_cast<int>(i));
        if (ch.enabled) enableMask |= (1u << i);
        packedBlend |= ((static_cast<uint32_t>(ch.blendMode) & 0xfu) << (i * 4u));
    }
    g.channelBlend = glm::uvec4(enableMask, packedBlend, 0u, 0u);
    g.channelMatA = glm::uvec4(
        packMaterialIndex(layer.channels.albedo.materialIndex),
        packMaterialIndex(layer.channels.normal.materialIndex),
        packMaterialIndex(layer.channels.roughness.materialIndex),
        packMaterialIndex(layer.channels.metallic.materialIndex));
    g.channelMatB = glm::uvec4(
        packMaterialIndex(layer.channels.ao.materialIndex),
        packMaterialIndex(layer.channels.height.materialIndex),
        packMaterialIndex(layer.channels.emissive.materialIndex),
        packMaterialIndex(layer.channels.wetness.materialIndex));
    g.tint = glm::vec4(layer.tint, 0.0f);
    g.emissiveColor = glm::vec4(layer.emissiveColor, 0.0f);
    out = g;
    if (error) error->clear();
    return true;
}

bool SurfaceEffectGpuPack::packAll(const SurfaceEffectStore& store,
                                   size_t materialCount,
                                   size_t definitionGraphCount,
                                   size_t entryGraphCount,
                                   std::vector<SurfaceEffectStackGpu>& outStacks,
                                   std::vector<SurfaceEffectLayerGpu>& outLayers,
                                   std::string* error,
                                   const SurfaceEffectPackLimits& limits) {
    if (materialCount > limits.maxStacks) {
        if (error) *error = "too many materials for surface effect stack table (capacity exceeded)";
        return false;
    }
    std::string validationError;
    if (!store.validate(materialCount, definitionGraphCount, entryGraphCount,
                        &validationError)) {
        if (error) *error = validationError;
        return false;
    }
    std::vector<SurfaceEffectStackGpu> stacks(materialCount);
    std::vector<SurfaceEffectLayerGpu> layers;
    layers.reserve(64);
    for (size_t material = 0; material < materialCount; ++material) {
        const SurfaceEffectStack& source = store.stack(material);
        SurfaceEffectStackGpu sg{};
        uint32_t layerCount = 0;
        uint32_t geometryCount = 0;
        float maxBound = 0.0f;
        float maxLip = 0.0f;
        float minWavelength = 1.0e30f;
        if (!source.previewBypass) {
            sg.header.x = static_cast<uint32_t>(layers.size());
            for (size_t li = 0; li < source.layers.size(); ++li) {
                const SurfaceEffectLayer& layer = source.layers[li];
                if (!layerIncluded(source, li, layer)) continue;
                if (layers.size() >= limits.maxLayers) {
                    if (error) *error = "surface effect layer pool capacity exceeded";
                    return false;
                }
                SurfaceEffectLayerGpu g;
                if (!packLayer(layer, g, error)) {
                    if (error) *error = "material " + std::to_string(material) +
                        " layer " + std::to_string(li) + ": " + *error;
                    return false;
                }
                layers.push_back(g);
                ++layerCount;
                if (layer.isGeometric() && layer.intensity > 0.0f) {
                    ++geometryCount;
                    const float bound = std::max(
                        layer.maxBound,
                        std::fabs(layer.depth) * std::min(layer.intensity, 2.0f));
                    maxBound += bound;
                    const float scaleMin = std::max(
                        std::min({layer.spatialScale.x, layer.spatialScale.y,
                                  layer.spatialScale.z}), 0.001f);
                    const float amp = std::max(std::fabs(layer.depth),
                                               layer.maxBound * 0.5f) * layer.intensity;
                    float derived = 1.0f + 8.0f * amp * layer.frequency / scaleMin;
                    // Graph-driven geometry/masks add domain repetition and
                    // multi-stage derivative terms; keep a documented 2x
                    // conservative allowance (matching the Graph shift bound).
                    if (layer.type == SurfaceEffectType::Graph ||
                        layer.maskType == SurfaceEffectMaskType::Graph)
                        derived *= 2.0f;
                    maxLip += std::max(layer.lipschitz, derived);
                    minWavelength = std::min(minWavelength, layer.wavelength);
                }
            }
        }
        sg.header.y = layerCount;
        sg.header.z = geometryCount;
        const uint32_t stackFlags =
            (layerCount > 0 ? 1u : 0u) |
            (source.previewMaskOnly ? kSurfaceEffectPreviewMaskOnlyBit : 0u) |
            (source.previewBypass ? kSurfaceEffectPreviewBypassBit : 0u);
        sg.header.w = stackFlags;
        sg.geometryBounds = glm::vec4(
            maxBound, maxLip,
            geometryCount > 0 ? minWavelength : 0.0f,
            (geometryCount > 0 && maxBound > 0.0f) ? 1.0f : 0.0f);
        stacks[material] = sg;
    }
    outStacks = std::move(stacks);
    outLayers = std::move(layers);
    if (error) error->clear();
    return true;
}
