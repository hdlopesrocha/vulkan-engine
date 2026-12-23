#pragma once

#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"

#include <algorithm>
#include <iostream>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "src/world/scenes/InfiniteTerrainListener.hpp"
#include "src/world/scenes/Scene.hpp"
#include "src/world/scenes/SceneContentBuilder.hpp"
#include "src/world/scenes/TestObjectCatalog.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/core/io/DocumentJson.hpp"

// Additional content used by the full procedural loader's terrain/water/fire/
// road sections (the shared catalogue lives in TestObjectCatalog.hpp).
#include "src/core/settings/Settings.hpp"
#include "src/core/math/HeightMap.hpp"
#include "src/core/math/GradientPerlinSurface.hpp"
#include "src/geometry/sdf/primitives/HeightMapDistanceFunction.hpp"
#include "src/geometry/octree/OctreeDifferenceFunction.hpp"
#include "src/geometry/sdf/primitives/RoadSpline.hpp"
#include "src/geometry/sdf/primitives/RoadDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/TriangleStripDistanceFunction.hpp"
#include "src/geometry/sdf/operations/DeleteSignedDistanceOperation.hpp"
#include "src/geometry/sdf/operations/PaintSignedDistanceOperation.hpp"
#include "src/geometry/sdf/operations/IntersectedDistanceFunction.hpp"
#include "src/geometry/sdf/operations/SubtractedDistanceFunction.hpp"
#include "src/geometry/brushes/brush/LandBrush.hpp"
#include "src/geometry/brushes/brush/NormalBrush.hpp"

class Settings;

// Full procedural scene loader: terrain/water/fire/road content plus the
// shared TestShape catalogue. The catalogue itself lives in
// TestObjectCatalog.hpp so the Test scene builder can use it independently.
class HeightmapIslandTerrain : public SceneContentBuilder, public TestObjectCatalog {
public:
    // Main keeps the historical 100 m texture cycle (uvScale 0.01); every other
    // built-in scene uses the real-world 1 m cycle.
    HeightmapIslandTerrain() { setPainterScale(0.01f); }
    explicit HeightmapIslandTerrain(Settings* settings) : settings_(settings) {
        setPainterScale(0.01f);
    }
    void setSettings(Settings* settings) { settings_ = settings; }

    // Live camera-following terrain. The host keeps this loader alive for the
    // tab and subscribes the handler while the tab is active, so camera-move
    // events can extend the finite Main map without bounds.
    IEventHandler* eventHandler() override {
        return infiniteTerrainListener_.get();
    }
    void rebindEventHandlers(
        const std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
        const std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override {
        if (!infiniteTerrainListener_) return;
        Octree::OctreeNodeDataHandler updateHandler =
            updateHandlers.empty() ? Octree::OctreeNodeDataHandler{} : updateHandlers[0];
        Octree::OctreeNodeDataHandler deleteHandler =
            deleteHandlers.empty() ? Octree::OctreeNodeDataHandler{} : deleteHandlers[0];
        infiniteTerrainListener_->setLayerHandlers(std::move(updateHandler),
                                                   std::move(deleteHandler));
    }
    Octree* eventLayerOctree() const override {
        return infiniteTerrainListener_ ? &infiniteTerrainListener_->opaqueLayer()
                                        : nullptr;
    }
    bool hasPendingEvents() const override {
        return infiniteTerrainListener_ && infiniteTerrainListener_->hasPending();
    }
    std::vector<size_t> processPendingEvents() override {
        if (!infiniteTerrainListener_ || !infiniteTerrainListener_->applyPending())
            return {};
        // HeightmapIslandTerrain only adds terrain to the opaque layer (0).
        return {0};
    }

    SceneCameraPose cameraPose() const override {
        // Wide procedural-map view: same start pose the app used before the
        // the old scene classes owned camera selection.
        return makeSceneCameraPose(glm::vec3(-512.0f, 2048.0f, 0.0f),
                                   -90.0f, 0.0f, 0.0f);
    }

    void loadScene(
        std::vector<Octree*>& octrees,
        std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
        std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers
        ) override {
        // Dynamic layers: layer 0 = opaque terrain, layer 1 = transparent
        // water when present. Extra layers start empty (brushes populate them).
        if (octrees.empty() || !octrees[0]) return;
        Octree& opaqueLayer = *octrees[0];
        Octree::OctreeNodeDataHandler opaqueUpdateHandler;
        Octree::OctreeNodeDataHandler opaqueDeleteHandler;
        if (!updateHandlers.empty()) opaqueUpdateHandler = updateHandlers[0];
        if (!deleteHandlers.empty()) opaqueDeleteHandler = deleteHandlers[0];
        Octree* transparentPtr = octrees.size() > 1 ? octrees[1] : nullptr;
        
        Octree::OctreeNodeDataHandler transparentUpdateHandler;
        Octree::OctreeNodeDataHandler transparentDeleteHandler;
        if (updateHandlers.size() > 1) transparentUpdateHandler = updateHandlers[1];
        if (deleteHandlers.size() > 1) transparentDeleteHandler = deleteHandlers[1];
        const bool hasTransparent = (transparentPtr != nullptr);
        Octree& transparentLayer = hasTransparent ? *transparentPtr : opaqueLayer;

        Octree::OctreeNodeDataHandler videoUpdateHandler = opaqueUpdateHandler;
        Octree::OctreeNodeDataHandler videoDeleteHandler = opaqueDeleteHandler;
        if (updateHandlers.size() > 2) videoUpdateHandler = updateHandlers[2];
        if (deleteHandlers.size() > 2) videoDeleteHandler = deleteHandlers[2];

        // Phase 0 L7: one scoped line per loader phase. The biome trees are
        // app-global now (GlobalTrees) and log their own placement/bake/stamp
        // phases, so this covers only the terrain/water/catalogue track.
        const auto loadPhaseStart = std::chrono::steady_clock::now();
        auto loadPhaseLast = loadPhaseStart;
        auto logLoadPhase = [&](const char* phase) {
            const auto now = std::chrono::steady_clock::now();
            const double ms = std::chrono::duration<double, std::milli>(
                now - loadPhaseLast).count();
            std::cout << "[load] " << phase << " " << ms << " ms" << std::endl;
            loadPhaseLast = now;
        };

        int tileSize = 16;
        int height = 2048;
        glm::vec3 mapCenter(0.0f);
        float noiseFrequency = 1.0f / (256.0f * static_cast<float>(tileSize));
        float noiseOffset = -64.0f;
        float waterLevel = 0.0f;
        bool infiniteTerrainEnabled = true;

        // The built-in scene definition lives in assets/scenes/main.vkscene;
        // read its builder parameters so editing the document changes the
        // generated island without touching this code.
        if (const SceneDocument* document = sceneDocument()) {
            if (const geojson::Value* terrain = document->configMember("terrain");
                terrain && terrain->isObject()) {
                double number = 0.0;
                if (documentJsonReadNumber(*terrain, "tileSize", number))
                    tileSize = std::max(1, static_cast<int>(std::llround(number)));
                if (documentJsonReadNumber(*terrain, "height", number))
                    height = std::max(1, static_cast<int>(std::llround(number)));
                if (documentJsonReadNumber(*terrain, "frequency", number) && number > 0.0)
                    noiseFrequency = static_cast<float>(number);
                else
                    noiseFrequency = 1.0f / (256.0f * static_cast<float>(tileSize));
                if (documentJsonReadNumber(*terrain, "offset", number))
                    noiseOffset = static_cast<float>(number);
                documentJsonReadVec3(documentJsonMember(*terrain, "mapCenter"), mapCenter);
            }
            double number = 0.0;
            if (documentJsonReadNumber(document->sceneConfiguration, "waterLevel", number))
                waterLevel = static_cast<float>(number);
            if (const geojson::Value* infinite =
                    document->configMember("infiniteTerrain");
                infinite && infinite->isObject()) {
                bool enabled = infiniteTerrainEnabled;
                if (documentJsonReadBool(*infinite, "enabled", enabled))
                    infiniteTerrainEnabled = enabled;
            }
        }

        // The map is a ball. Using the old square map's half-width as the
        // radius keeps the same 8 km span and terrain-node budget while the
        // island itself becomes round.
        float mapRadius = 4096.0f;
        if (const SceneDocument* document = sceneDocument()) {
            if (const geojson::Value* terrain = document->configMember("terrain");
                terrain && terrain->isObject()) {
                double number = 0.0;
                if (documentJsonReadNumber(*terrain, "mapRadius", number) && number > 0.0)
                    mapRadius = static_cast<float>(number);
            }
        }
        BoundingSphere mapBoundingVolume =
            BoundingSphere(mapCenter, mapRadius);

        {
            std::cout << "\tGradientPerlinSurface"<< std::endl;
            GradientPerlinSurface heightFunction =
                GradientPerlinSurface(height, noiseFrequency, noiseOffset);
            std::cout << "\tHeightMap"<< std::endl;
            // HeightMap is still a BoundingBox: the sphere only contributes
            // the sampling domain, the terrain clip below is the sphere.
            HeightMap heightMap = HeightMap(heightFunction, BoundingBox(mapBoundingVolume), tileSize);
            std::cout << "\tHeightMapDistanceFunction"<< std::endl;
            // The heightmap SDF is infinite. Finite landscapes are expressed
            // as intersections with clip shapes below, all sharing this
            // heightmap and the land material.
            HeightMapDistanceFunction heightMapFunction = HeightMapDistanceFunction(&heightMap);
            LandBrush landBrush;
            // Main terrain keeps the historical 100 m texture cycle.
            TriplanarMappingPainter painter(glm::vec2(0.01f));

            // Main terrain: the infinite heightmap limited to the map ball.
            {
                std::cout << "\topaqueLayer.add(heightmap ^ mapBoundingVolume)"<< std::endl;
                Transformation model = Transformation(mapBoundingVolume, 0, 0, 0);
                SphereDistanceFunction sphere = SphereDistanceFunction(model, tileSize);
                IntersectedDistanceFunction function = IntersectedDistanceFunction(heightMapFunction, sphere);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, landBrush, painter, tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
            }
        }
        logLoadPhase("terrain");
        glm::vec3 minTestObject(1500.0f, 0.0f, 500.0f);
        glm::vec3 lenTestObject(512.0f);
        if (const SceneDocument* document = sceneDocument()) {
            if (const geojson::Value* catalogue =
                    document->configMember("testCatalogue");
                catalogue && catalogue->isObject()) {
                documentJsonReadVec3(documentJsonMember(*catalogue, "origin"),
                                  minTestObject);
                documentJsonReadVec3(documentJsonMember(*catalogue, "objectSize"),
                                  lenTestObject);
            }
        }
        {
            std::cout << "\topaqueLayer.add(box)"<< std::endl;
            Transformation model = Transformation(BoundingBox(minTestObject, lenTestObject), 0, 0, 0);
            BoxDistanceFunction function = BoxDistanceFunction(model, tileSize);
            opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(0), TriplanarMappingPainter(glm::vec2(0.01f)), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }

        {
            std::cout << "\topaqueLayer.add(sphere)"<< std::endl;
            Transformation model = Transformation(BoundingSphere(minTestObject+3.0f*lenTestObject/4.0f, 256), 0, 0, 0);
            SphereDistanceFunction function = SphereDistanceFunction(model, tileSize);
            opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(5), TriplanarMappingPainter(glm::vec2(0.01f)), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }

        {
            std::cout << "\topaqueLayer.del(sphere)"<< std::endl;
            Transformation model = Transformation(BoundingSphere(minTestObject+lenTestObject, 128), 0, 0, 0);
            SphereDistanceFunction function = SphereDistanceFunction(model, tileSize);
            opaqueLayer.apply(DeleteSignedDistanceOperation(), function, SimpleBrush(20), TriplanarMappingPainter(glm::vec2(0.01f)), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }

        {
            std::cout << "\topaqueLayer.del(sphere)"<< std::endl;
            Transformation model = Transformation(BoundingSphere(minTestObject+3.0f*lenTestObject/4.0f, 128), 0, 0, 0);
            SphereDistanceFunction function = SphereDistanceFunction(model, tileSize);
            opaqueLayer.apply(DeleteSignedDistanceOperation(), function, SimpleBrush(4), TriplanarMappingPainter(glm::vec2(0.01f)), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }
        
        {
            Transformation model = Transformation();
            std::cout << "\topaqueLayer.del(capsule)"<< std::endl;
            CapsuleDistanceFunction function(
                glm::vec3(0,0, -3000), 
                glm::vec3(0,500,0), 
                128.0f, 
                model, 
                tileSize
            );
            PerlinDistortDistanceEffect distortedFunction = PerlinDistortDistanceEffect(
                function, 
                64.0f, 
                0.1f/32.0f, 
                kEffectOffset, 
                kEffectBrightness, 
                kEffectContrast, 
                model, 
                tileSize
            );
            opaqueLayer.apply(DeleteSignedDistanceOperation(), distortedFunction, SimpleBrush(7), TriplanarMappingPainter(glm::vec2(0.01f)), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }
        logLoadPhase("props");

        if (hasTransparent) {
            std::cout << "\ttransparentLayer.add(sphere)"<< std::endl;
            glm::vec3 center = glm::vec3(1500+512.0f,512.0f,500+512.0f);
            Transformation model = Transformation(BoundingSphere(center, 64), 0, 0, 0);
            SphereDistanceFunction function = SphereDistanceFunction(model, tileSize);
            transparentLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(1), TriplanarMappingPainter(glm::vec2(0.01f)), tileSize, simplifier, transparentUpdateHandler, transparentDeleteHandler);
        }

        if (hasTransparent) {
            std::cout << "\ttransparentLayer.add(sphere)"<< std::endl;
            glm::vec3 center = glm::vec3(1500+256.0f,256.0f,500+512.0f + 256.0f);
            Transformation model = Transformation(BoundingSphere(center, 128), 0, 0, 0);
            SphereDistanceFunction function = SphereDistanceFunction(model, tileSize);
            transparentLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(2), TriplanarMappingPainter(glm::vec2(0.01f)), tileSize, simplifier, transparentUpdateHandler, transparentDeleteHandler);
        }

        {
            std::cout << "\topaqueLayer.add(box)"<< std::endl;
            glm::vec3 min = glm::vec3(1500,0,-1000);
            glm::vec3 len = glm::vec3(512.0f);
            Transformation model = Transformation(BoundingBox(min,min+len), 0, 0, 0);
            BoxDistanceFunction function = BoxDistanceFunction(model, tileSize);
            opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(0), TriplanarMappingPainter(glm::vec2(0.01f)), tileSize*4, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }
        
        {
            std::cout << "\topaqueLayer.add(box)"<< std::endl;
            glm::vec3 min = glm::vec3(2500,0,-1000);
            glm::vec3 len = glm::vec3(512.0f);
            Transformation model = Transformation(BoundingBox(min,min+len), 0, 0, 0);
            BoxDistanceFunction function = BoxDistanceFunction(model, tileSize);
            opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(0), TriplanarMappingPainter(glm::vec2(0.01f)), tileSize*0.25, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }
        logLoadPhase("objects");
    
        if (hasTransparent) {
            std::cout << "\ttransparentLayer.add(water)"<< std::endl;
            const float bias = tileSize*2.0;
            // Sea = map ball clipped to the water plane, minus the opaque
            // terrain. The sphere keeps the shoreline round; the flat-topped
            // box stops the difference from wrapping a water dome over the
            // island (the ball's upper half is air, not sea).
            const BoundingSphere waterVolume(mapBoundingVolume.center,
                                             mapBoundingVolume.radius - bias);
            const glm::vec3 mapMin =
                mapBoundingVolume.center - glm::vec3(mapBoundingVolume.radius);
            const BoundingBox seaLevelBox(
                glm::vec3(mapMin.x, mapMin.y, mapMin.z),
                glm::vec3(mapBoundingVolume.center.x + mapBoundingVolume.radius,
                          waterLevel,
                          mapBoundingVolume.center.z + mapBoundingVolume.radius));
            Transformation seaModel(seaLevelBox, 0, 0, 0);
            BoxDistanceFunction seaLevel(seaModel, tileSize);
            OctreeDifferenceFunction belowTerrain(&opaqueLayer, waterVolume, bias);
            IntersectedDistanceFunction function(belowTerrain, seaLevel);
            NormalBrush waterBrush = NormalBrush(
                0, 
                glm::vec3(0.5f, 0.5f, 0.5f)
            );
            transparentLayer.apply(AddSignedDistanceOperation(), function, waterBrush, TriplanarMappingPainter(glm::vec2(0.01f)), tileSize, simplifier, transparentUpdateHandler, transparentDeleteHandler);
        }
        logLoadPhase("water");


        glm::vec3 fireSpotPosition(0.0f, 64.0f, 0.0f);
        float fireRadius = 128.0f;
        float fireSpotRadius = 256.0f;
        if (const SceneDocument* document = sceneDocument()) {
            if (const geojson::Value* fire = document->configMember("fire");
                fire && fire->isObject()) {
                documentJsonReadVec3(documentJsonMember(*fire, "position"),
                                  fireSpotPosition);
                double value = 0.0;
                if (documentJsonReadNumber(*fire, "radius", value) && value > 0.0)
                    fireRadius = static_cast<float>(value);
                if (documentJsonReadNumber(*fire, "spotRadius", value) && value > 0.0)
                    fireSpotRadius = static_cast<float>(value);
            }
        }
        

        {
            std::cout << "\topaqueLayer.add(fire)"<< std::endl;
            Transformation model = Transformation(BoundingSphere(fireSpotPosition, fireRadius), 0, 0, 0);
            SphereDistanceFunction function = SphereDistanceFunction(model, tileSize);
            opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(4), TriplanarMappingPainter(glm::vec2(0.01f)), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }


        {
            std::cout << "\topaqueLayer.add(fireSpot)"<< std::endl;

            BoundingSphere outSphere = BoundingSphere(fireSpotPosition, fireSpotRadius);
            BoundingSphere inSphere = BoundingSphere(fireSpotPosition, fireSpotRadius*0.75f);
            BoundingBox cutBox = BoundingBox(fireSpotPosition - glm::vec3(fireSpotRadius), fireSpotPosition + glm::vec3(fireSpotRadius));
            cutBox.setMaxY(cutBox.getMaxY() - 0.75f * fireSpotRadius);
            Transformation sphereModel(outSphere, 0, 0, 0);
            Transformation boxModel(cutBox, 0, 0, 0);
            SphereDistanceFunction outSphereFunc(outSphere, tileSize);
            SphereDistanceFunction inSphereFunc(inSphere, tileSize);
            BoxDistanceFunction boxFunc(boxModel, tileSize);
            IntersectedDistanceFunction intersectFunc(outSphereFunc, boxFunc);
            SubtractedDistanceFunction fireSpotFunc(intersectFunc, inSphereFunc);
            PerlinDistortDistanceEffect effectFunc(fireSpotFunc, 32.0f, 0.1f/32.0f, kEffectOffset, kEffectBrightness, kEffectContrast, sphereModel, tileSize);
            opaqueLayer.apply(AddSignedDistanceOperation(), effectFunc,
                                SimpleBrush(14), TriplanarMappingPainter(glm::vec2(0.01f)),
                                tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
            
        }
        logLoadPhase("fire+road");

        float ringTileSize = tileSize * 0.125f;

        if (hasTransparent) {
            std::cout << "\ttransparentLayer.add(disk)" << std::endl;
            const glm::vec3 diskCenter(0.0f, 512.0f, 0.0f);
            const glm::vec3 diskDim(1024.0f, 16.0f, 1024.0f);
            // A 512 m radius sphere clipped by a 24 m thick slab: the
            // intersection is a flat disk, not a ball.
            const BoundingSphere sphere(diskCenter, diskDim.x * 0.5f);
            const BoundingBox box(diskCenter - 0.5f * diskDim,
                                  diskCenter + 0.5f * diskDim);
            const Transformation sphereModel(sphere, 0, 0, 0);
            const Transformation boxModel(box, 0, 0, 0);
            // IntersectedDistanceFunction references its operands; keep them
            // alive until apply() returns (temporary operands dangle here).
            SphereDistanceFunction sphereFunction(sphereModel, ringTileSize);
            BoxDistanceFunction boxFunction(boxModel, ringTileSize);
            IntersectedDistanceFunction function(sphereFunction, boxFunction);
            transparentLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(1), TriplanarMappingPainter(glm::vec2(0.01f)), ringTileSize, simplifier, transparentUpdateHandler, transparentDeleteHandler);
        }
   

        logLoadPhase("triangle strips");

        {
            std::cout << "\topaqueLayer.paint(box)"<< std::endl;
            glm::vec3 min = glm::vec3(2500+128,256-128,-1000+128);
            glm::vec3 len = glm::vec3(256.0f, 512.0f, 512.0f);
            Transformation model = Transformation(BoundingBox(min,min+len), 0, 0, 0);
            BoxDistanceFunction function = BoxDistanceFunction(model, tileSize);
            opaqueLayer.apply(PaintSignedDistanceOperation(), function, SimpleBrush(1), TriplanarMappingPainter(glm::vec2(0.01f)), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }
        
        {
            std::cout << "\topaqueLayer.paint(box)"<< std::endl;
            glm::vec3 min = glm::vec3(1500+128,256-128,-1000+128);
            glm::vec3 len = glm::vec3(256.0f, 512.0f, 512.0f);
            Transformation model = Transformation(BoundingBox(min,min+len), 0, 0, 0);
            BoxDistanceFunction function = BoxDistanceFunction(model, tileSize);
            opaqueLayer.apply(PaintSignedDistanceOperation(), function, SimpleBrush(1), TriplanarMappingPainter(glm::vec2(0.01f)), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }

        logLoadPhase("paint boxes");

        // ── Infinite terrain camera listener ─────────────────────────────
        // The finite map above is the starting island. This listener keeps
        // stamping the same infinite heightmap around the camera as it moves.
        // It only ever unions new terrain (never replaces existing geometry),
        // so every shape built above and every later brush edit stays intact.
        if (settings_ && infiniteTerrainEnabled) {
            infiniteTerrainListener_ = std::make_shared<InfiniteTerrainListener>(
                opaqueLayer, opaqueUpdateHandler, opaqueDeleteHandler,
                *settings_, mapBoundingVolume, static_cast<float>(tileSize),
                static_cast<float>(height));
            std::cout << "\tinfinite terrain: camera listener attached"
                      << std::endl;
        }
        const double loadMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - loadPhaseStart).count();
        std::cout << "[load] loader total " << loadMs << " ms" << std::endl;
    }

private:
    Settings* settings_ = nullptr;
    std::shared_ptr<InfiniteTerrainListener> infiniteTerrainListener_;
};
