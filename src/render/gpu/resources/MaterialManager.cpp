#include "src/core/math/geometry/Vertex.hpp"
#include "src/render/gpu/resources/MaterialManager.hpp"
#include "src/geometry/materials/SurfaceEffectStore.hpp"
#include "src/geometry/materials/SurfaceEffectGpuPack.hpp"
#include "src/geometry/materials/SurfaceEffectStoragePlan.hpp"
#include "src/render/gpu/core/VulkanApp.hpp"
#include <iostream>
#include <stdexcept>
#include <cstring>
#include <algorithm>
#include <cmath>
#include "src/core/types/SecondarySdfPattern.hpp"

namespace {

constexpr double kPi = 3.141592653589793;

double lipSmoothstep(double e0, double e1) {
    return 1.5 / std::max(std::fabs(e1 - e0), 1.0e-6);
}

// The following two functions mirror rmPatternShapeLipschitz /
// rmSecondarySdfLipschitz from the shader (before they were moved to the CPU
// precompute) so the conservative bounds are identical while the ray-march
// shaders stay compact.
double patternNoiseScaleShapeLip(int pattern, double repeat) {
    if (pattern == secondary_sdf::kPerlin) {
        const double Ln = 21.25 * (2.0 / 1.5) / repeat;
        return Ln * lipSmoothstep(-0.35, 0.35);
    }
    if (pattern == secondary_sdf::kRidgedNoise) {
        const double Ln = 4.0 * 21.25 * 3.0 / 1.75 / repeat;
        return Ln * lipSmoothstep(0.30, 0.80);
    }
    if (pattern == secondary_sdf::kVoronoi) {
        return (3.29691 / repeat) * lipSmoothstep(0.0, 0.72);
    }
    // Scale patterns: triangle=1, hexagon=2 (and default fallback).
    const double Luv = 3.29691 / repeat;
    const double Lpulse = 0.1 * 2.0 * kPi;
    if (pattern == secondary_sdf::kTriangles) {
        const double Ltri = 1.5 / 0.07 * 1.1413 + 1.5 / 0.10 + 1.5 / 0.06;
        return Luv * (Ltri + Lpulse);
    }
    const double Lhex = (1.5 / 0.06) * 1.15 + 0.45 * (1.5 / 0.75);
    return Luv * (Lhex + Lpulse);
}

bool blendActive(const MaterialProperties& m, int pattern) {
    const int target = std::clamp(m.displacementPatternTarget, 0,
                                  secondary_sdf::kCount - 1);
    return pattern >= secondary_sdf::kTetrahedron &&
           pattern <= secondary_sdf::kStarIcosahedron &&
           target >= secondary_sdf::kTetrahedron &&
           target <= secondary_sdf::kStarIcosahedron;
}

double blendAmountLip(const MaterialProperties& m, double repeat) {
    if (m.displacementPatternBlendRamp <= 0.001) return 0.0;
    const double len = std::max(static_cast<double>(
        m.displacementPatternBlendRampLength), repeat);
    return 1.5 * std::clamp(static_cast<double>(
        m.displacementPatternBlendRamp), 0.0, 1.0) / len;
}

double shapeMaskEdge(int pattern, double repeat) {
    if (pattern == secondary_sdf::kStarIcosahedron ||
        secondary_sdf::isPrimitive(pattern))
        return std::max(0.35, repeat * 0.02);
    return repeat * 0.055;
}

double patternShapeLip(const MaterialProperties& m, int pattern) {
    const double repeat = std::max(static_cast<double>(m.displacementPatternRepeat), 1.0e-4);
    if (blendActive(m, pattern)) {
        const int target = std::clamp(m.displacementPatternTarget, 0,
                                      secondary_sdf::kCount - 1);
        const double eS = shapeMaskEdge(pattern, repeat);
        const double eT = shapeMaskEdge(target, repeat);
        const double edgeLo = std::max(0.35, std::min(eS, eT));
        const double Lt = blendAmountLip(m, repeat);
        const double Lraw = 1.0 + 4.0 * repeat * Lt;
        return (1.5 / edgeLo) * Lraw +
               (1.5 * 4.0 * repeat / (edgeLo * edgeLo)) *
                   std::fabs(eT - eS) * Lt;
    }
    if (secondary_sdf::isPrimitive(pattern)) {
        return 1.5 / std::max(0.35, repeat * 0.02);
    }
    if (secondary_sdf::isSolid(pattern)) {
        const double edgeLocal = pattern == secondary_sdf::kStarIcosahedron
            ? 0.02 : 0.055;
        return 1.5 / (edgeLocal * repeat);
    }
    if (pattern >= secondary_sdf::kPerlin) return patternNoiseScaleShapeLip(pattern, repeat);
    return patternNoiseScaleShapeLip(pattern, repeat);
}

double secondarySdfLip(const MaterialProperties& m, int pattern) {
    const double repeat = std::max(static_cast<double>(m.displacementPatternRepeat), 1.0e-4);
    const double scale = std::max(std::fabs(
        static_cast<double>(m.displacementPatternDisplacement)), 1.0e-4) *
        std::clamp(static_cast<double>(m.displacementStrength), 0.0, 1.0) *
        std::clamp(static_cast<double>(m.displacementSegmentIntensity), 0.0, 1.0);
    const bool geometricVoronoi = pattern == secondary_sdf::kVoronoi &&
        m.voronoiGeometric &&
        m.displacementPatternOperation != SecondarySdfOperation::Displace;
    if (geometricVoronoi) return 1.0;
    if (blendActive(m, pattern)) {
        return 1.0 + 4.0 * repeat * blendAmountLip(m, repeat);
    }
    if (secondary_sdf::isPrimitive(pattern)) return 1.0;
    if (secondary_sdf::isSolid(pattern)) {
        if (pattern == secondary_sdf::kStarIcosahedron) return 1.0;
        return 2.0 * scale / repeat;
    }
    return scale * patternNoiseScaleShapeLip(pattern, repeat);
}

}  // namespace

static Material toGPU(const MaterialProperties &m) {
    Material out;
    // .w = secondary SDF operation (SecondarySdfOperation). The shader reads
    // it through MaterialPatternNamed::displacementPatternOperation.
    out.materialFlags = glm::vec4(0.0f, m.voronoiGeometric ? 1.0f : 0.0f,
                                  m.ambientFactor,
                                  static_cast<float>(m.displacementPatternOperation));
    out.mappingParams = glm::vec4(m.mappingMode ? 1.0f : 0.0f, m.tessLevel, m.invertHeight ? 1.0f : 0.0f, m.tessHeightScale);
    out.specularParams = glm::vec4(m.specularStrength, m.shininess,
                                   m.bumpMixScale, m.bumpMixBias);
    // normalParams.w selects the per-material surface mapping algorithm
    // (0 Triplanar, 1 SDF Surface-Following, 2 Smoothed Geodesic Splines).
    const uint32_t surfaceMode =
        std::min(static_cast<uint32_t>(m.surfaceMappingMode), 2u);
    out.normalParams = glm::vec4(m.normalFlipY ? 1.0f : 0.0f, m.normalSwapXZ ? 1.0f : 0.0f, m.invertWidth ? 1.0f : 0.0f, static_cast<float>(surfaceMode));
    out.tessLevelParams = glm::vec4(m.tessMinLevel, m.tessMaxLevel, m.reflectionStrength, 0.0f);
    out.roughnessAOParams = glm::vec4(m.roughnessFactor, m.aoFactor,
                                      m.useAO ? 1.0f : 0.0f, m.bumpMixTransition);
    // layerParams.z (coordinate technique) is reserved: the technique is a
    // per-vertex value now (Vertex::textureType).
    out.layerParams = glm::vec4(static_cast<float>(m.kind), static_cast<float>(m.textureIndex),
                                static_cast<float>(m.displacementTexture),
                                static_cast<float>(m.blendMode));
    out.mappingOrigin = m.mappingOrigin;
    out.displacementParams = glm::vec4(m.displacementAmplitude, m.displacementFrequency,
                                       m.displacementOffset, m.displacementStrength);
    // The pattern is evaluated live on the GPU (including the animated
    // geometric Voronoi cells), so the authored pattern scale is uploaded
    // verbatim.
    out.patternParams = glm::vec4(
        static_cast<float>(m.displacementPattern),
        m.displacementPatternDisplacement,
        m.displacementPatternRepeat, m.displacementSegmentTime);
    out.segmentParams = glm::vec4(m.displacementSegmentVelocity,
                                  m.displacementSegmentIntensity);
    out.patternShapeParams = glm::vec4(
        m.displacementPatternRadius, m.displacementPatternHeight,
        m.displacementPatternTopRadius, m.displacementPatternVariation);
    out.patternOrientationParams = glm::vec4(
        m.displacementPatternAxis,
        static_cast<float>(m.displacementPatternAxisMode));
    const int patternId = std::clamp(m.displacementPattern, 0,
                                     secondary_sdf::kCount - 1);
    const double patternDispLip =
        std::fabs(static_cast<double>(m.displacementPatternDisplacement)) *
        std::clamp(static_cast<double>(m.displacementStrength), 0.0, 1.0) *
        std::clamp(static_cast<double>(m.displacementSegmentIntensity), 0.0, 1.0) *
        patternShapeLip(m, patternId);
    const double secCsgLip = secondarySdfLip(m, patternId);
    // Conservative bounds packed into the reserved .w slots; keep a small
    // positive floor so the shader max(w, eps) guards never collapse a valid
    // zero offset into a divide-by-zero step, and add a 0.1% float margin.
    auto finiteBound = [](double v) {
        if (!std::isfinite(v) || v > 1.0e30) return 3.0e30f;
        const double bounded = std::max(v, 0.0) * 1.001;
        return static_cast<float>(std::max(bounded, 1.0e-4));
    };
    out.patternOptionsParams = glm::vec4(
        m.displacementPatternCaps ? 1.0f : 0.0f,
        m.displacementPatternBlendRampOffset,
        m.displacementPatternBlendRampLength, finiteBound(patternDispLip));
    out.patternBlendParams = glm::vec4(
        static_cast<float>(m.displacementPatternTarget),
        m.displacementPatternBlend,
        m.displacementPatternBlendEasing,
        m.displacementPatternBlendRamp);
    out.patternTargetShapeParams = glm::vec4(
        m.displacementPatternTargetRadius,
        m.displacementPatternTargetHeight,
        m.displacementPatternTargetTopRadius, finiteBound(secCsgLip));
    // The reserved tessLevelParams.w carries the displacement clamp bound.
    out.tessLevelParams.w = m.displacementBounds;
    // Video bump/carving parameters. The shader consumes these directly; the
    // UI and GPU therefore share one set of defaults and ranges.
    if (m.automotive.active) {
        // Reserved automotive slots reuse the video-bump vec4 block (video
        // bump/carving is never enabled on automotive materials), keeping the
        // legacy Material SSBO layout byte-identical at 320 bytes for every
        // non-vehicle shader scene.
        out.videoBumpParams0 = glm::vec4(m.automotive.albedo,
                                         m.automotive.metallic);
        out.videoBumpParams1 = glm::vec4(m.automotive.roughness,
                                         m.automotive.clearcoat,
                                         m.automotive.clearcoatRoughness,
                                         m.automotive.f0);
        out.videoBumpParams2 = glm::vec4(m.automotive.transmission,
                                         m.automotive.opacity,
                                         m.automotive.thickness,
                                         m.automotive.microVariation);
        out.videoBumpParams3 = glm::vec4(m.automotive.emission,
                                         m.automotive.emissionIntensity);
    } else {
        out.videoBumpParams0 = glm::vec4(m.videoBump.enabled ? 1.0f : 0.0f,
                                         static_cast<float>(m.videoBump.extraction),
                                         static_cast<float>(m.videoBump.transform),
                                         m.videoBump.powerExponent);
        out.videoBumpParams1 = glm::vec4(m.videoBump.smoothstepEdge0,
                                         m.videoBump.smoothstepEdge1,
                                         m.videoBump.threshold,
                                         m.videoBump.heightOffset);
        out.videoBumpParams2 = glm::vec4(m.videoBump.levelsMin, m.videoBump.levelsMax,
                                         m.videoBump.contrast, m.videoBump.bumpStrength);
        out.videoBumpParams3 = glm::vec4(m.videoBump.worldHeightScale,
                                         m.videoBump.spatialScale,
                                         std::clamp(m.surfaceOpacity, 0.0f, 1.0f),
                                         0.0f);
    }
    return out;
}

void MaterialManager::allocate(size_t count, VulkanApp* app) {
    if (!app) throw std::runtime_error("MaterialManager::allocate: app is null");
    if (count == 0) return;

    size_t newSize = sizeof(Material) * count;

    // Destroy previous buffer if size differs
    if (materialBuffer.buffer != VK_NULL_HANDLE && materialBufferSize != newSize) {
        // Defer actual destruction to VulkanResourceManager; clear local handle
        materialBuffer.buffer = VK_NULL_HANDLE;
    }
    if (materialBuffer.memory != VK_NULL_HANDLE && materialBuffer.buffer == VK_NULL_HANDLE) {
        // Defer actual freeing to VulkanResourceManager; clear local handle
        materialBuffer.memory = VK_NULL_HANDLE;
    }

    if (materialBuffer.buffer == VK_NULL_HANDLE) {
        // Descriptor-buffer sources need a device address for vkGetDescriptorEXT,
        // which requires SHADER_DEVICE_ADDRESS_BIT at buffer creation. The flag
        // is harmless on the classic vkUpdateDescriptorSets path.
        VkBufferUsageFlags usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
        if (app->useDescriptorBuffer())
            usage |= VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
        materialBuffer = app->createBuffer(static_cast<VkDeviceSize>(newSize), usage, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        materialBufferSize = newSize;
    }

    materialCount = count;

    // Initialize to zeros on GPU
    memset(materialBuffer.mappedData, 0, materialBufferSize);
}

void MaterialManager::update(size_t index, const MaterialProperties& mat, VulkanApp* app) {
    if (!app) throw std::runtime_error("MaterialManager::update: app is null");
    if (index >= materialCount) throw std::out_of_range("MaterialManager::update: index out of range");
    Material gpu = toGPU(mat);

    VkDeviceSize offset = static_cast<VkDeviceSize>(index) * sizeof(Material);
    memcpy(materialBuffer.map(offset), &gpu, sizeof(Material));
}

void MaterialManager::allocateBrushMap(size_t count, VulkanApp* app) {
    if (!app) throw std::runtime_error("MaterialManager::allocateBrushMap: app is null");
    if (count == 0) return;
    const size_t newSize = sizeof(glm::uvec2) * count;
    if (brushMapBuffer.buffer != VK_NULL_HANDLE && brushMapByteSize != newSize) {
        brushMapBuffer.buffer = VK_NULL_HANDLE;
    }
    if (brushMapBuffer.memory != VK_NULL_HANDLE && brushMapBuffer.buffer == VK_NULL_HANDLE) {
        brushMapBuffer.memory = VK_NULL_HANDLE;
    }
    if (brushMapBuffer.buffer == VK_NULL_HANDLE) {
        VkBufferUsageFlags usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
        if (app->useDescriptorBuffer()) usage |= VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
        brushMapBuffer = app->createBuffer(static_cast<VkDeviceSize>(newSize), usage,
                                           VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        brushMapByteSize = newSize;
    }
    brushMapCount = count;
    memset(brushMapBuffer.mappedData, 0, brushMapByteSize);
}

void MaterialManager::updateBrushMap(size_t index, const BrushImage& image, VulkanApp* app) {
    if (!app) throw std::runtime_error("MaterialManager::updateBrushMap: app is null");
    if (index >= brushMapCount) throw std::out_of_range("MaterialManager::updateBrushMap: index out of range");
    glm::uvec2 entry(static_cast<uint32_t>(image.type), image.index);
    VkDeviceSize offset = static_cast<VkDeviceSize>(index) * sizeof(glm::uvec2);
    memcpy(brushMapBuffer.map(offset), &entry, sizeof(glm::uvec2));
}



void MaterialManager::allocateSurfaceEffects(size_t count, VulkanApp* app) {
    if (!app) return;
    if (count == 0) return;
    const size_t maxRange = static_cast<size_t>(
        std::max<VkDeviceSize>(app->getMaxStorageBufferRange(), 1u));
    const SurfaceEffectStoragePlan plan =
        SurfaceEffectStoragePlan::initial(count, maxRange);
    if (plan.stackCapacity < count || plan.layerCapacity == 0 ||
        plan.stackCapacity * sizeof(SurfaceEffectStackGpu) > maxRange ||
        plan.layerCapacity * sizeof(SurfaceEffectLayerGpu) > maxRange) {
        throw std::out_of_range(
            "MaterialManager::allocateSurfaceEffects: device storage range");
    }
    const size_t stackBytes = plan.stackBytes();
    const size_t layerBytes = plan.layerBytes();
    VkBufferUsageFlags usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    if (app->useDescriptorBuffer())
        usage |= VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    const VkMemoryPropertyFlags host =
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    if (surfaceEffectStackBuffer.buffer != VK_NULL_HANDLE)
        app->destroyBuffer(surfaceEffectStackBuffer);
    if (surfaceEffectLayerBuffer.buffer != VK_NULL_HANDLE)
        app->destroyBuffer(surfaceEffectLayerBuffer);
    surfaceEffectStackBuffer = {};
    surfaceEffectLayerBuffer = {};
    surfaceEffectStackBuffer = app->createBuffer(stackBytes, usage, host);
    surfaceEffectStackByteSize = stackBytes;
    surfaceEffectLayerBuffer = app->createBuffer(layerBytes, usage, host);
    surfaceEffectLayerByteSize = layerBytes;
    if (surfaceEffectStackBuffer.mappedData)
        std::memset(surfaceEffectStackBuffer.mappedData, 0, surfaceEffectStackByteSize);
    if (surfaceEffectLayerBuffer.mappedData)
        std::memset(surfaceEffectLayerBuffer.mappedData, 0, surfaceEffectLayerByteSize);
    surfaceEffectStackCount = count;
    surfaceEffectStackCapacity_ = plan.stackCapacity;
    surfaceEffectLayerCapacity_ = plan.layerCapacity;
    packedStacks_.assign(plan.stackCapacity, SurfaceEffectStackGpu{});
    packedLayers_.clear();
    lastCommittedRevision_ = UINT64_MAX;
    lastCommittedHash_ = 0;
    lastRejectedRevision_ = UINT64_MAX;
    lastRejectedHash_ = 0;
    hasRejectedState_ = false;
    surfaceEffectBuffersDirty_ = true;
    ++surfaceEffectGeneration_;
    ++surfaceEffectRevision_;
    activeMaterialStacks_ = 0;
    activeLayers_ = 0;
    geometryLayers_ = 0;
    surfaceEffectError_.clear();
}

bool MaterialManager::syncSurfaceEffects(const SurfaceEffectStore& store, VulkanApp* app) {
    if (!app) return false;
    if (surfaceEffectStackBuffer.buffer == VK_NULL_HANDLE ||
        surfaceEffectLayerBuffer.buffer == VK_NULL_HANDLE ||
        surfaceEffectStackCount == 0)
        return false;
    const uint64_t hash = store.contentHash();
    if (store.revision == lastCommittedRevision_ &&
        hash == lastCommittedHash_)
        return true;
    if (hasRejectedState_ && store.revision == lastRejectedRevision_ &&
        hash == lastRejectedHash_)
        return false; // preserve the exact last-valid GPU state and error
    const size_t maxRange = static_cast<size_t>(
        std::max<VkDeviceSize>(app->getMaxStorageBufferRange(), 1u));
    const size_t stackSlots = std::max(surfaceEffectStackCount, store.size());
    SurfaceEffectPackLimits limits;
    limits.maxStacks = maxRange / std::max<size_t>(sizeof(SurfaceEffectStackGpu), 1u);
    limits.maxLayers = maxRange / std::max<size_t>(sizeof(SurfaceEffectLayerGpu), 1u);
    if (stackSlots > limits.maxStacks) {
        lastRejectedRevision_ = store.revision;
        lastRejectedHash_ = hash;
        hasRejectedState_ = true;
        surfaceEffectError_ = "too many materials for device surface effect stack buffer";
        std::cerr << "[SurfaceEffects] pack rejected: " << surfaceEffectError_ << std::endl;
        return false;
    }
    std::vector<SurfaceEffectStackGpu> newStacks;
    std::vector<SurfaceEffectLayerGpu> newLayers;
    std::string error;
    if (!SurfaceEffectGpuPack::packAll(store, stackSlots, 113, 8,
                                       newStacks, newLayers, &error, limits)) {
        lastRejectedRevision_ = store.revision;
        lastRejectedHash_ = hash;
        hasRejectedState_ = true;
        surfaceEffectError_ = error;
        std::cerr << "[SurfaceEffects] pack rejected: " << error << std::endl;
        return false;
    }
    SurfaceEffectStoragePlan plan;
    if (!SurfaceEffectStoragePlan::planGrowth(
            surfaceEffectStackCapacity_, surfaceEffectLayerCapacity_,
            stackSlots, newLayers.size(), maxRange,
            surfaceEffectGeneration_ + 1u, plan, &error)) {
        lastRejectedRevision_ = store.revision;
        lastRejectedHash_ = hash;
        hasRejectedState_ = true;
        surfaceEffectError_ = error;
        std::cerr << "[SurfaceEffects] storage plan rejected: " << error << std::endl;
        return false;
    }
    const bool growStacks = plan.stackGrowth;
    const bool growLayers = plan.layerGrowth;
    const bool anyGrowth = growStacks || growLayers;
    if (anyGrowth) {
        VkBufferUsageFlags usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
        if (app->useDescriptorBuffer())
            usage |= VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
        const VkMemoryPropertyFlags host =
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        const size_t newStackBytes = growStacks
            ? plan.stackBytes() : surfaceEffectStackByteSize;
        const size_t newLayerBytes = growLayers
            ? plan.layerBytes() : surfaceEffectLayerByteSize;
        Buffer newStackBuffer = surfaceEffectStackBuffer;
        Buffer newLayerBuffer = surfaceEffectLayerBuffer;
        bool createdStack = false;
        bool createdLayer = false;
        try {
            if (growStacks) {
                newStackBuffer = app->createBuffer(newStackBytes, usage, host);
                createdStack = true;
            }
            if (growLayers) {
                newLayerBuffer = app->createBuffer(newLayerBytes, usage, host);
                createdLayer = true;
            }
        } catch (const std::exception& e) {
            if (createdStack) app->destroyBuffer(newStackBuffer);
            if (createdLayer) app->destroyBuffer(newLayerBuffer);
            lastRejectedRevision_ = store.revision;
            lastRejectedHash_ = hash;
            hasRejectedState_ = true;
            surfaceEffectError_ = std::string("surface effect buffer allocation failed: ") + e.what();
            std::cerr << "[SurfaceEffects] allocation rejected: " << surfaceEffectError_ << std::endl;
            return false;
        }
        if (newStackBuffer.mappedData)
            std::memset(newStackBuffer.mappedData, 0, newStackBytes);
        if (newLayerBuffer.mappedData)
            std::memset(newLayerBuffer.mappedData, 0, newLayerBytes);
        // Populate the new generation completely before publication.
        if (!newStacks.empty() && newStackBuffer.mappedData)
            std::memcpy(newStackBuffer.mappedData, newStacks.data(),
                        newStacks.size() * sizeof(SurfaceEffectStackGpu));
        if (!newLayers.empty() && newLayerBuffer.mappedData)
            std::memcpy(newLayerBuffer.mappedData, newLayers.data(),
                        newLayers.size() * sizeof(SurfaceEffectLayerGpu));
        // Growth is a major resource rebuild: wait for in-flight frames so the
        // retired generation cannot be read after destruction.
        app->deviceWaitIdle();
        if (growStacks) {
            app->destroyBuffer(surfaceEffectStackBuffer);
            surfaceEffectStackBuffer = newStackBuffer;
            surfaceEffectStackByteSize = newStackBytes;
            surfaceEffectStackCapacity_ = plan.stackCapacity;
        }
        if (growLayers) {
            app->destroyBuffer(surfaceEffectLayerBuffer);
            surfaceEffectLayerBuffer = newLayerBuffer;
            surfaceEffectLayerByteSize = newLayerBytes;
            surfaceEffectLayerCapacity_ = plan.layerCapacity;
        }
        surfaceEffectBuffersDirty_ = true;
        ++surfaceEffectGeneration_;
    } else {
        // Incremental changed-range publication into the current generation.
        const size_t oldStackCount = packedStacks_.size();
        const size_t newStackCount = newStacks.size();
        const size_t maxStackCount = std::max(oldStackCount, newStackCount);
        auto* stackDst = static_cast<SurfaceEffectStackGpu*>(
            surfaceEffectStackBuffer.mappedData);
        size_t runStart = SIZE_MAX;
        auto flushStackRun = [&](size_t end) {
            if (runStart == SIZE_MAX || end <= runStart) return;
            const SurfaceEffectStackGpu zero{};
            for (size_t i = runStart; i < end && i < surfaceEffectStackCapacity_; ++i) {
                const SurfaceEffectStackGpu* src =
                    i < newStackCount ? &newStacks[i] : &zero;
                if (stackDst) std::memcpy(stackDst + i, src, sizeof(*src));
            }
            runStart = SIZE_MAX;
        };
        for (size_t i = 0; i < maxStackCount; ++i) {
            bool changed = false;
            if (i < oldStackCount && i < newStackCount) {
                changed = std::memcmp(&newStacks[i], &packedStacks_[i],
                                      sizeof(SurfaceEffectStackGpu)) != 0;
            } else {
                changed = (i < newStackCount) || (i < oldStackCount);
            }
            if (changed && runStart == SIZE_MAX) runStart = i;
            if (!changed) flushStackRun(i);
        }
        flushStackRun(maxStackCount);
        const size_t oldCount = packedLayers_.size();
        const size_t newCount = newLayers.size();
        const size_t maxCount = std::max(oldCount, newCount);
        auto* layerDst = static_cast<SurfaceEffectLayerGpu*>(
            surfaceEffectLayerBuffer.mappedData);
        runStart = SIZE_MAX;
        auto flushLayerRun = [&](size_t end) {
            if (runStart == SIZE_MAX || end <= runStart) return;
            const size_t count = std::min(end, surfaceEffectLayerCapacity_) - runStart;
            if (count > 0 && layerDst) {
                for (size_t i = runStart; i < runStart + count; ++i) {
                    const SurfaceEffectLayerGpu* src =
                        i < newCount ? &newLayers[i] : nullptr;
                    if (src) std::memcpy(layerDst + i, src, sizeof(*src));
                    else { const SurfaceEffectLayerGpu zero{}; std::memcpy(layerDst + i, &zero, sizeof(zero)); }
                }
            }
            runStart = SIZE_MAX;
        };
        for (size_t i = 0; i < maxCount; ++i) {
            bool changed = false;
            if (i < oldCount && i < newCount) {
                changed = std::memcmp(&newLayers[i], &packedLayers_[i],
                                      sizeof(SurfaceEffectLayerGpu)) != 0;
            } else {
                changed = (i < newCount) || (i < oldCount);
            }
            if (changed && runStart == SIZE_MAX) runStart = i;
            if (!changed) flushLayerRun(i);
        }
        flushLayerRun(maxCount);
    }
    packedStacks_ = std::move(newStacks);
    packedLayers_ = std::move(newLayers);
    lastCommittedRevision_ = store.revision;
    lastCommittedHash_ = hash;
    lastRejectedRevision_ = UINT64_MAX;
    lastRejectedHash_ = 0;
    hasRejectedState_ = false;
    ++surfaceEffectRevision_;
    activeMaterialStacks_ = 0;
    activeLayers_ = 0;
    geometryLayers_ = 0;
    for (const auto& s : packedStacks_) {
        if (s.header.y > 0) ++activeMaterialStacks_;
        activeLayers_ += s.header.y;
        geometryLayers_ += s.header.z;
    }
    surfaceEffectError_.clear();
    return true;
}
