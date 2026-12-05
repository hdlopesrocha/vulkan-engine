#pragma once

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include "../math/geometry/BoundingBox.hpp"
#include "../painters/brush/LandBrush.hpp"
#include "../painters/brush/NormalBrush.hpp"
#include "../painters/textureCoordinates/TriplanarMappingPainter.hpp"
#include "../sdf/operations/AddSignedDistanceOperation.hpp"
#include "../sdf/operations/IntersectedDistanceFunction.hpp"
#include "../sdf/primitives/BoxDistanceFunction.hpp"
#include "../sdf/primitives/SatelliteDistance.hpp"
#include "../space/Octree.hpp"
#include "../space/Simplifier.hpp"
#include "MadeiraGeoreference.hpp"
#include "SceneLoaderCallback.hpp"

// Madeira archipelago scene: Madeira, the Desertas and Porto Santo.
//
// The three Copernicus GLO-30 DSM tiles in heightmaps/madeira/ are opened one
// by one through GDAL (plain GeoTIFFs; no /vsizip wrapper), the VRT mosaic is
// warped to UTM zone 28N (EPSG:32628) and read as a 112 x 88 km grid at 200 m.
// Layer 0 is the terrain; layer 1 is the Atlantic slab from the seabed up to
// y = 0. Madeira opts out of the app-global biome tree layers: the synthetic
// forest does not match this real terrain.
class MadeiraLoader : public SceneLoaderCallback {
public:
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
        const LandBrush landBrush;
        const TriplanarMappingPainter painter;

        const BoundingBox mapBox(
            glm::vec3(-madeira::kExtentX, madeira::kMinY, -madeira::kExtentZ),
            glm::vec3(madeira::kExtentX, madeira::kMaxY, madeira::kExtentZ));

        const std::vector<std::string> sources = heightmapSources();
        std::cout << "\tMadeira.loadScene: GDAL heightmap "
                  << sources.size() << " source(s) ("
                  << 2.0f * madeira::kExtentX << " x "
                  << 2.0f * madeira::kExtentZ << " m, "
                  << madeira::kPixelSize << " m/pixel)" << std::endl;
        if (sources.empty()) {
            std::cerr << "MadeiraLoader: no GeoTIFF tiles under "
                      << madeira::kHeightmapDirectory
                      << " (run scripts/fetch_madeira_dem.sh)" << std::endl;
            return;
        }

        SatelliteDistance satellite(
            sources, mapBox,
            glm::dvec2(madeira::kCenterEasting, madeira::kCenterNorthing),
            madeira::kTargetSrs, madeira::kPixelSize,
            madeira::kMinElevation, madeira::kMaxElevation);
        if (!satellite.isLoaded()) {
            std::cerr << "MadeiraLoader: " << satellite.error() << std::endl;
            return;
        }

        const float tileSize = satellite.tileSize();
        // Centre the cube on the map-box centre so the box sphere fits and
        // Octree::expand() does not double the root.
        const glm::vec3 mapCenter = mapBox.getCenter();
        opaqueLayer.setMin(glm::vec3(-0.5f * madeira::kMapRootSize,
                                     mapCenter.y -
                                         0.5f * madeira::kMapRootSize,
                                     -0.5f * madeira::kMapRootSize));
        opaqueLayer.setLength(madeira::kMapRootSize);
        opaqueLayer.reset();

        const Transformation mapModel(mapBox.getLength() * 0.5f,
                                      mapBox.getCenter(), 0, 0, 0);
        BoxDistanceFunction mapBoundary(mapModel, tileSize);
        IntersectedDistanceFunction terrain(satellite, mapBoundary);

        const auto terrainStart = std::chrono::steady_clock::now();
        opaqueLayer.apply(AddSignedDistanceOperation(), terrain, landBrush,
                          painter, tileSize, simplifier, opaqueUpdateHandler,
                          opaqueDeleteHandler);
        std::cout << "\tMadeira.loadScene: terrain stamped in "
                  << std::chrono::duration<double>(
                         std::chrono::steady_clock::now() - terrainStart)
                         .count()
                  << " s" << std::endl;

        if (transparentPtr != nullptr) {
            Octree &transparentLayer = *transparentPtr;
            // The Atlantic must reach the far plane in every direction; the
            // 112 x 88 km terrain crop is much smaller than the visible ocean.
            // A 400 km square at 2 km leaves is a flat, cheap surface and
            // keeps the map-box edge out of the frame.
            constexpr float kOceanHalfExtent = 200'000.0f;
            constexpr float kOceanTileSize = 2'000.0f;
            constexpr float kOceanDepth = -2'000.0f;
            const BoundingBox waterBox(
                glm::vec3(-kOceanHalfExtent, kOceanDepth,
                          -kOceanHalfExtent),
                glm::vec3(kOceanHalfExtent, 0.0f, kOceanHalfExtent));
            // A 480 km square has a 339 km bounding-sphere radius; the root
            // cube must contain that sphere or Octree::expand() doubles it
            // asymmetrically. Centre a 1,048,576 m cube on the slab centre.
            constexpr float kOceanRootSize = 1'048'576.0f;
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
        }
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

private:
    // Finds the staged Copernicus tiles. The app may run from bin/ or from the
    // repository root; both locations are checked in the usual order.
    static std::vector<std::string> heightmapSources() {
        constexpr const char *kDirectories[] = {
            madeira::kHeightmapDirectory,
            "bin/heightmaps/madeira",
            "../heightmaps/madeira",
        };
        namespace fs = std::filesystem;
        for (const char *directory : kDirectories) {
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
};
