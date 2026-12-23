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
#include "src/core/settings/FoliageSettings.hpp"
#include "src/world/trees/TreeBiomeFamily.hpp"
#include "src/world/scenes/BiomeForestAssets.hpp"
#include "src/world/scenes/BiomeForestBuildSettings.hpp"
#include "src/world/scenes/BiomeForestBuilder.hpp"
#include "src/world/scenes/BiomeTreeCache.hpp"
#include "src/geometry/brushes/brush/MadeiraBrush.hpp"
#include "src/geometry/brushes/brush/NormalBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/sdf/operations/IntersectedDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/SatelliteDistance.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/world/scenes/InlandWaterStamp.hpp"
#include "src/world/scenes/RiverSurfaceConfig.hpp"
#include "src/world/scenes/SceneContentBuilder.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/scenes/document/GeoReferenceDocument.hpp"
#include "src/core/io/DocumentJson.hpp"

// Madeira archipelago scene: Madeira, the Desertas and Porto Santo.
//
// The three Copernicus GLO-30 DSM tiles in assets/osm/heightmaps/madeira/ are opened one
// by one through GDAL (plain GeoTIFFs; no /vsizip wrapper), the VRT mosaic is
// warped to UTM zone 28N (EPSG:32628) and read as a 112 x 88 km grid at 200 m.
// Layer 0 is the terrain; layer 1 is the Atlantic slab from the seabed up to
// y = 0. Layers 3..11 are the scene-local biome forest, stamped on the real DEM
// by this loader (the app-global Main forest does not match this terrain).
class MadeiraTerrain : public SceneContentBuilder,
                      public sceneforest::SceneForestLateBinding {
public:
    explicit MadeiraTerrain(
        const foliage::FoliageSettings &foliage = {},
        std::shared_ptr<sceneforest::BiomeTreeCache> treeCache = {})
        : forestFoliage_(foliage), forestTreeCache_(std::move(treeCache)) {}

    ~MadeiraTerrain() override {
        if (forestBuild_) {
            // loadScene() always hands a running build to LocalScene's drain,
            // which moves the pointer out. Reaching this line means the host
            // never took it: say so instead of dropping a half-built forest
            // silently (the job cancels itself when it is destroyed).
            std::cerr << "MadeiraTerrain: scene forest build was never taken by "
                         "the scene drain; cancelling it"
                      << std::endl;
        }
    }

    void setSceneLayers(const std::vector<SceneLayerInfo> &layers) override {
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
        Octree::OctreeNodeDataHandler transparentUpdateHandler =
            opaqueUpdateHandler;
        Octree::OctreeNodeDataHandler transparentDeleteHandler =
            opaqueDeleteHandler;
        if (updateHandlers.size() > 1)
            transparentUpdateHandler = updateHandlers[1];
        if (deleteHandlers.size() > 1)
            transparentDeleteHandler = deleteHandlers[1];

        const Simplifier simplifier(0.05f);
        // Real-world texture scale: one triplanar texture cycle per metre.
        const TriplanarMappingPainter painter(glm::vec2(1.0f));

        const SceneDocument* document = sceneDocument();
        if (!document) {
            std::cerr << "MadeiraTerrain: no .vkscene document" << std::endl;
            return;
        }
        double number = 0.0;
        const std::string geoReferencePath = document->configString(
            "georeference", "assets/geo/madeira.vkgeo");
        GeoReferenceDocument geo;
        std::string geoError;
        if (!geo.loadFromFile(
                GeoReferenceDocument::resolvePath(geoReferencePath), &geoError)) {
            std::cerr << "MadeiraTerrain: cannot load .vkgeo georeference '"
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
        utmZone_ = geo.utmZone;
        const float oceanHalfExtent = static_cast<float>(geo.oceanHalfExtent);
        const float oceanTileSize = static_cast<float>(geo.oceanTileSize);
        const float oceanDepth = static_cast<float>(geo.oceanDepth);
        const float oceanRootSize = static_cast<float>(geo.oceanRootSize);
        if (oceanHalfExtent <= 0.0f || oceanTileSize <= 0.0f ||
            oceanRootSize <= 0.0f) {
            std::cerr << "MadeiraTerrain: .vkgeo georeference is missing the "
                         "ocean slab"
                      << std::endl;
            return;
        }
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

        const BoundingBox mapBox(
            glm::vec3(-extentX_, minY_, -extentZ_),
            glm::vec3(extentX_, maxY_, extentZ_));

        const std::vector<std::string> sources = heightmapSources(heightmapDirectory_);
        std::cout << "\tMadeira.loadScene: GDAL heightmap "
                  << sources.size() << " source(s) ("
                  << 2.0f * extentX_ << " x "
                  << 2.0f * extentZ_ << " m, "
                  << pixelSize_ << " m/pixel)" << std::endl;
        if (sources.empty()) {
            std::cerr << "MadeiraTerrain: no GeoTIFF tiles under "
                      << heightmapDirectory_
                      << " (run scripts/fetch_madeira_dem.sh)" << std::endl;
            return;
        }

        auto satellite = std::make_shared<SatelliteDistance>(
            sources, mapBox,
            glm::dvec2(centerEasting_, centerNorthing_),
            targetSrs_, pixelSize_, minElevation_, maxElevation_);
        if (!satellite->isLoaded()) {
            std::cerr << "MadeiraTerrain: " << satellite->error() << std::endl;
            return;
        }

        const float tileSize = satellite->tileSize();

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
                std::cout << "\tMadeira.loadScene: woodland from " << forestPath
                          << " (" << stats.features << " features, "
                          << stats.areaKm2 << " km2, "
                          << stats.coverage * 100.0f << "% of the crop)"
                          << std::endl;
            } else {
                std::cerr << "Madeira.loadScene: woodland unavailable: "
                          << forestError
                          << "; painting with LandBrush only" << std::endl;
            }
        }
        // OSM inland water: the island's reservoirs/lakes and its river,
        // stream and levada/canal centrelines. The union mask feeds one
        // masked heightfield water surface after the Atlantic slab.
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
                std::cout << "\tMadeira.loadScene: inland water from "
                          << waterPath << " (" << stats.polygons
                          << " lakes, " << stats.corridors << " rivers, "
                          << stats.lakeAreaKm2 << " km2, "
                          << stats.riverLengthKm << " km, "
                          << stats.coverage * 100.0f << "% of the crop)"
                          << std::endl;
            } else {
                std::cerr << "Madeira.loadScene: inland water unavailable: "
                          << waterError << std::endl;
            }
        }
        // Inside mapped woodland the brush paints the laurisilva forest floor;
        // everywhere else it returns the LandBrush sentinel.
        const MadeiraBrush terrainBrush(forestAreas->mask());

        // Centre the cube on the map-box centre so the box sphere fits and
        // Octree::expand() does not double the root.
        const glm::vec3 mapCenter = mapBox.getCenter();
        opaqueLayer.setMin(glm::vec3(-0.5f * mapRootSize_,
                                     mapCenter.y -
                                         0.5f * mapRootSize_,
                                     -0.5f * mapRootSize_));
        opaqueLayer.setLength(mapRootSize_);
        opaqueLayer.reset();

        const Transformation mapModel(mapBox.getLength() * 0.5f,
                                      mapBox.getCenter(), 0, 0, 0);
        BoxDistanceFunction mapBoundary(mapModel, tileSize);
        IntersectedDistanceFunction terrain(*satellite, mapBoundary);

        const auto terrainStart = std::chrono::steady_clock::now();
        opaqueLayer.apply(AddSignedDistanceOperation(), terrain, terrainBrush,
                          painter, tileSize, simplifier, opaqueUpdateHandler,
                          opaqueDeleteHandler);
        std::cout << "\tMadeira.loadScene: terrain stamped in "
                  << std::chrono::duration<double>(
                         std::chrono::steady_clock::now() - terrainStart)
                         .count()
                  << " s" << std::endl;

        // Inland water is split by representation: reservoirs/lakes stay
        // transparent water prisms, while rivers are painted into the opaque
        // terrain octree with a reserved HSV marker that RiverSurface.glsl
        // shades as flowing procedural water over the base terrain texture.
        // No river is carved or stamped into the water layer.
        const bool skipInlandWater =
            std::getenv("VULKAN_NO_INLAND_WATER") != nullptr &&
            std::getenv("VULKAN_NO_INLAND_WATER")[0] != '0';
        const RiverSurfaceConfig riverConfig =
            RiverSurfaceConfig::fromSceneValue(
                document->configMember("riverPaint"));
        if (!waterAreas->empty()) {
            if (skipInlandWater) {
                std::cout << "\tMadeira.loadScene: inland water stamp skipped "
                             "(VULKAN_NO_INLAND_WATER)\n";
            } else if (!riverConfig.enabled) {
                std::cout << "\tMadeira.loadScene: inland river painting "
                             "disabled (sceneConfiguration.riverPaint.enabled)\n";
            } else {
                const auto riverStart = std::chrono::steady_clock::now();
                const size_t painted = paintInlandRivers(
                    *waterAreas, *satellite, opaqueLayer, opaqueUpdateHandler,
                    opaqueDeleteHandler, terrainBrush, painter, riverConfig,
                    tileSize, simplifier);
                std::cout << "\tMadeira.loadScene: " << painted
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
            Octree &transparentLayer = *transparentPtr;
            // The Atlantic must reach the far plane in every direction; the
            // 112 x 88 km terrain crop is much smaller than the visible ocean.
            // A 400 km square at 2 km leaves is a flat, cheap surface and
            // keeps the map-box edge out of the frame. Octree::expand grows
            // the 262,144 m water root to the next power-of-two that contains
            // the slab, so the inland-water nodes survive the expansion.
            const float kOceanHalfExtent = oceanHalfExtent;
            const float kOceanTileSize = oceanTileSize;
            const float kOceanDepth = oceanDepth;
            // A 480 km square has a 339 km bounding-sphere radius; the root
            // cube must contain that sphere or Octree::expand() doubles it
            // asymmetrically. Centre a 1,048,576 m cube on the slab centre.
            const float kOceanRootSize = oceanRootSize;
            const BoundingBox waterBox(
                glm::vec3(-kOceanHalfExtent, kOceanDepth,
                          -kOceanHalfExtent),
                glm::vec3(kOceanHalfExtent, 0.0f, kOceanHalfExtent));
            const glm::vec3 waterCenter = waterBox.getCenter();
            transparentLayer.setMin(glm::vec3(
                -0.5f * kOceanRootSize,
                waterCenter.y - 0.5f * kOceanRootSize,
                -0.5f * kOceanRootSize));
            transparentLayer.setLength(kOceanRootSize);
            transparentLayer.reset();
            const Transformation waterModel(
                waterBox.getLength() * 0.5f, waterBox.getCenter(), 0, 0, 0);
            BoxDistanceFunction water(waterModel, kOceanTileSize);
            NormalBrush waterBrush(0, glm::vec3(0.5f));
            const auto waterStart = std::chrono::steady_clock::now();
            transparentLayer.apply(
                AddSignedDistanceOperation(), water, waterBrush, painter,
                kOceanTileSize, simplifier, transparentUpdateHandler,
                transparentDeleteHandler);
            std::cout << "\tMadeira.loadScene: water stamped in "
                      << std::chrono::duration<double>(
                             std::chrono::steady_clock::now() - waterStart)
                             .count()
                      << " s" << std::endl;

            // Headless benchmark load-time escape hatch (same contract as
            // Lisbon): skip only the CPU-heavy OSM inland water work. Only
            // lakes are stamped into the transparent layer; rivers were
            // painted into the opaque terrain above.
            if (!waterAreas->empty() && !skipInlandWater) {
                const auto inlandStart = std::chrono::steady_clock::now();
                const float radiusBoost = osmWaterRadiusBoost();
                const size_t stamped = stampInlandWater(
                    *waterAreas, *satellite, transparentLayer,
                    transparentUpdateHandler, transparentDeleteHandler,
                    radiusBoost, tileSize, simplifier);
                std::cout << "\tMadeira.loadScene: " << stamped
                          << " inland lakes stamped into water layer (+"
                          << radiusBoost << " m radius) in "
                          << std::chrono::duration<double>(
                                 std::chrono::steady_clock::now() - inlandStart)
                                 .count()
                          << " s" << std::endl;
            }
        }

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
        // South of Funchal, looking north across the island with Porto Santo
        // in the far right. The far plane covers the full 112 x 88 km crop.
        SceneCameraPose pose = makeSceneCameraPose(
            glm::vec3(-8'000.0f, 2'200.0f, 30'000.0f),
            5.0f, -7.0f, 0.0f);
        pose.farPlane = 180'000.0f;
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
                std::cerr << "MadeiraTerrain: forest layer '"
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

        // Match the terrain's 262,144 m root cube so the forest layers cover
        // the entire 112 x 88 km crop, including Porto Santo and the Desertas.
        const glm::vec3 mapCenter = mapBox.getCenter();
        const glm::vec3 rootMin(-0.5f * mapRootSize_,
                                mapCenter.y - 0.5f * mapRootSize_,
                                -0.5f * mapRootSize_);
        const float radius = 0.5f * glm::length(mapBox.getLength());
        const BoundingSphere mapVolume(mapBox.getCenter(), radius);

        sceneforest::BuildSettings settings =
            sceneforest::makeBuildSettings(forestFoliage_);
        settings.treeUvScale = glm::vec2(1.0f);
        // The mapped woodland covers the whole island, not a few grass
        // shelves, so the scene forest gets a much denser default budget than
        // the shared one: 13,100 per family = 39,300 instances on the 32 m
        // mapped woodland lattice. The shared-card renderer keeps one card set
        // per model, so this budget scales per-tree SDF/stamp work rather than
        // duplicating leaf-card geometry. Placement weights the budget by the
        // local OSM cover, so the solid laurisilva blocks are dense while the
        // thin strips stay sparse. 39,300 trees need roughly 20 GiB of CPU RSS
        // on the measured host; memorySafeTreesPerFamily() clamps the authored
        // 13,100/family default to a safe fraction of this host's RAM (and to
        // the measured 15,000-tree render ceiling), so a workstation is not
        // exhausted before the scene appears. The explicit
        // VULKAN_TREES_PER_FAMILY override still bypasses the guard for
        // density measurements. The environment still wins.
        if (std::getenv("VULKAN_TREES_PER_FAMILY") == nullptr &&
            std::getenv("VULKAN_NO_TREES") == nullptr) {
            settings.treesPerFamily =
                sceneforest::memorySafeTreesPerFamily(authoredTreesPerFamily_);
        }

        // The woodland mask loaded before the terrain stamp: placement is
        // restricted to the real laurisilva/plantation areas and the local
        // cover weights the groves. An empty mask keeps the procedural
        // placement.
        if (!forestAreas->mask().empty()) settings.forestMask = &forestAreas->mask();

        // Near-first: the loader camera orders the units by distance, so the
        // families inside its default view finish before the culled ones. The
        // placements, per-layer instance order and stamp work are unchanged.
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
        request.logName = "MadeiraForest";
        request.phaseName = "Madeira forest";
        request.rootMin = rootMin;
        request.rootSize = mapRootSize_;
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
            std::cout << "\t[MadeiraForest] synchronous forest build ("
                      << forestAssets_.instances << " instances)" << std::endl;
        }
    }

    // Finds the staged Copernicus tiles. The app may run from bin/ or from the
    // repository root; both locations are checked in the usual order.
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
                if (entry.path().extension() != ".tif") continue;
                tiles.push_back(entry.path().string());
            }
            if (!tiles.empty()) {
                std::sort(tiles.begin(), tiles.end());
                return tiles;
            }
        }
        return {};
    }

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
    int utmZone_ = 0;
    int authoredTreesPerFamily_ = 13100;
    bool forestEnabled_ = true;
};
