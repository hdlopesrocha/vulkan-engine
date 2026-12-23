#include "src/world/scenes/components/DesertBiome.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <stb/stb_perlin.h>

#include "src/core/math/HeightFieldColumn.hpp"
#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/HeightMap.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/world/plants/Fibonacci.hpp"
#include "src/world/plants/PlantGenerator.hpp"
#include "src/world/plants/PlantInfo.hpp"
#include "src/world/trees/TreeHandler.hpp"
#include "src/world/trees/foliage/FoliageSystem.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/sdf/effects/RockChopDistanceEffect.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/sdf/operations/IntersectedDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/HeightMapDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/SphereDistanceFunction.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/world/layers/LayerImpostor.hpp"
#include "src/world/trees/TreeImpostor.hpp"
#include "src/world/scenes/BiomeTreeModel.hpp"
#include "src/world/scenes/PlantCache.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/core/io/DocumentJson.hpp"

namespace {

constexpr float kTwoPi = 6.28318530717958647692f;
// Dune field: low-frequency dunes with a finer ridge detail. The central
// showcase basin (radius ~200 m) blends to a gentler flat so the default
// camera framing shows all plant families clearly.
struct DesertDuneParams {
    float broadScale = 330.0f;
    float detailScale = 95.0f;
    float base = 34.0f;
    float broadAmplitude = 24.0f;
    float detailAmplitude = 4.5f;
    float basinRadiusMin = 130.0f;
    float basinRadiusMax = 330.0f;
    float basinBase = 28.0f;
};

class DesertDuneSurface : public HeightFunction {
public:
    explicit DesertDuneSurface(DesertDuneParams params) : p_(params) {}
    float getHeightAt(float x, float z) const override {
        const float broad = stb_perlin_noise3(x / p_.broadScale, 0.0f,
                                              z / p_.broadScale, 0, 0, 0);
        const float detail = stb_perlin_noise3(x / p_.detailScale, 7.3f,
                                               z / p_.detailScale, 0, 0, 0);
        const float dunes = p_.base + p_.broadAmplitude * broad +
                            p_.detailAmplitude * detail * detail;
        const float radius = std::sqrt(x * x + z * z);
        const float flat =
            1.0f - glm::smoothstep(p_.basinRadiusMin, p_.basinRadiusMax, radius);
        const float basin = p_.basinBase + 3.0f * broad;
        return glm::mix(dunes, basin, flat);
    }
private:
    DesertDuneParams p_;
};

struct DesertRock {
    glm::vec2 center{0.0f};
    float radius = 30.0f;
    float top = 0.0f;
};

float hash01(uint32_t value) {
    value ^= value >> 16u;
    value *= 0x7feb352du;
    value ^= value >> 15u;
    value *= 0x846ca68bu;
    value ^= value >> 16u;
    return static_cast<float>(value & 0xffffffu) / 16777215.0f;
}

// Rebase an octree root to the desert map cube so every raymarch root covers
// the map and the framing camera before its first stamp.
void rebaseRoot(Octree& tree, float rootSize, float rootMinY) {
    tree.setMin(glm::vec3(-0.5f * rootSize, rootMinY, -0.5f * rootSize));
    tree.setLength(rootSize);
    tree.reset();
}

} // namespace

DesertBiome::DesertBiome(foliage::FoliageSettings foliageSettings,
                           std::shared_ptr<PlantCache> plantCache)
    : foliageSettings_(std::move(foliageSettings)),
      plantCache_(std::move(plantCache)) {
    plantLayerIndices_.fill(static_cast<size_t>(-1));
}

void DesertBiome::setSceneLayers(const std::vector<SceneLayerInfo>& layers) {
    plantLayerIndices_.fill(static_cast<size_t>(-1));
    for (size_t i = 0; i < layers.size(); ++i) {
        for (size_t family = 0; family < plantbiome::kPlantFamilyCount;
             ++family) {
            for (size_t generation = 0;
                 generation < plantbiome::kPlantGenerations; ++generation) {
                const char* name = plantbiome::layerName(
                    static_cast<plantbiome::PlantFamily>(family), generation);
                if (layers[i].name == name) {
                    plantLayerIndices_[family * plantbiome::kPlantGenerations +
                                       generation] = i;
                }
            }
        }
    }
}

void DesertBiome::loadScene(
    std::vector<Octree*>& octrees,
    std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
    std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) {
    if (octrees.empty() || !octrees[0]) return;
    Octree& opaqueLayer = *octrees[0];
    Octree::OctreeNodeDataHandler opaqueUpdate =
        updateHandlers.empty() ? Octree::OctreeNodeDataHandler{}
                               : updateHandlers[0];
    Octree::OctreeNodeDataHandler opaqueDelete =
        deleteHandlers.empty() ? Octree::OctreeNodeDataHandler{}
                               : deleteHandlers[0];

    const SceneDocument* document = sceneDocument();
    if (!document) {
        std::cerr << "DesertBiome: no .vkscene document" << std::endl;
        return;
    }
    const geojson::Value& cfg = document->sceneConfiguration;
    double number = 0.0;
    float halfExtent = 0.0f, minY = 0.0f, maxY = 0.0f, tileSize = 0.0f;
    float rootSize = 0.0f, rootMinY = 0.0f;
    if (documentJsonReadNumber(cfg, "halfExtent", number)) halfExtent = static_cast<float>(number);
    if (documentJsonReadNumber(cfg, "minY", number)) minY = static_cast<float>(number);
    if (documentJsonReadNumber(cfg, "maxY", number)) maxY = static_cast<float>(number);
    if (documentJsonReadNumber(cfg, "tileSize", number)) tileSize = static_cast<float>(number);
    if (documentJsonReadNumber(cfg, "rootSize", number)) rootSize = static_cast<float>(number);
    if (documentJsonReadNumber(cfg, "rootMinY", number)) rootMinY = static_cast<float>(number);
    if (halfExtent <= 0.0f || tileSize <= 0.0f || rootSize <= 0.0f) {
        std::cerr << "DesertBiome: incomplete scene configuration" << std::endl;
        return;
    }
    DesertDuneParams dune;
    if (const geojson::Value* dn = document->configMember("dune");
        dn && dn->isObject()) {
        if (documentJsonReadNumber(*dn, "broadScale", number)) dune.broadScale = static_cast<float>(number);
        if (documentJsonReadNumber(*dn, "detailScale", number)) dune.detailScale = static_cast<float>(number);
        if (documentJsonReadNumber(*dn, "base", number)) dune.base = static_cast<float>(number);
        if (documentJsonReadNumber(*dn, "broadAmplitude", number)) dune.broadAmplitude = static_cast<float>(number);
        if (documentJsonReadNumber(*dn, "detailAmplitude", number)) dune.detailAmplitude = static_cast<float>(number);
        if (documentJsonReadNumber(*dn, "basinRadiusMin", number)) dune.basinRadiusMin = static_cast<float>(number);
        if (documentJsonReadNumber(*dn, "basinRadiusMax", number)) dune.basinRadiusMax = static_cast<float>(number);
        if (documentJsonReadNumber(*dn, "basinBase", number)) dune.basinBase = static_cast<float>(number);
    }
    const BoundingBox mapBox(
        glm::vec3(-halfExtent, minY, -halfExtent),
        glm::vec3(halfExtent, maxY, halfExtent));
    const Simplifier simplifier(0.05f);
    const DesertDuneSurface surface(dune);
    const HeightMap heightMap(surface, mapBox, tileSize);

    // ── Terrain: dune heightfield clipped to the map box ──────────────────
    {
        const auto start = std::chrono::steady_clock::now();
        rebaseRoot(opaqueLayer, rootSize, rootMinY);
        HeightMapDistanceFunction heightField(
            const_cast<HeightMap*>(&heightMap));
        const Transformation mapModel(mapBox.getLength() * 0.5f,
                                      mapBox.getCenter(), 0.0f, 0.0f, 0.0f);
        BoxDistanceFunction mapClip(mapModel, tileSize);
        IntersectedDistanceFunction terrain(heightField, mapClip);
        // Real-world texture scale: one triplanar texture cycle per metre.
        opaqueLayer.apply(AddSignedDistanceOperation(), terrain, SimpleBrush(8),
                          TriplanarMappingPainter(glm::vec2(1.0f)),
                          tileSize, simplifier, opaqueUpdate, opaqueDelete);
        std::cout << "\tDesert.loadScene: dune terrain stamped in "
                  << std::chrono::duration<double>(
                         std::chrono::steady_clock::now() - start)
                         .count()
                  << " s" << std::endl;
    }

    // Complete rock/plant recipe comes from the `.vkscene` document.
    int rockCount = 9;
    float rockRadiusFactor = 0.78f, rockRadiusMin = 26.0f, rockRadiusRange = 30.0f;
    int rockMaterial = 15;
    int authoredPlantsPerLayer = 10;
    bool plantsEnabled = true;
    float plantShowcaseX = 0.0f, plantShowcaseZ = -260.0f;
    float plantMinSpacing = 13.0f;
    size_t plantCandidateCount = 1400;
    float plantImpostorDistance = 65.0f;
    if (const geojson::Value* rocksConfig = document->configMember("rocks");
        rocksConfig && rocksConfig->isObject()) {
        if (documentJsonReadNumber(*rocksConfig, "count", number))
            rockCount = std::clamp(static_cast<int>(std::llround(number)), 0, 64);
        if (documentJsonReadNumber(*rocksConfig, "fibonacciRadiusFactor", number)) rockRadiusFactor = static_cast<float>(number);
        if (documentJsonReadNumber(*rocksConfig, "radiusMin", number)) rockRadiusMin = static_cast<float>(number);
        if (documentJsonReadNumber(*rocksConfig, "radiusRange", number)) rockRadiusRange = static_cast<float>(number);
        if (documentJsonReadNumber(*rocksConfig, "material", number)) rockMaterial = static_cast<int>(std::llround(number));
    }
    if (const geojson::Value* plantsConfig = document->configMember("plants");
        plantsConfig && plantsConfig->isObject()) {
        bool enabled = true;
        if (documentJsonReadBool(*plantsConfig, "enabled", enabled))
            plantsEnabled = enabled;
        if (documentJsonReadNumber(*plantsConfig, "perLayer", number))
            authoredPlantsPerLayer = std::clamp(static_cast<int>(std::llround(number)), 0, 64);
        if (documentJsonReadNumber(*plantsConfig, "minSpacing", number)) plantMinSpacing = static_cast<float>(number);
        if (documentJsonReadNumber(*plantsConfig, "candidateCount", number))
            plantCandidateCount = static_cast<size_t>(std::max(0.0, number));
        if (documentJsonReadNumber(*plantsConfig, "impostorDistance", number)) plantImpostorDistance = static_cast<float>(number);
        if (const geojson::Value* sc = documentJsonMember(*plantsConfig, "showcaseCenter");
            sc && sc->isArray() && sc->array.size() >= 2) {
            plantShowcaseX = static_cast<float>(sc->array[0].number);
            plantShowcaseZ = static_cast<float>(sc->array[1].number);
        }
    }

    // ── Rock outcrops: deterministic golden-angle scatter, canyon rock ────
    std::vector<DesertRock> rocks;
    {
        const auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < rockCount; ++i) {
            const glm::vec2 p = plantbiome::fibonacciDisc(
                static_cast<size_t>(i), static_cast<size_t>(rockCount));
            const glm::vec2 center = p * (halfExtent * rockRadiusFactor);
            const HeightFieldColumn column = heightMap.sampleColumn(center.x, center.y);
            const float jitter = hash01(0x51ed270bu + static_cast<uint32_t>(i) * 977u);
            const float radius = rockRadiusMin + rockRadiusRange * jitter;
            const glm::vec3 rockCenter(center.x, column.height + radius * 0.12f,
                                       center.y);
            const Transformation rockModel(
                glm::vec3(radius, radius * (0.70f + 0.35f * jitter),
                          radius * (0.80f + 0.25f * jitter)),
                rockCenter, 20.0f * static_cast<float>(i), 0.0f,
                25.0f * static_cast<float>(i % 5));
            SphereDistanceFunction base(rockModel, tileSize);
            RockChopDistanceEffect rock(base, radius * 0.14f,
                                        1.0f / (tileSize * 2.5f),
                                        tileSize * 0.3f, 12, 0.20f,
                                        rockModel, tileSize);
            opaqueLayer.apply(AddSignedDistanceOperation(), rock,
                              SimpleBrush(rockMaterial),
                              TriplanarMappingPainter(glm::vec2(1.0f)),
                              tileSize, simplifier, opaqueUpdate, opaqueDelete);
            DesertRock info;
            info.center = center;
            info.radius = radius * 1.25f;
            info.top = rockCenter.y + radius;
            rocks.push_back(info);
        }
        std::cout << "\tDesert.loadScene: " << rocks.size()
                  << " rock outcrops stamped in "
                  << std::chrono::duration<double>(
                         std::chrono::steady_clock::now() - start)
                         .count()
                  << " s" << std::endl;
    }

    // ── Desert plants: four Fibonacci families x two generations ──────────
    if (!plantsEnabled) {
        std::cout << "\tDesert.loadScene: plants disabled in scene document"
                  << std::endl;
        return;
    }
    if (std::getenv("VULKAN_NO_PLANTS") != nullptr) {
        std::cout << "\tDesert.loadScene: plants disabled (VULKAN_NO_PLANTS)"
                  << std::endl;
        return;
    }
    int plantsPerLayer = authoredPlantsPerLayer;
    if (const char* env = std::getenv("VULKAN_PLANTS_PER_LAYER")) {
        plantsPerLayer = std::clamp(std::atoi(env), 0, 64);
    }
    if (plantsPerLayer <= 0) return;

    std::shared_ptr<PlantCache> cache = plantCache_;
    if (!cache) cache = std::make_shared<PlantCache>();
    const std::shared_ptr<const PlantCache::ModelSet> models =
        cache->getOrBuild("PlantCache");
    if (!models) {
        std::cerr << "\tDesert.loadScene: plant model cache failed; "
                     "skipping plants"
                  << std::endl;
        return;
    }

    const auto plantsStart = std::chrono::steady_clock::now();
    size_t totalInstances = 0;
    std::vector<glm::vec2> occupied;
    occupied.reserve(kPlantLayerCount * static_cast<size_t>(plantsPerLayer));
    const float kMinSpacing = plantMinSpacing;
    const size_t kCandidateCount = plantCandidateCount;

    for (size_t family = 0; family < plantbiome::kPlantFamilyCount; ++family) {
        for (size_t generation = 0;
             generation < plantbiome::kPlantGenerations; ++generation) {
            const size_t slot =
                family * plantbiome::kPlantGenerations + generation;
            const auto familyId =
                static_cast<plantbiome::PlantFamily>(family);
            const plantbiome::PlantInfo info =
                plantbiome::plantInfo(familyId, generation);
            const sceneforest::BiomeTreeModel& model = (*models)[slot];
            const size_t layerIndex = plantLayerIndices_[slot];
            if (layerIndex == static_cast<size_t>(-1) ||
                layerIndex >= octrees.size() || !octrees[layerIndex] ||
                !model.tree || !model.atlas) {
                std::cerr << "\tDesert.loadScene: missing layer or model for "
                          << plantbiome::layerName(familyId, generation)
                          << std::endl;
                continue;
            }
            Octree& layer = *octrees[layerIndex];
            Octree::OctreeNodeDataHandler remove =
                layerIndex < deleteHandlers.size() && deleteHandlers[layerIndex]
                    ? deleteHandlers[layerIndex]
                    : opaqueDelete;
            rebaseRoot(layer, rootSize, rootMinY);
            Octree::OctreeNodeDataHandler noop =
                [](const OctreeNodeData&) {};

            // Spots: one deterministic showcase cluster near the origin (all
            // eight layers in a golden-angle ring in front of the camera), then
            // Fibonacci-disc scatter over the map filtered by slope, rock
            // exclusion and minimum spacing.
            std::vector<treeimpostor::Spot> spots;
            spots.reserve(static_cast<size_t>(plantsPerLayer));
            auto tryPlace = [&](const glm::vec2& xz, float scaleBias,
                                uint32_t salt) -> bool {
                if (glm::length(xz) > halfExtent * 0.90f) return false;
                for (const DesertRock& rock : rocks) {
                    const glm::vec2 d = xz - rock.center;
                    if (glm::dot(d, d) < rock.radius * rock.radius) return false;
                }
                for (const glm::vec2& used : occupied) {
                    const glm::vec2 d = xz - used;
                    if (glm::dot(d, d) < kMinSpacing * kMinSpacing) return false;
                }
                const HeightFieldColumn column =
                    heightMap.sampleColumn(xz.x, xz.y);
                if (column.normal.y < 0.86f) return false;
                if (column.height < minY + 4.0f ||
                    column.height > maxY - 24.0f) {
                    return false;
                }
                treeimpostor::Spot spot;
                spot.position = glm::vec3(xz.x, column.height, xz.y);
                spot.normal = column.normal;
                spot.yaw = hash01(salt * 747796405u + 17u) * kTwoPi;
                spot.scale = scaleBias *
                    (0.85f + 0.30f * hash01(salt * 2891336453u + 5u));
                spot.material = info.materialIndex;
                spot.generation = static_cast<int>(generation);
                spots.push_back(spot);
                occupied.push_back(xz);
                return true;
            };

            // Two showcase rings in the framing view ahead of the camera:
            // golden-angle azimuths, alternating near/far radii so every
            // family and generation is in view. Centred south of the world
            // origin so the editor's default brush preview (a box over the
            // origin) never intrudes on the desert view.
            {
                const float angle0 = plantbiome::phyllotaxisAngle(slot);
                const float angle1 =
                    plantbiome::phyllotaxisAngle(slot + kPlantLayerCount);
                const float radius0 = 22.0f + static_cast<float>(slot) * 1.6f;
                const float radius1 = 38.0f + (slot % 2 == 0 ? 0.0f : 12.0f) +
                                      static_cast<float>(slot) * 1.2f;
                tryPlace(glm::vec2(plantShowcaseX + std::cos(angle0) * radius0,
                                   plantShowcaseZ + std::sin(angle0) * radius0),
                         1.05f, static_cast<uint32_t>(slot * 31 + 1));
                if (spots.size() < static_cast<size_t>(plantsPerLayer)) {
                    tryPlace(glm::vec2(plantShowcaseX + std::cos(angle1) * radius1,
                                       plantShowcaseZ + std::sin(angle1) * radius1),
                             0.85f, static_cast<uint32_t>(slot * 31 + 17));
                }
            }
            for (size_t candidate = 0;
                 spots.size() < static_cast<size_t>(plantsPerLayer) &&
                 candidate < kCandidateCount;
                 ++candidate) {
                // Offset each layer's Fibonacci ring so generations of the
                // same family intermix instead of stacking on the same cells.
                const size_t index = candidate + slot * 173u;
                const glm::vec2 p = plantbiome::fibonacciDisc(
                    index % kCandidateCount, kCandidateCount);
                const glm::vec2 xz = p * (halfExtent * 0.72f);
                tryPlace(xz, 0.85f + 0.30f * hash01(
                    static_cast<uint32_t>(candidate + 1u + slot * 97u)),
                    static_cast<uint32_t>(candidate * 13u + slot * 101u + 3u));
            }

            if (spots.empty()) {
                std::cout << "\t[DesertPlants] "
                          << plantbiome::layerName(familyId, generation)
                          << ": 0 instances" << std::endl;
                continue;
            }

            auto impostor = std::make_shared<LayerImpostor>();
            impostor->atlasData = model.atlas;
            impostor->revision = model.atlas->revision;
            impostor->instances = treeimpostor::makeInstances(
                *model.atlas, spots, model.worldHeight);
            impostor->impostorDistance = plantImpostorDistance;

            auto foliageAsset = std::make_shared<LayerFoliage>();
            foliageAsset->tree = model.tree;
            foliageAsset->family = info.cardFamily;
            foliageAsset->tint = info.foliageTint;
            foliageAsset->seedBase = model.seedBase;
            foliageAsset->settingsHash =
                foliage::hashSettings(foliageSettings_);
            foliageAsset->revision =
                model.atlas->revision ^ (generation + 1u);
            foliageAsset->cards = foliage::FoliageSystem::buildTemplate(
                *model.tree, info.cardFamily, foliageSettings_,
                model.seedBase, -1, info.foliageTint);
            foliageAsset->transforms.reserve(spots.size());

            const size_t instanceCount =
                std::min(impostor->instances.size(), spots.size());
            for (size_t i = 0; i < instanceCount; ++i) {
                const LayerImpostorInstance& inst = impostor->instances[i];
                const Transformation modelTransform(
                    glm::vec3(inst.scale), inst.position,
                    glm::degrees(inst.yaw), 0.0f, 0.0f);
                model.tree->applyToOctree(
                    layer, noop, remove, modelTransform, info.materialIndex,
                    simplifier, glm::vec2(1.0f));
                foliageAsset->transforms.push_back(modelTransform);
            }
            impostors_[slot] = std::move(impostor);
            foliage_[slot] = std::move(foliageAsset);
            totalInstances += instanceCount;
            std::cout << "\t[DesertPlants] "
                      << plantbiome::layerName(familyId, generation) << ": "
                      << instanceCount << " instances, "
                      << model.tree->stats.nodes << " nodes, "
                      << model.tree->stats.segments << " capsules, "
                      << model.tree->stats.foliageClusters
                      << " clusters, " << info.patternName << ", height "
                      << model.worldHeight << " m" << std::endl;
        }
    }
    std::cout << "[DesertPlants] " << totalInstances
              << " instances across " << plantbiome::kPlantFamilyCount
              << " families x " << plantbiome::kPlantGenerations
              << " generations in "
              << std::chrono::duration<double>(
                     std::chrono::steady_clock::now() - plantsStart)
                     .count()
              << " s" << std::endl;
}

std::vector<SceneContentBuilder::LayerImpostorBinding>
DesertBiome::layerImpostors() const {
    std::vector<LayerImpostorBinding> bindings;
    for (size_t slot = 0; slot < kPlantLayerCount; ++slot) {
        const size_t layerIndex = plantLayerIndices_[slot];
        if (impostors_[slot] && layerIndex != static_cast<size_t>(-1)) {
            bindings.push_back({layerIndex, impostors_[slot]});
        }
    }
    return bindings;
}

std::vector<SceneContentBuilder::LayerFoliageBinding>
DesertBiome::layerFoliage() const {
    std::vector<LayerFoliageBinding> bindings;
    for (size_t slot = 0; slot < kPlantLayerCount; ++slot) {
        const size_t layerIndex = plantLayerIndices_[slot];
        if (foliage_[slot] && layerIndex != static_cast<size_t>(-1)) {
            bindings.push_back({layerIndex, foliage_[slot]});
        }
    }
    return bindings;
}

SceneCameraPose DesertBiome::cameraPose() const {
    // Eye above the basin just south of the origin, looking along -Z across
    // the showcase ring at the dunes and rock outcrops; the 4 km far plane
    // covers the whole 1.6 km map. (The world origin stays behind the camera
    // so the editor's default brush preview never blocks the view.)
    SceneCameraPose pose = makeSceneCameraPose(
        glm::vec3(0.0f, 37.0f, -180.0f), 0.0f, -6.5f, 0.0f);
    pose.farPlane = 4096.0f;
    return pose;
}
