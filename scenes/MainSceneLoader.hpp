#pragma once

#include <algorithm>
#include <iostream>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "InfiniteTerrainListener.hpp"
#include "Scene.hpp"
#include "SceneLoaderCallback.hpp"
#include "TestObjectCatalog.hpp"

// Additional content used by the full procedural loader's terrain/water/fire/
// road sections (the shared catalogue lives in TestObjectCatalog.hpp).
#include "../types/Settings.hpp"
#include "../math/HeightMap.hpp"
#include "../math/GradientPerlinSurface.hpp"
#include "../sdf/primitives/HeightMapDistanceFunction.hpp"
#include "../sdf/primitives/OctreeDifferenceFunction.hpp"
#include "../sdf/primitives/RoadSpline.hpp"
#include "../sdf/primitives/RoadDistanceFunction.hpp"
#include "../sdf/primitives/TriangleStripDistanceFunction.hpp"
#include "../sdf/operations/DeleteSignedDistanceOperation.hpp"
#include "../sdf/operations/PaintSignedDistanceOperation.hpp"
#include "../sdf/operations/IntersectedDistanceFunction.hpp"
#include "../painters/brush/LandBrush.hpp"
#include "../painters/brush/NormalBrush.hpp"

class Settings;

// Full procedural scene loader: terrain/water/fire/road content plus the
// shared TestShape catalogue. The catalogue itself lives in
// TestObjectCatalog.hpp so TestSceneLoader can use it independently.
class MainSceneLoader : public SceneLoaderCallback, public TestObjectCatalog {
public:
    MainSceneLoader() = default;
    explicit MainSceneLoader(Settings* settings) : settings_(settings) {}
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
        // MainSceneLoader only adds terrain to the opaque layer (0).
        return {0};
    }

    SceneCameraPose cameraPose() const override {
        // Wide procedural-map view: same start pose the app used before the
        // scene loaders owned camera selection.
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

        int tileSize = 32;
        int height = 2048;

        // The map is a ball. Using the old square map's half-width as the
        // radius keeps the same 8 km span and terrain-node budget while the
        // island itself becomes round.
        const float mapRadius = 4096.0f;
        BoundingSphere mapBoundingVolume = BoundingSphere(glm::vec3(0.0f), mapRadius);

        {
            std::cout << "\tGradientPerlinSurface"<< std::endl;
            GradientPerlinSurface heightFunction = GradientPerlinSurface(height, 1.0/(256.0f*tileSize), -64);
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
            TriplanarMappingPainter painter;

            // Main terrain: the infinite heightmap limited to the map ball.
            {
                std::cout << "\topaqueLayer.add(heightmap ^ mapBoundingVolume)"<< std::endl;
                Transformation model = Transformation(glm::vec3(mapBoundingVolume.radius), mapBoundingVolume.center, 0, 0, 0);
                SphereDistanceFunction sphere = SphereDistanceFunction(model, tileSize);
                IntersectedDistanceFunction function = IntersectedDistanceFunction(heightMapFunction, sphere);
                opaqueLayer.apply(AddSignedDistanceOperation(), function, landBrush, painter, tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
            }
        }
        logLoadPhase("terrain");

        {
            std::cout << "\topaqueLayer.add(box)"<< std::endl;
            glm::vec3 min = glm::vec3(1500,0,500);
            glm::vec3 len = glm::vec3(512.0f);
            BoundingBox box = BoundingBox(min,min+len);
            Transformation model = Transformation(box.getLength()*0.5f, box.getCenter(), 0, 0, 0);
            BoxDistanceFunction function = BoxDistanceFunction(model, tileSize);
            opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(0), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }

        {
            std::cout << "\topaqueLayer.add(sphere)"<< std::endl;
            glm::vec3 min = glm::vec3(1500,0,500);
            glm::vec3 len = glm::vec3(512.0f);
            BoundingSphere sphere = BoundingSphere(min+3.0f*len/4.0f, 256);
            Transformation model = Transformation(glm::vec3(sphere.radius), sphere.center, 0, 0, 0);
            SphereDistanceFunction function = SphereDistanceFunction(model, tileSize);
            opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(5), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }

        {
            std::cout << "\topaqueLayer.del(sphere)"<< std::endl;
            glm::vec3 min = glm::vec3(1500,0,500);
            glm::vec3 len = glm::vec3(512.0f);
            BoundingSphere sphere = BoundingSphere(min+len, 128);
            Transformation model = Transformation(glm::vec3(sphere.radius), sphere.center, 0, 0, 0);
            SphereDistanceFunction function = SphereDistanceFunction(model, tileSize);
            opaqueLayer.apply(DeleteSignedDistanceOperation(), function, SimpleBrush(20), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }

        {
            std::cout << "\topaqueLayer.del(sphere)"<< std::endl;
            glm::vec3 min = glm::vec3(1500,0,500);
            glm::vec3 len = glm::vec3(512.0f);
            BoundingSphere sphere = BoundingSphere(min+3.0f*len/4.0f, 128);
            Transformation model = Transformation(glm::vec3(sphere.radius), sphere.center, 0, 0, 0);
            SphereDistanceFunction function = SphereDistanceFunction(model, tileSize);
            opaqueLayer.apply(DeleteSignedDistanceOperation(), function, SimpleBrush(4), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }
        
        {
            Transformation model = Transformation();
            std::cout << "\topaqueLayer.del(capsule)"<< std::endl;
            glm::vec3 a = glm::vec3(0,0, -3000);
            glm::vec3 b = glm::vec3(0,500,0);
            float r = 256.0f;
            CapsuleDistanceFunction function(a, b, r, model, tileSize);
            PerlinDistortDistanceEffect distortedFunction = PerlinDistortDistanceEffect(function, 64.0f, 0.1f/32.0f, kEffectOffset, kEffectBrightness, kEffectContrast, model, tileSize);
            opaqueLayer.apply(DeleteSignedDistanceOperation(), distortedFunction, SimpleBrush(7), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }
        logLoadPhase("props");

        if (hasTransparent) {
            std::cout << "\ttransparentLayer.add(sphere)"<< std::endl;
            glm::vec3 center = glm::vec3(1500+512.0f,512.0f,500+512.0f);
            BoundingSphere sphere = BoundingSphere(center, 64);
            Transformation model = Transformation(glm::vec3(sphere.radius), sphere.center, 0, 0, 0);
            SphereDistanceFunction function = SphereDistanceFunction(model, tileSize);
            transparentLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(1), TriplanarMappingPainter(), tileSize, simplifier, transparentUpdateHandler, transparentDeleteHandler);
        }

        if (hasTransparent) {
            std::cout << "\ttransparentLayer.add(sphere)"<< std::endl;
            glm::vec3 center = glm::vec3(1500+256.0f,256.0f,500+512.0f + 256.0f);
            BoundingSphere sphere = BoundingSphere(center, 128);
            Transformation model = Transformation(glm::vec3(sphere.radius), sphere.center, 0, 0, 0);
            SphereDistanceFunction function = SphereDistanceFunction(model, tileSize);
            transparentLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(2), TriplanarMappingPainter(), tileSize, simplifier, transparentUpdateHandler, transparentDeleteHandler);
        }

        {
            std::cout << "\topaqueLayer.add(box)"<< std::endl;
            glm::vec3 min = glm::vec3(1500,0,-1000);
            glm::vec3 len = glm::vec3(512.0f);
            BoundingBox box = BoundingBox(min,min+len);
            Transformation model = Transformation(box.getLength()*0.5f, box.getCenter(), 0, 0, 0);
            BoxDistanceFunction function = BoxDistanceFunction(model, tileSize);
            opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(0), TriplanarMappingPainter(), tileSize*4, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }
        
        {
            std::cout << "\topaqueLayer.add(box)"<< std::endl;
            glm::vec3 min = glm::vec3(2500,0,-1000);
            glm::vec3 len = glm::vec3(512.0f);
            BoundingBox box = BoundingBox(min,min+len);
            Transformation model = Transformation(box.getLength()*0.5f, box.getCenter(), 0, 0, 0);
            BoxDistanceFunction function = BoxDistanceFunction(model, tileSize);
            opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(0), TriplanarMappingPainter(), tileSize*0.25, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }
        logLoadPhase("objects");
    
        if (hasTransparent) {
            std::cout << "\ttransparentLayer.add(water)"<< std::endl;
            const float waterLevel = 0.0f;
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
            Transformation seaModel(seaLevelBox.getLength()*0.5f,
                                    seaLevelBox.getCenter(), 0, 0, 0);
            BoxDistanceFunction seaLevel(seaModel, tileSize);
            OctreeDifferenceFunction belowTerrain(&opaqueLayer, waterVolume, bias);
            IntersectedDistanceFunction function(belowTerrain, seaLevel);
            NormalBrush waterBrush = NormalBrush(
                0, 
                glm::vec3(0.5f, 0.5f, 0.5f)
            );
            transparentLayer.apply(AddSignedDistanceOperation(), function, waterBrush, TriplanarMappingPainter(), tileSize, simplifier, transparentUpdateHandler, transparentDeleteHandler);
        }
        logLoadPhase("water");


        glm::vec3 fireSpotPosition(0.0f, 1200.0f, 0.0f);
        float fireSpotHeight = 64.0f;
        float fireSpotRadius = 128.0f;

        {
            std::cout << "\topaqueLayer.add(fire)"<< std::endl;
            BoundingSphere sphere = BoundingSphere(fireSpotPosition, fireSpotRadius);
            Transformation model = Transformation(glm::vec3(sphere.radius,fireSpotHeight,sphere.radius), sphere.center, 0, 0, 0);
            SphereDistanceFunction function = SphereDistanceFunction(model, tileSize);
            opaqueLayer.apply(AddSignedDistanceOperation(), function, SimpleBrush(4), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }


        {
            std::cout << "\topaqueLayer.add(road)"<< std::endl;
            std::vector<RoadSpline::ControlPoint> ctrlPts;
            glm::vec3 up(0.0f, 1.0f, 0.0f);
            int numPts = 32;
            for (int i = 0; i <= numPts; ++i) {
                float t = (float)i / (float)numPts;
                float angle = t * 2.0f * glm::pi<float>();
                float x = fireSpotRadius * glm::cos(angle);
                float y = fireSpotHeight;
                float z = fireSpotRadius * glm::sin(angle);
                ctrlPts.emplace_back(fireSpotPosition + glm::vec3(x, y, z), up);
            }

            RoadSpline roadSpline(ctrlPts);
            int numSegs = 24;
            float overlap = 0.05f;
            float halfDiag = glm::length(glm::vec2(fireSpotRadius, fireSpotRadius)) * 0.5f;
            for (int i = 0; i < numSegs; ++i) {
                float t0 = (float)i / (float)numSegs;
                float t1 = (float)(i + 1) / (float)numSegs;
                float tMin = std::max(0.0f, t0 - overlap / (float)numSegs);
                float tMax = std::min(1.0f, t1 + overlap / (float)numSegs);
                bool startCap = false;
                bool endCap   = false;
                BoundingSphere segSphere = roadSpline.boundingSphereInRange(tMin, tMax, halfDiag);
                RoadDistanceFunction roadFunc(&roadSpline, 32.0f, 96.0f,
                                              tMin, tMax, startCap, endCap,
                                              segSphere.center, segSphere.radius, Transformation(), tileSize);
                opaqueLayer.apply(AddSignedDistanceOperation(), roadFunc,
                                  SimpleBrush(14), TriplanarMappingPainter(),
                                  tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
            }
        }
        logLoadPhase("fire+road");
        glm::vec3 ringPosition(0.0f, 1000.0f, 0.0f);
        glm::vec3 ringSize(256.0f, 32.0f, 256.0f);
        float ringTileSize = tileSize * 0.125f;

        if (hasTransparent) {
            int numSegs = 12;
            float angleStep = 2.0f * glm::pi<float>() / numSegs;
            float overlap = 0.05f;
            float unitInner = 0.5f;
            float unitOuter = 1.00f;
            float unitHalfThick = 0.125f;

            Transformation tsModel = Transformation(ringSize,
                ringPosition, 0, 0, 0);
            for (int i = 0; i < numSegs; ++i) {
                std::cout << "\ttransparentLayer.add(triangleStrip " << i << ")" << std::endl;
                float a0 = i * angleStep;
                float a1 = (i + 1) * angleStep;

                glm::vec3 v0(unitInner * glm::cos(a0), 0.0f, unitInner * glm::sin(a0));
                glm::vec3 v1(unitOuter * glm::cos(a0), 0.0f, unitOuter * glm::sin(a0));
                glm::vec3 v2(unitInner * glm::cos(a1), 0.0f, unitInner * glm::sin(a1));
                glm::vec3 v3(unitOuter * glm::cos(a1), 0.0f, unitOuter * glm::sin(a1));

                float aMin = a0 - overlap * angleStep;
                float aMax = a1 + overlap * angleStep;
                float hh = unitHalfThick * ringSize.y;
                float y = ringPosition.y;
                BoundingBox aabb;
                aabb.setMin(glm::vec3(std::numeric_limits<float>::max()));
                aabb.setMax(glm::vec3(std::numeric_limits<float>::lowest()));
                int samples = 4;
                for (int j = 0; j <= samples; ++j) {
                    float a = aMin + (aMax - aMin) * ((float)j / (float)samples);
                    float rInner = unitInner * ringSize.x;
                    float rOuter = unitOuter * ringSize.x;
                    glm::vec3 inner(rInner * glm::cos(a), y - hh, rInner * glm::sin(a));
                    glm::vec3 outer(rOuter * glm::cos(a), y + hh, rOuter * glm::sin(a));
                    aabb.setMin(glm::min(aabb.getMin(), inner));
                    aabb.setMin(glm::min(aabb.getMin(), outer));
                    aabb.setMax(glm::max(aabb.getMax(), inner));
                    aabb.setMax(glm::max(aabb.getMax(), outer));
                }
                glm::vec3 segCenter = aabb.getCenter();
                float segRadius = glm::length(aabb.getLength()) * 0.5f;

                TriangleStripDistanceFunction tsFunc(v0, v1, v2, v3, unitHalfThick,
                                                        segCenter, segRadius, tsModel, ringTileSize);
                transparentLayer.apply(AddSignedDistanceOperation(), tsFunc,
                                    SimpleBrush(0), TriplanarMappingPainter(),
                                    ringTileSize, simplifier, transparentUpdateHandler, transparentDeleteHandler);
            }
        }


        logLoadPhase("triangle strips");

        {
            std::cout << "\topaqueLayer.paint(box)"<< std::endl;
            glm::vec3 min = glm::vec3(2500+128,256-128,-1000+128);
            glm::vec3 len = glm::vec3(256.0f, 512.0f, 512.0f);
            BoundingBox box = BoundingBox(min,min+len);
            Transformation model = Transformation(box.getLength()*0.5f, box.getCenter(), 0, 0, 0);
            BoxDistanceFunction function = BoxDistanceFunction(model, tileSize);
            opaqueLayer.apply(PaintSignedDistanceOperation(), function, SimpleBrush(1), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }
        
        {
            std::cout << "\topaqueLayer.paint(box)"<< std::endl;
            glm::vec3 min = glm::vec3(1500+128,256-128,-1000+128);
            glm::vec3 len = glm::vec3(256.0f, 512.0f, 512.0f);
            BoundingBox box = BoundingBox(min,min+len);
            Transformation model = Transformation(box.getLength()*0.5f, box.getCenter(), 0, 0, 0);
            BoxDistanceFunction function = BoxDistanceFunction(model, tileSize);
            opaqueLayer.apply(PaintSignedDistanceOperation(), function, SimpleBrush(1), TriplanarMappingPainter(), tileSize, simplifier, opaqueUpdateHandler, opaqueDeleteHandler);
        }

        logLoadPhase("paint boxes");

        // ── Infinite terrain camera listener ─────────────────────────────
        // The finite map above is the starting island. This listener keeps
        // stamping the same infinite heightmap around the camera as it moves.
        // It only ever unions new terrain (never replaces existing geometry),
        // so every shape built above and every later brush edit stays intact.
        if (settings_) {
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
