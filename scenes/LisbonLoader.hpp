#pragma once

#include <iostream>

#include "SceneLoaderCallback.hpp"
#include "../space/Octree.hpp"

#include "../sdf/primitives/BoxDistanceFunction.hpp"
#include "../sdf/primitives/OctreeDifferenceFunction.hpp"
#include "../sdf/primitives/SatelliteDistance.hpp"
#include "../sdf/operations/AddSignedDistanceOperation.hpp"
#include "../sdf/operations/IntersectedDistanceFunction.hpp"

#include "../painters/brush/LandBrush.hpp"
#include "../painters/brush/NormalBrush.hpp"
#include "../painters/textureCoordinates/TriplanarMappingPainter.hpp"

// Lisbon scene: a real, satellite-derived elevation raster around the city.
//
// The 500x500 crop comes from the Copernicus GLO-30 DEM, reprojected to
// UTM 29N (EPSG:32629) on a 30 m grid, so the world units are metres and one
// raster pixel is exactly one 30 m octree tile. The raster encodes elevation
// linearly between kMinElevation and kMaxElevation, with sea/river cells
// flattened to a -5 m seabed for the water layer (see heightmaps/README.md).
//
// SatelliteDistance turns the image into an infinite height field; intersecting
// it with the map box makes the octree domain finite, exactly like
// OpenWorldLoader's terrain clip. Layer 0 is opaque terrain and layer 1 is the
// Tagus/Atlantic water volume; the remaining default layers stay empty for
// brushes.
class LisbonLoader : public SceneLoaderCallback {
public:
    // Downloaded crop: 500x500 pixels at 30 m -> 15 km x 15 km.
    static constexpr int kImageWidth = 500;
    static constexpr int kImageHeight = 500;
    static constexpr float kPixelSize = 30.0f;                     // metres
    static constexpr float kHalfExtent = 0.5f * kPixelSize * kImageWidth;  // 7,500 m
    // PNG encoding range (16-bit normalized): pixel 0 = -20 m, 65535 = 230 m.
    // Sea/river cells are prepared as a flat -5 m seabed so layer 1 has depth.
    static constexpr float kMinElevation = -20.0f;
    static constexpr float kMaxElevation = 230.0f;
    // Vertical clip around Lisbon's terrain (sea level to ~217 m).
    static constexpr float kMinY = -100.0f;
    static constexpr float kMaxY = 800.0f;
    static constexpr const char *kImagePath = "heightmaps/lisbon/lisbon_30m.png";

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

        Simplifier simplifier(0.05f);
        LandBrush landBrush;
        TriplanarMappingPainter painter;

        const BoundingBox mapBox(
            glm::vec3(-kHalfExtent, kMinY, -kHalfExtent),
            glm::vec3(kHalfExtent, kMaxY, kHalfExtent));

        std::cout << "\tLisbon.loadScene: satellite heightmap from " << kImagePath
                  << " (" << kImageWidth << "x" << kImageHeight << ", "
                  << kPixelSize << " m/pixel)" << std::endl;

        SatelliteDistance satellite(kImagePath, mapBox, kMinElevation, kMaxElevation);
        if (!satellite.isLoaded()) {
            std::cerr << "LisbonLoader: " << satellite.error()
                      << " (run from bin/ or keep heightmaps/ next to it)" << std::endl;
            return;
        }

        // The raster's ground sample is the minimum tile the image can resolve.
        const float tileSize = satellite.tileSize();
        std::cout << "\tLisbon.loadScene: terrain clip " << 2.0f * kHalfExtent
                  << " m square, tileSize " << tileSize << " m" << std::endl;

        // The heightmap is infinite; the box makes the landscape finite so the
        // octree has a bounded domain (same construction as OpenWorldLoader).
        const Transformation mapModel(mapBox.getLength() * 0.5f,
                                      mapBox.getCenter(), 0, 0, 0);
        BoxDistanceFunction mapBoundary(mapModel, tileSize);
        IntersectedDistanceFunction terrain(satellite, mapBoundary);

        opaqueLayer.apply(AddSignedDistanceOperation(), terrain, landBrush,
                          painter, tileSize, simplifier,
                          opaqueUpdateHandler, opaqueDeleteHandler);

        if (transparentPtr != nullptr) {
            std::cout << "\tLisbon.loadScene: water" << std::endl;
            Octree &transparentLayer = *transparentPtr;

            // The DEM crop lowers sea and river cells to a flat -5 m seabed
            // (see heightmaps/README.md), so this volume has depth below the
            // y = 0 water plane. Subtracting the opaque terrain gives an exact
            // shoreline. The box shares the terrain's X/Z extent so its side
            // walls are flush with the map boundary instead of leaving a gap.
            const float bias = tileSize * 2.0f;
            BoundingBox waterBox = mapBox;
            waterBox.setMinY(kMinY);
            waterBox.setMaxY(0.0f);

            NormalBrush waterBrush(0, glm::vec3(0.5f, 0.5f, 0.5f));
            OctreeDifferenceFunction water(&opaqueLayer, waterBox, bias);
            transparentLayer.apply(AddSignedDistanceOperation(), water,
                                   waterBrush, painter, tileSize, simplifier,
                                   transparentUpdateHandler,
                                   transparentDeleteHandler);
        }
    }

    SceneCameraPose cameraPose() const override {
        // High over the Tagus estuary, looking north across Lisbon. The 40 km
        // far plane keeps the whole 15 km map visible from the river.
        SceneCameraPose pose = makeSceneCameraPose(
            glm::vec3(0.0f, 1'100.0f, 0.82f * kHalfExtent),
            0.0f, -14.0f, 0.0f);
        pose.farPlane = 40960.0f;
        return pose;
    }
};
