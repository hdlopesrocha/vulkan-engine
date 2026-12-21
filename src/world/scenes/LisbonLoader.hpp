#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"
#include "src/world/landmarks/infrastructure/OsmForestAreas.hpp"
#include "src/world/landmarks/infrastructure/OsmWaterAreas.hpp"
#include "src/world/landmarks/statues/CristoReiModel.hpp"
#include "src/world/scenes/InlandWaterStamp.hpp"
#include "src/world/scenes/LisbonGeoreference.hpp"
#include "src/world/landmarks/infrastructure/Ponte25AbrilModel.hpp"
#include "src/world/landmarks/buildings/CasteloSaoJorgeModel.hpp"
#include "src/world/landmarks/infrastructure/AquedutoAguasLivresModel.hpp"
#include "src/world/landmarks/statues/PadraoDescobrimentosModel.hpp"
#include "src/world/scenes/SceneLoaderCallback.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/scenes/document/SceneJson.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/world/trees/TreeHandler.hpp"
#include "src/world/trees/TreeBiomeFamily.hpp"
#include "src/world/trees/TreeImpostor.hpp"
#include "src/world/trees/TreeImpostorSpot.hpp"
#include "src/world/scenes/BiomeForestAssets.hpp"
#include "src/world/scenes/BiomeForestBuildSettings.hpp"
#include "src/world/scenes/BiomeForestBuilder.hpp"
#include "src/world/scenes/BiomeTreeCache.hpp"

#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/SatelliteDistance.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/sdf/operations/DeleteSignedDistanceOperation.hpp"
#include "src/geometry/sdf/operations/IntersectedDistanceFunction.hpp"

#include "src/geometry/brushes/brush/LisbonBrush.hpp"
#include "src/geometry/brushes/brush/NormalBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"

// Lisbon scene: the wide satellite DEM around the city, the Tagus/Atlantic
// water volume, and five per-scene landmark layers.
//
// Terrain is a 40 x 50 km UTM 29N crop built from the EU-DEM zip tiles under
// assets/osm/heightmaps/lisbon/ and read through libgdal; the zips are the only source
// (no prebuilt wide GeoTIFF). The same raster supplies the ground height under
// Cristo Rei; the bridge is placed from the real tower coordinates and its
// documented 355.2-degree bearing.
//
// Layer contract:
//   0 opaque terrain, 1 transparent water, 2 video (empty),
//   3..11 app-global biome trees,
//   "Cristo Rei", "Ponte 25 de Abril", "Castelo de São Jorge",
//   "Aqueduto das Águas Livres" and "Padrão dos Descobrimentos" appended
//   by MyApp for Lisbon loads.
// The landmark layers are stamped into the octrees the loader finds by name
// through SceneLoaderCallback::setSceneLayers(); they are disabled and carry
// a near/far impostor, exactly like the global tree layers, so the raymarch
// table keeps their real SDF resident while the billboard covers the distance.
class LisbonLoader : public SceneLoaderCallback,
                     public sceneforest::SceneForestLateBinding {
public:
    explicit LisbonLoader(
        const foliage::FoliageSettings &foliage = {},
        std::shared_ptr<sceneforest::BiomeTreeCache> treeCache = {})
        : forestFoliage_(foliage), forestTreeCache_(std::move(treeCache)) {}

    ~LisbonLoader() override {
        if (forestBuild_) {
            // loadScene() always hands a running build to LocalScene's drain,
            // which moves the pointer out. Reaching this line means the host
            // never took it: say so instead of dropping a half-built forest
            // silently (the job cancels itself when it is destroyed).
            std::cerr << "LisbonLoader: scene forest build was never taken by "
                         "the scene drain; cancelling it"
                      << std::endl;
        }
    }

    static constexpr const char *kCristoReiLayerName = "Cristo Rei";
    static constexpr const char *kBridgeLayerName = "Ponte 25 de Abril";
    static constexpr const char *kCasteloLayerName = "Castelo de São Jorge";
    static constexpr const char *kAquedutoLayerName = "Aqueduto das Águas Livres";
    static constexpr const char *kPadraoLayerName = "Padrão dos Descobrimentos";

    // Impostor hand-off radii. The bridge is 2.3 km long and is looked at from
    // across the Tagus (1-3 km), so it keeps its real SDF much farther than
    // the default tree distance.
    static constexpr float kCristoReiImpostorDistance = 1'400.0f;
    static constexpr float kBridgeImpostorDistance = 7'000.0f;
    static constexpr float kCasteloImpostorDistance = 2'500.0f;
    static constexpr float kAquedutoImpostorDistance = 5'000.0f;
    static constexpr float kPadraoImpostorDistance = 2'000.0f;

    void setSceneLayers(const std::vector<SceneLayerInfo> &layers) override {
        cristoReiIndex_ = -1;
        bridgeIndex_ = -1;
        casteloIndex_ = -1;
        aquedutoIndex_ = -1;
        padraoIndex_ = -1;
        forestLayerIndices_.fill(static_cast<size_t>(-1));
        for (size_t i = 0; i < layers.size(); ++i) {
            if (layers[i].name == kCristoReiLayerName) cristoReiIndex_ = i;
            else if (layers[i].name == kBridgeLayerName) bridgeIndex_ = i;
            else if (layers[i].name == kCasteloLayerName) casteloIndex_ = i;
            else if (layers[i].name == kAquedutoLayerName) aquedutoIndex_ = i;
            else if (layers[i].name == kPadraoLayerName) padraoIndex_ = i;
            for (size_t family = 0; family < treebiome::kFamilyCount;
                 ++family) {
                for (size_t generation = 0;
                     generation < treebiome::kGenerations; ++generation) {
                    if (layers[i].name == treebiome::layerName(
                            static_cast<treebiome::Family>(family),
                            generation)) {
                        forestLayerIndices_[family *
                                                treebiome::kGenerations +
                                            generation] = i;
                    }
                }
            }
        }
    }

    void loadScene(
        std::vector<Octree *> &octrees,
        std::vector<Octree::OctreeNodeDataHandler> &updateHandlers,
        std::vector<Octree::OctreeNodeDataHandler> &deleteHandlers
    ) override {
        if (octrees.empty() || !octrees[0]) return;

        Octree &opaqueLayer = *octrees[0];
        Octree::OctreeNodeDataHandler opaqueUpdateHandler;
        Octree::OctreeNodeDataHandler opaqueDeleteHandler;
        if (!updateHandlers.empty()) opaqueUpdateHandler = updateHandlers[0];
        if (!deleteHandlers.empty()) opaqueDeleteHandler = deleteHandlers[0];

        Octree *transparentPtr = octrees.size() > 1 ? octrees[1] : nullptr;
        Octree::OctreeNodeDataHandler transparentUpdateHandler = opaqueUpdateHandler;
        Octree::OctreeNodeDataHandler transparentDeleteHandler = opaqueDeleteHandler;
        if (updateHandlers.size() > 1) transparentUpdateHandler = updateHandlers[1];
        if (deleteHandlers.size() > 1) transparentDeleteHandler = deleteHandlers[1];

        const Simplifier simplifier(0.05f);
        const TriplanarMappingPainter painter;

        std::string forestDataPath = "assets/osm/forest/lisbon_forest.geojson";
        std::string waterDataPath = "assets/osm/water/lisbon_water.geojson";
        float mapRootSize = 65'536.0f;
        if (const SceneDocument* document = sceneDocument()) {
            forestDataPath = document->configString("forestData", forestDataPath);
            waterDataPath = document->configString("waterData", waterDataPath);
            double number = 0.0;
            if (sceneJsonReadNumber(document->sceneConfiguration,
                                    "mapRootSize", number) && number > 0.0) {
                mapRootSize = static_cast<float>(number);
            }
            if (const geojson::Value* forest =
                    document->configMember("forest");
                forest && forest->isObject()) {
                bool enabled = true;
                if (sceneJsonReadBool(*forest, "enabled", enabled))
                    forestEnabled_ = enabled;
                if (sceneJsonReadNumber(*forest, "treesPerFamily", number)) {
                    authoredTreesPerFamily_ = std::max(
                        0, static_cast<int>(std::llround(number)));
                }
            }
            heightmapDirectory_ = document->configString(
                "heightmapDirectory", heightmapDirectory_);
        }

        const BoundingBox mapBox(
            glm::vec3(-lisbon::kExtentX, lisbon::kMinY, -lisbon::kExtentZ),
            glm::vec3(lisbon::kExtentX, lisbon::kMaxY, lisbon::kExtentZ));

        // The EU-DEM zips are the primary source. `RasterHeightFunction` opens
        // them one by one through GDAL's /vsizip/ VFS, mosaics them and warps
        // the result to the scene's UTM 29N grid in memory. The committed
        // GeoTIFF stays a fallback for builds/runs without the zips.
        const std::vector<std::string> heightSources = heightmapSources(heightmapDirectory_);
        std::cout << "\tLisbon.loadScene: GDAL heightmap "
                  << heightSources.size() << " source(s) ("
                  << 2.0f * lisbon::kExtentX << " x "
                  << 2.0f * lisbon::kExtentZ << " m, "
                  << lisbon::kPixelSize << " m/pixel)" << std::endl;

        auto satellite = std::make_shared<SatelliteDistance>(
            heightSources, mapBox,
            glm::dvec2(lisbon::kCenterEasting, lisbon::kCenterNorthing),
            "EPSG:32629", lisbon::kPixelSize, lisbon::kMinElevation,
            lisbon::kMaxElevation);
        if (!satellite->isLoaded()) {
            std::cerr << "LisbonLoader: " << satellite->error()
                      << " (stage the EU-DEM zips under assets/osm/heightmaps/lisbon; run from bin/ or "
                         "keep assets/osm/heightmaps/lisbon/ next to it)" << std::endl;
            return;
        }

        const float tileSize = satellite->tileSize();
        std::cout << "\tLisbon.loadScene: terrain tileSize " << tileSize << " m"
                  << std::endl;

        // OpenStreetMap woodland drives both the terrain paint and the scene
        // forest. The mask is heap-owned because the forest build outlives this
        // call (SceneForestBuild::Request::settingsOwner keeps it alive).
        auto forestAreas = std::make_shared<OsmForestAreas>(
            ExtractSite{"Lisbon", 29, lisbon::kCenterEasting,
                        lisbon::kCenterNorthing, lisbon::kExtentX,
                        lisbon::kExtentZ},
            100.0f);
        {
            std::string forestError;
            const std::string forestPath =
                OsmForestAreas::resolveDataPath(forestDataPath);
            if (forestAreas->load(forestPath, forestError)) {
                const OsmForestAreas::Stats &stats = forestAreas->stats();
                std::cout << "\tLisbon.loadScene: woodland from " << forestPath
                          << " (" << stats.features << " features, "
                          << stats.areaKm2 << " km2, "
                          << stats.coverage * 100.0f << "% of the crop)"
                          << std::endl;
            } else {
                std::cerr << "Lisbon.loadScene: woodland unavailable: "
                          << forestError
                          << "; painting with LandBrush only" << std::endl;
            }
        }
        // OSM inland water: lakes/reservoirs and buffered river/stream/canal
        // centrelines. The mask is union-filled; one masked heightfield water
        // surface is stamped after the sea slab.
        auto waterAreas = std::make_shared<OsmWaterAreas>(
            ExtractSite{"Lisbon", 29, lisbon::kCenterEasting,
                        lisbon::kCenterNorthing, lisbon::kExtentX,
                        lisbon::kExtentZ},
            *satellite, 100.0f, 1.0f);
        {
            std::string waterError;
            const std::string waterPath =
                OsmWaterAreas::resolveDataPath(waterDataPath);
            if (waterAreas->load(waterPath, waterError)) {
                const OsmWaterAreas::Stats &stats = waterAreas->stats();
                std::cout << "\tLisbon.loadScene: inland water from " << waterPath
                          << " (" << stats.polygons << " lakes, "
                          << stats.corridors << " rivers, "
                          << stats.lakeAreaKm2 << " km2, "
                          << stats.riverLengthKm << " km, "
                          << stats.coverage * 100.0f << "% of the crop)"
                          << std::endl;
            } else {
                std::cerr << "Lisbon.loadScene: inland water unavailable: "
                          << waterError << std::endl;
            }
        }
        // Inside mapped woodland the brush paints a forest ground; everywhere
        // else it returns the LandBrush sentinel (the per-vertex classifier).
        const LisbonBrush terrainBrush(forestAreas->mask());

        const Transformation mapModel(mapBox.getLength() * 0.5f,
                                      mapBox.getCenter(), 0, 0, 0);
        BoxDistanceFunction mapBoundary(mapModel, tileSize);
        IntersectedDistanceFunction terrain(*satellite, mapBoundary);
        // Keep the octree root a tight power-of-two cube around the map. The
        // default incremental expansion starts at 30 m and can overshoot to a
        // 122 km cube for this 40 x 50 km box, which wastes raymarch nodes and
        // forces the per-layer budget path.
        const float kMapRootSize = mapRootSize;
        opaqueLayer.setMin(glm::vec3(-0.5f * kMapRootSize));
        opaqueLayer.setLength(kMapRootSize);
        opaqueLayer.reset();
        if (transparentPtr != nullptr) {
            transparentPtr->setMin(glm::vec3(-0.5f * kMapRootSize));
            transparentPtr->setLength(kMapRootSize);
            transparentPtr->reset();
        }
        const auto terrainStart = std::chrono::steady_clock::now();
        opaqueLayer.apply(AddSignedDistanceOperation(), terrain, terrainBrush,
                          painter, tileSize, simplifier, opaqueUpdateHandler,
                          opaqueDeleteHandler);
        std::cout << "\tLisbon.loadScene: terrain stamped in "
                  << std::chrono::duration<double>(
                         std::chrono::steady_clock::now() - terrainStart).count()
                  << " s" << std::endl;

        // The aqueduct crosses the Alcântara valley, but the 125 m DEM cell at
        // its crest reads as a ridge. Cut a shallow trench along the real
        // arcade so the Arco Grande opens under the modern avenue. The floor
        // sits at 55 m (20 m below the modern ground): the arch spring and
        // crown are exposed, while the lowest piers stay buried as they are
        // under the avenue, and the cut does not become an artificial canyon
        // through the hillside.
        if (aquedutoIndex_ != static_cast<size_t>(-1)) {
            const glm::vec3 aqueductBase = lisbon::utmToWorld(
                lisbon::kAquedutoEasting, lisbon::kAquedutoNorthing,
                lisbon::kAquedutoGroundY);
            const Transformation cutting(
                glm::vec3(230.0f, 38.0f, 35.0f),
                aqueductBase + glm::vec3(0.0f, 58.0f, 0.0f),
                glm::degrees(lisbon::kAquedutoYawRadians), 0.0f, 0.0f);
            BoxDistanceFunction cutter(cutting, 24.0f);
            const auto cutStart = std::chrono::steady_clock::now();
            opaqueLayer.apply(DeleteSignedDistanceOperation(), cutter,
                              terrainBrush, painter, 24.0f, simplifier,
                              opaqueUpdateHandler, opaqueDeleteHandler);
            std::cout << "\tLisbon.loadScene: aqueduct valley cut in "
                      << std::chrono::duration<double>(
                             std::chrono::steady_clock::now() - cutStart).count()
                      << " s" << std::endl;
        }

        if (transparentPtr != nullptr) {
            std::cout << "\tLisbon.loadScene: water" << std::endl;
            Octree &transparentLayer = *transparentPtr;

            // Same sea construction as MainSceneLoader, simplified to the
            // map box: a solid slab from the seabed up to the y = 0 surface.
            // The opaque terrain is above the slab wherever there is land, so
            // it occludes the water naturally; over the Tagus/Atlantic the slab
            // top is the visible water plane. The old heightfield/octree
            // difference is unnecessary at this map scale and produced a
            // coarse, ringed water surface.
            const float waterTile = std::max(tileSize, 400.0f);
            BoundingBox waterBox = mapBox;
            waterBox.setMinY(lisbon::kMinY);
            waterBox.setMaxY(0.0f);
            const Transformation waterModel(waterBox.getLength() * 0.5f,
                                             waterBox.getCenter(), 0, 0, 0);
            BoxDistanceFunction water(waterModel, waterTile);

            NormalBrush waterBrush(0, glm::vec3(0.5f, 0.5f, 0.5f));
            const auto waterStart = std::chrono::steady_clock::now();
            transparentLayer.apply(AddSignedDistanceOperation(), water,
                                   waterBrush, painter, waterTile, simplifier,
                                   transparentUpdateHandler,
                                   transparentDeleteHandler);
            std::cout << "\tLisbon.loadScene: water stamped in "
                      << std::chrono::duration<double>(
                             std::chrono::steady_clock::now() - waterStart).count()
                      << " s" << std::endl;

            // Headless benchmark load-time escape hatch: stamping ~900 OSM
            // inland water bodies takes several minutes on Lisbon/Madeira and
            // is CPU-only load time, so deterministic A/B runs can skip it
            // while keeping the identical default scene for normal use.
            const bool skipInlandWater =
                std::getenv("VULKAN_NO_INLAND_WATER") != nullptr &&
                std::getenv("VULKAN_NO_INLAND_WATER")[0] != '0';
            if (!waterAreas->empty() && skipInlandWater) {
                std::cout << "\tLisbon.loadScene: inland water stamp skipped "
                             "(VULKAN_NO_INLAND_WATER)\n";
            } else if (!waterAreas->empty()) {
                const auto inlandStart = std::chrono::steady_clock::now();
                const float radiusBoost = osmWaterRadiusBoost();
                const size_t stamped = stampInlandWater(
                    *waterAreas, *satellite, transparentLayer,
                    transparentUpdateHandler, transparentDeleteHandler,
                    radiusBoost, tileSize, simplifier);
                std::cout << "\tLisbon.loadScene: " << stamped
                          << " inland water bodies stamped (+"
                          << radiusBoost << " m radius) in "
                          << std::chrono::duration<double>(
                                 std::chrono::steady_clock::now() - inlandStart)
                                 .count()
                          << " s" << std::endl;
            }
        }

        stampLandmarks(octrees, updateHandlers, deleteHandlers);
        buildForest(satellite, mapBox, tileSize, octrees, forestAreas);
    }

    std::vector<LayerFoliageBinding> layerFoliage() const override {
        std::vector<LayerFoliageBinding> bindings;
        for (size_t i = 0; i < forestLayerIndices_.size(); ++i) {
            if (forestAssets_.foliage[i] &&
                forestLayerIndices_[i] != static_cast<size_t>(-1)) {
                bindings.push_back(
                    {forestLayerIndices_[i], forestAssets_.foliage[i]});
            }
        }
        return bindings;
    }

    std::vector<LayerImpostorBinding> layerImpostors() const override {
        std::vector<LayerImpostorBinding> bindings;
        if (cristoReiImpostor_ && cristoReiIndex_ >= 0) {
            bindings.push_back(
                {cristoReiIndex_, cristoReiImpostor_});
        }
        if (bridgeImpostor_ && bridgeIndex_ >= 0)
            bindings.push_back({bridgeIndex_, bridgeImpostor_});
        if (casteloImpostor_ && casteloIndex_ >= 0)
            bindings.push_back({casteloIndex_, casteloImpostor_});
        if (aquedutoImpostor_ && aquedutoIndex_ >= 0)
            bindings.push_back({aquedutoIndex_, aquedutoImpostor_});
        if (padraoImpostor_ && padraoIndex_ >= 0)
            bindings.push_back({padraoIndex_, padraoImpostor_});
        for (size_t i = 0; i < forestLayerIndices_.size(); ++i) {
            if (forestAssets_.impostors[i] &&
                forestLayerIndices_[i] != static_cast<size_t>(-1)) {
                bindings.push_back(
                    {forestLayerIndices_[i], forestAssets_.impostors[i]});
            }
        }
        return bindings;
    }

    SceneCameraPose cameraPose() const override {
        // From the Tagus south-east of the city, looking north-west across
        // Lisbon, the bridge and the Cristo Rei cliff. 80 km far plane keeps
        // the full 40 x 50 km crop visible.
        SceneCameraPose pose = makeSceneCameraPose(
            glm::vec3(-7000.0f, 450.0f, -1500.0f),
            150.0f, -6.0f, 0.0f);
        pose.farPlane = 80'000.0f;
        return pose;
    }

    // sceneforest::SceneForestLateBinding: hands the still-running forest to
    // LocalScene, which attaches the finished units to this scene's layers
    // (a loader has no Layer access). Null when the forest was built
    // synchronously or is disabled.
    std::shared_ptr<sceneforest::SceneForestBuild> takePendingSceneForest()
        override {
        return std::move(forestBuild_);
    }

private:
    // Finds the staged EU-DEM zips and turns each into a GDAL /vsizip/ path.
    // The zips are the only source; an empty result makes the load fail loudly.
    std::vector<std::string> heightmapSources(const std::string& configured) const {
        std::vector<std::string> directories;
        if (!configured.empty()) directories.push_back(configured);
        for (const char* fallback : {"assets/osm/heightmaps/lisbon",
                                     "bin/assets/osm/heightmaps/lisbon",
                                     "../assets/osm/heightmaps/lisbon"}) {
            bool duplicate = false;
            for (const std::string& existing : directories)
                if (existing == fallback) duplicate = true;
            if (!duplicate) directories.push_back(fallback);
        }
        namespace fs = std::filesystem;
        for (const std::string& directory : directories) {
            std::error_code error;
            if (!fs::is_directory(directory, error)) continue;
            std::vector<std::string> tiles;
            for (const fs::directory_entry &entry :
                 fs::directory_iterator(directory, error)) {
                if (error) break;
                if (!entry.is_regular_file(error)) continue;
                const std::string name = entry.path().filename().string();
                if (name.size() < 2 || name.front() != 'N' ||
                    entry.path().extension() != ".zip") {
                    continue;
                }
                const std::string stem = entry.path().stem().string();
                const std::string absolute =
                    fs::absolute(entry.path(), error).lexically_normal().string();
                if (error) continue;
                tiles.push_back("/vsizip/" + absolute + "/" + stem + "/" +
                                stem + ".tif");
            }
            if (!tiles.empty()) {
                std::sort(tiles.begin(), tiles.end());
                return tiles;
            }
        }
        return {};
    }

    void buildForest(const std::shared_ptr<const SatelliteDistance> &satellite,
                     const BoundingBox &mapBox, float tileSize,
                     std::vector<Octree *> &octrees,
                     const std::shared_ptr<OsmForestAreas> &forestAreas) {
        if (!forestEnabled_) return;
        if (std::getenv("VULKAN_NO_TREES") != nullptr) return;
        std::array<Octree *, sceneforest::kLayerCount> targets{};
        for (size_t i = 0; i < forestLayerIndices_.size(); ++i) {
            const size_t index = forestLayerIndices_[i];
            if (index == static_cast<size_t>(-1) || index >= octrees.size() ||
                octrees[index] == nullptr) {
                std::cerr << "LisbonLoader: forest layer '"
                          << treebiome::layerName(
                                 static_cast<treebiome::Family>(
                                     i / treebiome::kGenerations),
                                 i % treebiome::kGenerations)
                          << "' missing; skipping the scene forest"
                          << std::endl;
                return;
            }
            targets[i] = octrees[index];
        }

        // The forest layers share the terrain's 65,536 m root cube, so every
        // trunk stays inside the layer root without an extra expansion pass.
        constexpr float kForestRootSize = 65'536.0f;
        const glm::vec3 rootMin(-0.5f * kForestRootSize);
        // The placement sphere encloses the 40 x 50 km crop; findBiomeForests
        // uses it to reject trunks outside the clipped map.
        const float radius = 0.5f * glm::length(mapBox.getLength());
        const BoundingSphere mapVolume(mapBox.getCenter(), radius);

        sceneforest::BuildSettings settings =
            sceneforest::makeBuildSettings(forestFoliage_);
        // The mapped woodland covers the crop's plantations, oak woods and
        // Monsanto; the density-weighted budget keeps the solid blocks dense
        // (13,100 per family = 39,300 instances on the 32 m mapped woodland
        // lattice). The shared-card renderer keeps one card set per model, so
        // this budget scales per-tree SDF/stamp work rather than duplicating
        // leaf-card geometry. Placement weights the budget by the local OSM
        // cover, so the solid blocks stay dense while the thin strips stay
        // sparse. 39,300 trees need roughly 20 GiB of CPU RSS on the measured
        // host; memorySafeTreesPerFamily() clamps the authored 13,100/family
        // default to a safe fraction of this host's RAM (and to the measured
        // 15,000-tree render ceiling), so a workstation is not exhausted
        // before the scene appears. The explicit VULKAN_TREES_PER_FAMILY
        // override still bypasses the guard for density measurements.
        if (std::getenv("VULKAN_TREES_PER_FAMILY") == nullptr &&
            std::getenv("VULKAN_NO_TREES") == nullptr) {
            settings.treesPerFamily =
                sceneforest::memorySafeTreesPerFamily(authoredTreesPerFamily_);
        }

        // The woodland mask loaded before the terrain stamp: placement is
        // restricted to mapped woodland and the local cover weights the
        // groves. An empty mask keeps the procedural placement.
        if (!forestAreas->mask().empty()) settings.forestMask = &forestAreas->mask();

        // Near-first: start the unit whose closest trunk is nearest the loader
        // camera, so the families this camera keeps finish before the ones it
        // culls. The placements, per-layer instance order and stamp work are
        // unchanged; only the unit start order differs.
        settings.prioritizeView = true;
        settings.preferredCenter = cameraPose().position;

        // The far units no longer block loadScene(): the job runs the same
        // build off the content thread and LocalScene's late-binding drain
        // attaches each finished unit to its layer. Everything the worker reads
        // is owned: the shared DEM height function and the OSM mask above, the
        // cached tree models, and the layer octrees (LocalScene retires layers
        // instead of destroying them). VULKAN_TREE_SYNC_FOREST restores the
        // historical blocking build for a load-time A/B.
        sceneforest::SceneForestBuild::Request request;
        request.heightFunction = satellite;
        request.heightBounds = mapBox;
        request.heightStep = tileSize;
        request.mapVolume = mapVolume;
        request.targets = targets;
        request.treeCache = forestTreeCache_;
        request.settings = settings;
        request.settingsOwner = forestAreas;
        request.logName = "LisbonForest";
        request.phaseName = "Lisbon forest";
        request.rootMin = rootMin;
        request.rootSize = kForestRootSize;
        forestAssets_ = sceneforest::Assets{};
        forestBuild_ = sceneforest::SceneForestBuild::launch(std::move(request));
        if (!forestBuild_) return;
        if (std::getenv("VULKAN_TREE_SYNC_FOREST") != nullptr ||
            forestBuild_->complete()) {
            // Settled before the first interactive frame: the Assets reach
            // LocalScene through layerImpostors()/layerFoliage(), exactly like
            // the historical synchronous load.
            forestAssets_ = forestBuild_->finish();
            forestBuild_.reset();
            std::cout << "\t[LisbonForest] synchronous forest build ("
                      << forestAssets_.instances << " instances)" << std::endl;
        }
    }

    void stampLandmarks(
        std::vector<Octree *> &octrees,
        std::vector<Octree::OctreeNodeDataHandler> &updateHandlers,
        std::vector<Octree::OctreeNodeDataHandler> &deleteHandlers) {
        if (cristoReiIndex_ < 0 || cristoReiIndex_ >= octrees.size() ||
            !octrees[cristoReiIndex_]) {
            std::cerr << "LisbonLoader: '" << kCristoReiLayerName
                      << "' layer missing; skipping the monument" << std::endl;
        } else {
            std::cout << "\tLisbon.loadScene: Cristo Rei at UTM "
                      << lisbon::kCristoReiEasting << ", "
                      << lisbon::kCristoReiNorthing << std::endl;
            const glm::vec3 base = lisbon::utmToWorld(
                lisbon::kCristoReiEasting, lisbon::kCristoReiNorthing,
                lisbon::kCristoReiGroundY);
            // Give the monument its own tight root cube. The layer was
            // created from the terrain lattice; stamping a 100 m monument into
            // a root shared with the 40 x 50 km map would force a gigantic
            // 1 m subdivision. Rebase before the first apply.
            Octree& monumentTree = *octrees[cristoReiIndex_];
            monumentTree.setMin(base + glm::vec3(-256.0f, -256.0f, -256.0f));
            monumentTree.setLength(512.0f);
            monumentTree.reset();
            // Landmark layers are raymarched and carry a far impostor; do not
            // feed chunk collectors.
            Octree::OctreeNodeDataHandler noop =
                [](const OctreeNodeData &) {};
            CristoReiModel::stamp(monumentTree, noop, noop, base);

            tree::TreeHandler emptyTree;
            std::vector<treeimpostor::Spot> spots(1);
            spots[0].position = base;
            spots[0].normal = glm::vec3(0.0f, 1.0f, 0.0f);
            spots[0].yaw = lisbon::kCristoReiYawRadians;
            spots[0].scale = 1.0f;
            cristoReiImpostor_ = treeimpostor::bake(
                emptyTree, spots, CristoReiModel::kTotalHeight, 0x5eed1234u,
                glm::vec3(0.68f, 0.66f, 0.61f), glm::vec3(1.0f),
                treebiome::Family::Cork, CristoReiModel::impostorSolids());
            if (cristoReiImpostor_) {
                for (LayerImpostorInstance &instance :
                     cristoReiImpostor_->instances) {
                    instance.sway = 0.0f;
                }
                cristoReiImpostor_->impostorDistance =
                    kCristoReiImpostorDistance;
            }
        }

        if (bridgeIndex_ < 0 || bridgeIndex_ >= octrees.size() ||
            !octrees[bridgeIndex_]) {
            std::cerr << "LisbonLoader: '" << kBridgeLayerName
                      << "' layer missing; skipping the bridge" << std::endl;
        } else {
            std::cout << "\tLisbon.loadScene: Ponte 25 de Abril at UTM "
                      << lisbon::kBridgeCenterEasting << ", "
                      << lisbon::kBridgeCenterNorthing << std::endl;
            const glm::vec3 center = lisbon::utmToWorld(
                lisbon::kBridgeCenterEasting, lisbon::kBridgeCenterNorthing,
                0.0f);
            Octree& bridgeTree = *octrees[bridgeIndex_];
            bridgeTree.setMin(center + glm::vec3(-2'048.0f, -2'048.0f,
                                                 -2'048.0f));
            bridgeTree.setLength(4'096.0f);
            bridgeTree.reset();
            Octree::OctreeNodeDataHandler noop =
                [](const OctreeNodeData &) {};
            Ponte25AbrilModel::stamp(bridgeTree, noop, noop, center,
                                     lisbon::kBridgeYawRadians);

            tree::TreeHandler emptyTree;
            std::vector<treeimpostor::Spot> spots(1);
            spots[0].position = center;
            spots[0].normal = glm::vec3(0.0f, 1.0f, 0.0f);
            spots[0].yaw = lisbon::kBridgeYawRadians;
            spots[0].scale = 1.0f;
            bridgeImpostor_ = treeimpostor::bake(
                emptyTree, spots, Ponte25AbrilModel::kTowerHeight,
                0x5eed5678u, glm::vec3(0.86f, 0.27f, 0.07f),
                glm::vec3(1.0f), treebiome::Family::Cork,
                Ponte25AbrilModel::impostorSolids());
            if (bridgeImpostor_) {
                for (LayerImpostorInstance &instance :
                     bridgeImpostor_->instances) {
                    instance.sway = 0.0f;
                }
                bridgeImpostor_->impostorDistance = kBridgeImpostorDistance;
            }
        }

        if (casteloIndex_ < 0 || casteloIndex_ >= octrees.size() ||
            !octrees[casteloIndex_]) {
            std::cerr << "LisbonLoader: '" << kCasteloLayerName
                      << "' layer missing; skipping the castle" << std::endl;
        } else {
            std::cout << "\tLisbon.loadScene: Castelo de São Jorge at UTM "
                      << lisbon::kCasteloSaoJorgeEasting << ", "
                      << lisbon::kCasteloSaoJorgeNorthing << std::endl;
            const glm::vec3 base = lisbon::utmToWorld(
                lisbon::kCasteloSaoJorgeEasting,
                lisbon::kCasteloSaoJorgeNorthing,
                lisbon::kCasteloSaoJorgeGroundY);
            Octree& castleTree = *octrees[casteloIndex_];
            // The castle is 80 x 79 m and 23 m tall; a centred 256 m cube
            // keeps the SDF shallow while leaving room for the barbican/moat.
            castleTree.setMin(base + glm::vec3(-128.0f, -128.0f, -128.0f));
            castleTree.setLength(256.0f);
            castleTree.reset();
            Octree::OctreeNodeDataHandler noop =
                [](const OctreeNodeData &) {};
            CasteloSaoJorgeModel::stamp(castleTree, noop, noop, base);

            tree::TreeHandler emptyTree;
            std::vector<treeimpostor::Spot> spots(1);
            spots[0].position = base;
            spots[0].normal = glm::vec3(0.0f, 1.0f, 0.0f);
            spots[0].yaw = lisbon::kCasteloSaoJorgeYawRadians;
            spots[0].scale = 1.0f;
            casteloImpostor_ = treeimpostor::bake(
                emptyTree, spots, CasteloSaoJorgeModel::kTotalHeight,
                0x5eed90a1u, glm::vec3(0.62f, 0.60f, 0.55f),
                glm::vec3(1.0f), treebiome::Family::Cork,
                CasteloSaoJorgeModel::impostorSolids());
            if (casteloImpostor_) {
                for (LayerImpostorInstance &instance :
                     casteloImpostor_->instances) {
                    instance.sway = 0.0f;
                }
                casteloImpostor_->impostorDistance = kCasteloImpostorDistance;
            }
        }

        if (aquedutoIndex_ < 0 || aquedutoIndex_ >= octrees.size() ||
            !octrees[aquedutoIndex_]) {
            std::cerr << "LisbonLoader: '" << kAquedutoLayerName
                      << "' layer missing; skipping the aqueduct" << std::endl;
        } else {
            std::cout << "\tLisbon.loadScene: Aqueduto das Águas Livres at UTM "
                      << lisbon::kAquedutoEasting << ", "
                      << lisbon::kAquedutoNorthing << std::endl;
            const glm::vec3 base = lisbon::utmToWorld(
                lisbon::kAquedutoEasting, lisbon::kAquedutoNorthing,
                lisbon::kAquedutoGroundY);
            Octree& aqueductTree = *octrees[aquedutoIndex_];
            aqueductTree.setMin(base + glm::vec3(-256.0f, -128.0f, -256.0f));
            aqueductTree.setLength(512.0f);
            aqueductTree.reset();
            Octree::OctreeNodeDataHandler noop =
                [](const OctreeNodeData &) {};
            AquedutoAguasLivresModel::stamp(
                aqueductTree, noop, noop, base,
                lisbon::kAquedutoYawRadians);

            tree::TreeHandler emptyTree;
            std::vector<treeimpostor::Spot> spots(1);
            spots[0].position = base;
            spots[0].normal = glm::vec3(0.0f, 1.0f, 0.0f);
            spots[0].yaw = lisbon::kAquedutoYawRadians;
            spots[0].scale = 1.0f;
            aquedutoImpostor_ = treeimpostor::bake(
                emptyTree, spots, AquedutoAguasLivresModel::kTotalHeight,
                0x5eed90b2u, glm::vec3(0.72f, 0.69f, 0.61f),
                glm::vec3(1.0f), treebiome::Family::Cork,
                AquedutoAguasLivresModel::impostorSolids());
            if (aquedutoImpostor_) {
                for (LayerImpostorInstance &instance :
                     aquedutoImpostor_->instances) {
                    instance.sway = 0.0f;
                }
                aquedutoImpostor_->impostorDistance = kAquedutoImpostorDistance;
            }
        }

        if (padraoIndex_ < 0 || padraoIndex_ >= octrees.size() ||
            !octrees[padraoIndex_]) {
            std::cerr << "LisbonLoader: '" << kPadraoLayerName
                      << "' layer missing; skipping the monument" << std::endl;
        } else {
            std::cout << "\tLisbon.loadScene: Padrão dos Descobrimentos at UTM "
                      << lisbon::kPadraoEasting << ", "
                      << lisbon::kPadraoNorthing << std::endl;
            const glm::vec3 base = lisbon::utmToWorld(
                lisbon::kPadraoEasting, lisbon::kPadraoNorthing,
                lisbon::kPadraoGroundY);
            Octree& padraoTree = *octrees[padraoIndex_];
            padraoTree.setMin(base + glm::vec3(-128.0f, -64.0f, -128.0f));
            padraoTree.setLength(256.0f);
            padraoTree.reset();
            Octree::OctreeNodeDataHandler noop =
                [](const OctreeNodeData &) {};
            PadraoDescobrimentosModel::stamp(
                padraoTree, noop, noop, base, lisbon::kPadraoYawRadians);

            tree::TreeHandler emptyTree;
            std::vector<treeimpostor::Spot> spots(1);
            spots[0].position = base;
            spots[0].normal = glm::vec3(0.0f, 1.0f, 0.0f);
            spots[0].yaw = lisbon::kPadraoYawRadians;
            spots[0].scale = 1.0f;
            padraoImpostor_ = treeimpostor::bake(
                emptyTree, spots, PadraoDescobrimentosModel::kTotalHeight,
                0x5eed90c3u, glm::vec3(0.78f, 0.75f, 0.66f),
                glm::vec3(1.0f), treebiome::Family::Cork,
                PadraoDescobrimentosModel::impostorSolids());
            if (padraoImpostor_) {
                for (LayerImpostorInstance &instance :
                     padraoImpostor_->instances) {
                    instance.sway = 0.0f;
                }
                padraoImpostor_->impostorDistance = kPadraoImpostorDistance;
            }
        }

        (void)updateHandlers;
        (void)deleteHandlers;
    }

    size_t cristoReiIndex_ = static_cast<size_t>(-1);
    size_t bridgeIndex_ = static_cast<size_t>(-1);
    size_t casteloIndex_ = static_cast<size_t>(-1);
    size_t aquedutoIndex_ = static_cast<size_t>(-1);
    size_t padraoIndex_ = static_cast<size_t>(-1);
    std::shared_ptr<LayerImpostor> cristoReiImpostor_;
    std::shared_ptr<LayerImpostor> bridgeImpostor_;
    std::shared_ptr<LayerImpostor> casteloImpostor_;
    std::shared_ptr<LayerImpostor> aquedutoImpostor_;
    std::shared_ptr<LayerImpostor> padraoImpostor_;
    std::array<size_t, sceneforest::kLayerCount> forestLayerIndices_{};
    sceneforest::Assets forestAssets_;
    // Running forest build handed to LocalScene's drain on return (null when
    // the forest is disabled or finished synchronously).
    std::shared_ptr<sceneforest::SceneForestBuild> forestBuild_;
    foliage::FoliageSettings forestFoliage_;
    std::shared_ptr<sceneforest::BiomeTreeCache> forestTreeCache_;
    std::string heightmapDirectory_ = "assets/osm/heightmaps/lisbon";
    int authoredTreesPerFamily_ = 13100;
    bool forestEnabled_ = true;
};
