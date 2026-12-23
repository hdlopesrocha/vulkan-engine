#pragma once

#include <algorithm>
#include <array>
#include <map>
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
#include "src/world/scenes/InlandWaterStamp.hpp"
#include "src/world/scenes/RiverSurfaceConfig.hpp"
#include "src/world/scenes/SceneContentBuilder.hpp"
#include "src/world/landmarks/document/ModelDocument.hpp"
#include "src/world/landmarks/document/ModelDocumentLibrary.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/scenes/document/GeoReferenceDocument.hpp"
#include "src/core/io/DocumentJson.hpp"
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
// through SceneContentBuilder::setSceneLayers(); they are disabled and carry
// a near/far impostor, exactly like the global tree layers, so the raymarch
// table keeps their real SDF resident while the billboard covers the distance.
class LisbonTerrain : public SceneContentBuilder,
                     public sceneforest::SceneForestLateBinding {
public:
    explicit LisbonTerrain(
        const foliage::FoliageSettings &foliage = {},
        std::shared_ptr<sceneforest::BiomeTreeCache> treeCache = {})
        : forestFoliage_(foliage), forestTreeCache_(std::move(treeCache)) {}

    ~LisbonTerrain() override {
        if (forestBuild_) {
            // loadScene() always hands a running build to LocalScene's drain,
            // which moves the pointer out. Reaching this line means the host
            // never took it: say so instead of dropping a half-built forest
            // silently (the job cancels itself when it is destroyed).
            std::cerr << "LisbonTerrain: scene forest build was never taken by "
                         "the scene drain; cancelling it"
                      << std::endl;
        }
    }

    void setSceneLayers(const std::vector<SceneLayerInfo> &layers) override {
        layers_ = layers;
        forestLayerIndices_.fill(static_cast<size_t>(-1));
        for (size_t i = 0; i < layers.size(); ++i) {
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
        // Real-world texture scale: one triplanar texture cycle per metre.
        const TriplanarMappingPainter painter(glm::vec2(1.0f));

        const SceneDocument* document = sceneDocument();
        if (!document) {
            std::cerr << "LisbonTerrain: no .vkscene document" << std::endl;
            return;
        }
        double number = 0.0;
        const std::string geoReferencePath = document->configString(
            "georeference", "assets/geo/lisbon.vkgeo");
        GeoReferenceDocument geo;
        std::string geoError;
        if (!geo.loadFromFile(
                GeoReferenceDocument::resolvePath(geoReferencePath), &geoError)) {
            std::cerr << "LisbonTerrain: cannot load .vkgeo georeference '"
                      << geoReferencePath << "': " << geoError << std::endl;
            return;
        }
        site_ = geo.site;
        const std::string forestDataPath = geo.forestData;
        const std::string waterDataPath = geo.waterData;
        heightmapDirectory_ = geo.heightmapDirectory;
        targetSrs_ = geo.targetSrs;
        centerEasting_ = geo.centerEasting;
        centerNorthing_ = geo.centerNorthing;
        extentX_ = static_cast<float>(geo.extentX);
        extentZ_ = static_cast<float>(geo.extentZ);
        pixelSize_ = static_cast<float>(geo.pixelSize);
        minElevation_ = static_cast<float>(geo.minElevation);
        maxElevation_ = static_cast<float>(geo.maxElevation);
        minY_ = static_cast<float>(geo.minY);
        maxY_ = static_cast<float>(geo.maxY);
        mapRootSize_ = static_cast<float>(geo.mapRootSize);
        waterLevel_ = static_cast<float>(geo.waterLevel);
        utmZone_ = geo.utmZone;
        if (const geojson::Value* forest = document->configMember("forest");
            forest && forest->isObject()) {
            bool enabled = true;
            if (documentJsonReadBool(*forest, "enabled", enabled))
                forestEnabled_ = enabled;
            if (documentJsonReadNumber(*forest, "treesPerFamily", number)) {
                authoredTreesPerFamily_ = std::max(
                    0, static_cast<int>(std::llround(number)));
            }
        }
        parseLandmarkConfigs(*document);

        const BoundingBox mapBox(
            glm::vec3(-extentX_, minY_, -extentZ_),
            glm::vec3(extentX_, maxY_, extentZ_));

        // The EU-DEM zips are the primary source. `RasterHeightFunction` opens
        // them one by one through GDAL's /vsizip/ VFS, mosaics them and warps
        // the result to the scene's UTM 29N grid in memory. The committed
        // GeoTIFF stays a fallback for builds/runs without the zips.
        const std::vector<std::string> heightSources = heightmapSources(heightmapDirectory_);
        std::cout << "\tLisbon.loadScene: GDAL heightmap "
                  << heightSources.size() << " source(s) ("
                  << 2.0f * extentX_ << " x "
                  << 2.0f * extentZ_ << " m, "
                  << pixelSize_ << " m/pixel)" << std::endl;

        auto satellite = std::make_shared<SatelliteDistance>(
            heightSources, mapBox,
            glm::dvec2(centerEasting_, centerNorthing_),
            targetSrs_, pixelSize_, minElevation_, maxElevation_);
        if (!satellite->isLoaded()) {
            std::cerr << "LisbonTerrain: " << satellite->error()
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
            ExtractSite{site_, utmZone_, centerEasting_, centerNorthing_,
                        extentX_, extentZ_},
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
            ExtractSite{site_, utmZone_, centerEasting_, centerNorthing_,
                        extentX_, extentZ_},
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
        const float kMapRootSize = mapRootSize_;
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
        if (const LandmarkConfig* aqueduct = findLandmark("aqueduto-aguas-livres")) {
            const glm::vec3 aqueductBase = landmarkBase(*aqueduct);
            const Transformation cutting(
                glm::vec3(230.0f, 38.0f, 35.0f),
                aqueductBase + glm::vec3(0.0f, 58.0f, 0.0f),
                glm::degrees(aqueduct->yawRadians), 0.0f, 0.0f);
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

        // Inland water is split by representation: lakes stay transparent
        // water prisms, while rivers are painted into the opaque terrain
        // octree with a reserved HSV marker that RiverSurface.glsl shades as
        // flowing procedural water over the base terrain texture. No river is
        // carved or stamped into the water layer.
        const bool skipInlandWater =
            std::getenv("VULKAN_NO_INLAND_WATER") != nullptr &&
            std::getenv("VULKAN_NO_INLAND_WATER")[0] != '0';
        const RiverSurfaceConfig riverConfig =
            RiverSurfaceConfig::fromSceneValue(
                document->configMember("riverPaint"));
        if (!waterAreas->empty()) {
            if (skipInlandWater) {
                std::cout << "\tLisbon.loadScene: inland water stamp skipped "
                             "(VULKAN_NO_INLAND_WATER)\n";
            } else if (!riverConfig.enabled) {
                std::cout << "\tLisbon.loadScene: inland river painting "
                             "disabled (sceneConfiguration.riverPaint.enabled)\n";
            } else {
                const auto riverStart = std::chrono::steady_clock::now();
                const size_t painted = paintInlandRivers(
                    *waterAreas, *satellite, opaqueLayer, opaqueUpdateHandler,
                    opaqueDeleteHandler, terrainBrush, painter, riverConfig,
                    tileSize, simplifier);
                std::cout << "\tLisbon.loadScene: " << painted
                          << " inland rivers painted into opaque terrain (+"
                          << riverConfig.width << " m min width, "
                          << std::min(tileSize, riverConfig.tile)
                          << " m tiles) in "
                          << std::chrono::duration<double>(
                                 std::chrono::steady_clock::now() - riverStart)
                                 .count()
                          << " s" << std::endl;
            }
        }

        if (transparentPtr != nullptr) {
            std::cout << "\tLisbon.loadScene: water" << std::endl;
            Octree &transparentLayer = *transparentPtr;

            // Same sea construction as HeightmapIslandTerrain, simplified to the
            // map box: a solid slab from the seabed up to the y = 0 surface.
            // The opaque terrain is above the slab wherever there is land, so
            // it occludes the water naturally; over the Tagus/Atlantic the slab
            // top is the visible water plane. The old heightfield/octree
            // difference is unnecessary at this map scale and produced a
            // coarse, ringed water surface.
            const float waterTile = std::max(tileSize, 400.0f);
            BoundingBox waterBox = mapBox;
            waterBox.setMinY(minY_);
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

            // Headless benchmark load-time escape hatch: inland-water
            // stamping/painting is CPU-only load time, so deterministic A/B
            // runs can skip it while keeping the identical default scene for
            // normal use. Only lakes are stamped into the transparent layer;
            // rivers were painted into the opaque terrain above.
            if (!waterAreas->empty() && !skipInlandWater) {
                const auto inlandStart = std::chrono::steady_clock::now();
                const float radiusBoost = osmWaterRadiusBoost();
                const size_t stamped = stampInlandWater(
                    *waterAreas, *satellite, transparentLayer,
                    transparentUpdateHandler, transparentDeleteHandler,
                    radiusBoost, tileSize, simplifier);
                std::cout << "\tLisbon.loadScene: " << stamped
                          << " inland lakes stamped into water layer (+"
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
        for (const auto& [layerIndex, impostor] : landmarkImpostors_) {
            if (impostor) bindings.push_back({layerIndex, impostor});
        }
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
        if (!configured.empty()) {
            const std::filesystem::path base(configured);
            for (const std::filesystem::path& candidate :
                 {std::filesystem::path("..") / base,
                  std::filesystem::path("../..") / base,
                  std::filesystem::path("bin") / base}) {
                const std::string text = candidate.lexically_normal().generic_string();
                if (std::find(directories.begin(), directories.end(), text) ==
                    directories.end())
                    directories.push_back(text);
            }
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
                std::cerr << "LisbonTerrain: forest layer '"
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
        const float kForestRootSize = mapRootSize_;
        const glm::vec3 rootMin(-0.5f * kForestRootSize);
        // The placement sphere encloses the 40 x 50 km crop; findBiomeForests
        // uses it to reject trunks outside the clipped map.
        const float radius = 0.5f * glm::length(mapBox.getLength());
        const BoundingSphere mapVolume(mapBox.getCenter(), radius);

        sceneforest::BuildSettings settings =
            sceneforest::makeBuildSettings(forestFoliage_);
        settings.treeUvScale = glm::vec2(1.0f);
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

    struct LandmarkConfig {
        std::string layer;
        std::string model;
        std::string label;
        size_t layerIndex = static_cast<size_t>(-1);
        double easting = 0.0;
        double northing = 0.0;
        float groundY = 0.0f;
        float yawRadians = 0.0f;
        uint32_t seed = 0;
        glm::vec3 fallbackTint{1.0f};
        float handoffDistance = 0.0f;
    };

    void parseLandmarkConfigs(const SceneDocument& document) {
        landmarks_.clear();
        landmarkImpostors_.clear();
        const geojson::Value* list = document.configMember("models");
        if (!list || !list->isArray()) return;
        for (const geojson::Value& entry : list->array) {
            if (!entry.isObject()) continue;
            LandmarkConfig config;
            if (!documentJsonReadString(entry, "layer", config.layer) ||
                !documentJsonReadString(entry, "model", config.model))
                continue;
            documentJsonReadString(entry, "label", config.label);
            double number = 0.0;
            documentJsonReadNumber(entry, "easting", config.easting);
            documentJsonReadNumber(entry, "northing", config.northing);
            if (documentJsonReadNumber(entry, "groundY", number))
                config.groundY = static_cast<float>(number);
            if (documentJsonReadNumber(entry, "yawRadians", number))
                config.yawRadians = static_cast<float>(number);
            if (documentJsonReadNumber(entry, "seed", number))
                config.seed = static_cast<uint32_t>(number);
            if (documentJsonReadNumber(entry, "handoffDistance", number))
                config.handoffDistance = static_cast<float>(number);
            if (const geojson::Value* tint = documentJsonMember(entry, "fallbackTint"))
                documentJsonReadVec3(tint, config.fallbackTint);
            for (size_t i = 0; i < layers_.size(); ++i)
                if (layers_[i].name == config.layer)
                    config.layerIndex = i;
            landmarks_.push_back(std::move(config));
        }
    }

    const LandmarkConfig* findLandmark(const std::string& modelType) const {
        for (const LandmarkConfig& config : landmarks_)
            if (config.model == modelType) return &config;
        return nullptr;
    }

    glm::vec3 landmarkBase(const LandmarkConfig& config) const {
        return glm::vec3(static_cast<float>(config.easting - centerEasting_),
                         config.groundY,
                         static_cast<float>(centerNorthing_ - config.northing));
    }

    void stampLandmarks(
        std::vector<Octree *> &octrees,
        std::vector<Octree::OctreeNodeDataHandler> &updateHandlers,
        std::vector<Octree::OctreeNodeDataHandler> &deleteHandlers) {
        (void)updateHandlers;
        (void)deleteHandlers;
        ModelDocumentLibrary models;
        std::string libraryError;
        if (!models.loadBuiltins(&libraryError)) {
            std::cerr << "LisbonTerrain: cannot load .vkmodel landmark library: "
                      << libraryError << std::endl;
            return;
        }
        landmarkImpostors_.clear();
        for (const LandmarkConfig& config : landmarks_) {
            if (config.layerIndex == static_cast<size_t>(-1) ||
                config.layerIndex >= octrees.size() ||
                !octrees[config.layerIndex]) {
                std::cerr << "LisbonTerrain: '" << config.layer
                          << "' layer missing; skipping model" << std::endl;
                continue;
            }
            const ModelDocument* model = models.findByType(config.model);
            if (!model) {
                std::cerr << "LisbonTerrain: landmark model '" << config.model
                          << "' not found; skipping" << std::endl;
                continue;
            }
            std::cout << "\tLisbon.loadScene: "
                      << (config.label.empty() ? config.layer : config.label)
                      << " (.vkmodel " << model->modelType << ")" << std::endl;
            Octree& layer = *octrees[config.layerIndex];
            Octree::OctreeNodeDataHandler noop =
                [](const OctreeNodeData &) {};
            std::string stampError;
            const glm::vec3 base = landmarkBase(config);
            if (!model->stamp(layer, noop, noop, base, config.yawRadians,
                              &stampError)) {
                std::cerr << "LisbonTerrain: model '" << model->modelType
                          << "' failed: " << stampError << std::endl;
                continue;
            }
            std::string solidsError;
            const std::vector<treeimpostor::Solid> solids =
                model->impostorSolids(&solidsError);
            if (!solidsError.empty()) {
                std::cerr << "LisbonTerrain: model '" << model->modelType
                          << "' impostor solids: " << solidsError << std::endl;
                continue;
            }
            tree::TreeHandler emptyTree;
            std::vector<treeimpostor::Spot> spots(1);
            spots[0].position = base;
            spots[0].normal = glm::vec3(0.0f, 1.0f, 0.0f);
            spots[0].yaw = config.yawRadians;
            spots[0].scale = 1.0f;
            auto impostor = treeimpostor::bake(
                emptyTree, spots, model->impostorHeight(),
                model->impostorSeed() != 0u ? model->impostorSeed() : config.seed,
                config.fallbackTint, glm::vec3(1.0f),
                treebiome::Family::Cork, solids);
            if (impostor) {
                for (LayerImpostorInstance &instance : impostor->instances)
                    instance.sway = 0.0f;
                impostor->impostorDistance =
                    config.handoffDistance > 0.0f
                        ? config.handoffDistance
                        : model->impostorHandoffDistance();
                landmarkImpostors_[config.layerIndex] = std::move(impostor);
            }
        }
    }

    std::vector<SceneLayerInfo> layers_;
    std::vector<LandmarkConfig> landmarks_;
    std::map<size_t, std::shared_ptr<LayerImpostor>> landmarkImpostors_;
    std::array<size_t, sceneforest::kLayerCount> forestLayerIndices_{};
    sceneforest::Assets forestAssets_;
    // Running forest build handed to LocalScene's drain on return (null when
    // the forest is disabled or finished synchronously).
    std::shared_ptr<sceneforest::SceneForestBuild> forestBuild_;
    foliage::FoliageSettings forestFoliage_;
    std::shared_ptr<sceneforest::BiomeTreeCache> forestTreeCache_;
    std::string heightmapDirectory_;
    std::string targetSrs_;
    std::string site_;
    double centerEasting_ = 0.0;
    double centerNorthing_ = 0.0;
    float extentX_ = 0.0f;
    float extentZ_ = 0.0f;
    float pixelSize_ = 0.0f;
    float minElevation_ = 0.0f;
    float maxElevation_ = 0.0f;
    float minY_ = 0.0f;
    float maxY_ = 0.0f;
    float mapRootSize_ = 0.0f;
    float waterLevel_ = 0.0f;
    int utmZone_ = 0;
    int authoredTreesPerFamily_ = 13100;
    bool forestEnabled_ = true;
};
