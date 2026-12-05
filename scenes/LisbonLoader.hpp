#pragma once

#include <algorithm>
#include <chrono>
#include <iostream>
#include <string>
#include <vector>

#include "CristoReiModel.hpp"
#include "LisbonGeoreference.hpp"
#include "Ponte25AbrilModel.hpp"
#include "SceneLoaderCallback.hpp"
#include "../space/Octree.hpp"
#include "../space/Simplifier.hpp"
#include "../tree/TreeHandler.hpp"
#include "../utils/TreeImpostor.hpp"

#include "../sdf/primitives/BoxDistanceFunction.hpp"
#include "../sdf/primitives/SatelliteDistance.hpp"
#include "../sdf/operations/AddSignedDistanceOperation.hpp"
#include "../sdf/operations/IntersectedDistanceFunction.hpp"

#include "../painters/brush/LandBrush.hpp"
#include "../painters/brush/NormalBrush.hpp"
#include "../painters/textureCoordinates/TriplanarMappingPainter.hpp"

// Lisbon scene: the wide satellite DEM around the city, the Tagus/Atlantic
// water volume, and two per-scene landmark layers.
//
// Terrain is a 40 x 50 km UTM 29N crop built from the EU-DEM tiles under
// heightmaps/ (see scripts/build_lisbon_dem.sh) and read through libgdal. The
// same GeoTIFF supplies the ground height under Cristo Rei; the bridge is
// placed from the real tower coordinates and its documented 355.2-degree
// bearing.
//
// Layer contract:
//   0 opaque terrain, 1 transparent water, 2 video (empty),
//   3..11 app-global biome trees,
//   "Cristo Rei" and "Ponte 25 de Abril" appended by MyApp for Lisbon loads.
// The landmark layers are stamped into the octrees the loader finds by name
// through SceneLoaderCallback::setSceneLayers(); they are disabled and carry
// a near/far impostor, exactly like the global tree layers, so the raymarch
// table keeps their real SDF resident while the billboard covers the distance.
class LisbonLoader : public SceneLoaderCallback {
public:
    static constexpr const char *kCristoReiLayerName = "Cristo Rei";
    static constexpr const char *kBridgeLayerName = "Ponte 25 de Abril";

    // Impostor hand-off radii. The bridge is 2.3 km long and is looked at from
    // across the Tagus (1-3 km), so it keeps its real SDF much farther than
    // the default tree distance.
    static constexpr float kCristoReiImpostorDistance = 1'400.0f;
    static constexpr float kBridgeImpostorDistance = 7'000.0f;

    void setSceneLayers(const std::vector<SceneLayerInfo> &layers) override {
        cristoReiIndex_ = -1;
        bridgeIndex_ = -1;
        for (size_t i = 0; i < layers.size(); ++i) {
            if (layers[i].name == kCristoReiLayerName) cristoReiIndex_ = i;
            else if (layers[i].name == kBridgeLayerName) bridgeIndex_ = i;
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
        const LandBrush landBrush;
        const TriplanarMappingPainter painter;

        const BoundingBox mapBox(
            glm::vec3(-lisbon::kExtentX, lisbon::kMinY, -lisbon::kExtentZ),
            glm::vec3(lisbon::kExtentX, lisbon::kMaxY, lisbon::kExtentZ));

        std::cout << "\tLisbon.loadScene: GDAL heightmap "
                  << lisbon::kHeightmapPath << " (" << lisbon::kImageWidth
                  << "x" << lisbon::kImageHeight << ", " << lisbon::kPixelSize
                  << " m/pixel, " << 2.0f * lisbon::kExtentX << " x "
                  << 2.0f * lisbon::kExtentZ << " m)" << std::endl;

        SatelliteDistance satellite(lisbon::kHeightmapPath, mapBox,
                                    lisbon::kMinElevation,
                                    lisbon::kMaxElevation);
        if (!satellite.isLoaded()) {
            std::cerr << "LisbonLoader: " << satellite.error()
                      << " (run scripts/build_lisbon_dem.sh; run from bin/ or "
                         "keep heightmaps/ next to it)" << std::endl;
            return;
        }

        const float tileSize = satellite.tileSize();
        std::cout << "\tLisbon.loadScene: terrain tileSize " << tileSize << " m"
                  << std::endl;

        const Transformation mapModel(mapBox.getLength() * 0.5f,
                                      mapBox.getCenter(), 0, 0, 0);
        BoxDistanceFunction mapBoundary(mapModel, tileSize);
        IntersectedDistanceFunction terrain(satellite, mapBoundary);
        // Keep the octree root a tight power-of-two cube around the map. The
        // default incremental expansion starts at 30 m and can overshoot to a
        // 122 km cube for this 40 x 50 km box, which wastes raymarch nodes and
        // forces the per-layer budget path.
        constexpr float kMapRootSize = 65'536.0f;
        opaqueLayer.setMin(glm::vec3(-0.5f * kMapRootSize));
        opaqueLayer.setLength(kMapRootSize);
        opaqueLayer.reset();
        if (transparentPtr != nullptr) {
            transparentPtr->setMin(glm::vec3(-0.5f * kMapRootSize));
            transparentPtr->setLength(kMapRootSize);
            transparentPtr->reset();
        }
        const auto terrainStart = std::chrono::steady_clock::now();
        opaqueLayer.apply(AddSignedDistanceOperation(), terrain, landBrush,
                          painter, tileSize, simplifier, opaqueUpdateHandler,
                          opaqueDeleteHandler);
        std::cout << "\tLisbon.loadScene: terrain stamped in "
                  << std::chrono::duration<double>(
                         std::chrono::steady_clock::now() - terrainStart).count()
                  << " s" << std::endl;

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
        }

        stampLandmarks(octrees, updateHandlers, deleteHandlers);
    }

    std::vector<LayerImpostorBinding> layerImpostors() const override {
        std::vector<LayerImpostorBinding> bindings;
        if (cristoReiImpostor_ && cristoReiIndex_ >= 0) {
            bindings.push_back(
                {cristoReiIndex_, cristoReiImpostor_, true});
        }
        if (bridgeImpostor_ && bridgeIndex_ >= 0)
            bindings.push_back({bridgeIndex_, bridgeImpostor_, true});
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

private:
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

        (void)updateHandlers;
        (void)deleteHandlers;
    }

    size_t cristoReiIndex_ = static_cast<size_t>(-1);
    size_t bridgeIndex_ = static_cast<size_t>(-1);
    std::shared_ptr<LayerImpostor> cristoReiImpostor_;
    std::shared_ptr<LayerImpostor> bridgeImpostor_;
};
