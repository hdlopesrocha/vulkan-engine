#include "src/app/controllers/SdfVegetationSceneBuilder.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/io/DocumentJson.hpp"
#include "src/geometry/sdf/types/SdfPitchGrass.hpp"
#include "src/world/scenes/Scene.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/trees/LayerFoliage.hpp"
#include "src/world/trees/TreeHandler.hpp"
#include "src/world/trees/TreeParameters.hpp"
#include "src/world/trees/FoliageShape.hpp"

namespace app {
namespace {

uint32_t hashU32(uint32_t x) {
    x ^= x >> 16u;
    x *= 0x7feb352du;
    x ^= x >> 15u;
    x *= 0x846ca68bu;
    x ^= x >> 16u;
    return x;
}

float hash01(int x, int y, int z, uint32_t salt = 0u) {
    uint32_t h = hashU32(static_cast<uint32_t>(x) * 73856093u ^
                         static_cast<uint32_t>(y) * 19349663u ^
                         static_cast<uint32_t>(z) * 83492791u ^ salt);
    return static_cast<float>(h & 0x00ffffffu) / 16777216.0f;
}

SdfMaterial makeVegetationMaterial(const glm::vec3& color) {
    SdfMaterial m;
    m.mode = SdfMaterialType::Surface;
    m.baseColor = glm::vec4(glm::max(color, glm::vec3(0.0f)), 1.0f);
    m.roughness = 0.85f;
    m.metallic = 0.0f;
    m.opacity = 1.0f;
    m.emission = glm::vec3(0.0f);
    m.emissionIntensity = 0.0f;
    m.density = 0.0f;
    m.absorption = 0.0f;
    m.scattering = 0.0f;
    m.tempScale = 0.0f;
    m.noiseScale = 1.0f;
    m.turbulence = 0.0f;
    m.riseSpeed = 0.0f;
    m.textureLayer = -1.0f;
    return m;
}

SdfDefinition makeGrassDefinition(float patchSize, float heightScale,
                                  float density, float windResponse,
                                  float flowerProb, float smallPlantProb) {
    const float size = std::clamp(patchSize, 0.5f, 12.0f);
    const float extent = size * 0.55f;
    // Repeat cells at roughly a fixed world size so a larger patch footprint
    // adds more plant clumps instead of scaling blades up into giant reeds.
    const float requestedCell = 0.80f;
    const float gridN = std::max(std::ceil(2.0f * extent / requestedCell - 1.0e-4f), 1.0f);
    const float cell = (2.0f * extent) / gridN;
    const float height = cell * 0.70f *
                         std::clamp(heightScale, 0.35f, 1.0f);
    const float wr = std::clamp(windResponse, 0.0f, 1.5f);
    SdfDefinition d;
    d.prim = SdfPrimitiveType::Grass;
    d.op = SdfOpType::Union;
    d.deformFlags = 0u;
    d.smoothK = 0.5f;
    d.params0 = glm::vec4(extent, height, cell,
                          std::clamp(density, 0.0f, 1.0f) * 0.92f);
    d.params1 = glm::vec4(std::min(0.30f * wr, 0.32f), 0.025f * wr,
                          std::clamp(flowerProb, 0.0f, 0.5f),
                          std::clamp(smallPlantProb, 0.0f, 0.5f));
    return d;
}

float leafShapeCodeFor(tree::FoliageShape shape) {
    switch (shape) {
        case tree::FoliageShape::Round:      return 1.0f;  // elliptic
        case tree::FoliageShape::Elliptic:   return 1.0f;
        case tree::FoliageShape::Lanceolate: return 2.0f;
        case tree::FoliageShape::Lobed:      return 5.0f;
        case tree::FoliageShape::Needle:     return 7.0f;
        case tree::FoliageShape::Compound:   return 5.0f;
        case tree::FoliageShape::Serrated:   return 6.0f;
        case tree::FoliageShape::Palmate:    return 10.0f;
        case tree::FoliageShape::Cordate:    return 4.0f;
        case tree::FoliageShape::Paddle:     return 2.0f;
        default:                             return 1.0f;
    }
}

SdfDefinition makeLeafDefinition(float radiusXZ, float halfHeightY,
                                 float cellLocal, float density,
                                 float maxLean, float windGain,
                                 float leafSizeLocal, float shapeId) {
    SdfDefinition d;
    d.prim = SdfPrimitiveType::LeafCluster;
    d.op = SdfOpType::Union;
    d.deformFlags = 0u;
    d.smoothK = 0.5f;
    d.params0 = glm::vec4(std::max(radiusXZ, 0.05f),
                          std::max(halfHeightY, 0.05f),
                          std::max(cellLocal, 0.05f),
                          std::clamp(density, 0.0f, 1.0f));
    d.params1 = glm::vec4(std::max(maxLean, 0.0f), std::max(windGain, 0.0f),
                          std::max(leafSizeLocal, 0.02f), shapeId);
    return d;
}

struct SpatialKey {
    int x = 0;
    int y = 0;
    int z = 0;
    bool operator==(const SpatialKey& other) const {
        return x == other.x && y == other.y && z == other.z;
    }
};

struct SpatialKeyHash {
    size_t operator()(const SpatialKey& k) const noexcept {
        return static_cast<size_t>(hashU32(static_cast<uint32_t>(k.x) * 73856093u ^
                                           static_cast<uint32_t>(k.y) * 19349663u ^
                                           static_cast<uint32_t>(k.z) * 83492791u));
    }
};

SpatialKey keyFor(const glm::vec3& p, float size) {
    const float inv = 1.0f / std::max(size, 0.01f);
    return {static_cast<int>(std::floor(p.x * inv)),
            static_cast<int>(std::floor(p.y * inv)),
            static_cast<int>(std::floor(p.z * inv))};
}

struct PendingInstance {
    SdfInstance inst;
    BoundingBox bounds;
    float containerTargetCell = 4.0f;
};

// Groups pending instances into spatial containers and adds them to `scene`.
// `regionSize` partitions world space; `cell target` controls the grid
// resolution inside each container so the shader's per-cell candidate list
// stays small. Definitions/materials must already be in `scene`.
void packInstancesIntoSpatialScene(sdf_gpu::SdfScene& scene,
                                   std::vector<PendingInstance>& pending,
                                   float regionSize) {
    if (pending.empty()) return;
    struct Region {
        std::vector<size_t> indices;
        glm::vec3 mn{std::numeric_limits<float>::max()};
        glm::vec3 mx{-std::numeric_limits<float>::max()};
        float targetCell = std::numeric_limits<float>::max();
    };
    std::unordered_map<SpatialKey, Region, SpatialKeyHash> regions;
    regions.reserve(pending.size() / 4 + 8);
    for (size_t i = 0; i < pending.size(); ++i) {
        const PendingInstance& p = pending[i];
        const glm::vec3 center = 0.5f * (p.bounds.getMin() + p.bounds.getMax());
        SpatialKey key = keyFor(center, regionSize);
        Region& r = regions[key];
        r.indices.push_back(i);
        r.mn = glm::min(r.mn, p.bounds.getMin());
        r.mx = glm::max(r.mx, p.bounds.getMax());
        r.targetCell = std::min(r.targetCell, p.containerTargetCell);
    }
    // Sort regions for deterministic container ordering across runs.
    std::vector<SpatialKey> keys;
    keys.reserve(regions.size());
    for (const auto& kv : regions) keys.push_back(kv.first);
    std::sort(keys.begin(), keys.end(), [](const SpatialKey& a, const SpatialKey& b) {
        if (a.x != b.x) return a.x < b.x;
        if (a.y != b.y) return a.y < b.y;
        return a.z < b.z;
    });
    for (const SpatialKey& key : keys) {
        Region& r = regions[key];
        const glm::vec3 extent = glm::max(r.mx - r.mn, glm::vec3(0.01f));
        const float target = std::max(r.targetCell, 0.25f);
        glm::uvec3 res(
            static_cast<uint32_t>(std::ceil(extent.x / target)),
            static_cast<uint32_t>(std::ceil(extent.y / target)),
            static_cast<uint32_t>(std::ceil(extent.z / target)));
        res = glm::clamp(res, glm::uvec3(1u), glm::uvec3(20u));
        // Keep per-container cell memory bounded: scale all axes down
        // uniformly if the product exceeds 4096 cells.
        while (res.x * res.y * res.z > 4096u) {
            uint32_t largest = 0u;
            if (res.y > res.x || res.z > res.x) largest = (res.y >= res.z) ? 1u : 2u;
            if (largest == 0u && res.y > res.z) largest = 1u;
            else if (largest == 0u && res.z > res.y) largest = 2u;
            if (res[largest] <= 1u) break;
            res[largest] -= 1u;
        }
        const uint32_t container = scene.addContainer(
            r.mn - glm::vec3(1.0e-3f), r.mx + glm::vec3(1.0e-3f), res);
        for (size_t index : r.indices) {
            pending[index].inst.containerIdx = container;
            scene.addInstance(pending[index].inst);
        }
    }
}

int grassPaletteForMaterial(int material) {
    switch (material) {
        case 3: case 63: case 64: case 65: case 22:
            return 0; // meadow / lush grass
        case 67: case 68: case 69: case 2:
            return 2; // forest floor
        case 1: case 21: case 7: case 17: case 24: case 25: case 74:
            return 3; // dry / sparse rock vegetation
        case 8: case 10:
            return 4; // dune / sand
        default:
            return 1;
    }
}

glm::vec3 paletteColor(int palette) {
    switch (palette) {
        case 0: return glm::vec3(0.18f, 0.34f, 0.09f);
        case 1: return glm::vec3(0.15f, 0.30f, 0.08f);
        case 2: return glm::vec3(0.13f, 0.26f, 0.09f);
        case 3: return glm::vec3(0.32f, 0.31f, 0.12f);
        case 4: return glm::vec3(0.38f, 0.34f, 0.16f);
        default: return glm::vec3(0.18f, 0.34f, 0.09f);
    }
}

} // namespace

sdf_gpu::SdfScene SdfVegetationSceneBuilder::buildGrassScene(
        const std::vector<VegetationBucket>& buckets,
        const SdfVegetationSettings& rawSettings,
        int skipMaterial) {
    sdf_gpu::SdfScene scene;
    if (!rawSettings.enabled || buckets.empty()) return scene;
    SdfVegetationSettings settings = rawSettings;
    settings.patchSize = std::clamp(settings.patchSize, 0.5f, 12.0f);

    struct Accum {
        glm::vec3 posSum{0.0f};
        glm::vec3 normalSum{0.0f};
        size_t count = 0;
        double densitySum = 0.0;
        size_t densityCount = 0;
        std::array<uint32_t, 5> palette{};
    };
    bool hasDensityWeights = false;
    for (const VegetationBucket& bucket : buckets) {
        if (!bucket.data) continue;
        if (!bucket.data->densities.empty() &&
            bucket.data->densities.size() == bucket.data->positions.size()) {
            hasDensityWeights = true;
            break;
        }
    }
    std::unordered_map<SpatialKey, Accum, SpatialKeyHash> groups;
    groups.reserve(4096);
    for (const VegetationBucket& bucket : buckets) {
        if (!bucket.data) continue;
        const auto& data = *bucket.data;
        const size_t n = data.positions.size();
        if (data.normals.size() != n || data.brushes.size() != n) continue;
        const bool weighted =
            hasDensityWeights && data.densities.size() == n;
        for (size_t i = 0; i < n; ++i) {
            if (skipMaterial >= 0 &&
                static_cast<int>(data.brushes[i]) == skipMaterial)
                continue;
            const glm::vec3 p = data.positions[i];
            const glm::vec3 nrm = data.normals[i];
            if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z))
                continue;
            SpatialKey key = keyFor(p, settings.patchSize);
            Accum& acc = groups[key];
            acc.posSum += p;
            acc.normalSum += nrm;
            ++acc.count;
            acc.densitySum += weighted
                ? std::clamp(data.densities[i], 0.0f, 1.0f) : 1.0;
            ++acc.densityCount;
            ++acc.palette[static_cast<size_t>(
                std::clamp(grassPaletteForMaterial(data.brushes[i]), 0, 4))];
        }
    }
    if (groups.empty()) return scene;

    std::vector<SpatialKey> keys;
    keys.reserve(groups.size());
    for (const auto& kv : groups) keys.push_back(kv.first);
    std::sort(keys.begin(), keys.end(), [](const SpatialKey& a, const SpatialKey& b) {
        if (a.x != b.x) return a.x < b.x;
        if (a.y != b.y) return a.y < b.y;
        return a.z < b.z;
    });
    const size_t maxPatches = settings.maxPatches > 0
        ? static_cast<size_t>(settings.maxPatches) : keys.size();
    if (keys.size() > maxPatches) {
        std::vector<SpatialKey> sampled;
        sampled.reserve(maxPatches);
        for (size_t i = 0; i < maxPatches; ++i) {
            const size_t index = (i * keys.size()) / maxPatches;
            sampled.push_back(keys[index]);
        }
        keys.swap(sampled);
    }

    // Without density weights the historical single definition is retained
    // bit-for-bit. With environmental weights, four continuous density tiers
    // let patch instances thin out smoothly using the existing SDF repetition
    // density parameter without any new shader or instance stride.
    std::array<uint32_t, 4> densityTierDefinitions{};
    uint32_t defaultDefinition = 0u;
    if (hasDensityWeights) {
        for (int tier = 1; tier <= 4; ++tier) {
            const float factor = static_cast<float>(tier) * 0.25f;
            const SdfDefinition def = makeGrassDefinition(
                settings.patchSize, settings.heightScale,
                settings.density * factor, settings.windResponse,
                settings.flowerProbability, settings.smallPlantProbability);
            densityTierDefinitions[static_cast<size_t>(tier - 1)] =
                scene.addDefinition(def);
        }
    } else {
        const SdfDefinition def = makeGrassDefinition(
            settings.patchSize, settings.heightScale, settings.density,
            settings.windResponse, settings.flowerProbability,
            settings.smallPlantProbability);
        defaultDefinition = scene.addDefinition(def);
    }
    std::array<uint32_t, 5> materialIndices{};
    for (int pal = 0; pal < 5; ++pal)
        materialIndices[static_cast<size_t>(pal)] =
            scene.addMaterial(makeVegetationMaterial(paletteColor(pal)));

    std::vector<PendingInstance> pending;
    pending.reserve(keys.size());
    const float patchSize = settings.patchSize;
    const float regionSize = std::clamp(patchSize * 20.0f, 24.0f, 128.0f);
    const float targetCell = std::max(patchSize * 1.4f, 1.5f);
    for (const SpatialKey& key : keys) {
        const Accum& acc = groups[key];
        if (acc.count == 0) continue;
        uint32_t definitionIndex = defaultDefinition;
        if (hasDensityWeights) {
            const float meanDensity = acc.densityCount > 0
                ? static_cast<float>(acc.densitySum /
                                     static_cast<double>(acc.densityCount))
                : 0.0f;
            if (meanDensity <= 0.02f) continue;
            const int tier = std::clamp(
                static_cast<int>(std::ceil(meanDensity * 4.0f)), 1, 4);
            definitionIndex =
                densityTierDefinitions[static_cast<size_t>(tier - 1)];
        }
        glm::vec3 pos = acc.posSum / static_cast<float>(acc.count);
        glm::vec3 normal = acc.normalSum;
        const float n2 = glm::dot(normal, normal);
        if (n2 > 1.0e-8f) normal /= std::sqrt(n2);
        else normal = glm::vec3(0.0f, 1.0f, 0.0f);
        if (normal.y < 0.25f) continue;
        pos -= normal * 0.02f;
        int palette = 0;
        uint32_t best = 0;
        for (int i = 0; i < 5; ++i) {
            if (acc.palette[static_cast<size_t>(i)] > best) {
                best = acc.palette[static_cast<size_t>(i)];
                palette = i;
            }
        }
        SdfInstance inst;
        inst.position = pos;
        inst.scale = 1.0f;
        inst.rotation = sdf_gpu::SdfScene::eulerAlignYToNormal(normal);
        inst.heightScale = 1.0f;
        inst.radiusScale = 1.0f;
        inst.intensity = 1.0f;
        inst.seed = hash01(key.x, key.y, key.z, 0x9e3779b9u) * 1000.0f;
        inst.defIdx = definitionIndex;
        inst.matIdx = materialIndices[static_cast<size_t>(palette)];
        PendingInstance pi;
        pi.inst = inst;
        pi.bounds = scene.computeInstanceBounds(inst);
        pi.containerTargetCell = targetCell;
        pending.push_back(pi);
    }
    packInstancesIntoSpatialScene(scene, pending, regionSize);
    return scene;
}

sdf_gpu::SdfScene SdfVegetationSceneBuilder::buildLeafScene(
        const Scene* scenePtr,
        const SceneDocument* document,
        const SdfVegetationSettings& rawSettings) {
    sdf_gpu::SdfScene scene;
    if (!rawSettings.sdfLeaves) return scene;
    SdfVegetationSettings settings = rawSettings;
    const float wr = std::clamp(settings.leafWindResponse, 0.0f, 1.5f);

    std::vector<PendingInstance> pending;
    // One shared definition/material per forest layer tree model.
    struct LayerCacheEntry {
        uint32_t defIdx = 0u;
        uint32_t matIdx = 0u;
    };

    auto addLeafModel = [&](float radiusXZ, float halfHeightY, float cellLocal,
                            float density, float shapeId, const glm::vec3& baseColor,
                            const glm::vec3& worldPos, float worldScale,
                            float seed) -> PendingInstance {
        SdfDefinition def = makeLeafDefinition(
            radiusXZ, halfHeightY, cellLocal, density,
            std::min(0.065f * wr, 0.10f), 0.006f * wr,
            std::clamp(cellLocal * 0.30f, 0.02f, 0.45f), shapeId);
        const uint32_t defIdx = scene.addDefinition(def);
        const uint32_t matIdx = scene.addMaterial(
            makeVegetationMaterial(baseColor));
        SdfInstance inst;
        inst.position = worldPos;
        inst.scale = std::max(worldScale, 0.01f);
        inst.rotation = glm::vec3(0.0f);
        inst.heightScale = 1.0f;
        inst.radiusScale = 1.0f;
        inst.intensity = 1.0f;
        inst.seed = seed;
        inst.defIdx = defIdx;
        inst.matIdx = matIdx;
        PendingInstance pi;
        pi.inst = inst;
        pi.bounds = scene.computeInstanceBounds(inst);
        const float worldRadius = std::max(radiusXZ, halfHeightY) * inst.scale;
        pi.containerTargetCell = std::clamp(worldRadius * 0.85f, 1.2f, 8.0f);
        return pi;
    };

    if (scenePtr != nullptr) {
        for (size_t li = 0; li < scenePtr->layerCount(); ++li) {
            const Layer* layer = scenePtr->layerAt(li);
            if (!layer) continue;
            const std::shared_ptr<const LayerFoliage> asset = layer->foliage();
            if (!asset || !asset->tree || asset->transforms.empty()) continue;
            const tree::TreeHandler& handler = *asset->tree;
            const tree::TreeParameters& params = handler.params;
            if (!params.foliage.enabled) continue;
            const std::vector<tree::FoliageCluster>& clusters =
                handler.generator.foliage;
            if (clusters.empty()) continue;

            // Average cluster proportions in generator-normalized space give
            // the shared leaf-cluster definition for this tree model.
            double planeSum = 0.0;
            double thickSum = 0.0;
            for (const tree::FoliageCluster& c : clusters) {
                planeSum += 0.5 * (std::abs(c.halfX) + std::abs(c.halfY));
                thickSum += std::abs(c.halfZ);
            }
            const float countF = static_cast<float>(std::max<size_t>(clusters.size(), 1));
            const float avgPlaneNorm = std::max(
                static_cast<float>(planeSum) / countF, 1.0e-4f);
            const float avgThickNorm = static_cast<float>(thickSum) / countF;
            const float ratioY = std::clamp(
                avgThickNorm / avgPlaneNorm, 0.24f, 0.85f);

            float scaleSum = 0.0f;
            for (const Transformation& model : asset->transforms) {
                scaleSum += (std::abs(model.scale.x) + std::abs(model.scale.y) +
                             std::abs(model.scale.z)) / 3.0f;
            }
            const float avgScale = std::max(
                scaleSum / static_cast<float>(std::max<size_t>(asset->transforms.size(), 1)),
                0.01f);
            const float avgPlaneWorld = std::max(avgPlaneNorm * avgScale, 0.05f);
            // Keep leaf cells near a constant world size (~0.62 m cells,
            // ~0.37 m leaves) across young/mature/old trees.
            const float cellLocal = std::clamp(0.62f / avgPlaneWorld, 0.03f, 2.0f);
            const float density = std::clamp(
                settings.leafDensity * (0.85f + 0.15f * params.foliage.density),
                0.0f, 1.0f);
            glm::vec3 baseColor = glm::mix(params.foliage.primaryColor,
                                           params.foliage.secondaryColor, 0.42f);
            baseColor = glm::max(baseColor * asset->tint, glm::vec3(0.0f));

            LayerCacheEntry entry;
            // Encode species leaf shape in params1.w (100 * shape + crown).
            // Legacy calls with shape 0 keep the ellipsoid leaf fallback.
            const float encodedLeafShape =
                100.0f * leafShapeCodeFor(params.foliage.shape);
            entry.defIdx = scene.addDefinition(makeLeafDefinition(
                1.0f, ratioY, cellLocal, density,
                std::min(0.060f * wr, 0.09f), 0.005f * wr,
                std::clamp(cellLocal * 0.30f, 0.012f, 0.45f),
                encodedLeafShape));
            entry.matIdx = scene.addMaterial(
                makeVegetationMaterial(baseColor));

            const uint64_t layerHash =
                static_cast<uint64_t>(asset->seedBase) * 1099511628211ull ^
                static_cast<uint64_t>(li + 1u) * 0x9e3779b97f4a7c15ull;
            for (const Transformation& model : asset->transforms) {
                size_t clusterIndex = 0;
                for (const tree::FoliageCluster& c : clusters) {
                    ++clusterIndex;
                    const glm::vec3 center =
                        model.translate +
                        model.quaternion * (model.scale * c.center);
                    glm::vec3 worldNormal =
                        model.quaternion * (model.scale * c.axisZ);
                    const float normalLen = glm::length(worldNormal);
                    if (!(normalLen > 1.0e-6f)) worldNormal = glm::vec3(0.0f, 1.0f, 0.0f);
                    else worldNormal /= normalLen;
                    const float extX = glm::length(
                        model.quaternion * (model.scale * c.axisX)) *
                        std::abs(c.halfX);
                    const float extY = glm::length(
                        model.quaternion * (model.scale * c.axisY)) *
                        std::abs(c.halfY);
                    const float extZ = normalLen * std::abs(c.halfZ);
                    // Slight expansion matches the card footprint (cards
                    // protrude past the cluster ellipsoid core).
                    const float planeRadius = std::max(
                        0.5f * (extX + extY) * 1.15f, 0.12f);
                    const float halfHeight = std::max(extZ * 1.25f, 0.08f);
                    const float heightScale = std::clamp(
                        halfHeight / (ratioY * planeRadius), 0.45f, 2.4f);

                    SdfInstance inst;
                    inst.position = center;
                    inst.scale = planeRadius;
                    inst.rotation = sdf_gpu::SdfScene::eulerAlignYToNormal(worldNormal);
                    inst.heightScale = heightScale;
                    inst.radiusScale = 1.0f;
                    inst.intensity = 1.0f;
                    inst.seed = hash01(
                        static_cast<int>(std::lround(center.x * 17.0f)),
                        static_cast<int>(std::lround(center.y * 17.0f)),
                        static_cast<int>(std::lround(center.z * 17.0f)),
                        static_cast<uint32_t>(layerHash) ^
                            static_cast<uint32_t>(clusterIndex * 2654435761u)) * 1000.0f;
                    inst.defIdx = entry.defIdx;
                    inst.matIdx = entry.matIdx;
                    PendingInstance pi;
                    pi.inst = inst;
                    pi.bounds = scene.computeInstanceBounds(inst);
                    pi.containerTargetCell = std::clamp(
                        planeRadius * 0.85f, 0.9f, 3.0f);
                    pending.push_back(pi);
                }
            }
        }
    }

    // Scene-authored canopy volumes (e.g. the brick-text diorama trees). Each
    // entry: { center, radii, shape?, density?, color? }.
    if (document != nullptr) {
        const geojson::Value* canopies =
            documentJsonMember(document->sceneConfiguration, "leafCanopies");
        if (canopies && canopies->isArray()) {
            size_t index = 0;
            for (const geojson::Value& entry : canopies->array) {
                ++index;
                if (!entry.isObject()) continue;
                glm::vec3 center(0.0f), radii(3.0f, 2.5f, 3.0f);
                glm::vec3 color(0.22f, 0.44f, 0.14f);
                if (!documentJsonReadVec3(documentJsonMember(entry, "center"), center))
                    continue;
                if (!documentJsonReadVec3(documentJsonMember(entry, "radii"), radii))
                    radii = glm::vec3(3.0f, 2.5f, 3.0f);
                radii = glm::max(glm::abs(radii), glm::vec3(0.1f));
                documentJsonReadVec3(documentJsonMember(entry, "color"), color);
                std::string shapeName = "ellipsoid";
                documentJsonReadString(entry, "shape", shapeName);
                double densityValue = settings.leafDensity;
                documentJsonReadNumber(entry, "density", densityValue);
                const float radiusXZ = 0.5f * (radii.x + radii.z);
                const float halfHeightY = radii.y;
                const float cellLocal = std::clamp(
                    std::max(radiusXZ, halfHeightY) * 0.14f, 0.22f, 0.8f);
                const float density = std::clamp(static_cast<float>(densityValue),
                                                 0.0f, 1.0f);
                const float shapeId = (shapeName == "cone" ||
                                       shapeName == "conical") ? 1.0f : 0.0f;
                PendingInstance pi = addLeafModel(
                    radiusXZ, halfHeightY, cellLocal, density, shapeId,
                    color, center, 1.0f,
                    hash01(static_cast<int>(std::lround(center.x * 10.0f)),
                           static_cast<int>(std::lround(center.y * 10.0f)),
                           static_cast<int>(std::lround(center.z * 10.0f)),
                           0x1234567u + static_cast<uint32_t>(index)) * 1000.0f);
                pending.push_back(pi);
            }
        }
    }

    packInstancesIntoSpatialScene(scene, pending, 64.0f);
    return scene;
}

sdf_gpu::SdfScene SdfVegetationSceneBuilder::buildScene(
        const std::vector<VegetationBucket>* buckets,
        const Scene* scene,
        const SceneDocument* document,
        const SdfVegetationSettings& settings) {
    sdf_gpu::SdfScene grass = buckets && settings.enabled
        ? buildGrassScene(*buckets, settings)
        : sdf_gpu::SdfScene{};
    sdf_gpu::SdfScene leaves = settings.sdfLeaves
        ? buildLeafScene(scene, document, settings)
        : sdf_gpu::SdfScene{};
    if (grass.containers().empty()) return leaves;
    if (leaves.containers().empty()) return grass;
    return sdf_gpu::SdfScene::merge(grass, leaves);
}

sdf_gpu::SdfScene SdfVegetationSceneBuilder::buildFootballPitchScene(
        const SceneDocument* document) {
    if (document == nullptr) return sdf_gpu::SdfScene{};
    const SdfPitchGrassConfig config =
        SdfPitchGrass::configFromConfiguration(document->sceneConfiguration);
    return SdfPitchGrass::buildScene(config, config.surfaceY);
}

sdf_gpu::SdfScene SdfVegetationSceneBuilder::buildFootballPitchScene(
        const SdfPitchGrassConfig& config, float surfaceY) {
    return SdfPitchGrass::buildScene(config, surfaceY);
}

} // namespace app
